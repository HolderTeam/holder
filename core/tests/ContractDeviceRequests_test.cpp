// Device requests as text and issues, the rules for approving them, and deploy key titles.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;
using Status = contract::DeviceRequestReadingStatus;
using Decision = contract::DeviceRequestVerdictDecision;

// Throwaway keys generated with ssh-keygen; only their public halves are kept.
const std::string kKey =
    "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBMkYwobZ"
    "qdUxOIO0z9K8KpTl0cpByJvvqlcQB2+c6xGpuPeZNk3h/8VpEhEv1XxnR8qU1v++l7tC3tJZ+ugmWB4=";
const std::string kOtherKey =
    "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBH1mfHQK"
    "YgBuA4XsLcV9wW9KMlzk0W9tvsSZ+IqL2P3An2tmBPiTA5+XZjGJl2gYBv8GRNmR3l+r9QZXo0LV4e4=";
const std::string kEd25519 =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHUP0KvOAQRRega6Ml0FUjrLaK2m3A4BQMR0GIwZUvNj";
const std::string kNistp521 =
    "ecdsa-sha2-nistp521 AAAAE2VjZHNhLXNoYTItbmlzdHA1MjEAAAAIbmlzdHA1MjEAAACFBAC8rV6M"
    "XxQUwS3tJIFZIZw8Lj2y2tluDMNXD1N/Z3agRfP/BB+uCd+IOcpzxq/luoTZ59tOXdqlyKfO3PH8RCfJ"
    "pQHgNtsJmGubxbAEK6OzQpZewD7Fnf/FeIm02Lo3MAVF2BNfWR3euq3suppQELBgD1EQrRRHSWjXjuWv"
    "emY9bpJAXg==";
const std::string kRsa =
    "ssh-rsa AAAAB3NzaC1yc2EAAAADAQABAAABAQDQNQX20NAY25zne2cLpa4WxwmSClC8qyBvpWRmnIc+"
    "lvraHtBoB9kiS5Yi2shyG4qUBevR80w3aAsg0y5Hu7h1kgVIhdM1H9i/oPDzMVSx2hgdFaLDBlmfKSwf"
    "qw2PLQRNsXMXgy55CQm/Z2PdiuuzPy0PkXeo2nreUU8uL3ttWwC2jQsjTR3IBSyyINyoqbjW2keijME6"
    "HnKxjyvP/8SGbTPJzqC1+56+rle9nur3I/fd4yws4Cna92AM/S1gWWG23wedasVE4YKZTdPm0FWbvKhC"
    "aNyRZ3IU9CdhYG3x4h5mQdvu/iRAOnbMlUHPqrTA58y+4xKWnH9evrCMj9+L";

contract::DeviceRequestReading read(const std::string& text) {
  return contract::read_device_request_text({text});
}

std::string text_of(const contract::DeviceRequest& request) {
  return contract::write_device_request_issue(request).text;
}

// [text] with each line passed through [change] and the lines joined with [separator].
template <class Change>
std::string each_line(const std::string& text, const std::string& separator, Change change) {
  std::string out;
  std::size_t at = 0;
  while (true) {
    const auto end = text.find('\n', at);
    out += change(text.substr(at, end == std::string::npos ? end : end - at));
    if (end == std::string::npos) return out;
    out += separator;
    at = end + 1;
  }
}

std::string quoted(const std::string& text, const std::string& separator = "\n") {
  return each_line(text, separator, [](const std::string& line) {
    return "> " + line;
  });
}

std::string wrapped(const std::string& text, std::size_t width) {
  return each_line(text, "\n", [&](const std::string& line) {
    std::string out;
    for (std::size_t at = 0; at < line.size(); at += width)
      out += (at ? "\n" : "") + line.substr(at, width);
    return out;
  });
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
  const auto at = text.find(from);
  REQUIRE(at != std::string::npos);
  return text.replace(at, from.size(), to);
}

void check_reads_as(const std::string& text, const contract::DeviceRequest& expected) {
  CAPTURE(text);
  const auto reading = read(text);
  CHECK(reading.status == Status::Found);
  REQUIRE(reading.request.has_value());
  CHECK(reading.request->public_key == expected.public_key);
  CHECK(reading.request->device_name == expected.device_name);
  CHECK(reading.request->repository == expected.repository);
}

const contract::DeviceRequest kRequest{kKey, "Pixel 6", "owner/holder-notes"};

contract::DeviceRequestCheck good_check() {
  contract::DeviceRequestCheck check;
  check.repository = "owner/holder-notes";
  check.shown_author_id = 42;
  check.shown_request = kRequest;
  const auto issue = contract::write_device_request_issue(kRequest);
  check.issue = {42, true, {"bug", issue.label}, issue.body};
  check.automatic = true;
  check.edited = false;
  check.permission = "write";
  return check;
}

template <class Change> Decision decision_when(Change change) {
  auto check = good_check();
  change(check);
  return contract::check_device_request(check).decision;
}

} // namespace

TEST_CASE(
    "A device request reads back as written, quoted, wrapped or repeated",
    "[device-requests]"
) {
  const auto issue = contract::write_device_request_issue(kRequest);
  // The wire format Android reads and writes too: changing it breaks requests between them.
  CHECK(
      issue.text ==
      "Holder device key request\nRepository: owner/holder-notes\nDevice: Pixel 6\nKey: " + kKey +
          "\nAdd this key to the repository as a deploy key with write access."
  );
  CHECK(issue.title == "Device access request: Pixel 6");
  CHECK(issue.label == "holder:device-request");
  CHECK(issue.body.starts_with(issue.text + "\nRequest ID: "));
  CHECK(issue.body != contract::write_device_request_issue(kRequest).body);
  CHECK(
      contract::write_device_request_issue({kKey, {}, {}}).title ==
      "Device access request: a device"
  );

  check_reads_as(issue.text, kRequest);
  check_reads_as(issue.body, kRequest);
  check_reads_as(issue.text + "\n\n" + quoted(issue.text), kRequest);
  check_reads_as(
      "> Holder device key request\n> Repository: owner/holder-notes\n>   Device: Pixel 6  \n> Key: " +
          replaced(kKey, " ", "   ") + "\n> Add this key...",
      kRequest
  );
  // A mail client wrapping at 76 characters, then the same message quoted in a reply. The line
  // after the key starts with Base64 characters ("Add"), which must not be taken.
  check_reads_as(wrapped(issue.text, 76), kRequest);
  check_reads_as(quoted(wrapped(issue.text, 76), "\r\n"), kRequest);
  check_reads_as(wrapped(kRsa, 70), {kRsa, {}, {}});
  // Wrapped at spaces instead, which only a key's type has after it.
  const auto at_space = replaced(issue.text, "nistp256 ", "nistp256\n");
  check_reads_as(at_space, kRequest);
  check_reads_as(quoted(at_space, "\r\n"), kRequest);
  check_reads_as(quoted(quoted(at_space)), kRequest);
  const auto long_name = replaced(at_space, "Repository: ", "Repository:\n");
  check_reads_as(long_name, kRequest);
  check_reads_as(quoted(long_name, "\r\n"), kRequest);
}

TEST_CASE("A bare key of each type is a request, without its comment", "[device-requests]") {
  for (const auto& key : {kKey, kEd25519, kNistp521, kRsa})
    check_reads_as(key + " user@laptop\n", {key, {}, {}});
  check_reads_as("Use ssh-ed25519 keys, please:\n" + kEd25519, {kEd25519, {}, {}});
  // An empty field gives nothing, and does not take the next line's.
  check_reads_as("Device:\nRepository: \n" + kEd25519, {kEd25519, {}, {}});
  check_reads_as("Device\n" + kEd25519, {kEd25519, {}, {}});
}

TEST_CASE("Text without one complete key is not a request", "[device-requests]") {
  CHECK(read("").status == Status::NoKey);
  CHECK(read("Holder device key request\nDevice: Pixel 6\n").status == Status::NoKey);
  CHECK(read("ssh-dss AAAAB3NzaC1kc3MAAACBAP").status == Status::NoKey);
  CHECK(read(kKey.substr(0, kKey.size() - 8)).status == Status::NoKey);
  CHECK(read(kKey.substr(0, 80) + "\n\nmore").status == Status::NoKey);
  // The type in front must match the one inside the key.
  CHECK(read(replaced(kKey, "nistp256 ", "nistp384 ")).status == Status::NoKey);
  // More lines than any key is wrapped onto.
  CHECK(read(wrapped(kRsa, 20)).status == Status::NoKey);
}

TEST_CASE("Requests whose details could be another's are refused", "[device-requests]") {
  const auto a = text_of({kKey, "Phone A", "owner/a"});
  const auto b = text_of({kOtherKey, "Phone B", "owner/b"});
  CHECK(read(a + "\n\n" + quoted(b)).status == Status::Ambiguous);
  CHECK(read(kKey + "\n" + kOtherKey).status == Status::Ambiguous);
  // The same key with conflicting details is just as unclear.
  CHECK(read(a + "\n" + text_of({kKey, "Phone B", "owner/a"})).status == Status::Ambiguous);
  CHECK(read(a + "\n" + text_of({kKey, "Phone A", "owner/b"})).status == Status::Ambiguous);
  // A cut-off request's details must not be taken for the bare key's.
  const auto cut_off = replaced(b, kOtherKey, kOtherKey.substr(0, kOtherKey.size() - 20));
  const auto reading = read(kEd25519 + "\n" + quoted(cut_off));
  CHECK(reading.status == Status::Incomplete);
  CHECK_FALSE(reading.request.has_value());
  // Nor a whole one's, when its key was wrapped after its type.
  CHECK(
      read(kEd25519 + "\n" + quoted(replaced(b, "nistp256 ", "nistp256\n"))).status ==
      Status::Ambiguous
  );
}

TEST_CASE("A request with details no Holder writes is refused", "[device-requests]") {
  CHECK(read("Repository: not a repository\n" + kKey).status == Status::InvalidDetails);
  for (const auto* repository : {"owner/..", "../user", "./user", "owner/."}) {
    CAPTURE(repository);
    CHECK(
        read("Repository: " + std::string(repository) + "\n" + kKey).status ==
        Status::InvalidDetails
    );
  }
  // Other hosts' owners can have dots.
  check_reads_as("Repository: a.team/notes.app\n" + kKey, {kKey, {}, "a.team/notes.app"});
  CHECK(read("Device: " + std::string(200, 'x') + "\n" + kKey).status == Status::InvalidDetails);
  CHECK_THROWS_AS(
      contract::write_device_request_issue({"not a key", {}, {}}),
      contract::InvalidArgument
  );
  CHECK_THROWS_AS(
      contract::write_device_request_issue({kKey, {}, "notes"}),
      contract::InvalidArgument
  );
}

TEST_CASE(
    "A device is added only when everything about its request is confirmed",
    "[device-requests]"
) {
  using Check = contract::DeviceRequestCheck;
  CHECK(decision_when([](Check&) {
        }) == Decision::Approve);
  CHECK(decision_when([](Check& c) {
          c.permission = "admin";
        }) == Decision::Approve);
  CHECK(decision_when([](Check& c) {
          c.repository = "Owner/Holder-Notes";
        }) == Decision::Approve);
  CHECK(decision_when([](Check& c) {
          c.shown_request.repository.reset();
          c.issue.body = text_of(c.shown_request);
        }) == Decision::Approve);

  SECTION("for this repository, with a complete key") {
    CHECK(decision_when([](Check& c) {
            c.repository = "owner/other";
          }) == Decision::Unreadable);
    CHECK(decision_when([](Check& c) {
            c.shown_request.public_key = "key";
          }) == Decision::Unreadable);
    CHECK_THROWS_AS(
        decision_when([](Check& c) {
          c.repository = "owner";
        }),
        contract::InvalidArgument
    );
  }
  SECTION("still the request the owner was shown") {
    CHECK(decision_when([](Check& c) {
            c.issue.open = false;
          }) == Decision::Changed);
    CHECK(decision_when([](Check& c) {
            c.issue.labels = {"bug"};
          }) == Decision::Changed);
    CHECK(decision_when([](Check& c) {
            c.issue.author_id = 7;
          }) == Decision::Changed);
    CHECK(decision_when([](Check& c) {
            c.issue.body = "Never mind";
          }) == Decision::Changed);
    const auto now_asks = [](contract::DeviceRequest request) {
      return decision_when([&](Check& c) {
        c.issue.body = text_of(request);
      });
    };
    CHECK(now_asks({kOtherKey, "Pixel 6", "owner/holder-notes"}) == Decision::Changed);
    CHECK(now_asks({kKey, "Pixel 7", "owner/holder-notes"}) == Decision::Changed);
    CHECK(now_asks({kKey, "Pixel 6", {}}) == Decision::Changed);
  }
  SECTION("never edited, unless the owner looked") {
    CHECK(decision_when([](Check& c) {
            c.edited = true;
          }) == Decision::Edited);
    CHECK(decision_when([](Check& c) {
            c.edited.reset();
          }) == Decision::Unconfirmed);
    for (const std::optional<bool> edited : {std::optional<bool>{}, std::optional<bool>{true}})
      CHECK(decision_when([&](Check& c) {
              c.automatic = false;
              c.edited = edited;
            }) == Decision::Approve);
  }
  SECTION("from someone who can push now") {
    CHECK(decision_when([](Check& c) {
            c.permission = "read";
          }) == Decision::NotAllowed);
    CHECK(decision_when([](Check& c) {
            c.permission.reset();
          }) == Decision::Unconfirmed);
    CHECK(decision_when([](Check& c) {
            c.automatic = false;
            c.permission.reset();
          }) == Decision::Unconfirmed);
  }
}

TEST_CASE("Only admin and write permissions can push", "[device-requests]") {
  CHECK(contract::read_push_permission("admin").can_push);
  CHECK(contract::read_push_permission("write").can_push);
  CHECK_FALSE(contract::read_push_permission("read").can_push);
  CHECK_FALSE(contract::read_push_permission("none").can_push);
  CHECK_FALSE(contract::read_push_permission("").can_push);
}

TEST_CASE("A deploy key's title says whose device it is", "[device-requests]") {
  const auto title = [](std::optional<std::string> name,
                        std::optional<contract::GitHostAccount> by) {
    return contract::describe_device_key({{kKey, std::move(name), {}}, "alice/notes", std::move(by)}
    )
        .title;
  };
  const auto owner = [](const std::string& key_title) {
    const auto owners = contract::read_device_key_owners({{{10, key_title}}});
    REQUIRE(owners.size() == 1);
    CHECK(owners[0].deploy_key_id == 10);
    return owners[0];
  };
  const contract::GitHostAccount bob{2, "bob"};

  CHECK(title("Pixel 6", {}) == "Holder — notes — Pixel 6");
  CHECK(title({}, {}) == "Holder — notes");
  CHECK(title("Bob's phone", bob) == "Holder — notes — Bob's phone (bob, #2)");
  // Characters, not bytes, so none is cut in half.
  std::string name, first_sixty;
  for (int i = 0; i < 20; ++i)
    name += "abcé";
  for (int i = 0; i < 15; ++i)
    first_sixty += "abcé";
  CHECK(title(name, {}) == "Holder — notes — " + first_sixty);

  const auto phone = owner(title("Bob's phone", bob));
  CHECK(phone.account_id == 2);
  CHECK(phone.login == "bob");
  CHECK(phone.device_name == "Bob's phone");
  CHECK(owner(title("Work — phone", bob)).device_name == "Work — phone");
  CHECK_FALSE(owner(title({}, bob)).device_name.has_value());
  CHECK(owner(title({}, bob)).account_id == 2);
  CHECK_FALSE(owner(title("#", bob)).device_name.has_value());
  CHECK(owner(title("Phone", contract::GitHostAccount{3, "carol_corp"})).login == "carol_corp");

  // A requester can't name another account in their device's name.
  CHECK(owner(title("x (eve, #9)", bob)).account_id == 2);
  CHECK_FALSE(owner(title("x (eve, #9)", {})).account_id.has_value());

  for (const auto* other :
       {"My laptop",
        "Laptop (bob, #2)",
        "Holder — notes — Phone",
        "Holder — notes (bob, #2) x",
        "Holder — (bob, #2)",
        "Holder —  — Phone (bob, #2)",
        "Holder — notes (bob)",
        "Holder — notes (bob, #)",
        "Holder — notes (bob, #2x)",
        "Holder — notes (b b, #2)",
        "Holder — notes (, #2)",
        "Holder — notes (bob, #0)",
        "Holder — notes (bob, #99999999999999999999)"}) {
    CAPTURE(other);
    const auto none = owner(other);
    CHECK_FALSE(none.account_id.has_value());
    CHECK_FALSE(none.login.has_value());
    CHECK_FALSE(none.device_name.has_value());
  }

  // One odd title doesn't stop the others being read.
  const auto mixed = contract::read_device_key_owners(
      {{{10, "Holder — (owner, #10)"}, {11, title("Phone", bob)}}}
  );
  REQUIRE(mixed.size() == 2);
  CHECK_FALSE(mixed[0].account_id.has_value());
  CHECK(mixed[1].account_id == 2);

  CHECK_THROWS_AS(title("Phone", contract::GitHostAccount{0, "bob"}), contract::InvalidArgument);
  CHECK_THROWS_AS(title("Phone", contract::GitHostAccount{2, "b, #1)"}), contract::InvalidArgument);
  CHECK_THROWS_AS(title("Phone", contract::GitHostAccount{2, ""}), contract::InvalidArgument);
}

TEST_CASE("A key's fingerprint matches ssh-keygen's", "[device-requests]") {
  const std::string key =
      "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";
  CHECK(
      contract::describe_device_key({{key + " comment", {}, {}}, "alice/notes", {}}
      ).key_fingerprint == "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8"
  );
}

TEST_CASE("Leftover keys are those of accounts that are no longer members", "[device-requests]") {
  const auto left = contract::find_leftover_device_keys({
      {{10, "Holder — notes — Bob's phone (bob, #2)"},
       {12, "Holder — notes — Carol's phone (carol, #3)"},
       {13, "Holder — notes — Laptop (Owner, #1)"},
       {14, "My laptop"}},
      // Bob's login changed; his ID didn't. Carol's name now belongs to someone else.
      {{1, "Owner"}, {2, "bob-renamed"}, {8, "carol"}},
  });
  REQUIRE(left.size() == 1);
  CHECK(left[0].deploy_key_id == 12);
  CHECK(left[0].account_id == 3);
  CHECK(left[0].login == "carol");
}
