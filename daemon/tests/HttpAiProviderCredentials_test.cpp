#include "ai/AiProviderCredentialRepo.h"
#include "ai/AiProviderSettingRepo.h"
#include "api/GeneratedRoutes.h"
#include "api/ProviderCredentials.h"
#include "api/support/ProviderUtils.h"
#include "http_test_helpers.h"
#include "platform/Paths.h"
#include "privacy/SecretStore.h"

#include <array>
#include <boost/beast/http.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <nlohmann/json.hpp>

using holder::test::http_json_request;
using holder::test::make_temp_dir;
using holder::test::open_db_with_schema;

namespace {
namespace http = boost::beast::http;

class ThrowingSecretStore final : public holder::privacy::SecretStore {
 public:
  explicit ThrowingSecretStore(holder::privacy::PrivacyErrorCode code)
      : code_(code) {}

  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string&)
      const override {
    return std::nullopt;
  }

  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }

  void set(
      const std::string&,
      const std::string&,
      const std::string&,
      const std::string&,
      long long,
      long long
  ) override {
    throw holder::privacy::PrivacyError(code_, "simulated secret store set failure");
  }

  void remove(const std::string&, const std::string&) override {
    throw holder::privacy::PrivacyError(code_, "simulated secret store remove failure");
  }

 private:
  holder::privacy::PrivacyErrorCode code_;
};

http::request<http::string_body> make_req(
    http::verb method,
    const std::string& target,
    const std::string& body = ""
) {
  http::request<http::string_body> req{method, target, 11};
  req.set(http::field::host, "127.0.0.1");
  if (!body.empty()) {
    req.set(http::field::content_type, "application/json");
    req.body() = body;
  }
  return req;
}
} // namespace

TEST_CASE("An API key's switch leaves the ChatGPT plan's alone", "[http][provider-plan]") {
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(dir / "keyring");
  const bool plan_enabled = GENERATE(false, true);
  holder::ai::AiProviderSettingRepo settings(db);
  settings.upsert("chadjeopardy-plan", plan_enabled, 1);
  holder::api::upsert_provider_credential(
      db,
      secrets.get(),
      {.provider = "chadjeopardy", .api_key = "test-key-1234567890"}
  );
  CHECK(settings.get("chadjeopardy")->enabled);
  CHECK(settings.get("chadjeopardy-plan")->enabled == plan_enabled);
  holder::api::delete_provider_credential(db, secrets.get(), "chadjeopardy");
  CHECK_FALSE(settings.get("chadjeopardy")->enabled);
  CHECK(settings.get("chadjeopardy-plan")->enabled == plan_enabled);
}

TEST_CASE("API key preview preserves UTF-8 characters", "[ai-credentials]") {
  const std::string key = "abc€defghij";
  const auto preview = holder::api::support::mask_api_key(key);
  REQUIRE(preview == "abc€...ij");
  REQUIRE_NOTHROW(nlohmann::json(preview).dump());
  REQUIRE(holder::api::support::mask_api_key("short") == "****");
  // A four-byte character is kept whole too.
  REQUIRE(holder::api::support::mask_api_key("abc\U0001F511defghij") == "abc\U0001F511...ij");
}

TEST_CASE("HTTP ai provider credentials put/get/delete", "[http]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";

  auto db = open_db_with_schema(db_path);

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread server_thread([&server, &signals]() {
    server.run(signals);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  const auto put = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::put,
      "/ai/providers/credentials",
      nlohmann::json{{"provider", "ChocolateFactory"}, {"api_key", "cf_test_key_12345"}},
      boost::beast::http::status::ok
  );
  REQUIRE(put["ok"] == true);
  REQUIRE(put["data"]["provider"] == "chocolatefactory");
  REQUIRE(put["data"]["configured"] == true);
  REQUIRE(put["data"]["api_key_preview"].is_string());
  REQUIRE(put.dump().find("cf_test_key_12345") == std::string::npos);

  const auto timestamped_key = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::put,
      "/ai/providers/credentials",
      nlohmann::json{
          {"provider", "ChocolateFactory"},
          {"api_key", "cf_test_key_12345"},
          {"updated_at", 123}
      },
      boost::beast::http::status::ok
  );
  REQUIRE(timestamped_key["data"]["created_at"] == put["data"]["created_at"]);
  REQUIRE(timestamped_key["data"]["updated_at"] == 123);

  const auto null_timestamp = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::put,
      "/ai/providers/credentials",
      nlohmann::json{
          {"provider", "ChocolateFactory"},
          {"api_key", "cf_test_key_12345"},
          {"updated_at", nullptr}
      },
      boost::beast::http::status::ok
  );
  REQUIRE(null_timestamp["data"]["created_at"] == put["data"]["created_at"]);
  REQUIRE(null_timestamp["data"]["updated_at"].is_number_integer());

  const auto list = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/ai/providers/credentials",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(list["ok"] == true);
  REQUIRE(list["data"]["providers"].is_array());
  REQUIRE(list["data"]["providers"].size() == 1);
  REQUIRE(list["data"]["providers"][0]["provider"] == "chocolatefactory");
  REQUIRE(list["data"]["providers"][0]["api_key_preview"] == "cf_t...45");

  const auto status = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/ai/status",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(status["ok"] == true);
  REQUIRE(status["data"]["cloud"].is_array());
  REQUIRE(status["data"]["cloud_configured_providers"] == 1);

  const auto settings_put = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::put,
      "/ai/providers/settings",
      nlohmann::json{{"provider", "chocolatefactory"}, {"enabled", false}},
      boost::beast::http::status::ok
  );
  REQUIRE(settings_put["ok"] == true);
  REQUIRE(settings_put["data"]["provider"] == "chocolatefactory");
  REQUIRE(settings_put["data"]["enabled"] == false);

  const auto timestamped = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::put,
      "/ai/providers/settings",
      nlohmann::json{{"provider", "ChocolateFactory"}, {"enabled", false}, {"updated_at", 123}},
      boost::beast::http::status::ok
  );
  REQUIRE(timestamped["data"]["provider"] == "chocolatefactory");
  REQUIRE(timestamped["data"]["updated_at"] == 123);

  const auto settings_list = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/ai/providers/settings",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(settings_list["ok"] == true);
  REQUIRE(settings_list["data"]["providers"].is_array());
  REQUIRE(settings_list["data"]["providers"].size() == 1);
  REQUIRE(settings_list["data"]["providers"][0]["provider"] == "chocolatefactory");
  REQUIRE(settings_list["data"]["providers"][0]["enabled"] == false);
  REQUIRE(settings_list["data"]["providers"][0]["updated_at"] == 123);

  const auto removed = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::delete_,
      "/ai/providers/credentials/chocolatefactory",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(removed["ok"] == true);

  const auto settings_after_remove = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/ai/providers/settings",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(settings_after_remove["ok"] == true);
  REQUIRE(settings_after_remove["data"]["providers"].is_array());
  REQUIRE(settings_after_remove["data"]["providers"].size() == 1);
  REQUIRE(settings_after_remove["data"]["providers"][0]["provider"] == "chocolatefactory");
  REQUIRE(settings_after_remove["data"]["providers"][0]["enabled"] == false);

  const auto setting_removed = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::delete_,
      "/ai/providers/settings/ChocolateFactory",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(
      setting_removed == nlohmann::json{{"ok", true}, {"data", {{"provider", "chocolatefactory"}}}}
  );
  const auto settings_empty = http_json_request(
      bound.bind,
      bound.port,
      token,
      boost::beast::http::verb::get,
      "/ai/providers/settings",
      nlohmann::json{},
      boost::beast::http::status::ok
  );
  REQUIRE(settings_empty["data"]["providers"].empty());

  std::raise(SIGTERM);
  server_thread.join();
}

TEST_CASE("Ai provider settings and credentials direct validation", "[http]") {
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  http::response<http::string_body> res;
  auto secret_store = holder::privacy::make_default_secret_store(dir);

  SECTION("credentials get masks older stored previews") {
    holder::ai::AiProviderCredentialRepo(db).upsert("legacy", "secret-example-12345", 1, 2);
    auto req = make_req(http::verb::get, "/ai/providers/credentials");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::ok);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["data"]["providers"][0]["api_key_preview"] == "secr...45");
  }

  SECTION("settings get returns an empty list") {
    auto req = make_req(http::verb::get, "/ai/providers/settings");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::ok);
    REQUIRE(
        nlohmann::json::parse(res.body()) ==
        nlohmann::json{{"ok", true}, {"data", {{"providers", nlohmann::json::array()}}}}
    );
  }

  SECTION("settings put missing provider/enabled") {
    auto req = make_req(http::verb::put, "/ai/providers/settings", nlohmann::json::object().dump());
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::bad_request);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "bad_request");
  }

  SECTION("settings put invalid provider") {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/settings",
        nlohmann::json{{"provider", "!!!"}, {"enabled", true}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("settings put malformed json catches exception") {
    auto req = make_req(http::verb::put, "/ai/providers/settings", "{");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("settings delete invalid provider") {
    auto req = make_req(http::verb::delete_, "/ai/providers/settings/%");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::bad_request);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["message"] == "invalid percent escape in URL parameter");
  }

  SECTION("settings delete success") {
    auto put = make_req(
        http::verb::put,
        "/ai/providers/settings",
        nlohmann::json{{"provider", "switchyard"}, {"enabled", true}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(put, res, db));
    REQUIRE(res.result() == http::status::ok);

    auto del = make_req(http::verb::delete_, "/ai/providers/settings/switchyard");
    REQUIRE(holder::api::dispatch_generated_routes(del, res, db));
    REQUIRE(res.result() == http::status::ok);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["data"]["provider"] == "switchyard");
  }

  SECTION("credentials put missing provider/api_key") {
    auto req =
        make_req(http::verb::put, "/ai/providers/credentials", nlohmann::json::object().dump());
    REQUIRE(
        holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, secret_store.get())
    );
    REQUIRE(res.result() == http::status::bad_request);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "bad_request");
    REQUIRE(payload["error"]["message"] == "missing provider");
  }

  SECTION("credentials put invalid provider") {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/credentials",
        nlohmann::json{{"provider", "!!!"}, {"api_key", "x"}}.dump()
    );
    REQUIRE(
        holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, secret_store.get())
    );
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("credentials put empty api_key after trim") {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/credentials",
        nlohmann::json{{"provider", "switchyard"}, {"api_key", "   "}}.dump()
    );
    REQUIRE(
        holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, secret_store.get())
    );
    REQUIRE(res.result() == http::status::bad_request);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["message"] == "api_key cannot be empty.");
  }

  SECTION("credentials put malformed json catches exception") {
    auto req = make_req(http::verb::put, "/ai/providers/credentials", "{");
    REQUIRE(
        holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, secret_store.get())
    );
    REQUIRE(res.result() == http::status::bad_request);
  }

  SECTION("credentials delete invalid provider") {
    auto req = make_req(http::verb::delete_, "/ai/providers/credentials/!!!");
    REQUIRE(
        holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, secret_store.get())
    );
    REQUIRE(res.result() == http::status::bad_request);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["message"] == "Invalid provider.");
  }

  SECTION("credentials put without a secret store") {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/credentials",
        nlohmann::json{{"provider", "switchyard"}, {"api_key", "key"}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::service_unavailable);
    REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "secret_store_unavailable");
  }

  SECTION("credentials delete without a secret store") {
    auto req = make_req(http::verb::delete_, "/ai/providers/credentials/switchyard");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db));
    REQUIRE(res.result() == http::status::service_unavailable);
    REQUIRE(nlohmann::json::parse(res.body())["error"]["code"] == "secret_store_unavailable");
  }
}

TEST_CASE("AiProviderCredentialRoutes report database failures as internal errors", "[http]") {
  holder::platform::Db unopened;
  http::response<http::string_body> res;
  const auto dir = make_temp_dir();
  auto secret_store = holder::privacy::make_default_secret_store(dir);

  {
    // Listing takes no input, so a database failure is a server error.
    auto req = make_req(http::verb::get, "/ai/providers/settings");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, unopened));
    REQUIRE(res.result() == http::status::internal_server_error);
  }
  {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/settings",
        nlohmann::json{{"provider", "switchyard"}, {"enabled", true}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(req, res, unopened));
    REQUIRE(res.result() == http::status::internal_server_error);
  }
  {
    auto req = make_req(http::verb::delete_, "/ai/providers/settings/switchyard");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, unopened));
    REQUIRE(res.result() == http::status::internal_server_error);
  }

  {
    // Listing takes no input, so a database failure is a server error.
    auto req = make_req(http::verb::get, "/ai/providers/credentials");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, unopened));
    REQUIRE(res.result() == http::status::internal_server_error);
  }
  {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/credentials",
        nlohmann::json{{"provider", "switchyard"}, {"api_key", "key"}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(
        req,
        res,
        unopened,
        nullptr,
        nullptr,
        secret_store.get()
    ));
    REQUIRE(res.result() == http::status::internal_server_error);
  }
  {
    auto req = make_req(http::verb::delete_, "/ai/providers/credentials/switchyard");
    REQUIRE(holder::api::dispatch_generated_routes(
        req,
        res,
        unopened,
        nullptr,
        nullptr,
        secret_store.get()
    ));
    REQUIRE(res.result() == http::status::internal_server_error);
  }
}

TEST_CASE("AiProviderCredentialRoutes map PrivacyError to service unavailable", "[http]") {
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  http::response<http::string_body> res;
  ThrowingSecretStore secret_store(holder::privacy::PrivacyErrorCode::KeyMaterialMissing);

  SECTION("credentials put returns 503 when secret store set fails") {
    auto req = make_req(
        http::verb::put,
        "/ai/providers/credentials",
        nlohmann::json{{"provider", "switchyard"}, {"api_key", "key"}}.dump()
    );
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, &secret_store));
    REQUIRE(res.result() == http::status::service_unavailable);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "privacy_key_material_missing");
    REQUIRE(payload["error"]["message"] == "simulated secret store set failure");
  }

  SECTION("credentials delete returns 503 when secret store remove fails") {
    auto req = make_req(http::verb::delete_, "/ai/providers/credentials/switchyard");
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, &secret_store));
    REQUIRE(res.result() == http::status::service_unavailable);
    const auto payload = nlohmann::json::parse(res.body());
    REQUIRE(payload["error"]["code"] == "privacy_key_material_missing");
    REQUIRE(payload["error"]["message"] == "simulated secret store remove failure");
  }
}

TEST_CASE("Credential errors preserve stable privacy codes in HTTP responses", "[http]") {
  using Code = holder::privacy::PrivacyErrorCode;
  struct Case {
    Code code;
    const char* response_code;
  };
  constexpr std::array cases{
      Case{Code::KeyMaterialMissing, "privacy_key_material_missing"},
      Case{Code::KeyringUnavailable, "privacy_keyring_unavailable"},
      Case{Code::RecoveryTokenInvalid, "privacy_recovery_token_invalid"},
      Case{Code::EnvelopeInvalid, "privacy_envelope_invalid"},
      Case{Code::EnvelopeMetadataMismatch, "privacy_envelope_metadata_mismatch"},
      Case{Code::CryptMetadataMissing, "privacy_metadata_missing"},
      Case{Code::EncryptionSafetyCheckFailed, "privacy_safety_check_failed"},
      Case{Code::PrivacyCryptoFailed, "privacy_crypto_failed"},
      Case{static_cast<Code>(255), "privacy_error"},
  };

  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  const auto req = make_req(http::verb::delete_, "/ai/providers/credentials/switchyard");
  for (const auto& test : cases) {
    CAPTURE(test.response_code);
    ThrowingSecretStore secret_store(test.code);
    http::response<http::string_body> res;
    REQUIRE(holder::api::dispatch_generated_routes(req, res, db, nullptr, nullptr, &secret_store));
    CHECK(res.result() == http::status::service_unavailable);
    CHECK(nlohmann::json::parse(res.body())["error"]["code"] == test.response_code);
  }
}
