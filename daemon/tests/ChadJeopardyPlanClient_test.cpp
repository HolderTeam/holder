#include "auth/chadjeopardy/PlanClient.h"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <nlohmann/json.hpp>
#include <thread>

namespace {

using holder::auth::chadjeopardy::PlanClient;
using holder::auth::chadjeopardy::PlanError;

} // namespace

TEST_CASE("Plan model discovery preserves visible model order", "[provider-plan]") {
  const PlanClient client([](const auto& url,
                             const auto& token,
                             const auto& body,
                             const auto& receive,
                             const auto*,
                             const auto&) {
    CHECK(url == "https://api.openai.com/v1/models");
    CHECK(token == "oauth-access");
    CHECK_FALSE(body.has_value());
    receive(200, R"({"models":[{"visibility":"list","slug":"second","display_name":"Second"},)");
    receive(
        200,
        R"({"visibility":"hidden"},{"visibility":"list","slug":"first","display_name":"First"}]})"
    );
    return 200;
  });
  const auto models = client.models("oauth-access");
  REQUIRE(models.size() == 2);
  CHECK(models[0].id == "second");
  CHECK(models[1].display_name == "First");
}

TEST_CASE(
    "Plan inference streams deltas once and requires an explicit completion",
    "[provider-plan]"
) {
  const PlanClient client([](const auto& url,
                             const auto& token,
                             const auto& body,
                             const auto& receive,
                             const auto*,
                             const auto&) {
    CHECK(url == "https://api.openai.com/v1/responses");
    CHECK(token == "oauth-access");
    REQUIRE(body);
    const auto request = nlohmann::json::parse(*body);
    CHECK(request.at("stream") == true);
    CHECK(request.at("store") == false);
    CHECK(request.at("model") == "first");
    CHECK(request.at("input")[0].at("content") == "Question");
    receive(200, ": keepalive\r\n\r\ndata: {\"type\":\"response.output_text.");
    receive(200, "delta\",\"delta\":\"hello \"}\r\n\r");
    receive(200, "\ndata: {\"type\":\"response.output_text.delta\",\n");
    receive(200, "data: \"delta\":\"world\"}\n\ndata: {\"type\":\"response.completed\"}\n\n");
    return 200;
  });
  std::vector<std::string> chunks;
  const auto output = client.run("oauth-access", "first", "Question", [&](std::string_view delta) {
    chunks.emplace_back(delta);
  });
  REQUIRE(chunks.size() == 2);
  CHECK(chunks[0] == "hello ");
  CHECK(chunks[1] == "world");
  CHECK(output == "hello world");
}

TEST_CASE("Plan inference distinguishes quota errors from incomplete streams", "[provider-plan]") {
  const auto text_delta =
      "data: {\"type\":\"response.output_text.delta\",\"delta\":\"partial\"}\n\n";
  const auto verify_failure = [&](long status, std::string_view terminal, std::string_view expected
                              ) {
    const PlanClient client(
        [&](const auto&, const auto&, const auto&, const auto& receive, const auto*, const auto&) {
          if (status == 200) receive(status, text_delta);
          receive(status, terminal);
          return status;
        }
    );
    std::string partial;
    try {
      (void)client.run("oauth-access", "first", "Question", [&](std::string_view delta) {
        partial += delta;
      });
      FAIL("An unfinished response reported success");
    } catch (const PlanError& error) {
      CHECK(error.code == expected);
      CHECK(partial == (status == 200 ? "partial" : ""));
    }
  };
  verify_failure(200, "data: [DONE]\n\n", "provider_stream_interrupted");
  verify_failure(
      200,
      "data: {\"type\":\"response.incomplete\"}\n\n",
      "provider_response_incomplete"
  );
  verify_failure(
      200,
      "data: {\"type\":\"response.failed\",\"response\":{\"error\":"
      "{\"code\":\"subscription_sharing_usage_limit_exceeded\"}}}\n\n",
      "plan_usage_limit"
  );
  verify_failure(
      403,
      R"({"error":{"code":"subscription_sharing_user_not_eligible"}})",
      "plan_not_eligible"
  );
}

TEST_CASE("Plan inference keeps its completed response after a transport drop", "[provider-plan]") {
  const PlanClient client(
      [](const auto&, const auto&, const auto&, const auto& receive, const auto*, const auto&)
          -> long {
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\"answer\"}\n\n");
        receive(200, "data: {\"type\":\"response.completed\"}\n\n");
        throw PlanError("provider_unavailable", "Transport dropped");
      }
  );
  std::string text;
  CHECK(client.run("oauth-access", "first", "Question", [&](auto delta) {
    text += delta;
  }) == "answer");
  CHECK(text == "answer");
}

TEST_CASE("Plan inference aborts an unfinished request during daemon shutdown", "[provider-plan]") {
  std::atomic<bool> stopping{false};
  int requests = 0;
  const PlanClient client(
      [&](const auto&, const auto&, const auto&, const auto& receive, const auto* stop, const auto&)
          -> long {
        ++requests;
        REQUIRE(stop == &stopping);
        CHECK_FALSE(stop->load());
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\"partial\"}\n\n");
        REQUIRE(stop->load());
        throw PlanError("provider_request_cancelled", "The daemon is shutting down.");
      }
  );
  const auto run = [&] {
    return client.run(
        "oauth-access",
        "first",
        "Question",
        [&](auto) {
          stopping.store(true);
        },
        &stopping
    );
  };
  for (int attempt = 0; attempt < 2; ++attempt) {
    try {
      (void)run();
      FAIL("Shutdown left the inference request running");
    } catch (const PlanError& error) {
      CHECK(error.code == "provider_request_cancelled");
    }
  }
  CHECK(requests == 1);
}

TEST_CASE("Plan streaming flushes buffered text on idle and failure", "[provider-plan]") {
  using namespace std::chrono_literals;
  std::string text;
  const PlanClient client(
      [&](const auto&,
          const auto&,
          const auto&,
          const auto& receive,
          const auto*,
          const auto& progress) -> long {
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\"first\"}\n\n");
        REQUIRE(text == "first");
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\" second\"}\n\n");
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\" third\"}\n\n");

        std::this_thread::sleep_for(550ms);
        progress();
        CHECK(text == "first second third");
        receive(200, "data: {\"type\":\"response.output_text.delta\",\"delta\":\" final\"}\n\n");
        receive(200, "data: {\"type\":\"response.incomplete\"}\n\n");
        return 200;
      }
  );
  CHECK_THROWS_AS(
      client.run(
          "oauth-access",
          "first",
          "Question",
          [&](auto delta) {
            text += delta;
          }
      ),
      PlanError
  );
  CHECK(text == "first second third final");
}

TEST_CASE(
    "Plan requests can drop tools when only the prompt fits",
    "[provider-plan][project-lookups]"
) {
  const std::string prompt(127800, 'p');
  bool checked = false;
  const holder::ai::AssistantTools tools{
      nlohmann::json::array(),
      std::string(500, 'i'),
      [&] {
        checked = true;
      },
      [](auto, const auto&) -> holder::ai::LookupResult {
        throw std::logic_error("unexpected lookup");
      }
  };
  const PlanClient client([&](const auto&,
                              const auto&,
                              const auto& body,
                              const auto& receive,
                              const auto*,
                              const auto&) {
    CHECK(checked);
    const auto request = nlohmann::json::parse(*body);
    CHECK_FALSE(request.contains("tools"));
    CHECK(request.at("input")[0].at("content") == prompt);
    receive(
        200,
        "data: {\"type\":\"response.output_text.delta\",\"delta\":\"ok\"}\n\n"
        "data: {\"type\":\"response.completed\"}\n\n"
    );
    return 200;
  });
  CHECK(
      client.run(
          "token",
          "model",
          prompt,
          [](auto) {
          },
          nullptr,
          &tools
      ) == "ok"
  );
}

TEST_CASE(
    "A plan answer keeps earlier turns and smaller results after an oversized lookup",
    "[provider-plan][project-lookups]"
) {
  using Json = nlohmann::json;
  int checks = 0;
  int calls = 0;
  int requests = 0;
  std::string reasoning = "opaque";
  SECTION("Only the larger result must be omitted") {}
  SECTION("Even the reasoning alone will not fit") { reasoning.resize(8100, 'r'); }
  const holder::ai::AssistantTools tools{
      Json::array(),
      "Read only",
      [&] {
        ++checks;
      },
      [&](auto, const auto&) {
        ++calls;
        if (calls == 2) return holder::ai::LookupResult{"Oversized" + std::string(8100, 'x')};
        return holder::ai::LookupResult{calls == 1 ? "Earlier result" : "Small result"};
      }
  };
  const PlanClient client([&](const auto&,
                              const auto&,
                              const auto& body,
                              const auto& receive,
                              const auto*,
                              const auto&) {
    ++requests;
    REQUIRE(requests <= 3);
    CHECK(checks == requests);
    REQUIRE(body->size() <= 128000);
    const auto request = Json::parse(*body);
    if (requests < 3) {
      CHECK(request.contains("tools"));
      const Json item{
          {"type", "function_call"},
          {"name", "list_cards"},
          {"arguments", "{}"},
          {"call_id", std::to_string(requests)}
      };
      auto output = Json::array({item});
      if (requests == 2) {
        output.insert(
            output.begin(),
            Json{{"type", "reasoning"}, {"encrypted_content", reasoning}}
        );
        output.push_back(item);
        output.back()["call_id"] = "3";
      }
      const Json event{{"type", "response.completed"}, {"response", {{"output", output}}}};
      receive(200, "data: " + event.dump() + "\n\n");
    } else {
      CHECK_FALSE(request.contains("tools"));
      CHECK(body->find("No more lookups") != std::string::npos);
      CHECK(body->find("Oversized") == std::string::npos);
      const Json& input = request.at("input");
      CHECK(input.at(2).at("output") == "Earlier result");
      if (reasoning == "opaque") {
        REQUIRE(input.size() == 8);
        CHECK(input.at(3).at("encrypted_content") == reasoning);
        CHECK(input.at(6).at("call_id") == "2");
        CHECK(Json::parse(input.at(6).at("output").get<std::string>()).contains("error"));
        CHECK(input.at(7).at("call_id") == "3");
        CHECK(input.at(7).at("output") == "Small result");
      } else {
        CHECK(input.size() == 3);
      }
      receive(
          200,
          "data: {\"type\":\"response.output_text.delta\",\"delta\":\"ok\"}\n\n"
          "data: {\"type\":\"response.completed\"}\n\n"
      );
    }
    return 200;
  });
  CHECK(
      client.run(
          "token",
          "model",
          std::string(120000, 'p'),
          [](auto) {
          },
          nullptr,
          &tools
      ) == "ok"
  );
  CHECK(calls == 3);
  CHECK(requests == 3);
}
