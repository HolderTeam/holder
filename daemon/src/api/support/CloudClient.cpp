#include "api/support/CloudClient.h"

#include "ai/LookupBatch.h"
#include "platform/TrustedCertificates.h"

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <nlohmann/json.hpp>
#include <openssl/ssl.h>
#include <spdlog/spdlog.h>

#include <cctype>
#include <mutex>
#include <utility>

namespace holder::api::support {
namespace {

struct ParsedHttpsBaseUrl {
  std::string host;
  std::string port;
  std::string base_path;
};

std::optional<ParsedHttpsBaseUrl> parse_https_base_url(const std::string& base_url) {
  constexpr const char kPrefix[] = "https://";
  if (base_url.rfind(kPrefix, 0) != 0) return std::nullopt;
  std::string rest = base_url.substr(sizeof(kPrefix) - 1);
  std::string host_port = rest;
  std::string base_path;
  const auto slash = rest.find('/');
  if (slash != std::string::npos) {
    host_port = rest.substr(0, slash);
    base_path = rest.substr(slash);
  }
  if (host_port.empty()) return std::nullopt;
  ParsedHttpsBaseUrl out;
  out.port = "443";
  const auto colon = host_port.find(':');
  if (colon == std::string::npos) {
    out.host = host_port;
  } else {
    out.host = host_port.substr(0, colon);
    out.port = host_port.substr(colon + 1);
  }
  out.base_path = base_path;
  if (out.host.empty()) return std::nullopt;
  return out;
}

std::string url_encode_component(const std::string& in) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(in.size() * 3);
  for (const char raw_ch : in) {
    const unsigned int ch = static_cast<unsigned char>(raw_ch);
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
        ch == '-' || ch == '_' || ch == '.' || ch == '~') {
      out.push_back(static_cast<char>(ch));
    } else {
      out.push_back('%');
      out.push_back(kHex[(ch >> 4U) & 0x0FU]);
      out.push_back(kHex[ch & 0x0FU]);
    }
  }
  return out;
} // LCOV_EXCL_LINE

std::string truncate_bytes(const std::string& text, size_t max_bytes) {
  if (text.size() <= max_bytes) return text;
  return text.substr(0, max_bytes);
}

// Uses live TLS sockets; validated via integration/system tests.
// LCOV_EXCL_START
bool https_post_json(
    const std::string& base_url,
    const std::string& target_path_and_query,
    const std::vector<std::pair<std::string, std::string>>& headers,
    const nlohmann::json& body,
    int* out_status,
    std::string* out_body,
    std::string* error
) {
  namespace http = boost::beast::http;
  namespace ssl = boost::asio::ssl;
  using tcp = boost::asio::ip::tcp;

  try {
    const auto parsed_opt = parse_https_base_url(base_url);
    if (!parsed_opt.has_value()) {
      if (error) *error = "invalid https base_url";
      return false;
    }
    const auto& parsed = parsed_opt.value();
    const std::string target = parsed.base_path + target_path_and_query;

    boost::asio::io_context ioc;
    ssl::context ctx(ssl::context::tls_client);
    holder::platform::trust_system_certificates(ctx);

    tcp::resolver resolver(ioc);
    auto endpoints = resolver.resolve(parsed.host, parsed.port);

    boost::beast::ssl_stream<boost::beast::tcp_stream> stream(ioc, ctx);
    if (!SSL_set_tlsext_host_name(stream.native_handle(), parsed.host.c_str())) {
      if (error) *error = "failed to set tls host name";
      return false;
    }
    boost::beast::get_lowest_layer(stream).connect(endpoints);
    stream.set_verify_mode(ssl::verify_peer);
    stream.set_verify_callback(ssl::host_name_verification(parsed.host));
    stream.handshake(ssl::stream_base::client);

    http::request<http::string_body> req{http::verb::post, target, 11};
    req.set(http::field::host, parsed.host);
    req.set(http::field::user_agent, "holder/cloud-runner");
    req.set(http::field::content_type, "application/json");
    for (const auto& [name, value] : headers) {
      req.set(name, value);
    }
    req.body() = body.dump();
    req.prepare_payload();

    http::write(stream, req);

    boost::beast::flat_buffer buffer;
    http::response<http::string_body> res;
    http::read(stream, buffer, res);

    boost::system::error_code ec;
    (void)stream.shutdown(ec);
    if (ec == boost::asio::error::eof || ec == boost::asio::ssl::error::stream_truncated) {
      ec = {};
    }

    if (out_status) *out_status = static_cast<int>(res.result_int());
    if (out_body) *out_body = res.body();
    return true;
  } catch (const std::exception& ex) {
    if (error) *error = ex.what();
    return false;
  }
}
// LCOV_EXCL_STOP

std::string status_error_code(int status) {
  if (status == 401 || status == 403) return "auth_failed";
  if (status == 402) return "quota_exceeded";
  if (status == 400 || status == 413 || status == 422) return "invalid_request";
  if (status == 404) return "model_unavailable";
  if (status == 429) return "rate_limited";
  if (status == 408 || status == 504) return "provider_timeout";
  if (status >= 500) return "provider_unavailable";
  return "provider_error";
}

std::string lowercase_ascii(std::string s) {
  for (char& ch : s) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

bool contains_insensitive(const std::string& haystack, const std::string& needle) {
  return lowercase_ascii(haystack).find(lowercase_ascii(needle)) != std::string::npos;
}

std::optional<std::string> classify_error_from_body(
    const std::string& provider_kind,
    int status,
    const std::string& response_body
) {
  // OpenRouter answers 403 when moderation, a guardrail or a spending limit blocks a request, which
  // a new key would not fix.
  if (status == 403 && provider_kind == "generic_chat") return std::string("request_refused");
  if (status == 401 || status == 403) return std::string("auth_failed");
  if (status == 408 || status == 504) return std::string("provider_timeout");
  if (status >= 500) return std::string("provider_unavailable");

  // Default mappings from status if body does not provide stronger signal.
  std::string code = status_error_code(status);

  try {
    const auto parsed = nlohmann::json::parse(response_body);
    if (!parsed.contains("error") || !parsed["error"].is_object()) return code;
    const auto& err = parsed["error"];

    if (provider_kind == "generic_responses") {
      if (err.contains("code") && err["code"].is_string() &&
          err["code"].get<std::string>() == "insufficient_quota") {
        return std::string("quota_exceeded");
      }
      if (err.contains("type") && err["type"].is_string() &&
          err["type"].get<std::string>() == "insufficient_quota") {
        return std::string("quota_exceeded");
      }
    }

    // This one answers 400, not 401.
    if (provider_kind == "chocolatefactory_generative_language" && err.contains("message") &&
        err["message"].is_string() &&
        contains_insensitive(err["message"].get<std::string>(), "API key not valid")) {
      return std::string("auth_failed");
    }

    if (provider_kind == "mechatropic_messages" && err.contains("message") &&
        err["message"].is_string()) {
      const std::string msg = err["message"].get<std::string>();
      if (contains_insensitive(msg, "credit balance is too low") ||
          contains_insensitive(msg, "purchase credits") ||
          contains_insensitive(msg, "plans & billing")) {
        return std::string("quota_exceeded");
      }
    }
  } catch (const std::exception& ex) {
    (void)ex;
    // Keep status-based fallback mapping.
  }

  return code;
}

std::optional<std::string> parse_chocolatefactory_text(const nlohmann::json& parsed) {
  if (!parsed.contains("candidates") || !parsed["candidates"].is_array() ||
      parsed["candidates"].empty()) {
    return std::nullopt;
  }
  const auto& first = parsed["candidates"][0];
  if (!first.contains("content") || !first["content"].contains("parts") ||
      !first["content"]["parts"].is_array()) {
    return std::nullopt;
  }
  std::string text;
  for (const auto& part : first["content"]["parts"]) {
    // Thinking models list their thoughts before the answer.
    if (part.contains("thought") && part["thought"] == true) continue;
    if (part.contains("text") && part["text"].is_string()) {
      text += part["text"].get<std::string>();
    }
  }
  if (text.empty()) return std::nullopt;
  return text;
}

std::optional<std::string> parse_generic_chat_text(const nlohmann::json& parsed) {
  if (!parsed.contains("choices") || !parsed["choices"].is_array() || parsed["choices"].empty()) {
    return std::nullopt;
  }
  const auto& choice = parsed["choices"][0];
  if (!choice.contains("message") || !choice["message"].is_object()) return std::nullopt;
  const auto& message = choice["message"];
  if (!message.contains("content")) return std::nullopt;
  const auto& content = message["content"];
  if (content.is_string()) {
    const auto text = content.get<std::string>();
    return text.empty() ? std::nullopt : std::optional<std::string>(text);
  }
  if (content.is_array()) {
    std::string text;
    for (const auto& item : content) {
      if (item.is_object() && item.value("type", "") == "text" && item.contains("text") &&
          item["text"].is_string()) {
        text += item["text"].get<std::string>();
      }
    }
    return text.empty() ? std::nullopt : std::optional<std::string>(text);
  }
  return std::nullopt;
}

std::optional<std::string> parse_generic_responses_text(const nlohmann::json& parsed) {
  // Some compatible services add the whole text here. OpenAI's own API does not: only its SDKs do.
  if (parsed.contains("output_text") && parsed["output_text"].is_string() &&
      !parsed["output_text"].get<std::string>().empty()) {
    return parsed["output_text"].get<std::string>();
  }
  if (!parsed.contains("output") || !parsed["output"].is_array()) return std::nullopt;
  std::string text;
  for (const auto& item : parsed["output"]) {
    // Reasoning and tool calls are listed next to the messages.
    if (!item.is_object() || item.value("type", "") != "message" || !item.contains("content") ||
        !item["content"].is_array()) {
      continue;
    }
    for (const auto& part : item["content"]) {
      if (part.is_object() && part.value("type", "") == "output_text" && part.contains("text") &&
          part["text"].is_string()) {
        text += part["text"].get<std::string>();
      }
    }
  }
  return text.empty() ? std::nullopt : std::optional<std::string>(text);
}

std::optional<std::string> parse_mechatropic_messages_text(const nlohmann::json& parsed) {
  if (!parsed.contains("content") || !parsed["content"].is_array()) {
    return std::nullopt;
  }
  std::string text;
  for (const auto& item : parsed["content"]) {
    if (item.is_object() && item.value("type", "") == "text" && item.contains("text") &&
        item["text"].is_string()) {
      text += item["text"].get<std::string>();
    }
  }
  return text.empty() ? std::nullopt : std::optional<std::string>(text);
}

std::string string_member(const nlohmann::json& object, const char* key) {
  if (!object.is_object()) return {};
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

// Each service answers 200 when it stops early, and says so in a field of its own.
std::string reason_cut_short(const std::string& provider_kind, const nlohmann::json& parsed) {
  const auto first_of = [&](const char* key) {
    const auto it = parsed.find(key);
    return it != parsed.end() && it->is_array() && !it->empty() ? it->front() : nlohmann::json{};
  };
  if (!parsed.is_object()) return {};

  if (provider_kind == "chocolatefactory_generative_language") {
    // A refused prompt has no candidates.
    const auto feedback = parsed.find("promptFeedback");
    if (feedback != parsed.end() && !string_member(*feedback, "blockReason").empty()) {
      return "filtered";
    }
    const auto reason = string_member(first_of("candidates"), "finishReason");
    if (reason.empty() || reason == "STOP" || reason == "FINISH_REASON_UNSPECIFIED") return {};
    if (reason == "MAX_TOKENS") return "length";
    if (reason == "SAFETY" || reason == "RECITATION" || reason == "BLOCKLIST" ||
        reason == "PROHIBITED_CONTENT" || reason == "SPII") {
      return "filtered";
    }
    return "other";
  }
  if (provider_kind == "generic_chat") {
    const auto reason = string_member(first_of("choices"), "finish_reason");
    if (reason == "length") return "length";
    if (reason == "content_filter") return "filtered";
    return reason == "error" ? "other" : "";
  }
  if (provider_kind == "generic_responses") {
    const auto status = string_member(parsed, "status");
    if (status.empty() || status == "completed") return {};
    const auto details = parsed.find("incomplete_details");
    const auto reason = details != parsed.end() ? string_member(*details, "reason") : std::string{};
    if (reason == "max_output_tokens") return "length";
    return reason == "content_filter" ? "filtered" : "other";
  }
  if (provider_kind == "mechatropic_messages") {
    const auto reason = string_member(parsed, "stop_reason");
    if (reason == "max_tokens" || reason == "model_context_window_exceeded") return "length";
    return reason == "refusal" ? "filtered" : "";
  }
  return {};
}

// OpenRouter puts an error at the top of its reply, or on the choice if the model had started.
nlohmann::json reported_error(const nlohmann::json& parsed) {
  if (!parsed.is_object()) return {};
  const auto error = parsed.find("error");
  if (error != parsed.end() && !error->is_null()) return *error;
  const auto choices = parsed.find("choices");
  if (choices == parsed.end() || !choices->is_array() || choices->empty() ||
      !choices->front().is_object()) {
    return {};
  }
  return choices->front().value("error", nlohmann::json{});
}

// The service's own explanation, on one line. Empty if the reply has none.
std::string provider_message(const std::string& response_body) {
  const auto parsed = nlohmann::json::parse(response_body, nullptr, false);
  const auto error = reported_error(parsed);
  auto message = error.is_string() ? error.get<std::string>() : string_member(error, "message");
  for (char& ch : message) {
    if (static_cast<unsigned char>(ch) < 0x20) ch = ' ';
  }
  constexpr std::size_t kMaxBytes = 300;
  if (message.size() > kMaxBytes) {
    auto end = kMaxBytes;
    while (end > 0 && (static_cast<unsigned char>(message[end]) & 0xc0) == 0x80)
      --end;
    message = message.substr(0, end) + "...";
  }
  return message;
}

std::string describe_error(
    const std::string& code,
    const std::string& cut_short,
    const std::string& said
) {
  // The service's words help with these: they name the setting or page that needs attention.
  const auto quoted = [&](std::string text) {
    return said.empty() ? text : text + " It said: " + said;
  };
  if (code == "auth_failed") return quoted("The service did not accept this API key.");
  if (code == "quota_exceeded") return quoted("This API key's account has no credit left.");
  if (code == "rate_limited") {
    return quoted("The service is limiting requests for this API key. Try again in a minute.");
  }
  if (code == "model_unavailable") return quoted("The service does not offer this model.");
  if (code == "provider_unavailable") {
    return "The service is busy or unavailable. Try again in a minute.";
  }
  if (code == "provider_timeout") return "The service took too long to answer. Try again.";
  if (code == "transport_error") {
    return "Could not reach the service. Check the internet connection.";
  }
  if (code == "response_incomplete") {
    if (cut_short == "length") return "The reply reached its length limit before any text.";
    if (cut_short == "filtered") return "The service's content filter stopped the reply.";
    return "The service stopped before writing a reply.";
  }
  if (code == "malformed_response") return "The service sent a reply that Holder could not read.";
  return quoted("The service refused the request.");
}

// Where a model that declines a request explains why, apart from its reply text.
std::optional<std::string> parse_refusal(
    const std::string& provider_kind,
    const nlohmann::json& parsed
) {
  std::string text;
  if (provider_kind == "generic_chat") {
    const auto choices = parsed.value("choices", nlohmann::json::array());
    if (choices.is_array() && !choices.empty()) {
      text = string_member(choices.front().value("message", nlohmann::json::object()), "refusal");
    }
  } else if (provider_kind == "generic_responses") {
    for (const auto& item : parsed.value("output", nlohmann::json::array())) {
      if (string_member(item, "type") != "message") continue;
      for (const auto& part : item.value("content", nlohmann::json::array())) {
        if (string_member(part, "type") == "refusal") text += string_member(part, "refusal");
      }
    }
  }
  return text.empty() ? std::nullopt : std::optional<std::string>(text);
}

std::mutex g_run_cloud_model_override_mu;
CloudModelRunnerOverride g_run_cloud_model_override;
std::mutex g_cloud_transport_post_override_mu;
CloudTransportPostOverride g_cloud_transport_post_override;

} // namespace

long long estimate_tokens_from_text(const std::string& text) {
  if (text.empty()) return 0;
  return static_cast<long long>((text.size() + 3) / 4);
}

std::string compact_context_tail(
    const std::string& context_json,
    long long allowed_context_tokens,
    bool* compacted
) {
  if (compacted) *compacted = false;
  if (allowed_context_tokens <= 0) {
    if (compacted) *compacted = !context_json.empty();
    return {};
  }
  const long long max_bytes = allowed_context_tokens * 4;
  if (max_bytes <= 0 || static_cast<long long>(context_json.size()) <= max_bytes) {
    return context_json;
  }
  if (compacted) *compacted = true;
  auto start = context_json.size() - static_cast<std::size_t>(max_bytes);
  while (start < context_json.size() &&
         (static_cast<unsigned char>(context_json[start]) & 0xc0) == 0x80)
    ++start;
  return std::string("[context_compacted]\n") + context_json.substr(start);
}

CloudResponseParse parse_cloud_response(
    const std::string& provider_kind,
    int status,
    const std::string& response_body
) {
  CloudResponseParse out;
  if (status < 200 || status >= 300) {
    out.error_code = classify_error_from_body(provider_kind, status, response_body)
                         .value_or(status_error_code(status));
    out.error_message = "cloud HTTP " + std::to_string(status) + ": " +
                        truncate_bytes(response_body, 300);
    return out;
  }

  try {
    const auto parsed = nlohmann::json::parse(response_body);
    std::optional<std::string> text;
    if (provider_kind == "chocolatefactory_generative_language") {
      text = parse_chocolatefactory_text(parsed);
    } else if (provider_kind == "generic_chat") {
      text = parse_generic_chat_text(parsed);
    } else if (provider_kind == "generic_responses") {
      text = parse_generic_responses_text(parsed);
    } else if (provider_kind == "mechatropic_messages") {
      text = parse_mechatropic_messages_text(parsed);
    }
    out.cut_short = reason_cut_short(provider_kind, parsed);
    if (!text.has_value()) {
      text = parse_refusal(provider_kind, parsed);
      // Callers must be able to tell it from an answer: it is no summary of a thread, for one.
      if (text.has_value()) out.cut_short = "declined";
    }
    // OpenRouter answers 200 once a model accepts the request, and reports a later failure here.
    const auto error = provider_kind == "generic_chat" ? reported_error(parsed) : nlohmann::json{};
    if (text.has_value()) {
      if (!error.is_null() && out.cut_short.empty()) out.cut_short = "other";
      out.text = std::move(text);
      return out;
    }
    if (!error.is_null()) {
      const auto code = error.is_object() ? error.find("code") : error.end();
      const bool has_status = code != error.end() && code->is_number_integer();
      out.cut_short.clear();
      out.error_code =
          has_status ? classify_error_from_body(provider_kind, code->get<int>(), response_body)
                           .value_or("provider_error")
                     : "provider_error";
      out.error_message = "the service reported an error in its reply";
      return out;
    }
    if (!out.cut_short.empty()) {
      out.error_code = "response_incomplete";
      out.error_message = "the service stopped before writing any text (" + out.cut_short + ")";
      return out;
    }
    out.error_code = "malformed_response";
    out.error_message = "cloud response missing expected text";
    return out;
  } catch (const std::exception& ex) {
    out.error_code = "malformed_response";
    out.error_message = ex.what();
    return out;
  }
} // LCOV_EXCL_LINE

namespace {

using Json = nlohmann::json;

void offer_lookups(
    const std::string& kind,
    Json& request,
    const holder::ai::AssistantTools& tools
) {
  if (kind == "generic_responses") {
    request["input"] = Json::array({{{"role", "user"}, {"content", request.at("input")}}});
    request["instructions"] = tools.instructions;
    request["store"] = false;
    request["include"] = Json::array({"reasoning.encrypted_content"});
    request["tools"] = tools.functions;
    return;
  }
  const bool google = kind == "chocolatefactory_generative_language";
  const bool chat = kind == "generic_chat";
  auto functions = Json::array();
  for (auto function : tools.functions) {
    function.erase("type");
    function.erase("strict");
    if (chat) {
      functions.push_back({{"type", "function"}, {"function", function}});
    } else {
      if (google) {
        function["parameters"].erase("additionalProperties");
      } else {
        function["input_schema"] = function.at("parameters");
        function.erase("parameters");
      }
      functions.push_back(std::move(function));
    }
  }
  if (google) {
    request["systemInstruction"] = {{"parts", Json::array({{{"text", tools.instructions}}})}};
    request["contents"][0]["role"] = "user";
    request["tools"] = Json::array({{{"functionDeclarations", functions}}});
  } else {
    if (chat) {
      auto& messages = request["messages"];
      messages.insert(messages.begin(), Json{{"role", "system"}, {"content", tools.instructions}});
    } else {
      request["system"] = tools.instructions;
    }
    request["tools"] = std::move(functions);
  }
}

void finish_lookups(const std::string& kind, Json& request) {
  if (kind == "mechatropic_messages") {
    // Preserve the prefix of any thinking blocks, including system and tool definitions.
    // Tool results must come first in the user turn, followed by any new text.
    request["tool_choice"] = {{"type", "none"}};
    auto& content = request.at("messages").back().at("content");
    if (content.is_array())
      content.push_back({{"type", "text"}, {"text", holder::ai::kFinishLookups}});
    else
      content.get_ref<std::string&>().append("\n").append(holder::ai::kFinishLookups);
    return;
  }
  request.erase("tools");
  auto& system = kind == "generic_responses" ? request.at("instructions")
                 : kind == "generic_chat"
                     ? request.at("messages").at(0).at("content")
                     : request.at("systemInstruction").at("parts").at(0).at("text");
  system.get_ref<std::string&>().append("\n").append(holder::ai::kFinishLookups);
}

// An invitation to use a tool needs room for both the request and a subsequent
// answer. Leave 64 tokens for the final instruction and disabling tools.
bool fits_lookup_budget(
    const CloudModelConfig& model,
    const CloudLookupUsage& used,
    const Json& request,
    bool offer_tools
) {
  const auto body = request.dump();
  if (body.size() > (offer_tools ? holder::ai::kLookupTurnBytes : holder::ai::kLookupRequestBytes))
    return false;
  const long long count = offer_tools ? 2 : 1;
  const auto cost = count * (estimate_tokens_from_text(body) + kCloudResponseReserve) +
                    (offer_tools ? 64 : 0);
  return (model.rpm <= 0 || used.minute_requests + count <= model.rpm) &&
         (model.rpd <= 0 || used.day_requests + count <= model.rpd) &&
         (model.tpm <= 0 || used.minute_tokens + cost <= model.tpm);
}

// The last turn is complete, including the instruction to finish. Only its
// result payloads are replaceable, never tool IDs, signatures or reasoning.
Json& lookup_payload(const std::string& kind, Json& request, std::size_t count, std::size_t i) {
  if (kind == "generic_responses") {
    auto& input = request.at("input");
    return input.at(input.size() - count + i).at("output");
  }
  if (kind == "generic_chat") {
    auto& messages = request.at("messages");
    return messages.at(messages.size() - count + i).at("content");
  }
  if (kind == "mechatropic_messages")
    return request.at("messages").back().at("content").at(i).at("content");
  return request.at("contents")
      .back()
      .at("parts")
      .at(i)
      .at("functionResponse")
      .at("response")
      .at("result");
}

// Keep each provider's original assistant turn, including any reasoning or thought signatures.
// Material from a lookup is always a function result, never an instruction or a user prompt.
bool continue_lookups(
    const std::string& kind,
    Json& request,
    const Json& reply,
    const holder::ai::AssistantTools& tools,
    holder::ai::LookupBatch& batch
) {
  const auto invoke = [&](const Json& function, const Json& args) {
    const auto& name = function.at("name").get_ref<const std::string&>();
    auto arguments = args.is_string() ? Json::parse(args.get_ref<const std::string&>()) : args;
    return batch.call(tools, name, arguments);
  };
  auto results = Json::array();
  if (kind == "generic_responses") {
    if (!reply.contains("output") || reply.value("status", "completed") != "completed")
      return false;
    for (const auto& item : reply.at("output")) {
      if (item.value("type", "") != "function_call") continue;
      results.push_back(
          {{"type", "function_call_output"},
           {"call_id", item.at("call_id")},
           {"output", invoke(item, item.at("arguments"))}}
      );
    }
    if (results.empty()) return false;
    for (const auto& item : reply.at("output"))
      request["input"].push_back(item);
    for (const auto& item : results)
      request["input"].push_back(item);
  } else if (kind == "generic_chat") {
    // Leave refusals and provider errors (including partial choices) to the response parser.
    if (!reported_error(reply).is_null() || !reply.contains("choices") ||
        !reply.at("choices").is_array() || reply.at("choices").empty() ||
        !reply.at("choices").front().contains("message"))
      return false;
    const auto& message = reply.at("choices").front().at("message");
    if (!message.contains("tool_calls") || message.at("tool_calls").empty()) return false;
    request["messages"].push_back(message);
    for (const auto& item : message.at("tool_calls")) {
      const auto& fn = item.at("function");
      request["messages"].push_back(
          {{"role", "tool"},
           {"tool_call_id", item.at("id")},
           {"content", invoke(fn, fn.at("arguments"))}}
      );
    }
  } else if (kind == "mechatropic_messages") {
    if (reply.value("stop_reason", "") != "tool_use") return false;
    for (const auto& item : reply.at("content")) {
      if (item.value("type", "") != "tool_use") continue;
      results.push_back(
          {{"type", "tool_result"},
           {"tool_use_id", item.at("id")},
           {"content", invoke(item, item.at("input"))}}
      );
    }
    if (results.empty()) return false;
    request["messages"].push_back({{"role", "assistant"}, {"content", reply.at("content")}});
    request["messages"].push_back({{"role", "user"}, {"content", results}});
  } else {
    if (!reply.contains("candidates") || reply.at("candidates").empty() ||
        !reply.at("candidates").at(0).contains("content"))
      return false;
    const auto& content = reply.at("candidates").at(0).at("content");
    for (const auto& part : content.at("parts")) {
      if (!part.contains("functionCall")) continue;
      const auto& fn = part.at("functionCall");
      Json response = {
          {"name", fn.at("name")},
          {"response", {{"result", Json::parse(invoke(fn, fn.value("args", Json::object())))}}}
      };
      if (fn.contains("id")) response["id"] = fn.at("id");
      results.push_back({{"functionResponse", std::move(response)}});
    }
    if (results.empty()) return false;
    request["contents"].push_back(content);
    request["contents"].push_back({{"role", "user"}, {"parts", results}});
  }
  return true;
}

} // namespace

std::optional<std::string> run_cloud_model(
    const CloudProviderConfig& provider,
    const CloudModelConfig& model,
    const std::string& api_key,
    const std::string& prompt_with_context,
    std::string* error,
    CloudCallInfo* info,
    const holder::ai::AssistantTools* tools,
    CloudLookupUsage usage,
    const RecordLookupUsage& record_usage
) {
  if (info) *info = {};
  CloudModelRunnerOverride override_fn;
  {
    std::lock_guard<std::mutex> lock(g_run_cloud_model_override_mu);
    override_fn = g_run_cloud_model_override;
  }
  if (override_fn) {
    return override_fn(provider, model, api_key, prompt_with_context, error);
  }

  if (provider.kind != "chocolatefactory_generative_language" && provider.kind != "generic_chat" &&
      provider.kind != "generic_responses" && provider.kind != "mechatropic_messages") {
    if (error) *error = "unsupported provider kind: " + provider.kind;
    return std::nullopt;
  }
  std::string target = model.endpoint;
  if (target.empty()) {
    if (error) *error = "missing provider model endpoint";
    return std::nullopt;
  }

  std::vector<std::pair<std::string, std::string>> headers;
  if (provider.auth_type == "api_key_query") {
    const std::string key_param = provider.key_param.empty() ? "key" : provider.key_param;
    target += "?" + key_param + "=" + url_encode_component(api_key);
  } else if (provider.auth_type == "bearer_header") {
    const std::string header_name = provider.header_name.empty() ? "Authorization"
                                                                 : provider.header_name;
    const std::string prefix = provider.bearer_prefix.empty() ? "Bearer" : provider.bearer_prefix;
    headers.emplace_back(header_name, prefix + " " + api_key);
  } else if (provider.auth_type == "header_key") {
    const std::string header_name = provider.header_name.empty() ? "x-api-key"
                                                                 : provider.header_name;
    headers.emplace_back(header_name, api_key);
  } else {
    if (error) *error = "unsupported auth type: " + provider.auth_type;
    return std::nullopt;
  }

  nlohmann::json req;
  if (provider.kind == "chocolatefactory_generative_language") {
    req["contents"] = nlohmann::json::array({nlohmann::json{
        {"parts", nlohmann::json::array({nlohmann::json{{"text", prompt_with_context}}})}
    }});
  } else if (provider.kind == "generic_chat") {
    req["model"] = model.id;
    req["messages"] = nlohmann::json::array({nlohmann::json{
        {"role", "user"},
        {"content", prompt_with_context},
    }});
  } else if (provider.kind == "generic_responses") {
    req["model"] = model.id;
    req["input"] = prompt_with_context;
  } else if (provider.kind == "mechatropic_messages") {
    headers.emplace_back("anthropic-version", "2023-06-01");
    req["model"] = model.id;
    // This service requires a limit. The reply is not streamed, so one much longer than this could
    // outlast a client waiting for it.
    req["max_tokens"] = 8000;
    req["messages"] = nlohmann::json::array({nlohmann::json{
        {"role", "user"},
        {"content", prompt_with_context},
    }});
  }

  if (tools) {
    // A prompt that fits the provider on its own need not fit the lookup loop.
    auto with_tools = req;
    offer_lookups(provider.kind, with_tools, *tools);
    if (fits_lookup_budget(model, usage, with_tools, true))
      req = std::move(with_tools);
    else if (provider.kind == "generic_responses")
      req["store"] = false;
  }
  bool can_lookup = req.contains("tools");
  for (;;) {
    if (tools) tools->check_access();
    const auto sent = tools ? estimate_tokens_from_text(req.dump()) : 0;
    int status = 0;
    std::string response_body;
    std::string transport_error;
    CloudTransportPostOverride transport_override;
    {
      std::lock_guard<std::mutex> lock(g_cloud_transport_post_override_mu);
      transport_override = g_cloud_transport_post_override;
    }
    const bool transport_ok = transport_override ? transport_override(
                                                       provider.base_url,
                                                       target,
                                                       headers,
                                                       req.dump(),
                                                       &status,
                                                       &response_body,
                                                       &transport_error
                                                   )
                                                 : https_post_json(
                                                       provider.base_url,
                                                       target,
                                                       headers,
                                                       req,
                                                       &status,
                                                       &response_body,
                                                       &transport_error
                                                   );
    if (!transport_ok) {
      spdlog::warn("Cloud request to {} failed: {}", provider.id, transport_error);
      if (error) *error = describe_error("transport_error", {}, {});
      if (info) {
        info->error_code = "transport_error";
        info->error_reason = describe_error("transport_error", {}, {});
      }
      return std::nullopt;
    }

    if (tools && can_lookup && status >= 200 && status < 300) {
      try {
        auto next = req;
        holder::ai::LookupBatch batch;
        if (continue_lookups(provider.kind, next, Json::parse(response_body), *tools, batch)) {
          const auto received = estimate_tokens_from_text(response_body);
          if (record_usage) {
            usage = record_usage(sent, received);
          } else {
            ++usage.minute_requests;
            ++usage.day_requests;
            usage.minute_tokens += sent + received;
          }
          can_lookup = !tools->exhausted() && fits_lookup_budget(model, usage, next, true);
          if (!can_lookup) {
            finish_lookups(provider.kind, next);
            const auto payload = [&](std::size_t i) -> Json& {
              return lookup_payload(provider.kind, next, batch.size(), i);
            };
            while (!fits_lookup_budget(model, usage, next, false)) {
              if (batch.omit_largest(payload)) continue;
              batch.report(*tools, true);
              next = std::move(req);
              finish_lookups(provider.kind, next);
              // A provider may have used more than its reserved output, or another
              // run may have consumed the remaining quota in the meantime.
              if (!fits_lookup_budget(model, usage, next, false))
                throw holder::ai::LookupError("Project lookups reached this model's request limits."
                );
              break;
            }
          }
          batch.report(*tools);
          req = std::move(next);
          continue;
        }
      } catch (const Json::exception&) {
        throw holder::ai::LookupError("The service returned an invalid project lookup.");
      }
    }
    if (tools && info && status >= 200 && status < 300) info->input_tokens = sent;
    const auto parsed = parse_cloud_response(provider.kind, status, response_body);
    if (!parsed.text.has_value()) {
      spdlog::warn(
          "Cloud model {} of {} failed with {}: HTTP {}",
          model.id,
          provider.id,
          parsed.error_code,
          status
      );
      if (error) {
        *error =
            describe_error(parsed.error_code, parsed.cut_short, provider_message(response_body));
      }
      if (info) {
        info->error_code = parsed.error_code;
        info->error_reason = describe_error(parsed.error_code, parsed.cut_short, {});
      }
      return std::nullopt;
    }
    if (info) info->cut_short = parsed.cut_short;
    return parsed.text;
  }
}

bool cloud_error_is_for_account(const std::string& error_code) {
  return error_code == "auth_failed" || error_code == "quota_exceeded";
}

bool cloud_error_may_pass(const std::string& error_code) {
  return !cloud_error_is_for_account(error_code) && error_code != "response_incomplete" &&
         error_code != "request_refused" && !cloud_error_is_for_model(error_code);
}

bool cloud_error_is_for_model(const std::string& error_code) {
  return error_code == "invalid_request";
}

void set_run_cloud_model_override_for_tests(CloudModelRunnerOverride fn) {
  std::lock_guard<std::mutex> lock(g_run_cloud_model_override_mu);
  g_run_cloud_model_override = std::move(fn);
}

void clear_run_cloud_model_override_for_tests() {
  std::lock_guard<std::mutex> lock(g_run_cloud_model_override_mu);
  g_run_cloud_model_override = nullptr;
}

void set_cloud_transport_post_override_for_tests(CloudTransportPostOverride fn) {
  std::lock_guard<std::mutex> lock(g_cloud_transport_post_override_mu);
  g_cloud_transport_post_override = std::move(fn);
}

void clear_cloud_transport_post_override_for_tests() {
  std::lock_guard<std::mutex> lock(g_cloud_transport_post_override_mu);
  g_cloud_transport_post_override = nullptr;
}

} // namespace holder::api::support
