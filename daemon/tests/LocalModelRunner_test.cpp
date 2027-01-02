#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "llm/ChatTurn.h"
#include "llm/LocalModelRunner.h"

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

class EnvGuard {
 public:
  EnvGuard(const char* key, const std::string& value)
      : key_(key) {
    const char* current = std::getenv(key_);
    if (current != nullptr) {
      had_old_ = true;
      old_ = current;
    }
    setenv(key_, value.c_str(), 1);
  }

  ~EnvGuard() {
    if (had_old_) {
      setenv(key_, old_.c_str(), 1);
    } else {
      unsetenv(key_);
    }
  }

 private:
  const char* key_;
  bool had_old_ = false;
  std::string old_;
};

struct HttpResponseSpec {
  int status = 200;
  std::string body;
  std::string content_type = "application/json";
  int delay_ms = 0;
  std::string expected_model{};
  // Sends the last bytes of the body separately, a moment later.
  std::size_t late_bytes = 0;
};

uint16_t reserve_loopback_port() {
  boost::asio::io_context ioc;
  boost::asio::ip::tcp::acceptor acceptor(ioc, {boost::asio::ip::make_address("127.0.0.1"), 0});
  return acceptor.local_endpoint().port();
}

std::string make_runner_script(const std::string& body) {
  const auto dir = std::filesystem::temp_directory_path() / "holder_runner_test_scripts";
  std::filesystem::create_directories(dir);
  const auto path = dir /
                    ("runner-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                     ".sh");
  std::ofstream out(path);
  out << "#!/usr/bin/env bash\n";
  out << body;
  out.close();
  std::filesystem::permissions(
      path,
      std::filesystem::perms::owner_exec | std::filesystem::perms::owner_read |
          std::filesystem::perms::owner_write,
      std::filesystem::perm_options::add
  );
  return path.string();
}

class StubHttpServer {
 public:
  StubHttpServer(uint16_t port, std::vector<HttpResponseSpec> responses)
      : port_(port),
        responses_(std::move(responses)) {}

  void start() {
    thread_ = std::thread([this]() {
      namespace http = boost::beast::http;
      using tcp = boost::asio::ip::tcp;

      try {
        boost::asio::io_context ioc;
        tcp::acceptor acceptor(ioc, {boost::asio::ip::make_address("127.0.0.1"), port_});
        {
          std::lock_guard<std::mutex> lock(mu_);
          ready_ = true;
        }
        cv_.notify_one();
        for (const auto& spec : responses_) {
          tcp::socket socket(ioc);
          acceptor.accept(socket);

          boost::beast::flat_buffer buffer;
          http::request<http::string_body> req;
          http::read(socket, buffer, req);
          {
            std::lock_guard<std::mutex> lock(mu_);
            requests_.emplace_back(std::string(req.target()), req.body());
          }

          if (spec.delay_ms > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(spec.delay_ms));
          }

          auto status = static_cast<http::status>(spec.status);
          if (!spec.expected_model.empty()) {
            const auto payload = nlohmann::json::parse(req.body(), nullptr, false);
            if (req.target() != "/api/generate" || !payload.is_object() ||
                payload.value("model", std::string{}) != spec.expected_model ||
                payload.value("think", true) || payload.value("stream", true))
              status = http::status::bad_request;
          }
          http::response<http::string_body> res(status, 11);
          res.set(http::field::server, "stub");
          res.set(http::field::content_type, spec.content_type);
          res.keep_alive(false);
          res.body() = spec.body;
          res.prepare_payload();
          if (spec.late_bytes > 0) {
            std::ostringstream text;
            text << res;
            const auto all = text.str();
            const auto split = all.size() - spec.late_bytes;
            boost::asio::write(socket, boost::asio::buffer(all.data(), split));
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            boost::asio::write(socket, boost::asio::buffer(all.data() + split, spec.late_bytes));
          } else {
            http::write(socket, res);
          }

          boost::system::error_code ec;
          socket.shutdown(tcp::socket::shutdown_both, ec);
        }
      } catch (...) {
        // Tests assert behaviour through client results; server thread should not crash test
        // process.
        {
          std::lock_guard<std::mutex> lock(mu_);
          ready_ = true;
        }
        cv_.notify_one();
      }
    });
    std::unique_lock<std::mutex> lock(mu_);
    cv_.wait(lock, [&]() {
      return ready_;
    });
  }

  std::vector<std::pair<std::string, std::string>> requests() {
    std::lock_guard<std::mutex> lock(mu_);
    return requests_;
  }

  ~StubHttpServer() {
    if (thread_.joinable()) {
      thread_.join();
    }
  }

 private:
  uint16_t port_;
  std::vector<HttpResponseSpec> responses_;
  std::vector<std::pair<std::string, std::string>> requests_;
  std::thread thread_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool ready_ = false;
};

} // namespace

TEST_CASE("LocalModelRunner fake mode probe populates status", "[llm]") {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "1");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "192.0.2.10");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9999");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "/tmp/does-not-matter");

  holder::llm::LocalModelRunner runner;
  runner.start_background_probe();
  const auto status = runner.status();
  REQUIRE(status.available == true);
  REQUIRE(status.spawn_attempted == false);
  REQUIRE(status.version == "fake");
  REQUIRE(status.models.size() == 1);
  REQUIRE(status.models[0].name == "fake-echo");
  REQUIRE(status.models[0].size == 1);
}

TEST_CASE("LocalModelRunner retry and stream_generate fake-mode branches", "[llm]") {
  holder::llm::LocalModelRunner runner;
  runner.set_fake_mode(true);

  const auto status = runner.retry();
  REQUIRE(status.available == true);
  REQUIRE(status.version == "fake");
  REQUIRE(status.models.size() == 1);

  std::string out;
  std::string err;
  REQUIRE(runner.stream_generate(
      "fake-echo",
      "hello",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  ));
  REQUIRE(out == "hello");
  REQUIRE(err.empty());

  out.clear();
  err.clear();
  REQUIRE_FALSE(runner.stream_generate(
      "",
      "hello",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  ));
  REQUIRE(out.empty());
  REQUIRE(err == "missing model");
}

TEST_CASE("LocalModelRunner pull job lifecycle in fake mode", "[llm]") {
  holder::llm::LocalModelRunner runner;
  runner.set_fake_mode(true);

  auto missing = runner.start_pull("");
  REQUIRE(missing.status == "failed");
  REQUIRE(missing.error == "missing model");
  REQUIRE(missing.job_id.empty());

  auto job = runner.start_pull("llama3");
  REQUIRE_FALSE(job.job_id.empty());
  REQUIRE(job.model == "llama3");

  const auto listed_initial = runner.list_pulls();
  REQUIRE_FALSE(listed_initial.empty());

  // Fake mode completes asynchronously; poll briefly for completion.
  bool completed = false;
  for (int i = 0; i < 50; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "completed") {
      completed = true;
      REQUIRE(fetched->progress.stage == "success");
      REQUIRE(fetched->progress.total == 1);
      REQUIRE(fetched->progress.completed == 1);
      REQUIRE(fetched->progress.percent == 100.0);
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(completed);

  REQUIRE_FALSE(runner.get_pull("missing-job-id").has_value());
}

TEST_CASE("LocalModelRunner stop without process is a no-op", "[llm]") {
  holder::llm::LocalModelRunner runner;
  REQUIRE_NOTHROW(runner.stop());
}

TEST_CASE(
    "LocalModelRunner clear_overrides_for_tests resets status and stream overrides",
    "[llm]"
) {
  holder::llm::LocalModelRunner runner;
  runner.set_fake_mode(true);
  const auto baseline = runner.retry();
  REQUIRE(baseline.available == true);
  REQUIRE(baseline.version == "fake");

  holder::llm::RunnerStatus forced;
  forced.available = false;
  forced.spawn_attempted = true;
  forced.error = "forced status";
  runner.set_status_override_for_tests(forced);
  runner.set_stream_generate_override_for_tests([](const std::string&,
                                                   const std::string&,
                                                   const std::string&,
                                                   const std::function<void(const std::string&)>&,
                                                   std::string* error) {
    if (error) {
      *error = "forced stream";
    }
    return false;
  });

  const auto overridden = runner.status();
  REQUIRE(overridden.available == false);
  REQUIRE(overridden.error == "forced status");

  std::string out;
  std::string err;
  REQUIRE_FALSE(runner.stream_generate(
      "fake-echo",
      "hello",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  ));
  REQUIRE(out.empty());
  REQUIRE(err == "forced stream");

  runner.clear_overrides_for_tests();

  const auto cleared = runner.status();
  REQUIRE(cleared.available == true);
  REQUIRE(cleared.version == "fake");

  out.clear();
  err.clear();
  REQUIRE(runner.stream_generate(
      "fake-echo",
      "hello",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  ));
  REQUIRE(out == "hello");
  REQUIRE(err.empty());
}

TEST_CASE("LocalModelRunner non-fake background probe runs once and sets status", "[llm]") {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "/definitely/not-found-ollama");

  holder::llm::LocalModelRunner runner;
  runner.start_background_probe();
  runner.start_background_probe();

  holder::llm::RunnerStatus status;
  bool seen_check = false;
  for (int i = 0; i < 500; ++i) {
    status = runner.status();
    if (status.last_checked > 0) {
      seen_check = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  REQUIRE(seen_check);
  REQUIRE((status.available || !status.error.empty() || status.spawn_attempted));
}

TEST_CASE("LocalModelRunner retry non-fake returns status instead of throwing", "[llm]") {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "/definitely/not-found-ollama");

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.last_checked > 0);
}

TEST_CASE("LocalModelRunner retry non-fake reads version and tags from HTTP", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{200, R"({"version":"test-v1"})"},
          HttpResponseSpec{
              200,
              R"({"models":[{"name":"m1","digest":"d1","size":42,"modified_at":"now"},{"name":"remote:cloud"},{"name":"alias","remote_model":"remote"}]})"
          },
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.available == true);
  REQUIRE(status.version == "test-v1");
  REQUIRE(status.models.size() == 1);
  REQUIRE(status.models[0].name == "m1");
  REQUIRE(status.models[0].digest == "d1");
  REQUIRE(status.models[0].size == 42);
}

TEST_CASE("Local tool calls survive fragmented chat streams and stay on device", "[llm]") {
  const auto port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          {200, R"({"capabilities":["tools"],"model_info":{"general.architecture":"local"}})"},
          {.body =
               R"({"message":{"thinking":"look","content":"","tool_calls":[{"function":{"name":"search_cards","arguments":{"q":"beacon"}}}]},"done":true})",
           .late_bytes = 32},
          // A model with remote metadata must not get the results, even if the name is unchanged.
          {200, R"({"capabilities":["tools"],"model_info":{},"remote_model":"other"})"},
      }
  );
  server.start();
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  holder::llm::LocalModelRunner runner;
  holder::llm::ChatTurn chat;
  chat.messages = nlohmann::json::array({{{"role", "system"}}, {{"role", "user"}}});
  std::string output;
  auto on_chunk = [&](const auto& text) {
    output += text;
  };
  std::string err;
  REQUIRE(runner.stream_generate("model", "prompt", "", on_chunk, &err, &chat));
  REQUIRE(output.empty());
  REQUIRE(chat.thinking == "look");
  CHECK(nlohmann::json::parse(server.requests().at(1).second).at("options").at("num_ctx") == 4096);
  REQUIRE(chat.calls.size() == 1);
  CHECK(chat.calls.at(0).at("function").at("arguments").at("q") == "beacon");
  chat.messages.push_back({{"role", "tool"}, {"content", "private"}});
  CHECK_FALSE(runner.stream_generate("model", "prompt", "", on_chunk, &err, &chat));
  CHECK(err.find("no longer available") != std::string::npos);
}

TEST_CASE("Local replacement bodies are complete, tool-free answers", "[card-edits][llm]") {
  using Json = nlohmann::json;
  const auto port = reserve_loopback_port();
  const bool truncated = GENERATE(false, true);
  const Json answer{
      {"message", {{"content", "Body"}}},
      {"done", true},
      {"done_reason", truncated ? "length" : "stop"}
  };
  StubHttpServer server(
      port,
      {{200,
        R"({"capabilities":["tools"],"model_info":{"general.architecture":"local","local.context_length":8192}})"
       },
       {200, answer.dump()}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  holder::llm::ChatTurn chat;
  chat.replacement_body = true;
  chat.messages.push_back({{"role", "user"}, {"content", "Rewrite this card"}});
  std::string error;
  CHECK(
      runner.stream_generate(
          "model",
          "prompt",
          "",
          [](const auto&) {
          },
          &error,
          &chat
      ) == !truncated
  );
  const auto requests = server.requests();
  REQUIRE(requests.size() == 2);
  const auto body = Json::parse(requests[1].second);
  CHECK(body.at("think") == false);
  CHECK(body.at("truncate") == false);
  CHECK(body.at("shift") == false);
  CHECK(body.at("messages") == chat.messages);
  CHECK_FALSE(body.contains("tools"));
}

TEST_CASE(
    "Only the final local lookup request disables tools and thinking",
    "[llm][project-lookups]"
) {
  using Json = nlohmann::json;
  const auto port = reserve_loopback_port();
  int context = 262144;
  SECTION("Cap the allocation for a large model") {}
  SECTION("Respect the smaller context of a local model") { context = 8192; }
  const Json metadata{{"general.architecture", "local"}, {"local.context_length", context}};
  const HttpResponseSpec installed{
      200,
      Json{{"capabilities", {"tools"}}, {"model_info", metadata}}.dump()
  };
  StubHttpServer server(
      port,
      {installed,
       {200,
        R"({"message":{"tool_calls":[{"function":{"name":"list_cards","arguments":{}}}]},"done":true})"
       },
       installed,
       {200, R"({"message":{"content":"A partial answer"},"done":true})"}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  holder::llm::ChatTurn chat;
  chat.tools.push_back({{"type", "function"}, {"function", {{"name", "list_cards"}}}});
  chat.messages.push_back({{"role", "system"}, {"content", "Look up relevant cards."}});
  chat.messages.push_back({{"role", "user"}, {"content", "List the codes."}});
  std::string answer;
  auto collect = [&](const std::string& text) {
    answer += text;
  };
  std::string error;
  REQUIRE(runner.stream_generate("model", "prompt", "", collect, &error, &chat));
  chat.messages.push_back({{"role", "assistant"}, {"tool_calls", chat.calls}});
  chat.messages.push_back({{"role", "tool"}, {"content", "Code 17"}});
  chat.final_answer = true;
  REQUIRE(runner.stream_generate("model", "prompt", "", collect, &error, &chat));
  CHECK(answer == "A partial answer");
  const auto requests = server.requests();
  REQUIRE(requests.size() == 4);
  const auto first = Json::parse(requests[1].second);
  CHECK(first.at("tools") == chat.tools);
  CHECK_FALSE(first.contains("think"));
  CHECK(first.at("messages").size() == 2);
  const auto final = Json::parse(requests[3].second);
  CHECK_FALSE(final.contains("tools"));
  CHECK(final.at("think") == false);
  const auto limit = std::min(16384, context);
  CHECK(chat.input_bytes == static_cast<std::size_t>(limit - 1024) * 3);
  for (const auto* turn : {&first, &final}) {
    CHECK(turn->at("options").at("num_ctx") == limit);
    CHECK(turn->at("truncate") == false);
    CHECK(turn->at("shift") == false);
  }
  const auto& messages = final.at("messages");
  REQUIRE(messages.size() == 5);
  CHECK(messages.at(3).at("content") == "Code 17");
  CHECK(messages.back().at("role") == "system");
  CHECK(messages.back().at("content").get<std::string>().starts_with(
      "No more lookups are available. Answer now"
  ));
}

TEST_CASE(
    "Four long results fit and only suggestions on the same model reuse the chat window",
    "[llm][project-lookups][suggestions]"
) {
  using Json = nlohmann::json;
  const auto port = reserve_loopback_port();
  const HttpResponseSpec installed{
      200,
      R"({"capabilities":["tools"],"model_info":{"general.architecture":"local","local.context_length":32768}})"
  };
  const HttpResponseSpec title{200, R"({"response":"Weather"})"};
  StubHttpServer server(
      port,
      {installed,
       {200, R"({"message":{"content":"Done"},"done":true})"},
       installed,
       title,
       installed,
       title}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  holder::llm::ChatTurn chat;
  chat.tools.push_back({{"type", "function"}, {"function", {{"name", "get_card"}}}});
  chat.messages.push_back({{"role", "user"}, {"content", "List the codes."}});
  for (int i = 0; i < 4; ++i)
    chat.messages.push_back(
        {{"role", "tool"}, {"tool_name", "get_card"}, {"content", std::string(7900, 'x')}}
    );
  std::string error;
  CHECK(runner.stream_generate(
      "model",
      "prompt",
      "",
      [](const std::string&) {
      },
      &error,
      &chat
  ));
  CHECK_FALSE(chat.final_answer);
  const std::atomic<bool> stop{false};
  CHECK(runner.generate_local_suggestion("Title", stop, "model") == "Weather");
  CHECK(runner.generate_local_suggestion("Title", stop, "other") == "Weather");
  const auto requests = server.requests();
  REQUIRE(requests.size() == 6);
  const auto turn = Json::parse(requests[1].second);
  CHECK(turn.at("messages") == chat.messages);
  CHECK(turn.at("tools") == chat.tools);
  CHECK(turn.at("options").at("num_ctx") == 16384);
  CHECK(
      Json::parse(requests[3].second).at("options") == Json{{"num_ctx", 16384}, {"num_predict", 80}}
  );
  CHECK(Json::parse(requests[5].second).at("options") == Json{{"num_predict", 80}});
}

TEST_CASE(
    "Local tool turns distinguish a context rejection from other errors",
    "[llm][project-lookups]"
) {
  const auto port = reserve_loopback_port();
  const HttpResponseSpec installed{
      200,
      R"({"capabilities":["tools"],"model_info":{"general.architecture":"local"}})"
  };
  StubHttpServer server(
      port,
      {installed,
       {400,
        R"({"error":"request (4400 tokens) exceeds the available context size (4096 tokens), try increasing it"})"
       },
       installed,
       {400,
        R"({"error":"the prompt is longer than the context length currently available to the model; shorten the prompt, or increase the context length"})"
       },
       installed,
       {400, R"({"error":"invalid arguments"})"}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  holder::llm::ChatTurn chat;
  chat.messages.push_back({{"role", "user"}, {"content", "List the codes."}});
  std::string error;
  auto ignore = [](const std::string&) {
  };
  CHECK_FALSE(runner.stream_generate("model", "prompt", "", ignore, &error, &chat));
  CHECK(chat.context_exceeded);
  CHECK_FALSE(runner.stream_generate("model", "prompt", "", ignore, &error, &chat));
  CHECK(chat.context_exceeded);
  CHECK_FALSE(runner.stream_generate("model", "prompt", "", ignore, &error, &chat));
  CHECK_FALSE(chat.context_exceeded);
}

TEST_CASE("LocalModelRunner stream_generate parses streamed response lines", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{
              200,
              "  \n"
              "not-json\n"
              "{\"response\":\"hi\"}\n"
              "{\"response\":\" there\",\"done\":true}\n"
          },
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  std::string out;
  std::string err;
  const bool ok = runner.stream_generate(
      "model-a",
      "prompt",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  );
  REQUIRE(ok);
  REQUIRE(err.empty());
  REQUIRE(out == "hi there");
}

TEST_CASE(
    "PDF title generation prefers the configured model and skips embeddings",
    "[llm][pdf-title]"
) {
  std::optional<std::string_view> preferred;
  std::string expected = "small-chat:latest";
  SECTION("A configured fast model wins over the smaller installed models") {
    preferred = "fast-chat:latest";
    expected = "fast-chat:latest";
  }
  SECTION("Automatic selection skips the smallest embedding models") {}
  const auto port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {{200, R"({"model_info":{"general.architecture":"local"}})"},
       {200, R"({"response":"Library Hours"})", "application/json", 0, expected}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  holder::llm::RunnerStatus status;
  status.available = true;
  status.models = {
      {"nomic-embed-text:latest", {}, 1, {}},
      {"all-minilm:latest", {}, 2, {}},
      {"small-chat:latest", {}, 3, {}},
      {"fast-chat:latest", {}, 5, {}},
  };
  runner.set_status_override_for_tests(status);
  const std::atomic<bool> stop{false};
  CHECK(runner.generate_local_suggestion("Give a title", stop, preferred) == "Library Hours");
  const auto requests = server.requests();
  REQUIRE(requests.size() == 2);
  CHECK(requests[0].first == "/api/show");
  CHECK(nlohmann::json::parse(requests[0].second) == nlohmann::json{{"model", expected}});
  CHECK(nlohmann::json::parse(requests[1].second).at("prompt") == "Give a title");
}

TEST_CASE("Automatic suggestions verify model locality before sharing text", "[llm][suggestions]") {
  const std::atomic<bool> stop{false};
  const auto port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {{200, R"({"remote_host":"remote","model_info":{"general.architecture":"chat"}})"},
       {200, R"({"remote_model":"chat","model_info":{"general.architecture":"chat"}})"},
       {200, R"({"model_info":{}})"},
       {200, "not json"},
       {404, R"({"error":"not found"})"},
       {200, R"({"model_info":{"general.architecture":"local"}})"},
       {200, R"({"response":"A local suggestion"})"}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  CHECK_FALSE(runner.generate_local_suggestion("private", stop, "assistant:cloud"));
  CHECK_FALSE(runner.generate_local_suggestion("private", stop, "model:4b-cloud"));
  for (int i = 0; i < 5; ++i)
    CHECK_FALSE(runner.generate_local_suggestion("private", stop, "alias"));
  CHECK(runner.generate_local_suggestion("allowed", stop, "alias") == "A local suggestion");

  const auto requests = server.requests();
  REQUIRE(requests.size() == 7);
  for (int i = 0; i < 6; ++i) {
    CHECK(requests[i].first == "/api/show");
    CHECK(nlohmann::json::parse(requests[i].second) == nlohmann::json{{"model", "alias"}});
  }
  CHECK(requests.back().first == "/api/generate");
  CHECK(nlohmann::json::parse(requests.back().second).at("prompt") == "allowed");
}

TEST_CASE("A model is looked up on the server each time", "[llm][suggestions]") {
  const auto port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {{200, R"({"models":[{"name":"chat","digest":"one"}]})"},
       {200, R"({"models":[{"name":"chat","digest":"two"}]})"},
       {200,
        R"({"models":[{"name":"all-minilm"},{"name":"far","remote_host":"x"},{"name":"chat"}]})"},
       {200, R"({"models":[{"name":"far","remote_host":"x"}]})"},
       {200, "not json"},
       {500, ""}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  CHECK(runner.find_model("chat").value().digest == "one");
  CHECK(runner.find_model("chat").value().digest == "two");
  CHECK(runner.find_model("").value().name == "chat");
  CHECK_FALSE(runner.find_model("far"));
  CHECK_FALSE(runner.find_model("chat"));
  CHECK_FALSE(runner.find_model("chat"));
  for (const auto& request : server.requests())
    CHECK(request.first == "/api/tags");
}

TEST_CASE("A suggestion can be held to a form", "[llm][suggestions]") {
  const auto port = reserve_loopback_port();
  const std::string info = R"({"model_info":{"general.architecture":"local"}})";
  StubHttpServer server(
      port,
      {{200, info}, {200, R"({"response":"null"})"}, {200, info}, {200, R"({"response":"a"})"}}
  );
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  const std::atomic<bool> stop{false};
  using namespace std::chrono_literals;
  CHECK(
      runner.generate_local_suggestion("x", stop, "chat", 5s, {R"({"type":"null"})", 256}) == "null"
  );
  CHECK(runner.generate_local_suggestion("x", stop, "chat", 5s) == "a");
  const auto requests = server.requests();
  REQUIRE(requests.size() == 4);
  CHECK(nlohmann::json::parse(requests[1].second).at("format") == nlohmann::json{{"type", "null"}});
  CHECK(nlohmann::json::parse(requests[1].second).at("options").at("num_predict") == 256);
  CHECK_FALSE(nlohmann::json::parse(requests[3].second).contains("format"));
  CHECK(nlohmann::json::parse(requests[3].second).at("options").at("num_predict") == 80);
}

TEST_CASE("Invalid text falls back without sending a suggestion prompt", "[llm][suggestions]") {
  const auto port = reserve_loopback_port();
  StubHttpServer server(port, {{200, R"({"model_info":{"general.architecture":"local"}})"}});
  server.start();
  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  const std::atomic<bool> stop{false};
  CHECK_FALSE(runner.generate_local_suggestion("bad \xe4\xb8", stop, "local"));
  REQUIRE(server.requests().size() == 1);
  CHECK(server.requests().front().first == "/api/show");
}

TEST_CASE("Background suggestions reject custom hosts before connecting", "[llm][suggestions]") {
  const std::atomic<bool> stop{false};
  for (const auto* host : {"192.0.2.42", "runner.example", "127.0.0.1@example.org"}) {
    holder::llm::LocalModelRunner runner(host, "11434", "", false);
    CHECK_FALSE(runner.generate_local_suggestion("private", stop, "alias"));
  }
}

TEST_CASE("LocalModelRunner start_pull non-fake marks job failed on HTTP error", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(port, {HttpResponseSpec{500, R"({"error":"nope"})"}});
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto job = runner.start_pull("model-b");
  REQUIRE_FALSE(job.job_id.empty());

  bool failed = false;
  for (int i = 0; i < 100; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "failed") {
      failed = true;
      REQUIRE_FALSE(fetched->error.empty());
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(failed);
}

TEST_CASE("LocalModelRunner lists a downloaded model before the job is complete", "[llm]") {
  HttpResponseSpec pull{200, "{\"status\":\"pulling\"}\n{\"status\":\"success\"}"};
  std::string expected = "completed";
  SECTION("the last line arrives whole") {}
  SECTION("the last line arrives in two parts") { pull.late_bytes = 6; }
  SECTION("the download stops early") {
    pull.body = "{\"status\":\"pulling\"}\n";
    expected = "failed";
  }
  std::vector<HttpResponseSpec> responses{pull};
  if (expected == "completed") {
    responses.push_back({200, R"({"version":"1"})"});
    responses.push_back(
        {200, R"({"models":[{"name":"new-model:latest"}]})", "application/json", 100}
    );
  }
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(port, std::move(responses));
  server.start();

  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  const auto job = runner.start_pull("new-model");
  std::string status;
  for (int i = 0; i < 1000; ++i) {
    status = runner.get_pull(job.job_id)->status;
    if (status == "completed" || status == "failed") break;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  REQUIRE(status == expected);
  // Whoever sees the end of the download may never look again.
  REQUIRE(runner.status().models.size() == (expected == "completed" ? 1 : 0));
}

TEST_CASE("LocalModelRunner start_pull returns existing queued job for same model", "[llm]") {
  holder::llm::LocalModelRunner runner;
  runner.set_fake_mode(true);

  auto first = runner.start_pull("same-model");
  auto second = runner.start_pull("same-model");
  REQUIRE_FALSE(first.job_id.empty());
  REQUIRE(second.job_id == first.job_id);

  // Avoid detached-thread teardown races: wait for fake pull completion.
  bool completed = false;
  for (int i = 0; i < 50; ++i) {
    auto fetched = runner.get_pull(first.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "completed") {
      completed = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(completed);
}

TEST_CASE("LocalModelRunner retry non-fake surfaces HTTP status errors", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(port, {HttpResponseSpec{500, R"({"error":"down"})"}});
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");

  holder::llm::LocalModelRunner runner("127.0.0.1", std::to_string(port), "", false);
  const auto status = runner.retry();
  REQUIRE(status.available == false);
  REQUIRE_FALSE(status.error.empty());
  REQUIRE(status.error.find("HTTP 500") != std::string::npos);
}

TEST_CASE("LocalModelRunner retry non-fake handles malformed version JSON", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{200, "{not-json"},
          HttpResponseSpec{500, R"({"error":"tags-down"})"},
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "/definitely/not-found-ollama");

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.available == false);
  REQUIRE_FALSE(status.error.empty());
}

TEST_CASE("LocalModelRunner start_pull non-fake parses stream progress to completion", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{
              200,
              "not-json\n"
              "{\"status\":\"verifying\",\"completed\":1,\"total\":4}\n"
              "{\"status\":\"success\",\"completed\":4,\"total\":4}\n"
          },
          HttpResponseSpec{200, R"({"version":"after-pull"})"},
          HttpResponseSpec{200, R"({"models":[]})"},
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto job = runner.start_pull("model-c");
  REQUIRE_FALSE(job.job_id.empty());

  bool completed = false;
  for (int i = 0; i < 100; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "completed") {
      completed = true;
      REQUIRE(fetched->progress.stage == "success");
      REQUIRE(fetched->progress.total == 4);
      REQUIRE(fetched->progress.completed == 4);
      REQUIRE(fetched->progress.percent == 100.0);
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(completed);
}

TEST_CASE("LocalModelRunner start_pull non-fake handles streamed error payload", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(port, {HttpResponseSpec{200, "{\"error\":\"download failed\"}\n"}});
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto job = runner.start_pull("model-d");
  REQUIRE_FALSE(job.job_id.empty());

  bool failed = false;
  for (int i = 0; i < 100; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "failed") {
      failed = true;
      REQUIRE(fetched->error == "download failed");
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(failed);
}

TEST_CASE("LocalModelRunner stop terminates spawned runner handle", "[llm]") {
  const std::string script = make_runner_script("exec sleep 30\n");

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", script);

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.spawn_attempted == true);

  REQUIRE_NOTHROW(runner.stop());
  // Second stop should hit the moved-out handle guard path.
  REQUIRE_NOTHROW(runner.stop());
}

// A program called ollama that ends at once. Windows only finds real programs, so there it is a
// copy of one.
void install_runner(const std::filesystem::path& dir) {
#ifdef _WIN32
  const char* system_root = std::getenv("SystemRoot");
  const std::filesystem::path root = system_root != nullptr ? system_root : "C:\\Windows";
  std::filesystem::copy_file(root / "System32" / "where.exe", dir / "ollama.exe");
#else
  std::filesystem::copy_file(make_runner_script("exit 0\n"), dir / "ollama");
#endif
}

TEST_CASE("A model runner installed later is started by a retry", "[llm]") {
  const auto dir = std::filesystem::path(make_runner_script("")).replace_extension("later");
  std::filesystem::create_directories(dir);
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");
  EnvGuard path_env("PATH", dir.string());

  holder::llm::LocalModelRunner runner;
  // The computer running this may have the real one.
  runner.set_usual_folders_for_tests({});
  REQUIRE_FALSE(runner.retry().spawn_attempted);

  install_runner(dir);
  REQUIRE(runner.retry().spawn_attempted);
  runner.stop();
}

#ifndef _WIN32
TEST_CASE("A model runner is found in its usual folders when PATH doesn't name them", "[llm]") {
  const auto dir = std::filesystem::path(make_runner_script("")).replace_extension("usual");
  std::filesystem::create_directories(dir);
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");
  EnvGuard path_env("PATH", "");

  holder::llm::LocalModelRunner runner;
  runner.set_usual_folders_for_tests({dir / "missing", dir});
  REQUIRE_FALSE(runner.retry().spawn_attempted);

  install_runner(dir);
  REQUIRE(runner.retry().spawn_attempted);
  runner.stop();
}
#endif

TEST_CASE("LocalModelRunner stop tolerates already-exited spawned process", "[llm]") {
  const std::string script = make_runner_script("exit 0\n");

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", script);

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.spawn_attempted == true);
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  REQUIRE_NOTHROW(runner.stop());
}

TEST_CASE("LocalModelRunner stream_generate returns false on HTTP error status", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(port, {HttpResponseSpec{500, R"({"error":"bad"})"}});
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  std::string out;
  std::string err;
  const bool ok = runner.stream_generate(
      "model-http-err",
      "prompt",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  );
  REQUIRE_FALSE(ok);
  REQUIRE(out.empty());
  REQUIRE(err.find("HTTP 500") != std::string::npos);
}

TEST_CASE("LocalModelRunner stream_generate returns false on invalid options JSON", "[llm]") {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  std::string out;
  std::string err;
  const bool ok = runner.stream_generate(
      "model-opts",
      "prompt",
      "{not-json",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  );
  REQUIRE_FALSE(ok);
  REQUIRE(out.empty());
  REQUIRE_FALSE(err.empty());
}

TEST_CASE("LocalModelRunner stream_generate can succeed without explicit done marker", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{
              200,
              "{\"response\":\"hello\"}   \n"
              "{\"response\":\" world\"}\n"
          },
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  std::string out;
  std::string err;
  const bool ok = runner.stream_generate(
      "model-no-done",
      "prompt",
      "",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  );
  REQUIRE(ok);
  REQUIRE(err.empty());
  REQUIRE(out == "hello world");
}

TEST_CASE("LocalModelRunner stream_generate accepts valid options JSON", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{200, "{\"response\":\"ok\",\"done\":true}\n"},
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  std::string out;
  std::string err;
  const bool ok = runner.stream_generate(
      "model-with-options",
      "prompt",
      R"({"temperature":0.1})",
      [&](const std::string& chunk) {
        out += chunk;
      },
      &err
  );
  REQUIRE(ok);
  REQUIRE(err.empty());
  REQUIRE(out == "ok");
}

TEST_CASE("LocalModelRunner start_pull reuses job when existing status is verifying", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {HttpResponseSpec{200, "{\"status\":\"verifying\"}\n{}\n", "application/json", 0, {}, 3}}
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto first = runner.start_pull("model-verifying");
  REQUIRE_FALSE(first.job_id.empty());

  bool seen_verifying = false;
  for (int i = 0; i < 100; ++i) {
    auto fetched = runner.get_pull(first.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "verifying") {
      seen_verifying = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(seen_verifying);

  auto second = runner.start_pull("model-verifying");
  REQUIRE(second.job_id == first.job_id);
}

TEST_CASE(
    "LocalModelRunner retry non-fake reports missing executable and handles repeat attempts",
    "[llm]"
) {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");
  EnvGuard path_env("PATH", "");

  holder::llm::LocalModelRunner runner;
  // The computer running this may have the real one.
  runner.set_usual_folders_for_tests({});
  const auto first = runner.retry();
  REQUIRE(first.spawn_attempted == false);
  REQUIRE_FALSE(first.error.empty());
  REQUIRE(first.error.find("model runner executable not found") != std::string::npos);

  // Second retry should not throw and should remain in a non-available state.
  const auto second = runner.retry();
  REQUIRE(second.last_checked > 0);
  REQUIRE(second.available == false);
}

TEST_CASE("LocalModelRunner retry non-fake handles malformed tags JSON", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{200, R"({"version":"v1"})"},
          HttpResponseSpec{200, "{not-json"},
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.available == true);
  REQUIRE(status.version == "v1");
  REQUIRE_FALSE(status.error.empty());
}

TEST_CASE(
    "LocalModelRunner retry non-fake surfaces tags transport error when version is OK",
    "[llm]"
) {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{200, R"({"version":"v1"})"},
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  const auto status = runner.retry();
  REQUIRE(status.available == true);
  REQUIRE(status.version == "v1");
  REQUIRE_FALSE(status.error.empty());
}

TEST_CASE("LocalModelRunner start_pull maps non-terminal status to downloading", "[llm]") {
  const uint16_t port = reserve_loopback_port();
  StubHttpServer server(
      port,
      {
          HttpResponseSpec{
              200,
              "{\"status\":\"pulling\",\"completed\":1,\"total\":2}\n{}\n",
              "application/json",
              0,
              {},
              3
          },
      }
  );
  server.start();

  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", std::to_string(port));
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto job = runner.start_pull("model-pulling");
  REQUIRE_FALSE(job.job_id.empty());

  bool seen = false;
  for (int i = 0; i < 100; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->progress.stage == "pulling") {
      seen = true;
      REQUIRE(fetched->status == "downloading");
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(seen);
}

TEST_CASE("LocalModelRunner start_pull marks failed on transport exception", "[llm]") {
  EnvGuard fake_env("HOLDER_MODEL_RUNNER_FAKE", "0");
  EnvGuard host_env("HOLDER_MODEL_RUNNER_HOST", "127.0.0.1");
  EnvGuard port_env("HOLDER_MODEL_RUNNER_PORT", "9");
  EnvGuard bin_env("HOLDER_MODEL_RUNNER_BIN", "");

  holder::llm::LocalModelRunner runner;
  auto job = runner.start_pull("model-no-server");
  REQUIRE_FALSE(job.job_id.empty());

  bool failed = false;
  for (int i = 0; i < 500; ++i) {
    auto fetched = runner.get_pull(job.job_id);
    REQUIRE(fetched.has_value());
    if (fetched->status == "failed") {
      failed = true;
      REQUIRE_FALSE(fetched->error.empty());
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(failed);
}

TEST_CASE("LocalModelRunner gives up on a server that never answers", "[llm]") {
  // It accepts connections and says nothing.
  boost::asio::io_context ioc;
  boost::asio::ip::tcp::acceptor silent(ioc, {boost::asio::ip::make_address("127.0.0.1"), 0});
  const auto port = std::to_string(silent.local_endpoint().port());
  boost::asio::ip::tcp::socket connection(ioc);
  auto runner = std::make_unique<holder::llm::LocalModelRunner>("127.0.0.1", port, "", false);
  const auto started = std::chrono::steady_clock::now();

  SECTION("At once when the runner is closed") {
    runner->start_background_probe();
    silent.accept(connection);
    runner.reset();
    CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(5));
  }
  SECTION("After a while when someone is waiting for it") {
    const auto status = runner->retry();
    CHECK_FALSE(status.available);
    CHECK_FALSE(status.error.empty());
    CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(40));
  }
}
