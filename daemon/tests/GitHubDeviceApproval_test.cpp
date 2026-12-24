#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "github/DeviceApproval.h"
#include "github_test_helpers.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <stdexcept>

namespace contract = holder::contract;
namespace github = holder::github;
using Decision = contract::DeviceRequestVerdictDecision;
using github::ApprovalStatus;
using holder::test::FakeGitHub;
using nlohmann::json;

namespace {

const std::string kKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";
const contract::DeviceRequest kRequest{kKey, "Pixel 6", "alice/notes"};
const github::ShownRequest kShown{"alice/notes", 3, 2, kRequest};
const std::string kInUse = R"({"errors":[{"message":"key is already in use"}]})";

// Bob's request on Alice's repository, approved by Alice.
struct Fixture {
  FakeGitHub fake;
  std::optional<contract::ProjectDevice> recorded;
  std::optional<long long> replaced;
  bool record_fails = false;
  std::string name_now = "alice/notes";

  void issue(
      const std::string& state = "open",
      bool pull_request = false,
      const contract::DeviceRequest& request = kRequest
  ) {
    json issue{
        {"number", 3},
        {"user", {{"id", 2}, {"login", "bob"}}},
        {"state", state},
        {"labels", {{{"name", "holder:device-request"}}}},
        {"body", contract::write_device_request_issue(request).body},
    };
    if (pull_request) issue["pull_request"] = json::object();
    fake.answer(200, issue.dump());
  }
  void requester(const std::string& permission = "write") {
    fake.answer(200, R"({"id":2,"login":"bob"})");
    fake.answer(200, json{{"permission", permission}}.dump());
  }
  void owner() { fake.answer(200, R"({"id":1,"login":"alice"})"); }
  void key_added() { fake.answer(201, json{{"id", 10}, {"title", "t"}, {"key", kKey}}.dump()); }
  void key_there(const std::string& title, bool read_only = false) {
    fake.answer(422, kInUse);
    fake.answer(
        200,
        json::array({{{"id", 10}, {"title", title}, {"key", kKey}, {"read_only", read_only}}}
        ).dump()
    );
  }
  void closed() {
    fake.answer(200, "{}");
    fake.answer(201, "{}");
  }
  github::Approval approve(bool automatic = false, const github::ShownRequest& shown = kShown) {
    // The first thing asked is what the repository is called now.
    fake.answers.push_front({200, json{{"full_name", name_now}}.dump(), {}, false});
    auto client = fake.client();
    return github::approve_device(client, shown, automatic, [&](const auto& device, auto old_key) {
      if (record_fails) throw std::runtime_error("disk full");
      recorded = device;
      replaced = old_key;
    });
  }
  bool changed_anything() const {
    for (const auto& request : fake.requests)
      if (request.method != "GET" && request.target != "/graphql") return true;
    return false;
  }
};

} // namespace

TEST_CASE("Approving a device adds its key, records it and closes the request", "[github]") {
  Fixture f;
  f.issue();
  f.requester();
  f.owner();
  f.key_added();
  f.closed();
  const auto approval = f.approve();
  CHECK(approval.status == ApprovalStatus::Added);
  CHECK(approval.decision == Decision::Approve);
  CHECK(approval.login == "bob");
  CHECK(f.fake.answers.empty());

  const auto key = json::parse(f.fake.requests[5].body);
  CHECK(key["title"] == "Holder — notes — Pixel 6 (bob, #2)");
  CHECK(key["key"] == kKey);
  REQUIRE(f.recorded.has_value());
  CHECK(f.recorded->deploy_key_id == 10);
  CHECK(f.recorded->key_fingerprint == "SHA256:eUXGGm1YGsMAS7vkcx6JOJdOGHPem5gQp4taiCfCLB8");
  CHECK(f.recorded->repository == "alice/notes");
  CHECK(f.recorded->device_name == "Pixel 6");
  CHECK(f.recorded->host_user_id == 2);
  CHECK(f.recorded->host_login == "bob");
  CHECK(f.recorded->request_number == 3);
  CHECK(f.recorded->added_by == "alice");
  CHECK(f.recorded->added_at > 0);
  CHECK(
      json::parse(f.fake.requests[7].body)["body"] == "Added this device for bob. It can sync now."
  );
}

TEST_CASE("A device that may not be added changes nothing on GitHub", "[github]") {
  Fixture f;
  auto expected = Decision::Changed;
  bool automatic = false;
  SECTION("closed since it was shown") {
    f.issue("closed");
    f.requester();
  }
  SECTION("a pull request") {
    f.issue("open", true);
    f.requester();
  }
  SECTION("the requester can't push") {
    f.issue();
    f.requester("read");
    expected = Decision::NotAllowed;
  }
  SECTION("the requester's account is gone") {
    f.issue();
    f.fake.answer(404);
    expected = Decision::NotAllowed;
  }
  SECTION("the requester is an app, whose login can't be a person's") {
    f.issue();
    f.fake.answer(200, R"({"id":2,"login":"some-app[bot]"})");
    expected = Decision::NotAllowed;
  }
  SECTION("edited, and nobody looking") {
    automatic = true;
    f.issue();
    f.fake.answer(200, R"({"data":{"repository":{"issue":{"lastEditedAt":"2026-12-06"}}}})");
    f.requester();
    expected = Decision::Edited;
  }
  SECTION("GitHub doesn't say whether it was edited") {
    automatic = true;
    f.issue();
    f.fake.answer(200, "{}");
    f.requester();
    expected = Decision::Unconfirmed;
  }
  const auto approval = f.approve(automatic);
  CHECK(approval.status == ApprovalStatus::NotAdded);
  CHECK(approval.decision == expected);
  CHECK_FALSE(f.changed_anything());
  CHECK_FALSE(f.recorded.has_value());
}

TEST_CASE("A check that fails stops the approval before anything changes", "[github]") {
  Fixture f;
  f.issue();
  f.fake.answer(200, R"({"id":2,"login":"bob"})");
  f.fake.answer(500);
  CHECK_THROWS_AS(f.approve(), github::GitHubError);
  CHECK_FALSE(f.changed_anything());
}

TEST_CASE("An approval interrupted part-way is finished by approving again", "[github]") {
  Fixture f;
  f.issue();
  f.requester();
  f.owner();
  f.key_added();
  SECTION("before it was recorded") {
    f.record_fails = true;
    const auto approval = f.approve();
    CHECK(approval.status == ApprovalStatus::AddedNotRecorded);
    CHECK(approval.error == "disk full");
    // The request stays open for the next attempt.
    CHECK(f.fake.requests.back().target == "/repos/alice/notes/keys");
  }
  SECTION("before the request was closed") {
    f.fake.answer(500);
    const auto approval = f.approve();
    CHECK(approval.status == ApprovalStatus::AddedNotClosed);
    CHECK(approval.not_closed->status == 500);
    // Nothing was said yet, so finishing it later says it once.
    CHECK(f.fake.requests.back().method == "PATCH");
    CHECK(f.recorded.has_value());
  }
  f.record_fails = false;
  f.issue();
  f.requester();
  f.owner();
  f.key_there("Holder — notes — Pixel 6 (bob, #2)");
  f.closed();
  CHECK(f.approve().status == ApprovalStatus::Added);
  REQUIRE(f.recorded.has_value());
  CHECK(f.recorded->deploy_key_id == 10);
}

TEST_CASE("A key already on the repository must give this device its access", "[github]") {
  Fixture f;
  f.issue();
  f.requester();
  f.owner();
  auto expected = ApprovalStatus::KeyConflict;
  SECTION("not another account's") { f.key_there("Holder — notes — Phone (carol, #3)"); }
  SECTION("not read-only") { f.key_there("Holder — notes — Pixel 6 (bob, #2)", true); }
  SECTION("one added by hand is added again, under the account's name") {
    f.key_there("Bob's phone");
    f.fake.answer(204);
    f.fake.answer(201, json{{"id", 11}, {"title", "t"}, {"key", kKey}}.dump());
    f.closed();
    expected = ApprovalStatus::Added;
  }
  CHECK(f.approve().status == expected);
  CHECK(f.recorded.has_value() == (expected == ApprovalStatus::Added));
  if (expected != ApprovalStatus::Added) return;
  CHECK(f.fake.requests[7].method == "DELETE");
  CHECK(f.fake.requests[7].target == "/repos/alice/notes/keys/10");
  CHECK(json::parse(f.fake.requests[8].body)["title"] == "Holder — notes — Pixel 6 (bob, #2)");
  CHECK(f.recorded->deploy_key_id == 11);
  CHECK(f.replaced == 10);
}

TEST_CASE("An automatic approval leaves a key added by hand to the owner", "[github]") {
  // Anyone who can push could ask with it, and removing them would then remove someone's device.
  Fixture f;
  f.issue();
  f.fake.answer(200, R"({"data":{"repository":{"issue":{"lastEditedAt":null}}}})");
  f.requester();
  f.owner();
  f.key_there("Build server");
  CHECK(f.approve(true).status == ApprovalStatus::KeyConflict);
  CHECK_FALSE(f.recorded.has_value());
  CHECK(f.fake.requests.back().method == "GET"); // the keys: nothing was deleted
  CHECK(f.fake.answers.empty());
}

TEST_CASE("A request can name the repository from before or after a rename", "[github]") {
  Fixture f;
  f.name_now = "alice/journal";
  auto shown = kShown;
  const bool automatic = GENERATE(false, true);
  auto expected = ApprovalStatus::Added;
  SECTION("after") { shown.request.repository = "alice/journal"; }
  SECTION("before") {}
  SECTION("but not another") {
    shown.request.repository = "alice/other";
    expected = ApprovalStatus::NotAdded;
  }
  f.issue("open", false, shown.request);
  if (shown.request.repository != "alice/journal") {
    // What the request's name leads to, then this one's.
    f.fake.answer(
        200,
        json{{"full_name", expected == ApprovalStatus::Added ? "alice/journal" : "alice/other"}
        }.dump()
    );
    f.fake.answer(200, R"({"full_name":"alice/journal"})");
  }
  if (automatic) f.fake.answer(200, R"({"data":{"repository":{"issue":{"lastEditedAt":null}}}})");
  f.requester();
  if (expected == ApprovalStatus::Added) {
    f.owner();
    f.key_added();
    f.closed();
  }
  const auto approval = f.approve(automatic, shown);
  CHECK(approval.status == expected);
  CHECK(f.fake.answers.empty());
  if (expected != ApprovalStatus::Added) {
    CHECK(approval.decision == Decision::Unreadable);
    return;
  }
  CHECK(f.recorded->repository == "alice/journal");
  CHECK(f.fake.requests.back().target == "/repos/alice/journal/issues/3/comments");
  for (const auto& request : f.fake.requests)
    if (request.target == "/graphql")
      CHECK(json::parse(request.body)["variables"]["repo"] == "journal");
}

TEST_CASE("Declining closes a request only while its device has no access", "[github]") {
  Fixture f;
  auto client = f.fake.client();
  std::optional<contract::DeviceRequest> shown = kRequest;
  const auto decline = [&] {
    return github::decline_device(client, "alice/notes", 3, shown);
  };
  SECTION("not added") {
    f.issue();
    f.fake.answer(200, R"([{"id":9,"title":"Laptop","key":"ssh-ed25519 AAAA"}])");
    f.closed();
    CHECK(decline() == github::DeclineOutcome::Declined);
    CHECK(json::parse(f.fake.requests[2].body)["state_reason"] == "not_planned");
    CHECK(json::parse(f.fake.requests[3].body)["body"] == "Not added.");
    return;
  }
  SECTION("dealt with on another device") {
    f.issue("closed");
    CHECK(decline() == github::DeclineOutcome::NotOpen);
  }
  SECTION("not a device request") {
    f.issue("open", true);
    CHECK(decline() == github::DeclineOutcome::NotOpen);
    f.fake.answer(
        200,
        R"({"number":3,"user":{"id":2,"login":"bob"},"state":"open","labels":[{"name":"bug"}]})"
    );
    CHECK(decline() == github::DeclineOutcome::NotOpen);
  }
  SECTION("its key is on the repository") {
    // Whether that's the key the owner saw, or the one it asks for now.
    if (GENERATE(false, true)) shown.reset();
    f.issue();
    f.fake.answer(200, json::array({{{"id", 10}, {"title", "t"}, {"key", kKey + " x"}}}).dump());
    CHECK(decline() == github::DeclineOutcome::HasAccess);
  }
  CHECK_FALSE(f.changed_anything());
}
