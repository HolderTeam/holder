#if __has_include(<catch2/catch_all.hpp>)
#include <catch2/catch_all.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core_test_helpers.h"
#include "privacy/CryptoService.h"
#include "privacy/Password.h"
#include "privacy/ProjectPrivacy.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <fstream>
#include <stdexcept>
#include <string>

using holder::privacy::normalize_password;
using nlohmann::json;

namespace {

json vectors() {
  std::ifstream in(PASSWORD_VECTORS_PATH);
  return json::parse(in);
}

constexpr const char* kWords = "velvet badger lantern cabbage orbit meadow";

// A project's key in a keystore of its own, and a file made from it.
struct File {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keystore{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string()};
  json token;

  File() {
    const auto key = holder::privacy::key_to_base64(holder::privacy::generate_random_key());
    holder::privacy::import_project_key("project", "key", key);
    token = json::parse(holder::privacy::export_recovery_token("project", "key", kWords));
  }
  bool opens(const std::string& typed) const {
    try {
      return holder::privacy::inspect_recovery_token(typed, token.dump()).project_id == "project";
    } catch (const holder::privacy::PrivacyError& error) {
      CHECK(error.code() == holder::privacy::PrivacyErrorCode::RecoveryTokenInvalid);
      return false;
    }
  }
};

} // namespace

TEST_CASE("Passwords that look the same are the same", "[privacy][password]") {
  for (const auto& example : vectors().at("same")) {
    const auto typed = example.at("typed").get<std::string>();
    const auto normalized = example.at("normalized").get<std::string>();
    CAPTURE(typed);
    CHECK(normalize_password(typed) == normalized);
    CHECK(normalize_password(normalized) == normalized);
  }
}

TEST_CASE("A password with nothing in it is refused", "[privacy][password]") {
  for (const auto& typed : vectors().at("refused"))
    CHECK_THROWS_AS(normalize_password(typed.get<std::string>()), std::invalid_argument);
}

TEST_CASE("A password that isn't UTF-8 is refused", "[privacy][password]") {
  for (const std::string typed : {"velvet\xff", "\xc3", "\xed\xa0\x80", "\xc0\xaf"})
    CHECK_THROWS_AS(normalize_password(typed), std::invalid_argument);
}

TEST_CASE("Digits, punctuation and accents still count", "[privacy][password]") {
  CHECK(normalize_password("badger1") != normalize_password("badger"));
  CHECK(normalize_password("badger-fox") != normalize_password("badgerfox"));
  CHECK(normalize_password("caf\xc3\xa9") != normalize_password("cafe"));
  CHECK(holder::privacy::password_characters("caf\xc3\xa9") == 4);
}

TEST_CASE("A file opens however its password is typed", "[privacy][password]") {
  const File file;
  CHECK(file.opens(kWords));
  CHECK(file.opens("VelvetBadgerLanternCabbageOrbitMeadow"));
  CHECK_FALSE(file.opens("velvet badger lantern cabbage orbit"));
  CHECK_FALSE(file.opens(""));
  CHECK_FALSE(file.opens("\xff"));
}

TEST_CASE("Nothing outside the encrypted text can be changed", "[privacy][password]") {
  File file;
  REQUIRE(file.opens(kWords));
  CHECK(file.token.at("version") == 2);
  CHECK(file.token.at("kdf").at("name") == "Argon2id");
  SECTION("more memory, still allowed") { file.token["kdf"]["memory_kib"] = 65537; }
  SECTION("more passes, still allowed") { file.token["kdf"]["passes"] = 4; }
  SECTION("something added beside") { file.token["note"] = "hello"; }
  SECTION("something added within") { file.token["kdf"]["note"] = "hello"; }
  SECTION("another salt") { file.token["kdf"]["salt_b64"] = "AAAAAAAAAAAAAAAAAAAAAA=="; }
  CHECK_FALSE(file.opens(kWords));
}

TEST_CASE("A file can't ask for too much work", "[privacy][password]") {
  File file;
  const json value = GENERATE(
      json(-1),
      json(0),
      json(1),
      json(1LL << 40),
      json(18446744073709551615ULL),
      json(3.5),
      json("3"),
      json(nullptr)
  );
  const std::string field = GENERATE("memory_kib", "passes");
  CAPTURE(field, value);
  file.token["kdf"][field] = value;
  const auto start = std::chrono::steady_clock::now();
  CHECK_FALSE(file.opens(kWords));
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(50));
}

TEST_CASE("Only what this Holder writes is opened", "[privacy][password]") {
  File file;
  SECTION("two lanes") { file.token["kdf"]["lanes"] = 2; }
  SECTION("another way to make the key") { file.token["kdf"]["name"] = "PBKDF2-HMAC-SHA256"; }
  SECTION("another cipher") { file.token["cipher"]["name"] = "none"; }
  SECTION("a short salt") { file.token["kdf"]["salt_b64"] = "AAAA"; }
  SECTION("no encrypted text") { file.token["cipher"].erase("wrapped"); }
  CHECK_FALSE(file.opens(kWords));
}
