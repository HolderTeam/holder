#include "llm/LocalModelRunner.h"
#include "ai/AssistantTools.h"
#include "core/ActivityTracker.h"
#include "llm/ChatTurn.h"

#include <curl/curl.h>
#include <spdlog/spdlog.h>

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/process/v2/environment.hpp>
#include <boost/process/v2/process.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <optional>
#include <thread>

namespace holder::llm {
namespace {

template <typename T> void ignore_result(T&&) noexcept {}

long long now_epoch_seconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch()
  )
      .count();
}

std::string getenv_or(const char* key, const std::string& fallback) {
  const char* val = std::getenv(key);
  if (val && *val) {
    return std::string(val);
  }
  return fallback;
}

std::string trim(const std::string& input) {
  size_t start = 0;
  while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start]))) {
    ++start;
  }
  size_t end = input.size();
  while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1]))) {
    --end;
  }
  return input.substr(start, end - start);
}

struct SuggestionResponse {
  std::size_t limit;
  std::string body;
};

std::size_t read_suggestion_response(
    char* data,
    std::size_t size,
    std::size_t count,
    void* client
) {
  auto& response = *static_cast<SuggestionResponse*>(client);
  const auto length = size * count;
  if (length > response.limit - response.body.size()) return 0;
  response.body.append(data, length);
  return length;
}

int stop_suggestion_request(void* client, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
  return static_cast<const std::atomic<bool>*>(client)->load() ? 1 : 0;
}

bool cloud_model(std::string_view name) {
  return name.ends_with(":cloud") || name.ends_with("-cloud");
}

constexpr auto kConnectLimit = std::chrono::seconds(2);
// A busy server can be slow to describe a model.
constexpr auto kAnswerLimit = std::chrono::seconds(10);
constexpr auto kClosingCheck = std::chrono::milliseconds(50);

bool installed_model(const nlohmann::json& info) {
  return !info.contains("remote_model") && !info.contains("remote_host") &&
         info.contains("model_info") && info.at("model_info").is_object() &&
         !info.at("model_info").empty();
}

std::size_t chat_context_size(const nlohmann::json& info) {
  // Limit memory use even when the model advertises a very large training window.
  const auto& metadata = info.at("model_info");
  const auto architecture = metadata.find("general.architecture");
  if (architecture == metadata.end() || !architecture->is_string()) return 4096;
  const auto key = architecture->get_ref<const std::string&>() + ".context_length";
  const auto limit = metadata.find(key);
  if (limit == metadata.end() || !limit->is_number_unsigned() || *limit == 0) return 4096;
  return std::min<std::size_t>(16384, limit->get<std::size_t>());
}

bool can_generate_local_suggestion(std::string_view name) {
  if (name.empty() || cloud_model(name)) return false;
  if (const auto slash = name.rfind('/'); slash != std::string_view::npos)
    name.remove_prefix(slash + 1);
  auto family = std::string(name.substr(0, name.find(':')));
  std::ranges::transform(family, family.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  constexpr std::string_view embedding_families[]{
      "nomic-embed",
      "mxbai-embed",
      "all-minilm",
      "bge-",
      "snowflake-arctic-embed",
      "qwen3-embedding",
      "embeddinggemma"
  };
  return std::ranges::none_of(embedding_families, [&](std::string_view embedding) {
    return family.starts_with(embedding);
  });
}

// The models in Ollama's answer that run on this device.
std::vector<LocalModel> parse_models(const std::string& body) {
  std::vector<LocalModel> models;
  const auto json = nlohmann::json::parse(body);
  if (!json.contains("models") || !json["models"].is_array()) return models;
  for (const auto& model : json["models"]) {
    LocalModel item;
    if (model.contains("name")) item.name = model["name"].get<std::string>();
    // A cloud model can be listed by a loopback Ollama server. Never route a
    // prompt or an automatic title to it as if it ran on this device.
    if (cloud_model(item.name) || model.contains("remote_model") || model.contains("remote_host"))
      continue;
    if (model.contains("digest")) item.digest = model["digest"].get<std::string>();
    if (model.contains("size")) item.size = model["size"].get<long long>();
    if (model.contains("modified_at")) item.modified_at = model["modified_at"].get<std::string>();
    models.push_back(item);
  }
  return models;
}

} // namespace

struct LocalModelRunner::RunnerProcess {
  std::mutex mu;
  boost::asio::io_context ioc;
  std::optional<boost::process::v2::process::handle_type> handle;
};

LocalModelRunner::LocalModelRunner()
    : host_(getenv_or("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1")),
      port_(getenv_or("HOLDER_MODEL_RUNNER_PORT", "11434")),
      exec_path_(getenv_or("HOLDER_MODEL_RUNNER_BIN", "")),
      allow_spawn_(true) {
  const char* fake = std::getenv("HOLDER_MODEL_RUNNER_FAKE");
  if (fake && std::string(fake) == "1") {
    fake_mode_ = true;
  }
}

LocalModelRunner::LocalModelRunner(
    std::string host,
    std::string port,
    std::string exec_path,
    bool allow_spawn
)
    : host_(std::move(host)),
      port_(std::move(port)),
      exec_path_(std::move(exec_path)),
      allow_spawn_(allow_spawn) {
  const char* fake = std::getenv("HOLDER_MODEL_RUNNER_FAKE");
  if (fake && std::string(fake) == "1") {
    fake_mode_ = true;
  }
}

LocalModelRunner::~LocalModelRunner() {
  closing_.store(true);
  {
    std::lock_guard<std::mutex> lock(pull_threads_mu_);
    for (auto& thread : pull_threads_) {
      if (thread.joinable()) {
        thread.join();
      }
    }
    pull_threads_.clear();
  }

  if (background_thread_.joinable()) {
    if (background_thread_.get_id() == std::this_thread::get_id()) {
      background_thread_.detach(); // LCOV_EXCL_LINE
      return; // LCOV_EXCL_LINE
    }
    background_thread_.join();
  }
}

void LocalModelRunner::start_background_probe() {
  if (fake_mode_) {
    RunnerStatus fake;
    fake.available = true;
    fake.spawn_attempted = false;
    fake.last_checked = now_epoch_seconds();
    fake.version = "fake";
    LocalModel model;
    model.name = "fake-echo";
    model.size = 1;
    fake.models.push_back(model);
    std::lock_guard<std::mutex> lock(mu_);
    status_ = std::move(fake);
    return;
  }
  bool expected = false;
  if (!background_started_.compare_exchange_strong(expected, true)) {
    return;
  }
  background_thread_ = std::thread([this]() {
    probe(true);
  });
}

RunnerStatus LocalModelRunner::status() const {
  std::lock_guard<std::mutex> lock(mu_);
  if (status_override_for_tests_.has_value()) {
    return status_override_for_tests_.value();
  }
  return status_;
}

RunnerStatus LocalModelRunner::retry() {
  if (fake_mode_) {
    RunnerStatus fake;
    fake.available = true;
    fake.spawn_attempted = false;
    fake.last_checked = now_epoch_seconds();
    fake.version = "fake";
    LocalModel model;
    model.name = "fake-echo";
    model.size = 1;
    fake.models.push_back(model);
    std::lock_guard<std::mutex> lock(mu_);
    status_ = std::move(fake);
    return status_;
  }
  probe(true);
  return status();
}

void LocalModelRunner::set_fake_mode(bool enabled) { fake_mode_ = enabled; }

void LocalModelRunner::set_status_override_for_tests(const std::optional<RunnerStatus>& status) {
  std::lock_guard<std::mutex> lock(mu_);
  status_override_for_tests_ = status;
}

void LocalModelRunner::set_stream_generate_override_for_tests(StreamGenerateOverride override_fn) {
  std::lock_guard<std::mutex> lock(mu_);
  stream_generate_override_for_tests_ = std::move(override_fn);
}

void LocalModelRunner::clear_overrides_for_tests() {
  std::lock_guard<std::mutex> lock(mu_);
  status_override_for_tests_.reset();
  stream_generate_override_for_tests_ = nullptr;
}

std::string LocalModelRunner::generate_job_id() {
  static std::atomic<unsigned long long> counter{0};
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto seq = ++counter;
  return "pull-" + std::to_string(static_cast<unsigned long long>(now)) + "-" + std::to_string(seq);
}

LocalModelRunner::PullJob LocalModelRunner::start_pull(const std::string& model) {
  PullJob job;
  if (model.empty()) {
    job.status = "failed";
    job.error = "missing model";
    job.updated_at = now_epoch_seconds();
    return job;
  }

  {
    std::lock_guard<std::mutex> lock(pulls_mu_);
    for (auto& [id, existing] : pulls_) {
      if (existing.model == model &&
          (existing.status == "queued" || existing.status == "downloading" ||
           existing.status == "verifying")) {
        return existing;
      }
    }
  }

  job.job_id = generate_job_id();
  job.model = model;
  job.status = "queued";
  job.updated_at = now_epoch_seconds();

  {
    std::lock_guard<std::mutex> lock(pulls_mu_);
    pulls_[job.job_id] = job;
  }

  if (fake_mode_) {
    return job;
  }

  std::lock_guard<std::mutex> lock(pull_threads_mu_);
  // A model download outlives the request that started it; it is work until it finishes.
  pull_threads_.emplace_back(
      [this, job_id = job.job_id, model, activity_scope = holder::core::activity().begin()]() {
        run_pull(job_id, model);
      }
  );
  return job;
}

std::optional<LocalModelRunner::PullJob> LocalModelRunner::get_pull(const std::string& job_id
) const {
  std::lock_guard<std::mutex> lock(pulls_mu_);
  maybe_complete_fake_pulls_locked();
  const auto it = pulls_.find(job_id);
  if (it == pulls_.end()) {
    return std::nullopt;
  }
  return it->second;
}

std::vector<LocalModelRunner::PullJob> LocalModelRunner::list_pulls() const {
  std::lock_guard<std::mutex> lock(pulls_mu_);
  maybe_complete_fake_pulls_locked();
  std::vector<PullJob> out;
  out.reserve(pulls_.size());
  for (const auto& [id, job] : pulls_) {
    (void)id;
    out.push_back(job);
  }
  return out;
}

void LocalModelRunner::maybe_complete_fake_pulls_locked() const {
  if (!fake_mode_) return;

  for (auto& [id, job] : pulls_) {
    (void)id;
    if (job.status != "queued") continue;
    job.status = "completed";
    job.progress.stage = "success";
    job.progress.total = 1;
    job.progress.completed = 1;
    job.progress.percent = 100.0;
    job.updated_at = now_epoch_seconds();
  }
}

bool LocalModelRunner::http_json(
    const std::string& target,
    std::string* out,
    std::string* error,
    const std::string& post
) {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  try {
    boost::asio::io_context ioc;
    tcp::resolver resolver(ioc);
    auto endpoints = resolver.resolve(host_, port_);

    boost::beast::tcp_stream stream(ioc);

    http::request<http::string_body> req{
        post.empty() ? http::verb::get : http::verb::post,
        target,
        11
    };
    if (!post.empty()) {
      req.set(http::field::content_type, "application/json");
      req.body() = post;
      req.prepare_payload();
    }
    req.set(http::field::host, host_);
    req.set(http::field::user_agent, "holder/model-runner");

    boost::beast::flat_buffer buffer;
    http::response<http::string_body> res;
    boost::system::error_code failure;
    // The stream's time limits apply only to these asynchronous calls.
    stream.expires_after(kConnectLimit);
    stream.async_connect(endpoints, [&](boost::system::error_code connected, const auto&) {
      if ((failure = connected)) return;
      stream.expires_after(kAnswerLimit);
      http::async_write(stream, req, [&](boost::system::error_code written, std::size_t) {
        if ((failure = written)) return;
        http::async_read(stream, buffer, res, [&](boost::system::error_code answered, std::size_t) {
          failure = answered;
        });
      });
    });
    while (!ioc.stopped()) {
      if (closing_.load()) {
        // Let the calls finish before what they write to is gone.
        stream.close();
        ioc.run();
        throw std::runtime_error("The model runner is closing.");
      }
      ioc.run_for(kClosingCheck);
    }
    if (failure) throw boost::system::system_error(failure);

    boost::system::error_code ec;
    ignore_result(stream.socket().shutdown(tcp::socket::shutdown_both, ec)
    ); // NOLINT(bugprone-unused-return-value)

    if (res.result() != http::status::ok) {
      if (error) {
        *error = "HTTP " + std::to_string(res.result_int());
      }
      return false;
    }

    if (out) {
      *out = res.body();
    }
    return true;
  } catch (const std::exception& ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

std::optional<LocalModel> LocalModelRunner::find_model(const std::string& name) {
  bool pretend = fake_mode_;
  {
    std::lock_guard<std::mutex> lock(mu_);
    pretend = pretend || status_override_for_tests_.has_value();
  }
  std::vector<LocalModel> models;
  if (pretend) {
    const auto known = status();
    if (known.available) models = known.models;
  } else {
    std::string body;
    if (!http_json("/api/tags", &body, nullptr)) return std::nullopt;
    try {
      models = parse_models(body);
    } catch (const nlohmann::json::exception&) {
      return std::nullopt;
    }
  }
  const auto found = std::ranges::find_if(models, [&](const LocalModel& model) {
    return name.empty() ? can_generate_local_suggestion(model.name) : model.name == name;
  });
  return found == models.end() ? std::nullopt : std::optional(*found);
}

std::optional<std::string> LocalModelRunner::generate_local_suggestion(
    const std::string& prompt,
    const std::atomic<bool>& stop,
    std::optional<std::string_view> preferred_model,
    std::chrono::milliseconds timeout,
    const SuggestionOptions& suggestion
) {
  if (stop.load() || timeout.count() <= 0 || suggestion.max_tokens <= 0) return std::nullopt;
  const auto& format = suggestion.format;
  std::string model;
  if (preferred_model) {
    if (!can_generate_local_suggestion(*preferred_model)) return std::nullopt;
    model = *preferred_model;
  } else {
    const auto available = status();
    if (!available.available) return std::nullopt;
    const LocalModel* selected = nullptr;
    for (const auto& candidate : available.models) {
      if (!can_generate_local_suggestion(candidate.name)) continue;
      if (!selected ||
          (candidate.size > 0 && (selected->size == 0 || candidate.size < selected->size)))
        selected = &candidate;
    }
    if (!selected) return std::nullopt;
    model = selected->name;
  }

  StreamGenerateOverride override_fn;
  {
    std::lock_guard<std::mutex> lock(mu_);
    override_fn = stream_generate_override_for_tests_;
  }
  if (override_fn) {
    std::string title;
    const auto collect = [&title](const std::string& chunk) {
      title += chunk;
    };
    const std::string wanted(format.empty() ? "{}" : format);
    return override_fn(model, prompt, wanted, collect, nullptr) ? std::optional(title)
                                                                : std::nullopt;
  }
  if (fake_mode_) return std::nullopt;

  // A configured fast model can be on another computer or be a local alias for a
  // cloud model. Verify both the endpoint and current model before sending any text.
  boost::system::error_code ec;
  const auto address =
      boost::asio::ip::make_address(host_ == "localhost" ? "127.0.0.1" : host_, ec);
  if (ec || !address.is_loopback() || port_.empty() ||
      port_.find_first_not_of("0123456789") != std::string::npos)
    return std::nullopt;
  const auto host = address.is_v6() ? "[" + address.to_string() + "]" : address.to_string();
  const auto base = "http://" + host + ":" + port_;
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  static const auto curl_status = curl_global_init(CURL_GLOBAL_DEFAULT);
  if (curl_status != CURLE_OK) return std::nullopt;
  const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(
      curl_easy_init(),
      curl_easy_cleanup
  );
  const std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
      curl_slist_append(nullptr, "Content-Type: application/json"),
      curl_slist_free_all
  );
  if (!curl || !headers) return std::nullopt;
  curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "http");
  curl_easy_setopt(curl.get(), CURLOPT_NOPROXY, "*");
  curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
  curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, read_suggestion_response);
  curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, stop_suggestion_request);
  curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &stop);
  const auto post = [&](const std::string& path, const nlohmann::json& payload, std::size_t limit) {
    using namespace std::chrono;
    const auto remaining = duration_cast<milliseconds>(deadline - steady_clock::now());
    if (remaining.count() <= 0 || stop.load()) return nlohmann::json{};
    std::string body;
    try {
      body = payload.dump();
    } catch (const nlohmann::json::exception&) {
      // Malformed text should leave the built-in suggestion in place.
      return nlohmann::json{};
    }
    SuggestionResponse response{limit, {}};
    curl_easy_setopt(curl.get(), CURLOPT_URL, (base + path).c_str());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, static_cast<long>(remaining.count()));
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
    if (curl_easy_perform(curl.get()) != CURLE_OK || stop.load()) return nlohmann::json{};
    long status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    if (status != 200) return nlohmann::json{};
    return nlohmann::json::parse(response.body, nullptr, false);
  };
  const auto info = post("/api/show", {{"model", model}}, 2 * 1024 * 1024);
  if (!installed_model(info)) return std::nullopt;
  nlohmann::json options{{"num_predict", suggestion.max_tokens}};
  {
    // Switching the context size can reload the model just to write a title.
    // Leave suggestion-only models at their usual allocation.
    std::lock_guard<std::mutex> lock(mu_);
    if (model == last_chat_model_) options["num_ctx"] = chat_context_size(info);
  }
  nlohmann::json request{
      {"model", model},
      {"prompt", prompt},
      {"stream", false},
      // A reasoning model would otherwise spend every token thinking, and answer with nothing.
      {"think", false},
      {"options", std::move(options)}
  };
  if (!format.empty()) request["format"] = nlohmann::json::parse(format);
  const auto parsed = post("/api/generate", request, 16384);
  if (!parsed.is_object() || !parsed.contains("response") || !parsed["response"].is_string())
    return std::nullopt;
  return parsed["response"].get<std::string>();
}

std::size_t LocalModelRunner::local_tool_context(const std::string& model) {
  // A manual server or a cloud model behind Ollama must never receive local project lookups.
  boost::system::error_code ec;
  const auto address = boost::asio::ip::make_address(host_, ec);
  if (ec || !address.is_loopback()) return 0;
  std::string details;
  if (!http_json("/api/show", &details, nullptr, nlohmann::json{{"model", model}}.dump())) return 0;
  const auto info = nlohmann::json::parse(details, nullptr, false);
  if (info.contains("remote_model") || info.contains("remote_host"))
    throw std::runtime_error("The local model is no longer available on this device.");
  if (!installed_model(info) || !info.contains("capabilities")) return 0;
  const auto& caps = info.at("capabilities");
  if (!caps.is_array() || std::find(caps.begin(), caps.end(), "tools") == caps.end()) return 0;
  return chat_context_size(info);
}

bool LocalModelRunner::stream_generate(
    const std::string& model,
    const std::string& prompt,
    const std::string& options_json,
    const std::function<void(const std::string&)>& on_chunk,
    std::string* error,
    ChatTurn* chat
) {
  StreamGenerateOverride override_fn;
  {
    std::lock_guard<std::mutex> lock(mu_);
    override_fn = stream_generate_override_for_tests_;
  }
  if (override_fn) {
    return override_fn(model, prompt, options_json, on_chunk, error);
  }
  if (fake_mode_) {
    if (model.empty()) {
      if (error) *error = "missing model";
      return false;
    }
    on_chunk(prompt);
    return true;
  }
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  try {
    if (cloud_model(model)) throw std::runtime_error("Choose an installed local model.");
    const bool rewrite = chat && chat->replacement_body;
    const auto context = chat ? local_tool_context(model) : 0;
    if (chat) chat->context_exceeded = false;
    if (chat && context == 0) {
      if (chat->messages.size() > 2) {
        if (error) *error = "The local model is no longer available for project lookups.";
        return false;
      }
      chat = nullptr;
    }
    boost::asio::io_context ioc;
    tcp::resolver resolver(ioc);
    auto endpoints = resolver.resolve(host_, port_);

    boost::beast::tcp_stream stream(ioc);
    stream.expires_never();
    stream.connect(endpoints);

    nlohmann::json body;
    body["model"] = model;
    if (!options_json.empty()) body["options"] = nlohmann::json::parse(options_json);
    if (chat) {
      // Estimate three bytes per token and reserve room for the chat template and reply.
      // Tokenization varies. Also prevent Ollama from silently losing earlier messages.
      chat->input_bytes = context > 1024 ? (context - 1024) * 3 : 0;
      body["options"]["num_ctx"] = context;
      body["truncate"] = false;
      body["shift"] = false;
      if (chat->messages.dump().size() + chat->tools.dump().size() > chat->input_bytes)
        chat->final_answer = true;
      body["messages"] = chat->messages;
      if (rewrite) {
        body["think"] = false;
      } else if (chat->final_answer) {
        // Without an explicit end to the search, a reasoning model can spend
        // its last turn planning another call and return an empty answer.
        body["think"] = false;
        body["messages"].push_back({{"role", "system"}, {"content", holder::ai::kFinishLookups}});
      } else if (!chat->tools.empty()) {
        body["tools"] = chat->tools;
      }
    } else {
      body["prompt"] = prompt;
      if (rewrite) {
        body["think"] = false;
        body["truncate"] = false;
        body["shift"] = false;
      }
    }
    body["stream"] = true;

    http::request<http::string_body> req{
        http::verb::post,
        chat ? "/api/chat" : "/api/generate",
        11
    };
    req.set(http::field::host, host_);
    req.set(http::field::user_agent, "holder/model-runner");
    req.set(http::field::content_type, "application/json");
    req.body() = body.dump();
    req.prepare_payload();

    http::write(stream, req);

    boost::beast::flat_buffer buffer;
    http::response_parser<http::string_body> parser;
    parser.body_limit(chat ? 32 * 1024 * 1024 : (std::numeric_limits<std::uint64_t>::max)());
    http::read_header(stream, buffer, parser);
    const auto header = parser.get();
    if (header.result() != http::status::ok) {
      if (chat && header.result() == http::status::bad_request) {
        // With truncation disabled, the tokenizer can reject a request that
        // fit our byte estimate. Only retry that specific failure.
        http::read(stream, buffer, parser);
        const auto reply = nlohmann::json::parse(parser.get().body(), nullptr, false);
        if (reply.is_object()) {
          const auto reason = reply.value("error", "");
          chat->context_exceeded = reason.find("exceeds the available context size") !=
                                       std::string::npos ||
                                   reason.find("prompt is longer than the context length") !=
                                       std::string::npos;
        }
      }
      if (error) *error = "HTTP " + std::to_string(header.result_int());
      return false;
    }

    parser.get().body().clear();
    boost::system::error_code ec;
    std::string chunk;
    // Non-deterministic transport parser edge states; exercised in integration/system tests.
    // LCOV_EXCL_START
    while (!parser.is_done()) {
      http::read_some(stream, buffer, parser, ec);
      if (ec == http::error::need_buffer || ec == boost::asio::error::would_block) {
        continue;
      }
      if (ec == http::error::end_of_stream) {
        break;
      }
      if (ec) {
        throw boost::system::system_error(ec);
      }

      chunk += parser.get().body();
      parser.get().body().clear();
      size_t start = 0;
      while (start < chunk.size()) {
        const auto end = chunk.find('\n', start);
        if (end == std::string::npos && !parser.is_done()) break;
        const auto line = (end == std::string::npos) ? chunk.substr(start)
                                                     : chunk.substr(start, end - start);
        start = (end == std::string::npos) ? chunk.size() : end + 1;
        const auto trimmed = trim(line);
        if (trimmed.empty()) continue;
        try {
          const auto payload = nlohmann::json::parse(trimmed);
          if (chat) {
            if (payload.contains("error")) throw std::runtime_error("The local model failed.");
            const auto& message = payload.at("message");
            const auto text = message.value("content", "");
            if (!text.empty()) on_chunk(text);
            chat->thinking += message.value("thinking", "");
            if (message.contains("tool_calls")) {
              for (const auto& call : message.at("tool_calls"))
                chat->calls.push_back(call);
            }
          } else if (payload.contains("response")) {
            const auto text = payload["response"].get<std::string>();
            if (!text.empty()) on_chunk(text);
          }
          if (payload.contains("done") && payload["done"].get<bool>()) {
            if (rewrite && payload.value("done_reason", "") == "length")
              throw std::runtime_error("The proposed replacement was cut short.");
            if (chat) {
              std::lock_guard<std::mutex> lock(mu_);
              last_chat_model_ = model;
            }
            boost::system::error_code shutdown_ec;
            ignore_result(stream.socket().shutdown(tcp::socket::shutdown_both, shutdown_ec)
            ); // NOLINT(bugprone-unused-return-value)
            return true;
          }
        } catch (const std::exception& ex) {
          if (chat || rewrite) throw;
          (void)ex;
          // ignore malformed lines
        }
      }
      chunk.erase(0, start);
    }
    if (chat || rewrite) throw std::runtime_error("The local assistant stream ended early.");
    // LCOV_EXCL_STOP

    boost::system::error_code shutdown_ec;
    ignore_result(stream.socket().shutdown(tcp::socket::shutdown_both, shutdown_ec)
    ); // NOLINT(bugprone-unused-return-value)
    return true;
  } catch (const std::exception& ex) {
    if (error) {
      *error = ex.what();
    }
    return false;
  }
}

bool LocalModelRunner::try_spawn(std::string* error) {
  if (spawn_attempted_.load()) {
    return false;
  }

  boost::process::v2::filesystem::path exe_path;
  if (!exec_path_.empty()) {
    exe_path = boost::process::v2::filesystem::path(exec_path_);
  } else {
    exe_path = boost::process::v2::environment::find_executable("ollama");
  }

  if (exe_path.empty()) {
    if (error) {
      *error = "model runner executable not found";
    }
    return false;
  }
  // Only now, as it can be installed later and then be started by a retry.
  if (spawn_attempted_.exchange(true)) return false;

  try {
    if (!process_) {
      process_ = std::make_unique<RunnerProcess>();
    }
    boost::process::v2::process proc(process_->ioc.get_executor(), exe_path, {"serve"});
    auto handle = proc.detach();
    {
      std::lock_guard<std::mutex> lock(process_->mu);
      process_->handle = std::move(handle);
    }
    spdlog::info("Spawned model runner: {}", exe_path.string());
    return true;
  } catch (const std::exception& ex) {
    if (error) {
      *error = ex.what();
    }
    spdlog::warn("Failed to spawn model runner: {}", ex.what());
    return false;
  }
}

void LocalModelRunner::probe(bool allow_spawn) {
  RunnerStatus next;
  next.spawn_attempted = spawn_attempted_.load();
  next.last_checked = now_epoch_seconds();

  std::string err;
  std::string version_body;
  bool spawned = false;

  if (!http_json("/api/version", &version_body, &err)) {
    if (allow_spawn && allow_spawn_ && try_spawn(&err)) {
      spawned = true;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
      version_body.clear();
      err.clear();
      if (!http_json("/api/version", &version_body, &err)) {
        next.available = false;
        next.error = err.empty() ? "model runner not reachable" : err;
      }
    } else {
      next.available = false;
      next.error = err.empty() ? "model runner not reachable" : err;
    }
  }

  if (!version_body.empty()) {
    try {
      auto json = nlohmann::json::parse(version_body);
      if (json.contains("version")) {
        next.version = json["version"].get<std::string>();
      }
    } catch (const std::exception& ex) {
      next.error = ex.what();
    }
  }

  std::string tags_body;
  if (http_json("/api/tags", &tags_body, &err)) {
    try {
      next.models = parse_models(tags_body);
    } catch (const std::exception& ex) {
      next.error = ex.what();
    }
  } else if (next.error.empty() && !err.empty()) {
    next.error = err;
  }

  if (!next.version.empty() || !next.models.empty()) {
    next.available = true;
  }

  next.spawn_attempted = spawn_attempted_.load();

  {
    std::lock_guard<std::mutex> lock(mu_);
    status_ = next;
  }

  if (next.available) {
    const std::string provider = "ollama";
    // Spawn/connection logging branches are operational noise and environment-dependent.
    // LCOV_EXCL_START
    if (spawned) {
      if (!next.version.empty()) {
        spdlog::info("Started local model runner subprocess ({} {}).", provider, next.version);
      } else {
        spdlog::info("Started local model runner subprocess ({}).", provider);
      }
    } else {
      if (!next.version.empty()) {
        spdlog::info(
            "Connected to already running local model runner instance ({} {}).",
            provider,
            next.version
        );
      } else {
        spdlog::info("Connected to already running local model runner instance ({}).", provider);
      }
    }
    // LCOV_EXCL_STOP
  } else {
    spdlog::info("No local model runner available.");
  }
}

void LocalModelRunner::stop() {
  if (!process_) {
    return;
  }

  std::optional<boost::process::v2::process::handle_type> handle;
  {
    std::lock_guard<std::mutex> lock(process_->mu);
    handle = std::move(process_->handle);
  }
  if (!handle.has_value()) {
    return; // LCOV_EXCL_LINE
  }

  boost::system::error_code ec;
  auto& proc = handle.value();
  boost::process::v2::native_exit_code_type exit_status{};
  proc.terminate(exit_status, ec);
  // OS/process-specific termination error path is non-deterministic in unit tests.
  // LCOV_EXCL_START
  if (ec) {
    spdlog::warn("Failed to terminate local model runner: {}", ec.message());
    return;
  }
  // LCOV_EXCL_STOP
  spdlog::info("Local model runner terminated.");
}

void LocalModelRunner::run_pull(const std::string& job_id, const std::string& model) {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  {
    std::lock_guard<std::mutex> lock(pulls_mu_);
    auto it = pulls_.find(job_id);
    if (it == pulls_.end()) return;
    it->second.status = "downloading";
    it->second.updated_at = now_epoch_seconds();
  }

  try {
    boost::asio::io_context ioc;
    tcp::resolver resolver(ioc);
    auto endpoints = resolver.resolve(host_, port_);

    boost::beast::tcp_stream stream(ioc);
    stream.expires_after(std::chrono::seconds(10));
    stream.connect(endpoints);

    nlohmann::json body;
    body["name"] = model;
    body["stream"] = true;

    http::request<http::string_body> req{http::verb::post, "/api/pull", 11};
    req.set(http::field::host, host_);
    req.set(http::field::user_agent, "holder/model-runner");
    req.set(http::field::content_type, "application/json");
    req.body() = body.dump();
    req.prepare_payload();

    http::write(stream, req);

    boost::beast::flat_buffer buffer;
    http::response_parser<http::string_body> parser;
    parser.body_limit((std::numeric_limits<std::uint64_t>::max)());
    http::read_header(stream, buffer, parser);
    const auto header = parser.get();
    if (header.result() != http::status::ok) {
      std::string msg = "HTTP " + std::to_string(header.result_int());
      std::lock_guard<std::mutex> lock(pulls_mu_);
      auto it = pulls_.find(job_id);
      if (it != pulls_.end()) {
        it->second.status = "failed";
        it->second.error = msg;
        it->second.updated_at = now_epoch_seconds();
      }
      return;
    }

    parser.get().body().clear();
    boost::system::error_code ec;
    bool finished = false;
    std::string unread; // A line can arrive in parts.
    // Non-deterministic transport parser edge states; exercised in integration/system tests.
    // LCOV_EXCL_START
    while (!parser.is_done()) {
      http::read_some(stream, buffer, parser, ec);
      if (ec == http::error::need_buffer || ec == boost::asio::error::would_block) {
        continue;
      }
      if (ec == http::error::end_of_stream) {
        break;
      }
      if (ec) {
        throw boost::system::system_error(ec);
      }

      unread += parser.get().body();
      parser.get().body().clear();
      if (parser.is_done()) unread += '\n';
      for (auto end = unread.find('\n'); end != std::string::npos; end = unread.find('\n')) {
        const auto line = unread.substr(0, end);
        unread.erase(0, end + 1);
        const auto trimmed = trim(line);
        if (trimmed.empty()) continue;
        try {
          const auto payload = nlohmann::json::parse(trimmed);
          PullJob update;
          bool done = false;
          if (payload.contains("error")) {
            update.status = "failed";
            update.error = payload["error"].get<std::string>();
            done = true;
          }
          if (payload.contains("status")) {
            update.progress.stage = payload["status"].get<std::string>();
            if (update.progress.stage == "success") {
              update.status = "completed";
              done = true;
            } else if (update.progress.stage == "verifying") {
              update.status = "verifying";
            } else if (update.status.empty()) {
              update.status = "downloading";
            }
          }
          if (payload.contains("completed")) {
            update.progress.completed = payload["completed"].get<long long>();
          }
          if (payload.contains("total")) {
            update.progress.total = payload["total"].get<long long>();
          }
          if (update.progress.total > 0) {
            update.progress.percent = (static_cast<double>(update.progress.completed) /
                                       static_cast<double>(update.progress.total)) *
                                      100.0;
          }

          // Clients stop checking once the job is complete, so the model must be listed by then.
          if (update.status == "completed") probe(false);

          {
            std::lock_guard<std::mutex> lock(pulls_mu_);
            auto it = pulls_.find(job_id);
            if (it != pulls_.end()) {
              if (!update.status.empty()) it->second.status = update.status;
              if (!update.error.empty()) it->second.error = update.error;
              if (!update.progress.stage.empty()) it->second.progress.stage = update.progress.stage;
              if (update.progress.total > 0) it->second.progress.total = update.progress.total;
              if (update.progress.completed > 0)
                it->second.progress.completed = update.progress.completed;
              if (update.progress.total > 0) it->second.progress.percent = update.progress.percent;
              it->second.updated_at = now_epoch_seconds();
            }
          }
          if (done) {
            finished = true;
            break;
          }
        } catch (const std::exception& ex) {
          (void)ex;
          // Ignore malformed progress lines.
        }
      }
      if (finished) break;
    }
    // LCOV_EXCL_STOP

    boost::system::error_code shutdown_ec;
    ignore_result(stream.socket().shutdown(tcp::socket::shutdown_both, shutdown_ec)
    ); // NOLINT(bugprone-unused-return-value)
    if (!finished) throw std::runtime_error("The download stopped before it finished.");
  } catch (const std::exception& ex) {
    std::lock_guard<std::mutex> lock(pulls_mu_);
    auto it = pulls_.find(job_id);
    if (it != pulls_.end()) {
      it->second.status = "failed";
      it->second.error = ex.what();
      it->second.updated_at = now_epoch_seconds();
    }
  }
}

} // namespace holder::llm
