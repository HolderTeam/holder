// Holder Messages: the envelope, device requests, and recovery keys carried in one.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "message/HolderMessage.h"

#include <nlohmann/json.hpp>
#include <sodium.h>

#include <initializer_list>
#include <string>

namespace {

namespace contract = holder::contract;

struct Host {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder_context context{db, fts, nullptr};
};

// An ed25519 public key as ssh-keygen writes it.
const std::string kKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";

// A public key line of [type] whose blob holds [fields] after the type's name, each
// length-prefixed.
std::string key_of(
    const std::string& type,
    std::initializer_list<std::string> fields,
    std::string tail = ""
) {
  std::string blob;
  const auto add = [&](const std::string& field) {
    const auto size = static_cast<std::uint32_t>(field.size());
    for (int shift = 24; shift >= 0; shift -= 8)
      blob.push_back(static_cast<char>((size >> shift) & 0xff));
    blob += field;
  };
  add(type);
  for (const auto& field : fields)
    add(field);
  blob += tail;
  REQUIRE(sodium_init() >= 0);
  std::string out(sodium_base64_encoded_len(blob.size(), sodium_base64_VARIANT_ORIGINAL), '\0');
  sodium_bin2base64(
      out.data(),
      out.size(),
      reinterpret_cast<const unsigned char*>(blob.data()),
      blob.size(),
      sodium_base64_VARIANT_ORIGINAL
  );
  out.resize(out.find('\0'));
  return type + " " + out;
}

std::string point(std::size_t size) {
  std::string p(size, '\x07');
  p[0] = '\x04';
  return p;
}

std::string read_error(Host& host, const std::string& message) {
  try {
    contract::read_holder_message(host.context, {message});
  } catch (const contract::InvalidArgument& error) {
    return error.what();
  }
  return "";
}

} // namespace

TEST_CASE("A device request goes out as a message and is read back as one", "[messages]") {
  Host host;
  const auto file = contract::write_device_request_message(
      host.context,
      {{kKey + " bob@laptop", "Pixel 6", "alice/notes"}, "project-1", "Notes"}
  );
  CHECK(file.file_name == "Notes-Pixel-6-key-request.holder");
  CHECK_FALSE(file.id.empty());

  const auto summary = contract::read_holder_message(host.context, {file.message});
  CHECK(summary.id == file.id);
  CHECK(summary.type == contract::HolderMessageSummaryType::DeviceRequest);
  CHECK(summary.project_id == "project-1");
  CHECK(summary.project_name == "Notes");
  CHECK(summary.from_device == "Pixel 6");
  CHECK(summary.created_at > 0);
  REQUIRE(summary.device_request.has_value());
  // The key's comment, which can name a user or host, stays behind.
  CHECK(summary.device_request->public_key == kKey);
  CHECK(summary.device_request->device_name == "Pixel 6");
  CHECK(summary.device_request->repository == "alice/notes");
}

TEST_CASE("A device request needs a complete key and an owner/repo", "[messages]") {
  Host host;
  const auto write = [&](contract::DeviceRequest request) {
    contract::write_device_request_message(host.context, {std::move(request), {}, {}});
  };
  CHECK_THROWS_AS(write({"not a key", {}, {}}), contract::InvalidArgument);
  CHECK_THROWS_AS(write({kKey.substr(0, kKey.size() - 8), {}, {}}), contract::InvalidArgument);
  // The base64 of one key type under another's name.
  CHECK_THROWS_AS(write({"ssh-rsa " + kKey.substr(12), {}, {}}), contract::InvalidArgument);
  CHECK_THROWS_AS(write({kKey, {}, "notes"}), contract::InvalidArgument);
  CHECK_THROWS_AS(write({kKey, {}, "alice/notes/extra"}), contract::InvalidArgument);
  CHECK_THROWS_AS(write({kKey, std::string(200, 'x'), {}}), contract::InvalidArgument);
}

TEST_CASE("Reading a message refuses what this Holder can't read, and says why", "[messages]") {
  Host host;
  const auto good = nlohmann::json::parse(
      contract::write_device_request_message(host.context, {{kKey, {}, {}}, {}, {}}).message
  );
  const auto with = [&](const char* key, nlohmann::json value) {
    auto changed = good;
    changed[key] = std::move(value);
    return changed.dump();
  };
  CHECK_THAT(
      read_error(host, "{\"cipher\": {}}"),
      Catch::Matchers::ContainsSubstring("isn't a Holder Message")
  );
  CHECK_THAT(
      read_error(host, "not json"),
      Catch::Matchers::ContainsSubstring("isn't a Holder Message")
  );
  CHECK_THAT(
      read_error(host, with("version", 2)),
      Catch::Matchers::ContainsSubstring("newer Holder")
  );
  CHECK_THAT(
      read_error(host, with("type", "card.share")),
      Catch::Matchers::ContainsSubstring("doesn't know")
  );
  CHECK_THAT(
      read_error(host, with("payload", "text")),
      Catch::Matchers::ContainsSubstring("no contents")
  );
  CHECK_THAT(read_error(host, with("id", "")), Catch::Matchers::ContainsSubstring("no id"));
  CHECK_THAT(
      read_error(host, with("payload", {{"public_key", "ssh-ed25519 AAAA"}})),
      Catch::Matchers::ContainsSubstring("key")
  );
  CHECK_THAT(
      read_error(host, std::string(holder::message::kMaxMessageBytes + 1, ' ')),
      Catch::Matchers::ContainsSubstring("too big")
  );
  // A newer Holder's extra fields are passed over.
  CHECK(read_error(host, with("note", "from the future")).empty());
}

TEST_CASE("A sender's names are shown tidied", "[messages]") {
  Host host;
  auto body = nlohmann::json::parse(
      contract::write_device_request_message(host.context, {{kKey, {}, {}}, {}, {}}).message
  );
  body["from"] = {{"device", "  Bob's\nphone\x07  "}};
  body["project"] = {{"name", "  Notes  "}};
  const auto summary = contract::read_holder_message(host.context, {body.dump()});
  CHECK(summary.from_device == "Bob'sphone");
  CHECK(summary.project_name == "Notes");
}

TEST_CASE("A recovery key is read as one without opening it", "[messages]") {
  Host host;
  holder::message::Envelope envelope;
  envelope.type = holder::message::kRecoveryKey;
  envelope.project_id = "project-1";
  envelope.project_name = "Notes";
  envelope.payload = {{"cipher", {{"name", "sealed"}}}};
  const auto summary =
      contract::read_holder_message(host.context, {holder::message::write(envelope)});
  CHECK(summary.type == contract::HolderMessageSummaryType::RecoveryKey);
  CHECK(summary.project_name == "Notes");
  CHECK_FALSE(summary.device_request.has_value());
}

TEST_CASE("Importing a recovery key refuses another kind of message", "[messages][recovery]") {
  Host host;
  const auto request =
      contract::write_device_request_message(host.context, {{kKey, {}, {}}, {}, {}}).message;
  CHECK_THROWS_AS(
      contract::import_recovery_token_global(host.context, {"1234", request}),
      contract::RecoveryTokenInvalid
  );
  CHECK_THROWS_AS(
      contract::import_recovery_token_global(host.context, {"1234", "{\"cipher\": {}}"}),
      contract::RecoveryTokenInvalid
  );
}

TEST_CASE("A device request's key must be complete for its type", "[messages]") {
  Host host;
  const auto accepts = [&](const std::string& key) {
    return contract::write_device_request_message(
               host.context,
               {{key, {}, {}}, {}, {}}
           ).message.find(key) != std::string::npos;
  };
  const auto refuses = [&](const std::string& key) {
    try {
      contract::write_device_request_message(host.context, {{key, {}, {}}, {}, {}});
    } catch (const contract::InvalidArgument&) {
      return true;
    }
    return false;
  };
  const std::string ed(32, '\x01');
  CHECK(accepts(key_of("ssh-ed25519", {ed})));
  CHECK(refuses(key_of("ssh-ed25519", {ed}, "extra")));
  CHECK(accepts(key_of("ssh-rsa", {"\x01\x00\x01", std::string(256, '\x05')})));
  CHECK(refuses(key_of("ssh-rsa", {})));
  CHECK(refuses(key_of("ssh-rsa", {"\x01\x00\x01"})));
  CHECK(refuses(key_of("ssh-rsa", {"", std::string(256, '\x05')})));
  CHECK(accepts(key_of("ecdsa-sha2-nistp256", {"nistp256", point(65)})));
  CHECK(accepts(key_of("ecdsa-sha2-nistp384", {"nistp384", point(97)})));
  CHECK(accepts(key_of("ecdsa-sha2-nistp521", {"nistp521", point(133)})));
  CHECK(refuses(key_of("ecdsa-sha2-nistp256", {"nistp384", point(65)})));
  CHECK(refuses(key_of("ecdsa-sha2-nistp256", {"nistp256", point(64)})));
  CHECK(refuses(key_of("ecdsa-sha2-nistp256", {"nistp256"})));
  CHECK(accepts(key_of("sk-ssh-ed25519@openssh.com", {ed, "ssh:"})));
  CHECK(refuses(key_of("sk-ssh-ed25519@openssh.com", {ed})));
  CHECK(accepts(key_of("sk-ecdsa-sha2-nistp256@openssh.com", {"nistp256", point(65), "ssh:"})));
  CHECK(refuses(key_of("sk-ecdsa-sha2-nistp256@openssh.com", {"nistp256", point(65)})));
  CHECK(refuses(key_of("ssh-rsa", {"\x01\x00\x01", std::string(64, '\x05')})));
}

TEST_CASE("A message whose format isn't text isn't a Holder Message", "[messages]") {
  Host host;
  CHECK_THAT(
      read_error(host, R"({"format": 1, "version": 1})"),
      Catch::Matchers::ContainsSubstring("isn't a Holder Message")
  );
}
