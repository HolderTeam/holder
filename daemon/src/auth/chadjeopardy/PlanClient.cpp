#include "auth/chadjeopardy/PlanClient.h"

#include "ai/LookupBatch.h"
#include "platform/CurlCertificates.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <exception>
#include <memory>
#include <set>
#include <utility>

namespace holder::auth::chadjeopardy {
namespace {

using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
constexpr char kModelsUrl[] = "https://api.openai.com/v1/models";
constexpr char kResponsesUrl[] = "https://api.openai.com/v1/responses";
constexpr auto kMaxFrame = std::size_t{1024} * 1024;
constexpr auto kMaxOutput = std::size_t{8} * 1024 * 1024;
constexpr std::size_t kChunkBytes = 4096;
constexpr auto kChunkInterval = std::chrono::milliseconds(500);

struct Transfer {
  CURL* handle;
  const PlanClient::Receive& receive;
  const std::atomic<bool>* stopping;
  const PlanClient::Progress& progress;
  std::exception_ptr failure{};
};

int transfer_progress(void* opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
  auto& transfer = *static_cast<Transfer*>(opaque);
  if (transfer.stopping && transfer.stopping->load()) return 1;
  try {
    if (transfer.progress) transfer.progress();
    return 0;
  } catch (...) {
    transfer.failure = std::current_exception();
    return 1;
  }
}

void require_running(const std::atomic<bool>* stopping) {
  if (stopping && stopping->load()) {
    throw PlanError("provider_request_cancelled", "The daemon is shutting down.");
  }
}

std::size_t receive_body(char* bytes, std::size_t size, std::size_t count, void* opaque) noexcept {
  auto& transfer = *static_cast<Transfer*>(opaque);
  long status = 0;
  try {
    if (curl_easy_getinfo(transfer.handle, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return 0;
    const auto length = size * count;
    transfer.receive(status, std::string_view(bytes, length));
    return length;
  } catch (...) {
    transfer.failure = std::current_exception();
    return 0;
  }
}

long https_request(
    const std::string& url,
    const std::string& access_token,
    const std::optional<std::string>& body,
    const PlanClient::Receive& receive,
    const std::atomic<bool>* stopping,
    const PlanClient::Progress& progress
) {
  static const auto initialized = curl_global_init(CURL_GLOBAL_DEFAULT);
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(
      initialized == CURLE_OK ? curl_easy_init() : nullptr,
      curl_easy_cleanup
  );
  if (!handle) throw PlanError("provider_unavailable", "Could not start the provider request.");
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
      curl_slist_append(nullptr, "Content-Type: application/json"),
      curl_slist_free_all
  );
  if (!headers) throw PlanError("provider_unavailable", "Could not prepare the provider request.");
  Transfer transfer{handle.get(), receive, stopping, progress};
  curl_easy_setopt(handle.get(), CURLOPT_URL, url.c_str());
  curl_easy_setopt(handle.get(), CURLOPT_PROTOCOLS_STR, "https");
  holder::platform::use_certificate_file(handle.get());
  curl_easy_setopt(handle.get(), CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(handle.get(), CURLOPT_SSL_VERIFYPEER, 1L);
  curl_easy_setopt(handle.get(), CURLOPT_SSL_VERIFYHOST, 2L);
  curl_easy_setopt(handle.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle.get(), CURLOPT_CONNECTTIMEOUT, 5L);
  curl_easy_setopt(handle.get(), CURLOPT_TIMEOUT, body ? 900L : 15L);
  if (body) {
    curl_easy_setopt(handle.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(handle.get(), CURLOPT_LOW_SPEED_TIME, 180L);
  }
  curl_easy_setopt(handle.get(), CURLOPT_HTTPAUTH, static_cast<long>(CURLAUTH_BEARER));
  curl_easy_setopt(handle.get(), CURLOPT_XOAUTH2_BEARER, access_token.c_str());
  curl_easy_setopt(handle.get(), CURLOPT_WRITEFUNCTION, receive_body);
  curl_easy_setopt(handle.get(), CURLOPT_WRITEDATA, &transfer);
  if (stopping || progress) {
    curl_easy_setopt(handle.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(handle.get(), CURLOPT_XFERINFOFUNCTION, transfer_progress);
    curl_easy_setopt(handle.get(), CURLOPT_XFERINFODATA, &transfer);
  }
  if (body) {
    curl_easy_setopt(handle.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(
        handle.get(),
        CURLOPT_POSTFIELDSIZE_LARGE,
        static_cast<curl_off_t>(body->size())
    );
    curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, body->c_str());
  }
  const auto result = curl_easy_perform(handle.get());
  if (transfer.failure) std::rethrow_exception(transfer.failure);
  if (result == CURLE_ABORTED_BY_CALLBACK) require_running(stopping);
  long status = 0;
  if (result != CURLE_OK ||
      curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) {
    throw PlanError("provider_unavailable", "The provider connection was interrupted.");
  }
  return status;
}

void append_bounded(std::string& destination, std::string_view piece, std::size_t limit) {
  if (piece.size() > limit - destination.size()) {
    throw PlanError("provider_response_invalid", "The provider response was too large.");
  }
  destination.append(piece);
}

std::string error_code(const Json& error) {
  if (!error.is_object()) return {};
  const auto code = error.find("code");
  return code != error.end() && code->is_string() ? code->get<std::string>() : std::string{};
}

[[noreturn]] void fail_response(const std::string& code, long status = 0) {
  if (code == "subscription_sharing_usage_limit_exceeded") {
    throw PlanError("plan_usage_limit", "The provider plan usage limit was reached.");
  }
  if (code == "subscription_sharing_user_not_eligible") {
    throw PlanError("plan_not_eligible", "This account cannot use its plan in Holder.");
  }
  if (code == "subscription_sharing_usage_unavailable" || status >= 500) {
    throw PlanError("provider_unavailable", "The provider plan is temporarily unavailable.");
  }
  if (status == 401) {
    throw PlanError(
        "provider_authentication_failed",
        "The provider could not authorize this request."
    );
  }
  if (status == 429) {
    throw PlanError("provider_rate_limited", "The provider is rate limiting requests.");
  }
  throw PlanError("provider_request_failed", "The provider could not complete the request.");
}

void require_success(long status, const std::string& body) {
  if (status == 200) return;
  const auto document = Json::parse(body, nullptr, false);
  fail_response(
      document.is_object() && document.contains("error") ? error_code(document["error"])
                                                         : std::string{},
      status
  );
}

struct Turn {
  std::string text;
  Json items;
};

void emit_text(std::string_view text, const PlanClient::TextDelta& on_delta) {
  if (!on_delta) return;
  while (!text.empty()) {
    auto end = std::min(kChunkBytes, text.size());
    while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
      --end;
    on_delta(text.substr(0, end));
    text.remove_prefix(end);
  }
}

class ResponseStream {
 public:
  explicit ResponseStream(const PlanClient::TextDelta& on_delta)
      : on_delta_(on_delta) {}

  bool completed() const { return completed_; }

  void flush_if_ready() {
    // Deliver the first text immediately. Batch later deltas so the replay journal
    // can retain more of the response without delaying sparse text until completion.
    if (emitted_ == 0 || output_.size() - emitted_ >= kChunkBytes ||
        Clock::now() - last_emitted_ >= kChunkInterval) {
      flush();
    }
  }

  void flush() {
    if (!on_delta_ || emitted_ == output_.size()) return;
    last_emitted_ = Clock::now();
    const auto fresh = std::string_view(output_).substr(emitted_);
    emitted_ = output_.size();
    emit_text(fresh, on_delta_);
  }

  void read(std::string_view chunk) {
    while (!chunk.empty()) {
      const auto newline = chunk.find('\n');
      append_bounded(line_, chunk.substr(0, newline), kMaxFrame);
      if (newline == chunk.npos) return;
      chunk.remove_prefix(newline + 1);
      if (line_.ends_with('\r')) line_.pop_back();
      if (line_.empty() && !data_.empty()) {
        event();
        data_.clear();
      } else if (line_.starts_with("data:")) {
        auto data = std::string_view(line_).substr(5);
        if (data.starts_with(' ')) data.remove_prefix(1);
        if (!data_.empty()) append_bounded(data_, "\n", kMaxFrame);
        append_bounded(data_, data, kMaxFrame);
      }
      line_.clear();
    }
  }

  Turn finish() && {
    if (!completed_)
      throw PlanError("provider_stream_interrupted", "The provider stream ended early.");
    return {std::move(output_), std::move(items_)};
  }

 private:
  void event() {
    if (completed_ || data_ == "[DONE]") return;
    const auto document = Json::parse(data_, nullptr, false);
    if (!document.is_object() || !document.contains("type") || !document.at("type").is_string()) {
      throw PlanError(
          "provider_response_invalid",
          "The provider returned an invalid stream event."
      );
    }
    const auto type = document.at("type").get<std::string>();
    if (type == "response.output_text.delta") {
      const auto& delta = document.value("delta", Json{});
      if (!delta.is_string()) {
        throw PlanError(
            "provider_response_invalid",
            "The provider returned an invalid text event."
        );
      }
      const auto& text = delta.get_ref<const std::string&>();
      append_bounded(output_, text, kMaxOutput);
      flush_if_ready();
    } else if (type == "response.output_item.done") {
      const auto item = document.find("item");
      if (item == document.end() || !item->is_object() || data_.size() > kMaxFrame - item_bytes_)
        throw PlanError("provider_response_invalid", "Invalid provider output items.");
      item_bytes_ += data_.size();
      items_.push_back(*item);
    } else if (type == "response.completed") {
      // Some streams also send each item separately. Use the final list exactly once.
      const auto response = document.find("response");
      if (response != document.end() && response->contains("output")) {
        items_ = response->at("output");
        if (!items_.is_array())
          throw PlanError("provider_response_invalid", "Invalid provider output list.");
      }
      completed_ = true;
      flush();
    } else if (type == "response.incomplete") {
      throw PlanError("provider_response_incomplete", "The provider response was incomplete.");
    } else if (type == "response.failed" || type == "error") {
      const auto response = document.value("response", Json{});
      if (response.is_object() && response.contains("error"))
        fail_response(error_code(response["error"]));
      fail_response(
          document.contains("error") ? error_code(document["error"]) : error_code(document)
      );
    }
  }

  const PlanClient::TextDelta& on_delta_;
  std::string line_;
  std::string data_;
  std::string output_;
  Json items_ = Json::array();
  std::size_t item_bytes_ = 0;
  std::size_t emitted_ = 0;
  Clock::time_point last_emitted_{};
  bool completed_ = false;
};

} // namespace

PlanError::PlanError(std::string error_code, const char* message)
    : std::runtime_error(message),
      code(std::move(error_code)) {}

PlanClient::PlanClient(Transport transport)
    : request_(transport ? std::move(transport) : https_request) {}

std::vector<PlanModel> PlanClient::models(
    const std::string& access_token,
    const std::atomic<bool>* stopping
) const {
  require_running(stopping);
  std::string response;
  const auto status = request_(
      kModelsUrl,
      access_token,
      std::nullopt,
      [&](long, std::string_view bytes) {
        append_bounded(response, bytes, kMaxFrame);
      },
      stopping,
      {}
  );
  require_success(status, response);
  try {
    const auto document = Json::parse(response);
    const auto& models = document.at("models");
    if (!models.is_array()) throw std::runtime_error("Invalid model list");
    std::vector<PlanModel> result;
    for (const auto& model : models) {
      if (model.at("visibility") != "list") continue;
      auto id = model.at("slug").get<std::string>();
      auto name = model.at("display_name").get<std::string>();
      if (!id.empty() && !name.empty()) result.push_back({std::move(id), std::move(name)});
    }
    return result;
  } catch (const std::exception&) {
    throw PlanError("provider_response_invalid", "The provider returned an invalid model list.");
  }
}

namespace {

Turn request_turn(
    const PlanClient::Transport& request,
    const std::string& access_token,
    const Json& body,
    const PlanClient::TextDelta& on_delta,
    const std::atomic<bool>* stopping
) {
  ResponseStream stream(on_delta);
  std::string error_body;
  try {
    const auto status = request(
        kResponsesUrl,
        access_token,
        body.dump(),
        [&](long status, std::string_view bytes) {
          if (status == 200)
            stream.read(bytes);
          else
            append_bounded(error_body, bytes, kMaxFrame);
        },
        stopping,
        [&] {
          stream.flush_if_ready();
        }
    );
    require_success(status, error_body);
  } catch (const PlanError& error) {
    if (!stream.completed() ||
        (error.code != "provider_unavailable" && error.code != "provider_request_cancelled")) {
      stream.flush();
      throw;
    }
  }
  stream.flush();
  return std::move(stream).finish();
}

const std::string& call_field(const Json& item, const char* key, std::size_t limit) {
  const auto field = item.find(key);
  if (field == item.end() || !field->is_string() || field->get_ref<const std::string&>().empty() ||
      field->get_ref<const std::string&>().size() > limit)
    throw PlanError("provider_response_invalid", "Invalid provider tool call.");
  return field->get_ref<const std::string&>();
}

} // namespace

std::string PlanClient::run(
    const std::string& access_token,
    const std::string& model,
    const std::string& prompt,
    const TextDelta& on_delta,
    const std::atomic<bool>* stopping,
    const holder::ai::AssistantTools* tools
) const {
  Json body{
      {"model", model},
      {"input", Json::array({{{"role", "user"}, {"content", prompt}}})},
      {"store", false},
      {"stream", true}
  };
  if (tools) {
    body["tools"] = Json::array(
        {{{"type", "namespace"},
          {"name", "holder"},
          {"description", "Read cards in the current Holder project."},
          {"tools", tools->functions}}}
    );
    body["instructions"] = tools->instructions;
    body["include"] = Json::array({"reasoning.encrypted_content"});
    if (body.dump().size() > holder::ai::kLookupTurnBytes) {
      body.erase("tools");
      body.erase("instructions");
      body.erase("include");
    }
  }
  std::set<std::string> called;
  std::string answer;
  const bool final_only = tools && tools->final_text_only;
  const auto stream = final_only ? TextDelta{} : on_delta;
  for (;;) {
    require_running(stopping);
    if (tools) tools->check_access();
    auto turn = request_turn(request_, access_token, body, stream, stopping);
    if (!final_only) append_bounded(answer, turn.text, kMaxOutput);
    const auto is_call = [](const Json& item) {
      return item.contains("type") && item.at("type") == "function_call";
    };
    if (!body.contains("tools") || !std::ranges::any_of(turn.items, is_call)) {
      if (turn.text.empty())
        throw PlanError("provider_response_empty", "The provider returned no text.");
      if (final_only) {
        emit_text(turn.text, on_delta);
        return turn.text;
      }
      return answer;
    }
    // Stateless plan requests need the complete output, including reasoning, before results.
    auto& input = body["input"];
    const auto before_turn = input.size();
    holder::ai::LookupBatch batch;
    for (const auto& item : turn.items)
      input.push_back(item);
    for (const auto& item : turn.items) {
      if (!is_call(item)) continue;
      require_running(stopping);
      const auto& id = call_field(item, "call_id", 256);
      const auto& name = call_field(item, "name", 128);
      if (!called.insert(id).second ||
          (item.contains("namespace") && item.at("namespace") != "holder") ||
          (item.contains("status") && item.at("status") != "completed"))
        throw PlanError("provider_response_invalid", "Invalid provider tool call.");
      const auto arguments = Json::parse(call_field(item, "arguments", 2048), nullptr, false);
      if (!arguments.is_object())
        throw PlanError("provider_response_invalid", "Invalid provider tool arguments.");
      auto result = batch.call(*tools, name, arguments);
      input.push_back(
          {{"type", "function_call_output"}, {"call_id", id}, {"output", std::move(result)}}
      );
    }
    if (tools->exhausted() || body.dump().size() > holder::ai::kLookupTurnBytes) {
      body.erase("tools");
      body["instructions"] = tools->instructions + "\n" + holder::ai::kFinishLookups;
      const auto payload = [&](std::size_t i) -> Json& {
        return input.at(input.size() - batch.size() + i).at("output");
      };
      while (body.dump().size() > holder::ai::kLookupRequestBytes) {
        if (batch.omit_largest(payload)) continue;
        // The calls and reasoning alone exceed the budget. Keep earlier turns.
        input.get_ref<Json::array_t&>().resize(before_turn);
        break;
      }
    }
    batch.report(*tools, input.size() == before_turn);
  }
}

} // namespace holder::auth::chadjeopardy
