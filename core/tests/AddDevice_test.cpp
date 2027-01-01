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
using Reason = DeviceInvitation::Reason;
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
  std::string value;
  std::string number;
  Asked() {
    REQUIRE(
        laptop.receive_request(phone.request("Alice's Pixel"), answer, kNow) == Request::Answered
    );
    value = phone.receive_answer(answer).value();
    REQUIRE(laptop.receive_value(value, kNow) == Request::Answered);
    number = phone.number();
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
  CHECK_FALSE(phone.receive_answer(answer));
  CHECK(laptop.receive_value("anything", kNow) == Request::NotValid);
  const auto request = phone.request("Alice's Pixel");
  CHECK(phone.request("Another name") == request);
  REQUIRE(laptop.receive_request(request, answer, kNow + 1) == Request::Answered);
  CHECK(laptop.device_name() == "Alice's Pixel");
  // The server can give it again.
  std::string again;
  CHECK(laptop.receive_request(request, again, kNow + 2) == Request::Answered);
  CHECK(again == answer);

  CHECK(phone.number().empty());
  const auto value = phone.receive_answer(answer);
  REQUIRE(value);
  const auto number = phone.number();
  CHECK(number.size() == 6);
  CHECK(phone.receive_answer(answer) == value);
  // Nor is anything typed right before the laptop has that value.
  CHECK_FALSE(laptop.has_number());
  CHECK(laptop.confirm(number, kOpensHome, message, kNow + 2) == Typed::Wrong);
  REQUIRE(laptop.receive_value(*value, kNow + 2) == Request::Answered);
  CHECK(laptop.receive_value(*value, kNow + 2) == Request::Answered);
  CHECK(laptop.has_number());
  for (const auto* typo : {"", "12345", "1234567", "12345a", "١٢٣٤٥٦"})
    CHECK(laptop.confirm(typo, kOpensHome, message, kNow + 3) == Typed::NotANumber);
  CHECK(message.empty());
  const auto spaced = number.substr(0, 3) + " " + number.substr(3);
  REQUIRE(laptop.confirm(spaced, kOpensHome, message, kNow + 3) == Typed::Right);
  CHECK(phone.receive_home(message) == kOpensHome);

  // The code was for one device.
  CHECK(laptop.ended(kNow + 3));
  CHECK(laptop.reason() == Reason::Sent);
  CHECK(phone.ended());
  CHECK(laptop.code().empty());
  CHECK(laptop.confirm(number, kOpensHome, message, kNow + 4) == Typed::Ended);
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
  CHECK(asked.laptop.reason() == Reason::WrongNumbers);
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
    auto why = Reason::ClockChanged;
    SECTION("too late") {
      when = kEnd;
      why = Reason::TooLate;
    }
    SECTION("the clock was put back") { when = kNow - 1; }
    SECTION("the clock was put back, but not to before the code was made") {
      CHECK_FALSE(asked.laptop.ended(kEnd - 1));
      when = kEnd - 2;
    }
    SECTION("closed") {
      asked.laptop.end();
      why = Reason::Closed;
    }
    CHECK(asked.laptop.confirm(asked.number, kOpensHome, message, when) == Typed::Ended);
    CHECK(asked.laptop.reason() == why);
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
    CHECK(stranger.receive_answer(answer));
    CHECK_FALSE(phone.receive_answer(answer));
    CHECK(phone.number().empty());
  }
  SECTION("asking as well ends the code, whoever was first") {
    const bool she_is_first = GENERATE(true, false);
    REQUIRE(
        laptop.receive_request(she_is_first ? hers : theirs, answer, kNow) == Request::Answered
    );
    auto& first = she_is_first ? phone : stranger;
    const auto value = first.receive_answer(answer);
    REQUIRE(value);
    if (GENERATE(true, false)) REQUIRE(laptop.receive_value(*value, kNow) == Request::Answered);
    CHECK(laptop.receive_request(she_is_first ? theirs : hers, answer, kNow) == Request::Ended);
    CHECK(answer.empty());
    CHECK(laptop.receive_value(*value, kNow) == Request::Ended);
    CHECK(laptop.confirm(first.number(), kOpensHome, message, kNow) == Typed::Ended);
    CHECK(laptop.reason() == Reason::TwoDevices);
    CHECK(message.empty());
  }
  SECTION("watching everything doesn't open what her phone was sent") {
    REQUIRE(laptop.receive_request(hers, answer, kNow) == Request::Answered);
    CHECK_FALSE(stranger.receive_answer(answer));
    REQUIRE(laptop.receive_value(*phone.receive_answer(answer), kNow) == Request::Answered);
    REQUIRE(laptop.confirm(phone.number(), kOpensHome, message, kNow) == Typed::Right);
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
    CHECK_FALSE(phone.receive_answer(answer));
  }
}

// They have a photo of the laptop's code, and her phone scanned one of their own that says the
// same.
TEST_CASE("Someone between the two devices has two numbers", "[home][add-device]") {
  int same = 0;
  for (int i = 0; i < 50; ++i) {
    DeviceInvitation laptop(kHome, kNow);
    DeviceInvitation their_code(kHome, kNow);
    DeviceJoining phone(their_code.code());
    DeviceJoining stranger(laptop.code());
    std::string for_stranger;
    std::string for_phone;
    REQUIRE(
        their_code.receive_request(phone.request("Alice's Pixel"), for_phone, kNow) ==
        Request::Answered
    );
    REQUIRE(
        laptop.receive_request(stranger.request("Alice's Pixel"), for_stranger, kNow) ==
        Request::Answered
    );
    // What one side says can't be passed on to the other.
    CHECK_FALSE(phone.receive_answer(for_stranger));
    const auto phones_value = phone.receive_answer(for_phone).value();
    CHECK(laptop.receive_value(phones_value, kNow) == Request::NotValid);
    REQUIRE(their_code.receive_value(phones_value, kNow) == Request::Answered);
    REQUIRE(
        laptop.receive_value(stranger.receive_answer(for_stranger).value(), kNow) ==
        Request::Answered
    );
    std::string message;
    if (laptop.confirm(phone.number(), kOpensHome, message, kNow) == Typed::Right) ++same;
  }
  CHECK(same <= 1); // One chance in a million each time.
}

namespace {

// As a stranger's own program would, which can say what it likes: locks [text] as message [kind].
std::string locked(
    unsigned char kind,
    const std::array<unsigned char, 32>& shared,
    const std::string& text,
    std::size_t length,
    const std::string& before
) {
  std::array<unsigned char, 32> key{};
  std::array<unsigned char, 32> context{};
  crypto_kdf_derive_from_key(key.data(), key.size(), kind, "HldrAddD", shared.data());
  crypto_generichash(
      context.data(),
      context.size(),
      reinterpret_cast<const unsigned char*>(before.data()),
      before.size(),
      nullptr,
      0
  );
  auto padded = text + '\x80';
  padded.resize(length, '\0');
  std::string out(24 + length + 16, '\0');
  auto* const start = reinterpret_cast<unsigned char*>(out.data());
  randombytes_buf(start, 24);
  crypto_aead_xchacha20poly1305_ietf_encrypt(
      start + 24,
      nullptr,
      reinterpret_cast<const unsigned char*>(padded.data()),
      padded.size(),
      context.data(),
      context.size(),
      nullptr,
      start,
      key.data()
  );
  return out;
}

// One side of the exchange, made again from its description in AddDevice.h.
struct Program {
  std::array<unsigned char, 32> public_key{};
  std::array<unsigned char, 32> private_key{};
  std::array<unsigned char, 32> shared{};

  Program() { crypto_kx_keypair(public_key.data(), private_key.data()); }

  static std::string text(const std::array<unsigned char, 32>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
  }
  static std::array<unsigned char, 32> field(const std::string& code, const char* name) {
    std::array<unsigned char, 32> out{};
    const auto value = nlohmann::json::parse(code)[name].get<std::string>();
    REQUIRE(
        sodium_base642bin(
            out.data(),
            out.size(),
            value.data(),
            value.size(),
            nullptr,
            nullptr,
            nullptr,
            sodium_base64_VARIANT_URLSAFE_NO_PADDING
        ) == 0
    );
    return out;
  }
  static std::string hash(const std::string& of) {
    std::array<unsigned char, 32> out{};
    crypto_generichash(
        out.data(),
        out.size(),
        reinterpret_cast<const unsigned char*>(of.data()),
        of.size(),
        nullptr,
        0
    );
    return text(out);
  }

  void share(const std::string& code, bool has_home, const std::array<unsigned char, 32>& theirs) {
    std::array<unsigned char, 32> in{};
    std::array<unsigned char, 32> out{};
    const auto share_keys = has_home ? crypto_kx_server_session_keys
                                     : crypto_kx_client_session_keys;
    REQUIRE(
        share_keys(in.data(), out.data(), public_key.data(), private_key.data(), theirs.data()) == 0
    );
    const auto secret = field(code, "secret");
    const auto all = "holder add device 2" + text(has_home ? out : in) + text(has_home ? in : out) +
                     text(has_home ? theirs : public_key) + hash(code);
    crypto_generichash(
        shared.data(),
        shared.size(),
        reinterpret_cast<const unsigned char*>(all.data()),
        all.size(),
        secret.data(),
        secret.size()
    );
  }
};

const std::string kLabel = "holder add device 2";

} // namespace

TEST_CASE("A value that isn't the one that was hashed ends the code", "[home][add-device]") {
  DeviceInvitation laptop(kHome, kNow);
  const auto code = laptop.code();
  Program stranger;
  stranger.share(code, false, Program::field(code, "key"));
  const std::string value(32, 'v');
  const auto request =
      Program::text(stranger.public_key) +
      locked(1, stranger.shared, Program::hash(kLabel + value) + "Alice's Pixel", 160, "");
  std::string answer;
  REQUIRE(laptop.receive_request(request, answer, kNow) == Request::Answered);
  CHECK(laptop.device_name() == "Alice's Pixel");
  const auto says = [&](const std::string& what) {
    return laptop.receive_value(locked(3, stranger.shared, what, 48, request + answer), kNow);
  };
  std::string message;

  SECTION("they settled on it") {
    CHECK(says(value) == Request::Answered);
    CHECK(laptop.has_number());
    SECTION("and say it only once") {
      CHECK(says(value) == Request::Ended);
      CHECK(laptop.reason() == Reason::TwoDevices);
    }
  }
  SECTION("another, found after the laptop's was known") {
    CHECK(says(std::string(32, 'w')) == Request::Ended);
    CHECK(laptop.reason() == Reason::TwoDevices);
    CHECK_FALSE(laptop.has_number());
    CHECK(laptop.confirm("000000", kOpensHome, message, kNow) == Typed::Ended);
  }
  SECTION("not a whole one") { CHECK(says("v") == Request::NotValid); }
}

TEST_CASE("A second answer ends it on the new device", "[home][add-device]") {
  // A stranger's code, whose maker answers twice to get another number.
  Program stranger;
  auto fields = nlohmann::json::parse(DeviceInvitation(kHome, kNow).code());
  std::string key(sodium_base64_ENCODED_LEN(32, sodium_base64_VARIANT_URLSAFE_NO_PADDING), '\0');
  sodium_bin2base64(
      key.data(),
      key.size(),
      stranger.public_key.data(),
      stranger.public_key.size(),
      sodium_base64_VARIANT_URLSAFE_NO_PADDING
  );
  key.pop_back();
  fields["key"] = key;
  const auto code = fields.dump();
  DeviceJoining phone(code);
  const auto request = phone.request("Alice's Pixel");
  std::array<unsigned char, 32> theirs{};
  std::copy_n(request.begin(), theirs.size(), theirs.begin());
  stranger.share(code, true, theirs);

  const auto first = locked(2, stranger.shared, std::string(32, 'a'), 48, request);
  const auto value = phone.receive_answer(first);
  REQUIRE(value);
  CHECK(phone.number().size() == 6);
  CHECK_FALSE(phone.ended());
  CHECK_FALSE(phone.receive_answer(locked(2, stranger.shared, std::string(32, 'b'), 48, request)));
  CHECK(phone.ended());
  CHECK(phone.number().empty());
  CHECK_FALSE(phone.receive_answer(first));
  CHECK_FALSE(phone.receive_home(locked(4, stranger.shared, "Home", 8192, request + first + *value))
  );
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
    return !phone.receive_answer(changed);
  });
  // The messages of another exchange are no good in this one.
  CHECK_FALSE(phone.receive_answer(asked.answer));
  CHECK_FALSE(phone.receive_home(home));
  const auto value = phone.receive_answer(answer);
  REQUIRE(value);
  each_change(*value, [&](const std::string& changed) {
    return laptop.receive_value(changed, kNow) == Request::NotValid && !laptop.has_number();
  });
  CHECK(laptop.receive_value(asked.value, kNow) == Request::NotValid);
  CHECK(laptop.receive_value(answer, kNow) == Request::NotValid);
  CHECK(laptop.receive_value(*value, kNow) == Request::Answered);
  CHECK_FALSE(phone.receive_home(home));
  CHECK_FALSE(phone.receive_home(answer));

  each_change(home, [&](const std::string& changed) {
    return !asked.phone.receive_home(changed);
  });
  CHECK(asked.phone.receive_home(home) == kOpensHome);
  // Its keys are gone, so nothing more is read, whoever sent it.
  CHECK_FALSE(asked.phone.receive_home(home));
  CHECK_FALSE(asked.phone.receive_answer(asked.answer));
}

TEST_CASE("Nobody can send another Home once a device has joined", "[home][add-device]") {
  Asked asked;
  std::string message;
  REQUIRE(asked.laptop.confirm(asked.number, kOpensHome, message, kNow) == Typed::Right);
  REQUIRE(asked.phone.receive_home(message) == kOpensHome);
  // Locked with a key made from erased bytes, using only what the server saw.
  const auto forged =
      locked(4, {}, "x", 8192, asked.phone.request("") + asked.answer + asked.value);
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
    const auto value = phone.receive_answer(answer).value();
    REQUIRE(laptop.receive_value(value, kNow) == Request::Answered);
    const auto number = phone.number();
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

TEST_CASE("Both devices show the same things to compare", "[home][add-device]") {
  const auto both = [](const HomeToJoin& home) {
    const DeviceInvitation laptop(home, kNow);
    const DeviceJoining phone(laptop.code());
    const auto here = holder::home::to_compare(laptop.home());
    const auto there = holder::home::to_compare(phone.home());
    CHECK(here.address == there.address);
    CHECK(here.server == there.server);
    CHECK(here.account == there.account);
    CHECK(here.computer == there.computer);
    CHECK(here.home_code == there.home_code);
    return there;
  };
  const auto github = both(
      {"https://github.com/alice/home.git", {}, "Alice's\n\xE2\x80\xAElaptop", "73ded33747e5"}
  );
  CHECK(github.server == "github.com");
  CHECK(github.account == "alice");
  CHECK(github.computer == "Alice'slaptop"); // On one line, and not turned round.
  CHECK(github.home_code == "73de d337 47e5");

  const auto own = both({"https://git.example.com:8443/alice/home.git", {}, "", "not one"});
  CHECK(own.server == "git.example.com:8443");
  CHECK_FALSE(own.account);
  CHECK_FALSE(own.computer);
  CHECK_FALSE(own.home_code);

  // A code can be made by anybody.
  auto made = nlohmann::json::parse(DeviceInvitation(kHome, kNow).code());
  made["computer"] = "a\nb";
  made["home_code"] = "73ded33747e5\nYours";
  const DeviceJoining phone(made.dump());
  CHECK(phone.home().computer == "ab");
  CHECK(phone.home().home_code.empty());
  made["computer"] = 5;
  CHECK_THROWS_AS(DeviceJoining(made.dump()), std::invalid_argument);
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
        "https://example.com:0/home.git",
        "https://github.com:0443/home.git",
        "https://github.com:99999/home.git",
        "http://192.168.1.5:3000/alice/home", // Anybody on the way could read a password.
        "https://github.com./alice/home.git",
        "ssh://git@github.com.:22/home.git",
        "https://[github.com]/home.git",
        "ssh://git@[github.com]:22/home.git",
        "https://2130706433/home.git",
        "https://0x7f.1/home.git",
        "https://127.1/home.git",
        "https://127.0.0.0x1/home.git",
        "https://192.168.1.256/home.git",
        "https://192.168.1.05/home.git",
        "https://1.2.3.4.5/home.git",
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
      {"https://192.168.1.5:3000/alice/home", "192.168.1.5:3000"},
      {"https://git.4nas/alice/home", "git.4nas"},
      {"https://4nas:65535/alice/home", "4nas:65535"},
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
    for (const auto& value : {nlohmann::json(), nlohmann::json(1), nlohmann::json("AAAA")}) {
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
