#include "api/support/CloudClient.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

TEST_CASE("CloudClient parses chocolatefactory response", "[cloud_client]") {
  const std::string body =
      R"({"candidates":[{"content":{"parts":[{"text":"hello "},{"text":"world"}]}}]})";
  const auto parsed =
      holder::api::support::parse_cloud_response("chocolatefactory_generative_language", 200, body);
  REQUIRE(parsed.text.has_value());
  REQUIRE(parsed.text.value() == "hello world");
  REQUIRE(parsed.error_code.empty());
}

TEST_CASE("CloudClient leaves a model's thoughts out of its reply", "[cloud_client]") {
  const auto answered = holder::api::support::parse_cloud_response(
      "chocolatefactory_generative_language",
      200,
      R"({"candidates":[{"finishReason":"STOP","content":{"parts":[
          {"text":"The user wants a greeting.","thought":true},{"text":"Hello!"}]}}]})"
  );
  REQUIRE(answered.text == "Hello!");

  const auto only_thoughts = holder::api::support::parse_cloud_response(
      "chocolatefactory_generative_language",
      200,
      R"({"candidates":[{"finishReason":"MAX_TOKENS","content":{"parts":[
          {"text":"A lighthouse. Long story.","thought":true}]}}]})"
  );
  CHECK_FALSE(only_thoughts.text.has_value());
  CHECK(only_thoughts.error_code == "response_incomplete");
}

TEST_CASE("CloudClient parses generic chat response", "[cloud_client]") {
  const std::string body = R"({"choices":[{"message":{"content":"chat answer"}}]})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 200, body);
  REQUIRE(parsed.text.has_value());
  REQUIRE(parsed.text.value() == "chat answer");
}

TEST_CASE("CloudClient parses generic responses response", "[cloud_client]") {
  const std::string body = R"({"output_text":"responses answer"})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_responses", 200, body);
  REQUIRE(parsed.text.has_value());
  REQUIRE(parsed.text.value() == "responses answer");
}

TEST_CASE("CloudClient parses the Responses API's own output list", "[cloud_client]") {
  const std::string body = R"({"object":"response","status":"completed","output":[
    {"type":"reasoning","id":"rs_1","summary":[]},
    {"type":"message","id":"msg_1","role":"assistant","content":[
      {"type":"output_text","text":"responses ","annotations":[]},
      {"type":"refusal","refusal":"no"},
      {"type":"output_text","text":"answer","annotations":[]}]}]})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_responses", 200, body);
  REQUIRE(parsed.text == std::optional<std::string>("responses answer"));

  const auto unanswered = holder::api::support::parse_cloud_response(
      "generic_responses",
      200,
      R"({"output":[{"type":"reasoning","summary":[]},{"type":"message"}]})"
  );
  REQUIRE_FALSE(unanswered.text.has_value());
  REQUIRE(unanswered.error_code == "malformed_response");
}

TEST_CASE("CloudClient parses mechatropic messages response", "[cloud_client]") {
  const std::string body =
      R"({"content":[{"type":"text","text":"mecha "},{"type":"text","text":"answer"}]})";
  const auto parsed = holder::api::support::parse_cloud_response("mechatropic_messages", 200, body);
  REQUIRE(parsed.text.has_value());
  REQUIRE(parsed.text.value() == "mecha answer");
}

TEST_CASE("CloudClient maps HTTP 429 to rate_limited", "[cloud_client]") {
  const std::string body = R"({"error":"too many requests"})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 429, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "rate_limited");
  REQUIRE_FALSE(parsed.error_message.empty());
}

TEST_CASE(
    "CloudClient maps generic responses insufficient_quota to quota_exceeded",
    "[cloud_client]"
) {
  const std::string body =
      R"({"error":{"message":"quota","type":"insufficient_quota","code":"insufficient_quota"}})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_responses", 429, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "quota_exceeded");
}

TEST_CASE("CloudClient maps mechatropic low credits to quota_exceeded", "[cloud_client]") {
  const std::string body =
      R"({"type":"error","error":{"type":"invalid_request_error","message":"Your credit balance is too low to access the Anthropic API. Please go to Plans & Billing to upgrade or purchase credits."}})";
  const auto parsed = holder::api::support::parse_cloud_response("mechatropic_messages", 400, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "quota_exceeded");
}

TEST_CASE("CloudClient maps malformed success body", "[cloud_client]") {
  const std::string body = R"({"unexpected":"shape"})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 200, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "malformed_response");
}

TEST_CASE("CloudClient malformed success variants hit parser nullopt branches", "[cloud_client]") {
  SECTION("chocolatefactory missing candidates") {
    const auto parsed = holder::api::support::parse_cloud_response(
        "chocolatefactory_generative_language",
        200,
        R"({"x":1})"
    );
    REQUIRE_FALSE(parsed.text.has_value());
    REQUIRE(parsed.error_code == "malformed_response");
  }

  SECTION("chocolatefactory missing parts shape") {
    const auto parsed = holder::api::support::parse_cloud_response(
        "chocolatefactory_generative_language",
        200,
        R"({"candidates":[{"content":{"no_parts":[]}}]})"
    );
    REQUIRE_FALSE(parsed.text.has_value());
    REQUIRE(parsed.error_code == "malformed_response");
  }

  SECTION("generic chat unsupported content type") {
    const auto parsed = holder::api::support::parse_cloud_response(
        "generic_chat",
        200,
        R"({"choices":[{"message":{"content":{"type":"x"}}}]})"
    );
    REQUIRE_FALSE(parsed.text.has_value());
    REQUIRE(parsed.error_code == "malformed_response");
  }

  SECTION("mechatropic missing content array") {
    const auto parsed =
        holder::api::support::parse_cloud_response("mechatropic_messages", 200, R"({"x":1})");
    REQUIRE_FALSE(parsed.text.has_value());
    REQUIRE(parsed.error_code == "malformed_response");
  }

  SECTION("generic responses empty output_text") {
    const auto parsed = holder::api::support::parse_cloud_response(
        "generic_responses",
        200,
        R"({"output_text":""})"
    );
    REQUIRE_FALSE(parsed.text.has_value());
    REQUIRE(parsed.error_code == "malformed_response");
  }
}

TEST_CASE("CloudClient truncates long non-2xx response message", "[cloud_client]") {
  const std::string body(800, 'x');
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 400, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "invalid_request");
  // "cloud HTTP 400: " is prefix then at most 300 bytes of body
  REQUIRE(parsed.error_message.size() <= std::string("cloud HTTP 400: ").size() + 300);
}

TEST_CASE("CloudClient run override returns mocked output", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "switchyard";
  provider.kind = "generic_chat";
  provider.base_url = "https://127.0.0.1:1";

  holder::api::support::CloudModelConfig model;
  model.id = "openrouter/auto";
  model.endpoint = "/api/v1/chat/completions";

  holder::api::support::set_run_cloud_model_override_for_tests(
      [](const holder::api::support::CloudProviderConfig& p,
         const holder::api::support::CloudModelConfig& m,
         const std::string&,
         const std::string& prompt,
         std::string*) -> std::optional<std::string> {
        if (p.id != "switchyard" || m.id != "openrouter/auto") return std::nullopt;
        return std::string("mocked: ") + prompt;
      }
  );

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "key", "hello", &error);
  holder::api::support::clear_run_cloud_model_override_for_tests();

  REQUIRE(out.has_value());
  REQUIRE(out.value() == "mocked: hello");
  REQUIRE(error.empty());
}

TEST_CASE(
    "CloudClient maps generic_responses insufficient_quota type to quota_exceeded",
    "[cloud_client]"
) {
  const std::string body = R"({"error":{"message":"quota","type":"insufficient_quota"}})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_responses", 400, body);
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "quota_exceeded");
}

TEST_CASE("CloudClient parses generic chat array content response", "[cloud_client]") {
  const std::string body =
      R"({"choices":[{"message":{"content":[{"type":"text","text":"hello "},{"type":"text","text":"array"}]}}]})";
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 200, body);
  REQUIRE(parsed.text.has_value());
  REQUIRE(parsed.text.value() == "hello array");
}

TEST_CASE("CloudClient parse_cloud_response catches malformed json body", "[cloud_client]") {
  const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 200, "{");
  REQUIRE_FALSE(parsed.text.has_value());
  REQUIRE(parsed.error_code == "malformed_response");
}

TEST_CASE("CloudClient compact_context_tail handles zero token budget", "[cloud_client]") {
  bool compacted = false;
  const auto out = holder::api::support::compact_context_tail("{}", 0, &compacted);
  REQUIRE(out.empty());
  REQUIRE(compacted);
}

TEST_CASE("CloudClient run_cloud_model rejects unsupported provider kind", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "unsupported_kind";
  provider.auth_type = "bearer_header";
  provider.base_url = "https://invalid.invalid";

  holder::api::support::CloudModelConfig model;
  model.id = "m";
  model.endpoint = "/v1";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error.find("unsupported provider kind") != std::string::npos);
}

TEST_CASE("CloudClient run_cloud_model rejects missing endpoint", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "bearer_header";
  provider.base_url = "https://invalid.invalid";

  holder::api::support::CloudModelConfig model;
  model.id = "m";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error.find("missing provider model endpoint") != std::string::npos);
}

TEST_CASE("CloudClient run_cloud_model rejects unsupported auth type", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "magic_auth";
  provider.base_url = "https://invalid.invalid";

  holder::api::support::CloudModelConfig model;
  model.id = "m";
  model.endpoint = "/v1";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error.find("unsupported auth type") != std::string::npos);
}

TEST_CASE(
    "CloudClient run_cloud_model builds query-key auth target and fails invalid https base",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_responses";
  provider.auth_type = "api_key_query";
  provider.key_param = "api_key";
  provider.base_url = "http://not-https";

  holder::api::support::CloudModelConfig model;
  model.id = "m";
  model.endpoint = "/v1/responses";

  std::string error;
  const auto out =
      holder::api::support::run_cloud_model(provider, model, "k a+b/c", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE("CloudClient run_cloud_model rejects https base with empty host", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "https:///api";

  holder::api::support::CloudModelConfig model;
  model.id = "chat-test";
  model.endpoint = "/v1/chat";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE(
    "CloudClient run_cloud_model builds bearer auth and mechatropic payload",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "mechatropic_messages";
  provider.auth_type = "bearer_header";
  provider.header_name = "Authorization";
  provider.bearer_prefix = "Bearer";
  provider.base_url = "http://not-https";

  holder::api::support::CloudModelConfig model;
  model.id = "claude-test";
  model.endpoint = "/v1/messages";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE(
    "CloudClient run_cloud_model reaches https parse with host/port/base_path",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "chocolatefactory_generative_language";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "https://127.0.0.1:1/base";

  holder::api::support::CloudModelConfig model;
  model.id = "cf-model";
  model.endpoint = "/v1/run";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE("CloudClient run_cloud_model reaches https parse with host only", "[cloud_client]") {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "https://localhost";

  holder::api::support::CloudModelConfig model;
  model.id = "chat-test";
  model.endpoint = "/v1/chat";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE(
    "CloudClient run_cloud_model builds header-key auth and generic chat payload",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "http://not-https";

  holder::api::support::CloudModelConfig model;
  model.id = "chat-test";
  model.endpoint = "/v1/chat";

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  REQUIRE_FALSE(out.has_value());
  REQUIRE(error == "Could not reach the service. Check the internet connection.");
}

TEST_CASE(
    "CloudClient run_cloud_model returns parsed text on transport success",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "https://example.com";

  holder::api::support::CloudModelConfig model;
  model.id = "chat-test";
  model.endpoint = "/v1/chat";

  holder::api::support::set_cloud_transport_post_override_for_tests(
      [](const std::string&,
         const std::string&,
         const std::vector<std::pair<std::string, std::string>>&,
         const std::string&,
         int* out_status,
         std::string* out_body,
         std::string*) -> bool {
        if (out_status) *out_status = 200;
        if (out_body) *out_body = R"({"choices":[{"message":{"content":"ok text"}}]})";
        return true;
      }
  );

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  holder::api::support::clear_cloud_transport_post_override_for_tests();

  REQUIRE(out.has_value());
  REQUIRE(out.value() == "ok text");
  REQUIRE(error.empty());
}

TEST_CASE(
    "CloudClient run_cloud_model propagates parsed cloud error on transport success",
    "[cloud_client]"
) {
  holder::api::support::CloudProviderConfig provider;
  provider.id = "p";
  provider.kind = "generic_chat";
  provider.auth_type = "header_key";
  provider.header_name = "x-api-key";
  provider.base_url = "https://example.com";

  holder::api::support::CloudModelConfig model;
  model.id = "chat-test";
  model.endpoint = "/v1/chat";

  holder::api::support::set_cloud_transport_post_override_for_tests(
      [](const std::string&,
         const std::string&,
         const std::vector<std::pair<std::string, std::string>>&,
         const std::string&,
         int* out_status,
         std::string* out_body,
         std::string*) -> bool {
        if (out_status) *out_status = 429;
        if (out_body) *out_body = R"({"error":"too many requests"})";
        return true;
      }
  );

  std::string error;
  const auto out = holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error);
  holder::api::support::clear_cloud_transport_post_override_for_tests();

  REQUIRE_FALSE(out.has_value());
  REQUIRE(
      error == "The service is limiting requests for this API key. Try again in a minute. "
               "It said: too many requests"
  );
}

TEST_CASE("CloudClient says when and why a reply was cut short", "[cloud_client]") {
  struct Case {
    const char* kind;
    const char* body;
    const char* cut_short;
  };
  const Case cases[] = {
      {"generic_responses",
       R"({"status":"incomplete","incomplete_details":{"reason":"max_output_tokens"},"output":[
           {"type":"message","content":[{"type":"output_text","text":"half"}]}]})",
       "length"},
      {"generic_responses",
       R"({"status":"incomplete","incomplete_details":{"reason":"content_filter"},"output_text":"half"})",
       "filtered"},
      {"generic_responses",
       R"({"status":"incomplete","incomplete_details":null,"output_text":"half"})",
       "other"},
      {"generic_responses",
       R"({"status":"completed","incomplete_details":null,"output_text":"half"})",
       ""},
      {"generic_chat",
       R"({"choices":[{"finish_reason":"length","message":{"content":"half"}}]})",
       "length"},
      {"generic_chat",
       R"({"choices":[{"finish_reason":"content_filter","message":{"content":"half"}}]})",
       "filtered"},
      {"generic_chat",
       R"({"choices":[{"finish_reason":"error","message":{"content":"half"},
           "error":{"code":502,"message":"Upstream failed"}}]})",
       "other"},
      {"generic_chat", R"({"choices":[{"finish_reason":"stop","message":{"content":"half"}}]})", ""
      },
      {"mechatropic_messages",
       R"({"stop_reason":"max_tokens","content":[{"type":"text","text":"half"}]})",
       "length"},
      {"mechatropic_messages",
       R"({"stop_reason":"model_context_window_exceeded","content":[{"type":"text","text":"half"}]})",
       "length"},
      {"mechatropic_messages",
       R"({"stop_reason":"refusal","content":[{"type":"text","text":"half"}]})",
       "filtered"},
      {"mechatropic_messages",
       R"({"stop_reason":"end_turn","content":[{"type":"text","text":"half"}]})",
       ""},
      {"chocolatefactory_generative_language",
       R"({"candidates":[{"finishReason":"MAX_TOKENS","content":{"parts":[{"text":"half"}]}}]})",
       "length"},
      {"chocolatefactory_generative_language",
       R"({"candidates":[{"finishReason":"SAFETY","content":{"parts":[{"text":"half"}]}}]})",
       "filtered"},
      {"chocolatefactory_generative_language",
       R"({"candidates":[{"finishReason":"OTHER","content":{"parts":[{"text":"half"}]}}]})",
       "other"},
      {"chocolatefactory_generative_language",
       R"({"candidates":[{"finishReason":"STOP","content":{"parts":[{"text":"half"}]}}]})",
       ""},
  };
  for (const auto& item : cases) {
    CAPTURE(item.kind, item.body);
    const auto parsed = holder::api::support::parse_cloud_response(item.kind, 200, item.body);
    REQUIRE(parsed.text == "half");
    CHECK(parsed.cut_short == item.cut_short);
  }

  // An error beside the text means that the reply is unfinished, whatever the finish reason says.
  for (const auto* body : {
           R"({"error":{"code":502},"choices":[{"message":{"content":"half"}}]})",
           R"({"error":{"code":502},"choices":[{"finish_reason":null,"message":{"content":"half"}}]})",
           R"({"choices":[{"error":{"code":502},"message":{"content":"half"}}]})",
       }) {
    CAPTURE(body);
    const auto parsed = holder::api::support::parse_cloud_response("generic_chat", 200, body);
    CHECK(parsed.text == std::optional<std::string>("half"));
    CHECK(parsed.cut_short == "other");
  }

  // A reasoning model can use its whole allowance before it writes anything.
  const auto silent = holder::api::support::parse_cloud_response(
      "generic_responses",
      200,
      R"({"status":"incomplete","incomplete_details":{"reason":"max_output_tokens"},"output":[]})"
  );
  CHECK_FALSE(silent.text.has_value());
  CHECK(silent.error_code == "response_incomplete");

  const auto refused = holder::api::support::parse_cloud_response(
      "chocolatefactory_generative_language",
      200,
      R"({"promptFeedback":{"blockReason":"PROHIBITED_CONTENT"}})"
  );
  CHECK_FALSE(refused.text.has_value());
  CHECK(refused.error_code == "response_incomplete");
  CHECK(refused.cut_short == "filtered");
}

TEST_CASE("CloudClient shows a model's explanation for declining a request", "[cloud_client]") {
  const std::pair<const char*, const char*> cases[] = {
      {"generic_responses",
       R"({"status":"completed","output":[{"type":"reasoning","summary":[]},
           {"type":"message","content":[{"type":"refusal","refusal":"I can't help with that."}]}]})"
      },
      {"generic_chat",
       R"({"choices":[{"finish_reason":"stop",
           "message":{"content":null,"refusal":"I can't help with that."}}]})"},
  };
  for (const auto& [kind, body] : cases) {
    CAPTURE(kind);
    const auto parsed = holder::api::support::parse_cloud_response(kind, 200, body);
    CHECK(parsed.text == std::optional<std::string>("I can't help with that."));
    CHECK(parsed.cut_short == "declined");
    CHECK(parsed.error_code.empty());
  }
}

TEST_CASE("CloudClient explains a failure in plain words", "[cloud_client]") {
  struct Case {
    const char* kind;
    int status;
    std::string body;
    const char* code;
    std::string error;
    bool may_pass;
  };
  const Case cases[] = {
      {"generic_responses",
       429,
       R"({"error":{"code":"credit_balance_exhausted","type":"insufficient_quota",
           "message":"You have no credits remaining."}})",
       "quota_exceeded",
       "This API key's account has no credit left. It said: You have no credits remaining.",
       false},
      {"generic_chat",
       402,
       R"({"error":{"code":402,"message":"Insufficient credits."}})",
       "quota_exceeded",
       "This API key's account has no credit left. It said: Insufficient credits.",
       false},
      {"generic_chat",
       403,
       R"({"error":{"code":403,"message":"Your input was flagged by moderation"}})",
       "request_refused",
       "The service refused the request. It said: Your input was flagged by moderation",
       false},
      {"generic_responses",
       401,
       R"({"error":{"message":"Incorrect\nkey."}})",
       "auth_failed",
       "The service did not accept this API key. It said: Incorrect key.",
       false},
      {"chocolatefactory_generative_language",
       400,
       R"({"error":{"code":400,"message":"API key not valid. Please pass a valid API key."}})",
       "auth_failed",
       "The service did not accept this API key. It said: API key not valid. Please pass a valid "
       "API key.",
       false},
      {"chocolatefactory_generative_language",
       503,
       R"({"error":{"code":503,"message":"This model is experiencing high demand."}})",
       "provider_unavailable",
       "The service is busy or unavailable. Try again in a minute.",
       true},
      {"chocolatefactory_generative_language",
       404,
       "<html>",
       "model_unavailable",
       "The service does not offer this model.",
       true},
      {"mechatropic_messages",
       400,
       R"({"error":{"message":")" + std::string(299, 'x') + "\u00e9\u00e9" + R"("}})",
       "invalid_request",
       "The service refused the request. It said: " + std::string(299, 'x') + "...",
       false},
      {"generic_chat",
       200,
       R"({"error":{"code":502,"message":"Upstream failed"}})",
       "provider_unavailable",
       "The service is busy or unavailable. Try again in a minute.",
       true},
      {"generic_chat",
       200,
       R"({"error":{"code":403,"message":"Flagged"},"choices":[{"finish_reason":"error"}]})",
       "request_refused",
       "The service refused the request. It said: Flagged",
       false},
      {"generic_chat",
       200,
       R"({"choices":[{"finish_reason":"error","message":{"content":""},
           "error":{"code":502,"message":"Upstream failed"}}]})",
       "provider_unavailable",
       "The service is busy or unavailable. Try again in a minute.",
       true},
      {"generic_chat",
       200,
       R"({"choices":[{"finish_reason":"error","error":{"code":403,"message":"Flagged"}}]})",
       "request_refused",
       "The service refused the request. It said: Flagged",
       false},
      {"generic_chat",
       200,
       R"({"error":{"code":"odd","message":"Something broke"}})",
       "provider_error",
       "The service refused the request. It said: Something broke",
       true},
      {"generic_chat",
       200,
       R"({"choices":[{"finish_reason":"length","message":{"content":""}}]})",
       "response_incomplete",
       "The reply reached its length limit before any text.",
       false},
  };
  for (const auto& item : cases) {
    CAPTURE(item.kind, item.body);
    holder::api::support::CloudProviderConfig provider;
    provider.kind = item.kind;
    provider.auth_type = "header_key";
    provider.base_url = "https://example.com";
    holder::api::support::CloudModelConfig model;
    model.endpoint = "/run";
    holder::api::support::set_cloud_transport_post_override_for_tests(
        [&](const std::string&,
            const std::string&,
            const std::vector<std::pair<std::string, std::string>>&,
            const std::string&,
            int* out_status,
            std::string* out_body,
            std::string*) {
          *out_status = item.status;
          *out_body = item.body;
          return true;
        }
    );
    std::string error;
    holder::api::support::CloudCallInfo info;
    const auto out =
        holder::api::support::run_cloud_model(provider, model, "k", "prompt", &error, &info);
    if (provider.kind == "generic_chat" && item.status == 200) {
      const holder::ai::AssistantTools tools{
          nlohmann::json::array(),
          "Read only",
          [] {
          },
          [](auto, const auto&) -> holder::ai::LookupResult {
            throw std::logic_error("A failed response must never execute a lookup");
          }
      };
      CHECK_FALSE(holder::api::support::run_cloud_model(
          provider,
          model,
          "k",
          "prompt",
          &error,
          &info,
          &tools
      ));
    }
    holder::api::support::clear_cloud_transport_post_override_for_tests();
    CHECK_FALSE(out.has_value());
    CHECK(info.error_code == item.code);
    CHECK(error == item.error);
    CHECK(holder::api::support::cloud_error_may_pass(info.error_code) == item.may_pass);
  }
}

TEST_CASE(
    "API key providers return project tool results to the selected service",
    "[cloud_client][project-lookups]"
) {
  using namespace holder::api::support;
  using Json = nlohmann::json;
  struct Exchange {
    std::string kind;
    std::string first;
    std::string result_field;
    std::string last;
  };
  const Exchange examples[] = {
      {"generic_responses",
       R"({"output":[{"type":"reasoning","id":"rs_1","encrypted_content":"opaque"},{"type":"function_call","name":"list_cards","arguments":"{}","call_id":"call"}]})",
       "function_call_output",
       R"({"output_text":"Answer"})"},
      {"generic_chat",
       R"({"choices":[{"message":{"role":"assistant","tool_calls":[{"id":"call","function":{"name":"list_cards","arguments":"{}"}}]}}]})",
       "tool_call_id",
       R"({"choices":[{"message":{"content":"Answer"}}]})"},
      {"mechatropic_messages",
       R"({"stop_reason":"tool_use","content":[{"type":"tool_use","id":"call","name":"list_cards","input":{}}]})",
       "tool_result",
       R"({"content":[{"type":"text","text":"Answer"}]})"},
      {"chocolatefactory_generative_language",
       R"({"candidates":[{"content":{"role":"model","parts":[{"functionCall":{"name":"list_cards","args":{},"id":"call"},"thoughtSignature":"sig"}]}}]})",
       "functionResponse",
       R"({"candidates":[{"content":{"parts":[{"text":"Answer"}]}}]})"}
  };
  int overflow_at = 0;
  SECTION("The lookup count is exhausted") {}
  SECTION("A smaller result fits after an oversized one") { overflow_at = 1; }
  SECTION("An additional result would exceed the input budget") { overflow_at = 2; }
  const int final_request = overflow_at == 2 ? 3 : 2;
  for (const auto& example : examples) {
    CAPTURE(example.kind);
    CloudProviderConfig provider{};
    provider.kind = example.kind;
    provider.auth_type = "bearer_header";
    CloudModelConfig model{};
    model.endpoint = "/fixture";
    int requests = 0;
    int calls = 0;
    int charged = 0;
    Json definitions;
    const holder::ai::AssistantTools tools{
        Json::array(
            {{{"type", "function"}, {"name", "list_cards"}, {"parameters", {{"type", "object"}}}}}
        ),
        "Read only",
        [] {
        },
        [&](std::string_view name, const Json& arguments) {
          CHECK(name == "list_cards");
          CHECK(arguments == Json::object());
          ++calls;
          if (calls == overflow_at)
            return holder::ai::LookupResult{Json{{"content", "SKIP-ME" + std::string(8100, 'x')}
            }.dump()};
          return holder::ai::LookupResult{R"([{"title":"Beacon"}])"};
        },
        [&] {
          return overflow_at == 0 && calls == 1;
        }
    };
    struct Cleanup {
      ~Cleanup() { clear_cloud_transport_post_override_for_tests(); }
    } cleanup;
    set_cloud_transport_post_override_for_tests([&](const auto&,
                                                    const auto&,
                                                    const auto&,
                                                    const std::string& body,
                                                    int* status,
                                                    std::string* reply,
                                                    auto*) {
      ++requests;
      CHECK(body.find("Read only") != body.npos);
      const auto request = Json::parse(body);
      REQUIRE(requests <= final_request);
      const bool has_result = requests >= 2;
      const bool partial = overflow_at != 0 && requests == final_request;
      CHECK((body.find("size limit") != body.npos) == partial);
      CHECK((body.find("call-small") != body.npos) == (partial && overflow_at == 1));
      CHECK((body.find("Beacon") != body.npos) == has_result);
      CHECK((body.find(example.result_field) != body.npos) == has_result);
      CHECK(body.size() <= 128000);
      CHECK(body.find("SKIP-ME") == body.npos);
      CHECK((body.find("No more lookups") != body.npos) == (requests == final_request));
      if (requests < final_request) {
        definitions = request.at("tools");
        CHECK(definitions.dump().find("list_cards") != body.npos);
        CHECK_FALSE(request.contains("tool_choice"));
      } else if (example.kind == "mechatropic_messages") {
        CHECK(request.at("tools") == definitions);
        CHECK(request.at("tool_choice") == Json{{"type", "none"}});
        CHECK(request.at("system") == "Read only");
        const auto& last = request.at("messages").back();
        CHECK(last.at("role") == "user");
        if (has_result) {
          const auto& blocks = last.at("content");
          REQUIRE(blocks.size() == (overflow_at == 1 ? 3 : 2));
          CHECK(blocks.at(0).at("type") == "tool_result");
          CHECK(blocks.back().at("type") == "text");
          CHECK(blocks.back().at("text") == holder::ai::kFinishLookups);
        }
      } else {
        CHECK_FALSE(request.contains("tools"));
      }
      if (example.kind == "generic_responses") {
        CHECK(request.at("store") == false);
        CHECK(request.at("include") == Json::array({"reasoning.encrypted_content"}));
        const auto turns = requests - 1;
        const auto extra = partial && overflow_at == 1 ? 2 : 0;
        REQUIRE(request.at("input").size() == static_cast<std::size_t>(1 + 3 * turns + extra));
        if (has_result) CHECK(request.at("input")[1].at("encrypted_content") == "opaque");
      }
      if (example.kind == "chocolatefactory_generative_language")
        CHECK((body.find("thoughtSignature") != body.npos) == has_result);
      *status = 200;
      *reply = requests < final_request ? example.first : example.last;
      if (requests == 1 && overflow_at == 1) {
        auto response = Json::parse(example.first);
        auto& calls = example.kind == "generic_responses" ? response.at("output")
                      : example.kind == "generic_chat"
                          ? response.at("choices")[0].at("message").at("tool_calls")
                      : example.kind == "mechatropic_messages"
                          ? response.at("content")
                          : response.at("candidates")[0].at("content").at("parts");
        auto small = calls.back();
        if (example.kind == "generic_responses")
          small["call_id"] = "call-small";
        else if (small.contains("functionCall"))
          small["functionCall"]["id"] = "call-small";
        else
          small["id"] = "call-small";
        calls.push_back(small);
        *reply = response.dump();
      }
      return true;
    });
    std::string error;
    const auto answer = run_cloud_model(
        provider,
        model,
        "test",
        overflow_at != 0 ? std::string(120000, 'p') : "Question",
        &error,
        nullptr,
        &tools,
        {},
        [&](long long sent, long long received) {
          CHECK(sent > 0);
          CHECK(received > 0);
          CHECK(sent <= 32000);
          ++charged;
          return CloudLookupUsage{charged, sent + received, charged};
        }
    );
    CHECK(answer == "Answer");
    CHECK(requests == final_request);
    CHECK(calls == (overflow_at == 1 ? 2 : final_request - 1));
    CHECK(charged == final_request - 1);
  }
}

TEST_CASE(
    "An oversized lookup prompt can still run without tools",
    "[cloud_client][project-lookups]"
) {
  using namespace holder::api::support;
  using Json = nlohmann::json;
  CloudProviderConfig provider{};
  provider.kind = "generic_responses";
  provider.auth_type = "bearer_header";
  CloudModelConfig model{};
  model.endpoint = "/fixture";
  const std::string prompt(130000, 'p');
  int checks = 0;
  const holder::ai::AssistantTools tools{
      Json::array(),
      "Read only",
      [&] {
        ++checks;
      },
      [](auto, const auto&) -> holder::ai::LookupResult {
        throw std::logic_error("unexpected lookup");
      }
  };
  struct Cleanup {
    ~Cleanup() { clear_cloud_transport_post_override_for_tests(); }
  } cleanup;
  set_cloud_transport_post_override_for_tests([&](const auto&,
                                                  const auto&,
                                                  const auto&,
                                                  const std::string& body,
                                                  int* status,
                                                  std::string* reply,
                                                  auto*) {
    const auto request = Json::parse(body);
    CHECK_FALSE(request.contains("tools"));
    CHECK(request.at("store") == false);
    CHECK(request.at("input") == prompt);
    *status = 200;
    *reply = R"({"output_text":"Answer"})";
    return true;
  });
  CHECK(run_cloud_model(provider, model, "key", prompt, nullptr, nullptr, &tools) == "Answer");
  CHECK(checks == 1);
}
