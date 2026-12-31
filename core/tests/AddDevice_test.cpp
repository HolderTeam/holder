#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "home/AddDevice.h"

#include <nlohmann/json.hpp>
#include <sodium.h>

#include <array>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using holder::home::DeviceInvitation;
using holder::home::DeviceJoining;
using holder::home::HomeToJoin;
using Request = DeviceInvitation::Request;
using Typed = DeviceInvitation::Typed;

constexpr long long kNow = 1'000'000;
const std::string kServerKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";
const HomeToJoin kHome{"ssh://git@git.example.com:2222/alice/home.git", {kServerKey}};
const std::string kOpensHome = "what opens Home";

std::string wrong(std::string number) {
  number[0] = number[0] == '9' ? '0' : static_cast<char>(number[0] + 1);
  return number;
}

// As far as the phone showing the number.
struct Asked {
  DeviceInvitation laptop{kHome, kNow};
  DeviceJoining phone{laptop.code()};
  std::string answer;
  std::string number;
  Asked() {
    REQUIRE(
        laptop.receive_request(phone.request("Alice's Pixel"), answer, kNow) == Request::Answered
    );
    const auto shown = phone.receive_number(answer);
    REQUIRE(shown);
    number = *shown;
  }
};

} // namespace

TEST_CASE("A new device gets Home's key once its number is typed", "[home][add-device]") {
  DeviceInvitation laptop(kHome, kNow);
  DeviceJoining phone(laptop.code());
  CHECK(phone.home().address == kHome.address);
  CHECK(phone.home().server_keys == kHome.server_keys);
  CHECK(phone.id() == laptop.id());

  std::string answer;
  std::string message;
  // Nothing typed is right before a device has asked.
  CHECK(laptop.confirm("000000", kOpensHome, message, kNow) == Typed::Wrong);
  CHECK_FALSE(phone.receive_number(answer));
  const auto request = phone.request("Alice's Pixel");
  CHECK(phone.request("Another name") == request);
  REQUIRE(laptop.receive_request(request, answer, kNow + 1) == Request::Answered);
  CHECK(laptop.device_name() == "Alice's Pixel");
  // The server can give it again.
  std::string again;
  CHECK(laptop.receive_request(request, again, kNow + 2) == Request::Answered);
  CHECK(again == answer);

  const auto number = phone.receive_number(answer);
  REQUIRE(number);
  CHECK(number->size() == 6);
  CHECK(phone.receive_number(answer) == number);
  for (const auto* typo : {"", "12345", "1234567", "12345a", "١٢٣٤٥٦"})
    CHECK(laptop.confirm(typo, kOpensHome, message, kNow + 3) == Typed::NotANumber);
  CHECK(laptop.confirm(wrong(*number), kOpensHome, message, kNow + 3) == Typed::Wrong);
  CHECK(message.empty());
  const auto spaced = number->substr(0, 3) + " " + number->substr(3);
  REQUIRE(laptop.confirm(spaced, kOpensHome, message, kNow + 3) == Typed::Right);
  CHECK(phone.receive_home(message) == kOpensHome);

  // The code was for one device.
  CHECK(laptop.ended(kNow + 3));
  CHECK(laptop.code().empty());
  CHECK(laptop.confirm(*number, kOpensHome, message, kNow + 4) == Typed::Ended);
  CHECK(message.empty());
  CHECK(laptop.receive_request(request, answer, kNow + 4) == Request::Ended);
  CHECK(answer.empty());
}

TEST_CASE("Three wrong numbers end the code", "[home][add-device]") {
  Asked asked;
  std::string message;
  const auto bad = wrong(asked.number);
  CHECK(asked.laptop.confirm(bad, kOpensHome, message, kNow) == Typed::Wrong);
  // Asking again doesn't give more tries.
  std::string answer;
  CHECK(asked.laptop.receive_request(asked.phone.request(""), answer, kNow) == Request::Answered);
  CHECK(asked.laptop.confirm(bad, kOpensHome, message, kNow) == Typed::Wrong);
  CHECK(asked.laptop.confirm(bad, kOpensHome, message, kNow) == Typed::Ended);
  CHECK(asked.laptop.confirm(asked.number, kOpensHome, message, kNow) == Typed::Ended);
  CHECK(message.empty());
}

TEST_CASE("A code lasts ten minutes, or until it is closed", "[home][add-device]") {
  Asked asked;
  std::string message;
  constexpr auto kEnd = kNow + holder::home::kCodeLastsSeconds;
  SECTION("in time") {
    CHECK(asked.laptop.confirm(asked.number, kOpensHome, message, kEnd - 1) == Typed::Right);
  }
  SECTION("ended") {
    long long when = kNow;
    SECTION("too late") { when = kEnd; }
    SECTION("the clock was put back") { when = kNow - 1; }
    SECTION("the clock was put back, but not to before the code was made") {
      CHECK_FALSE(asked.laptop.ended(kEnd - 1));
      when = kEnd - 2;
    }
    SECTION("closed") { asked.laptop.end(); }
    CHECK(asked.laptop.confirm(asked.number, kOpensHome, message, when) == Typed::Ended);
    // For good.
    CHECK(asked.laptop.confirm(asked.number, kOpensHome, message, kNow) == Typed::Ended);
    CHECK(message.empty());
  }
}

TEST_CASE("Someone with a photo of the code can't be let in", "[home][add-device]") {
  DeviceInvitation laptop(kHome, kNow);
  DeviceJoining phone(laptop.code());
  DeviceJoining stranger(laptop.code());
  const auto theirs = stranger.request("Alice's Pixel");
  const auto hers = phone.request("Alice's Pixel");
  std::string answer;
  std::string message;

  SECTION("holding back her request: only they see a number, and she has none to type") {
    REQUIRE(laptop.receive_request(theirs, answer, kNow) == Request::Answered);
    CHECK(stranger.receive_number(answer));
    CHECK_FALSE(phone.receive_number(answer));
  }
  SECTION("asking as well ends the code, whoever was first") {
    const bool she_is_first = GENERATE(true, false);
    REQUIRE(
        laptop.receive_request(she_is_first ? hers : theirs, answer, kNow) == Request::Answered
    );
    const auto number = (she_is_first ? phone : stranger).receive_number(answer);
    REQUIRE(number);
    CHECK(laptop.receive_request(she_is_first ? theirs : hers, answer, kNow) == Request::Ended);
    CHECK(answer.empty());
    CHECK(laptop.confirm(*number, kOpensHome, message, kNow) == Typed::Ended);
    CHECK(message.empty());
  }
  SECTION("watching everything doesn't open what her phone was sent") {
    REQUIRE(laptop.receive_request(hers, answer, kNow) == Request::Answered);
    CHECK_FALSE(stranger.receive_number(answer));
    REQUIRE(
        laptop.confirm(*phone.receive_number(answer), kOpensHome, message, kNow) == Typed::Right
    );
    CHECK_FALSE(stranger.receive_home(message));
    CHECK(phone.receive_home(message) == kOpensHome);
  }
  SECTION("making her phone show a number from another code of theirs") {
    // Even one that says all the same things, apart from the key only the laptop has.
    DeviceInvitation fake(kHome, kNow);
    auto copied = nlohmann::json::parse(laptop.code());
    copied["key"] = nlohmann::json::parse(fake.code())["key"];
    DeviceJoining other(copied.dump());
    CHECK(fake.receive_request(hers, answer, kNow) == Request::NotValid);
    CHECK(laptop.receive_request(other.request("x"), answer, kNow) == Request::NotValid);
    CHECK_FALSE(phone.receive_number(answer));
  }
}

TEST_CASE("Only the whole code lets a device ask", "[home][add-device]") {
  DeviceInvitation laptop(kHome, kNow);
  const DeviceInvitation other(kHome, kNow);
  std::string answer;
  // Such as from someone who saw part of it, or whose copy of it was changed on the way.
  for (const auto* field : {"id", "key", "secret", "home", "server"}) {
    CAPTURE(field);
    auto changed = nlohmann::json::parse(laptop.code());
    if (std::string(field) == "home")
      changed[field] = "https://example.com/home.git";
    else if (std::string(field) == "server")
      changed.erase(field);
    else
      changed[field] = nlohmann::json::parse(other.code())[field];
    DeviceJoining phone(changed.dump());
    CHECK(laptop.receive_request(phone.request("x"), answer, kNow) == Request::NotValid);
  }
  CHECK(
      laptop.receive_request(DeviceJoining(laptop.code()).request("x"), answer, kNow) ==
      Request::Answered
  );
}

TEST_CASE("Any change to a message is noticed", "[home][add-device]") {
  Asked asked;
  std::string home;
  REQUIRE(asked.laptop.confirm(asked.number, kOpensHome, home, kNow) == Typed::Right);

  DeviceInvitation laptop(kHome, kNow);
  DeviceJoining phone(laptop.code());
  const auto request = phone.request("Alice's Pixel");
  std::string answer;
  const auto each_change = [](const std::string& message, const auto& refused) {
    std::size_t missed = 0;
    for (std::size_t i = 0; i < message.size(); ++i) {
      auto changed = message;
      changed[i] = static_cast<char>(changed[i] ^ 1);
      if (!refused(changed)) ++missed;
    }
    CHECK(missed == 0);
    for (const auto& other :
         {std::string(), message.substr(1), message.substr(0, message.size() - 1), message + 'x'})
      CHECK(refused(other));
  };
  // None of these ends the code: anyone who can write to the server could send them.
  each_change(request, [&](const std::string& changed) {
    return laptop.receive_request(changed, answer, kNow) == Request::NotValid && answer.empty();
  });
  REQUIRE(laptop.receive_request(request, answer, kNow) == Request::Answered);
  each_change(answer, [&](const std::string& changed) {
    return !phone.receive_number(changed);
  });
  // The messages of another exchange are no good in this one.
  CHECK_FALSE(phone.receive_number(asked.answer));
  CHECK_FALSE(phone.receive_home(home));
  REQUIRE(phone.receive_number(answer));
  CHECK_FALSE(phone.receive_home(home));
  CHECK_FALSE(phone.receive_home(answer));

  each_change(home, [&](const std::string& changed) {
    return !asked.phone.receive_home(changed);
  });
  CHECK(asked.phone.receive_home(home) == kOpensHome);
  // Its keys are gone, so nothing more is read, whoever sent it.
  CHECK_FALSE(asked.phone.receive_home(home));
  CHECK_FALSE(asked.phone.receive_number(asked.answer));
}

TEST_CASE("Nobody can send another Home once a device has joined", "[home][add-device]") {
  Asked asked;
  std::string message;
  REQUIRE(asked.laptop.confirm(asked.number, kOpensHome, message, kNow) == Typed::Right);
  REQUIRE(asked.phone.receive_home(message) == kOpensHome);
  // Locked with a key made from erased bytes, using only what the server saw.
  const std::string before = asked.phone.request("") + asked.answer;
  std::array<unsigned char, 32> erased{};
  std::array<unsigned char, 32> key{};
  std::array<unsigned char, 32> context{};
  crypto_kdf_derive_from_key(key.data(), key.size(), 3, "HldrAddD", erased.data());
  crypto_generichash(
      context.data(),
      context.size(),
      reinterpret_cast<const unsigned char*>(before.data()),
      before.size(),
      nullptr,
      0
  );
  std::array<unsigned char, 8192> text{};
  text[0] = 'x';
  text[1] = 0x80;
  std::string forged(24 + text.size() + 16, '\0');
  auto* const start = reinterpret_cast<unsigned char*>(forged.data());
  crypto_aead_xchacha20poly1305_ietf_encrypt(
      start + 24,
      nullptr,
      text.data(),
      text.size(),
      context.data(),
      context.size(),
      nullptr,
      start,
      key.data()
  );
  REQUIRE(forged.size() == message.size());
  CHECK_FALSE(asked.phone.receive_home(forged));
}

TEST_CASE("Erased secrets can't be used", "[home][add-device]") {
  holder::home::SecretBytes secret;
  CHECK_THROWS_AS(std::as_const(secret).data(), std::logic_error);
  secret.fill()[0] = 1;
  auto moved = std::move(secret);
  CHECK(std::as_const(moved).data()[0] == 1);
  CHECK_THROWS_AS(std::as_const(secret).data(), std::logic_error);
  moved.erase();
  CHECK_THROWS_AS(std::as_const(moved).data(), std::logic_error);
}

TEST_CASE("Home isn't opened before the number was shown", "[home][add-device]") {
  DeviceInvitation laptop(kHome, kNow);
  DeviceJoining phone(laptop.code());
  std::string answer;
  CHECK_FALSE(phone.receive_home("anything"));
  REQUIRE(laptop.receive_request(phone.request("x"), answer, kNow) == Request::Answered);
  CHECK_FALSE(phone.receive_home(answer));
}

TEST_CASE("Messages don't show what is in them", "[home][add-device]") {
  std::set<std::size_t> requests;
  std::set<std::size_t> homes;
  std::set<std::string> numbers;
  for (const std::string& name :
       {std::string(), std::string("Alice's Pixel"), std::string(500, 'x')}) {
    DeviceInvitation laptop(kHome, kNow);
    DeviceJoining phone(laptop.code());
    const auto request = phone.request(name);
    CHECK((name.empty() || request.find(name.substr(0, 5)) == std::string::npos));
    std::string answer;
    REQUIRE(laptop.receive_request(request, answer, kNow) == Request::Answered);
    CHECK(laptop.device_name() == name.substr(0, 100));
    const auto number = *phone.receive_number(answer);
    CHECK(answer.find(number) == std::string::npos);
    numbers.insert(number);
    std::string home;
    REQUIRE(laptop.confirm(number, name, home, kNow) == Typed::Right);
    CHECK(phone.receive_home(home) == name);
    requests.insert(request.size());
    homes.insert(home.size());
  }
  CHECK(requests.size() == 1);
  CHECK(homes.size() == 1);
  CHECK(numbers.size() > 1);
}

TEST_CASE("A device's name can't disturb the question it appears in", "[home][add-device]") {
  const std::vector<std::pair<std::string, std::string>> names{
      {"Zoë’s 手机", "Zoë’s 手机"},
      {"one\ntwo\t\x7F", "onetwo"},
      {"a\xE2\x80\xAE"
       "b\xE2\x80\x8B"
       "c",
       "abc"}, // Right to left, and a space of no width.
      {"bad \xFF\xC3", "bad "},
      {"   ", ""},
      {"\xE3\x85\xA4 \xE2\xA0\x80\xC2\xA0", ""}, // Blank letters, symbols and spaces.
      {"\xCC\x81", ""}, // An accent on nothing.
      {std::string(99, 'x') + "é", std::string(99, 'x')},
  };
  for (const auto& [given, shown] : names) {
    DeviceInvitation laptop(kHome, kNow);
    DeviceJoining phone(laptop.code());
    std::string answer;
    REQUIRE(laptop.receive_request(phone.request(given), answer, kNow) == Request::Answered);
    CHECK(laptop.device_name() == shown);
  }
}

TEST_CASE("What a code may say", "[home][add-device]") {
  const auto code = DeviceInvitation(kHome, kNow).code();
  CHECK(code.size() < 500); // Small enough for a camera to read easily.
  CHECK(code != DeviceInvitation(kHome, kNow).code());
  // A password in the address isn't for another device.
  const DeviceInvitation web({"https://alice:secret@example.com/home.git", {}}, kNow);
  CHECK(web.code().find("alice") == std::string::npos);
  CHECK(DeviceJoining(web.code()).home().address == "https://example.com/home.git");

  for (const std::string address :
       {"",
        "/home/alice/home",
        "file:///home/alice",
        "../home",
        "https://a b/c",
        "ssh://a\n/b",
        "https://",
        "https:///",
        "https://github.com%2eevil.example/home.git",
        "https://g\xD1\x96thub.com/home.git", // With a Cyrillic letter.
        "https://evil.example/\xE2\x80\xAEtig.emoh", // Turned round.
        "https://-x/home.git",
        "https://[::1/home.git",
        "https://example.com:x/home.git",
        "ssh://-oProxyCommand=x/home.git",
        "-oProxyCommand=x:home.git",
        "ssh://-l@example.com/home.git",
        "ssh://alice:secret@example.com/home.git",
        "ssh://github.com@x@evil.example/home.git"}) {
    CAPTURE(address);
    CHECK_THROWS_AS(DeviceInvitation({address, {}}, kNow), std::invalid_argument);
    auto changed = nlohmann::json::parse(code);
    changed["home"] = address;
    CHECK_THROWS_AS(DeviceJoining(changed.dump()), std::invalid_argument);
  }
  // Not valid text, which a code can't hold anyway.
  CHECK_THROWS_AS(DeviceInvitation({"https://example.com/\xFF", {}}, kNow), std::invalid_argument);
  // The laptop leaves out what comes before the @, so nobody honest sends these.
  for (const std::string address :
       {"https://github.com@evil.example/home.git",
        "https://evil.example#@github.com/home.git",
        "https://evil.example?@github.com/home.git",
        "https://evil.example\\@github.com/home.git"}) {
    CAPTURE(address);
    auto disguised = nlohmann::json::parse(code);
    disguised["home"] = address;
    CHECK_THROWS_AS(DeviceJoining(disguised.dump()), std::invalid_argument);
  }
  const std::vector<std::pair<std::string, std::string>> servers{
      {"https://github.com/alice/home.git", "github.com"},
      {"https://git.example.com:8443/~alice/home.git", "git.example.com:8443"},
      {"http://192.168.1.5:3000/alice/home", "192.168.1.5:3000"},
      {"git@github.com:alice/home.git", "github.com"},
      {"ssh://git@git.example.com:2222/alice/home.git", "git.example.com:2222"},
      {"ssh://github.com@evil.example/home.git", "evil.example"},
      {"ssh://git@[fe80::1%eth0]:2222/home.git", "[fe80::1%eth0]:2222"},
      {"https://[::1]/home.git", "[::1]"},
      {"ssh://my_nas.local/home.git", "my_nas.local"},
  };
  for (const auto& [address, server] : servers) {
    CAPTURE(address);
    const DeviceInvitation laptop({address, {}}, kNow);
    CHECK(DeviceJoining(laptop.code()).server() == server);
  }
  for (const std::string text : {"", "null", "[]", "{}", "https://example.com", "{\"id\":1}"})
    CHECK_THROWS_AS(DeviceJoining(text), std::invalid_argument);
  for (const auto& field : {"holder_add_device", "id", "key", "secret", "home"}) {
    CAPTURE(field);
    for (const auto& value : {nlohmann::json(), nlohmann::json(2), nlohmann::json("AAAA")}) {
      auto changed = nlohmann::json::parse(code);
      changed[field] = value;
      CHECK_THROWS_AS(DeviceJoining(changed.dump()), std::invalid_argument);
    }
    auto missing = nlohmann::json::parse(code);
    missing.erase(field);
    CHECK_THROWS_AS(DeviceJoining(missing.dump()), std::invalid_argument);
  }
  auto changed = nlohmann::json::parse(code);
  changed["server"] = {"ssh-ed25519 AAAA"};
  CHECK_THROWS_AS(DeviceJoining(changed.dump()), std::invalid_argument);
  // A public key that would make the shared one the same for everybody.
  changed = nlohmann::json::parse(code);
  changed["key"] = std::string(43, 'A');
  CHECK_THROWS_AS(DeviceJoining(changed.dump()).request("x"), std::invalid_argument);

  std::string message;
  Asked asked;
  CHECK_THROWS_AS(
      asked.laptop.confirm(asked.number, std::string(8192, 'x'), message, kNow),
      std::invalid_argument
  );
}
