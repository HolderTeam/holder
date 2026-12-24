#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "github/Contributors.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>

namespace github = holder::github;
using github::CancelOutcome;
using github::DeviceRemoval;
using github::ErrorKind;
using github::InviteOutcome;
using github::LeftoverRemoval;
using github::RemovalStatus;
using nlohmann::json;

namespace {

const std::string kRepo = "alice/notes";
const std::string kBase = "/repos/alice/notes";

// alice/notes as Alice, its owner, sees it. Bob (2) and Carol (3) are contributors with devices.
struct Fixture {
  std::map<long long, std::string> accounts{{1, "alice"}, {2, "bob"}, {3, "carol"}, {4, "dave"}};
  std::set<long long> members{3, 1, 2};
  std::set<long long> read_only; // of the members
  std::map<std::string, std::string> elsewhere; // permission through an organization
  std::map<long long, std::string> invited; // by invitation ID
  std::set<long long> expired; // of those
  long long owner = 1;
  std::string name_now = kRepo;
  std::string name_before = "alice/diary";
  long long signed_in = 1;
  std::map<long long, std::string> keys{
      {20, "Holder — alice/notes — Pixel 6 (bob, #2)"},
      {21, "Holder — alice/notes — Laptop (bob, #2)"},
      {30, "Holder — alice/notes — Phone (carol, #3)"},
      {90, "bob's build server"},
  };
  std::map<std::string, int> failures; // by "METHOD /path", without its query; 0 is offline
  std::set<std::string> ignored; // answered as done, but not done
  std::vector<std::string> requests;
  std::vector<long long> forgotten;
  int forget_fails = 0; // 1 not recorded, 2 can't be written

  std::string permission(const std::string& login) const {
    for (const auto id : members)
      if (accounts.at(id) == login)
        return id == 1 ? "admin" : read_only.contains(id) ? "read" : "write";
    const auto found = elsewhere.find(login);
    return found == elsewhere.end() ? "none" : found->second;
  }

  github::HttpResponse respond(const github::HttpRequest& request) {
    const auto path = request.target.substr(0, request.target.find('?'));
    const auto name = request.method + " " + path;
    requests.push_back(name);
    const auto answer = [](int status, const json& body = json::object()) {
      return github::HttpResponse{status, body.dump(), {}, false};
    };
    if (const auto failure = failures.find(name); failure != failures.end()) {
      if (failure->second == 0) throw github::TransportError("no connection");
      return answer(failure->second);
    }
    if (ignored.contains(name)) return answer(204);
    for (const auto& [id, login] : accounts) {
      const json account{{"id", id}, {"login", login}};
      if (name == "GET /user/" + std::to_string(id)) return answer(200, account);
      if (name == "GET /users/" + login) return answer(200, account);
      const auto at = kBase + "/collaborators/" + login;
      if (name == "GET " + at + "/permission")
        return answer(200, {{"permission", permission(login)}});
      if (name == "PUT " + at) {
        if (elsewhere.contains(login)) return answer(204);
        invited[500] = login;
        return answer(201, {{"id", 500}});
      }
      if (name == "DELETE " + at) return answer(members.erase(id) ? 204 : 404);
    }
    if (name == "GET /user")
      return answer(200, {{"id", signed_in}, {"login", accounts.at(signed_in)}});
    if (name == "GET /repos/" + name_before) return answer(200, {{"full_name", name_now}});
    if (name == "GET " + kBase) {
      const auto login = accounts.contains(owner) ? accounts.at(owner) : "team";
      return answer(200, {{"full_name", name_now}, {"owner", {{"id", owner}, {"login", login}}}});
    }
    json list = json::array();
    if (name == "GET " + kBase + "/collaborators") {
      for (const auto id : members)
        list.push_back({{"id", id}, {"login", accounts.at(id)}});
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/invitations") {
      for (const auto& [id, login] : invited)
        list.push_back(
            {{"id", id},
             {"invitee", {{"id", 9}, {"login", login}}},
             {"expired", expired.contains(id)}}
        );
      return answer(200, list);
    }
    if (name == "GET " + kBase + "/keys") {
      for (const auto& [id, title] : keys)
        list.push_back({{"id", id}, {"title", title}, {"key", "ssh-ed25519 AAAA"}});
      return answer(200, list);
    }
    for (const auto& [id, title] : keys)
      if (name == "DELETE " + kBase + "/keys/" + std::to_string(id)) {
        keys.erase(id);
        return answer(204);
      }
    for (const auto& [id, login] : invited)
      if (name == "DELETE " + kBase + "/invitations/" + std::to_string(id)) {
        invited.erase(id);
        return answer(204);
      }
    return answer(404);
  }

  github::GitHubClient client = github::GitHubClient(
      [this](const github::HttpRequest& request, const std::string&) {
        return respond(request);
      },
      [] {
        return std::string("token");
      }
  );
  std::vector<holder::contract::ProjectDevice> recorded;
  bool records_readable = true;
  github::DeviceRecords records{
      [this] {
        if (!records_readable) throw std::runtime_error("project is locked");
        return recorded;
      },
      [this](long long key_id) {
        if (forget_fails == 1) throw holder::contract::NotFound("no device recorded");
        if (forget_fails == 2) throw std::runtime_error("project is locked");
        forgotten.push_back(key_id);
        std::erase_if(recorded, [&](const auto& device) {
          return device.deploy_key_id == key_id;
        });
      },
  };
  void record(long long key_id, long long account_id, std::optional<std::string> repository) {
    holder::contract::ProjectDevice device;
    device.deploy_key_id = key_id;
    device.host_user_id = account_id;
    device.repository = std::move(repository);
    recorded.push_back(device);
  }

  bool sent(const std::string& name) const {
    return std::ranges::find(requests, name) != requests.end();
  }
  // Whether anything was sent that could change the repository.
  bool changed_anything() const {
    return std::ranges::any_of(requests, [](const std::string& name) {
      return !name.starts_with("GET ");
    });
  }
};

ErrorKind error_of(const std::function<void()>& action) {
  try {
    action();
  } catch (const github::GitHubError& error) {
    return error.kind;
  }
  FAIL("it didn't throw");
  return ErrorKind::Unexpected;
}

} // namespace

TEST_CASE("Contributors are listed with the owner first", "[github][contributors]") {
  Fixture f;
  f.accounts = {{1, "Zoe"}, {2, "bob"}, {3, "Alice"}};
  f.invited = {{7, "dave"}, {8, "Carol"}};
  // The owner has renamed since the project's remote was set.
  const auto found = github::list_contributors(f.client, kRepo);
  REQUIRE(found.members.size() == 3);
  CHECK(found.members[0].account.login == "Zoe");
  CHECK(found.members[0].owner);
  CHECK(found.members[1].account.login == "Alice");
  CHECK_FALSE(found.members[1].owner);
  CHECK(found.members[2].account.id == 2);
  REQUIRE(found.invited.size() == 2);
  CHECK(found.invited[0].login == "Carol");
}

TEST_CASE("Inviting someone says how it stands", "[github][contributors]") {
  Fixture f;
  SECTION("invited, once") {
    CHECK(github::invite_contributor(f.client, kRepo, "dave") == InviteOutcome::Invited);
    f.requests.clear();
    CHECK(github::invite_contributor(f.client, kRepo, "Dave") == InviteOutcome::AlreadyInvited);
    CHECK_FALSE(f.changed_anything());
  }
  SECTION("again, once an invitation has expired") {
    f.invited[7] = "dave";
    f.expired.insert(7);
    CHECK(github::list_contributors(f.client, kRepo).invited[0].expired);
    CHECK(github::invite_contributor(f.client, kRepo, "dave") == InviteOutcome::Invited);
    CHECK_FALSE(f.invited.contains(7));
    CHECK(f.invited.contains(500));
  }
  SECTION("already able to push: their role isn't touched") {
    CHECK(github::invite_contributor(f.client, kRepo, "bob") == InviteOutcome::AlreadyContributor);
    f.elsewhere["dave"] = "admin";
    CHECK(github::invite_contributor(f.client, kRepo, "dave") == InviteOutcome::AlreadyContributor);
    CHECK_FALSE(f.changed_anything());
  }
  SECTION("could read, and can now push") {
    f.elsewhere["dave"] = "read";
    CHECK(github::invite_contributor(f.client, kRepo, "dave") == InviteOutcome::GrantedPush);
  }
  SECTION("no such account") {
    CHECK(github::invite_contributor(f.client, kRepo, "nobody") == InviteOutcome::NoSuchAccount);
  }
  SECTION("refused for another reason") {
    f.failures["PUT " + kBase + "/collaborators/dave"] = 403;
    const auto invite = [&] {
      github::invite_contributor(f.client, kRepo, "dave");
    };
    CHECK(error_of(invite) == ErrorKind::Forbidden);
    f.failures["GET /users/dave"] = 500;
    CHECK(error_of(invite) == ErrorKind::Forbidden);
  }
  SECTION("not sent when what they can do now isn't known") {
    f.failures["GET " + kBase + "/collaborators/dave/permission"] = 500;
    CHECK(error_of([&] {
            github::invite_contributor(f.client, kRepo, "dave");
          }) == ErrorKind::Unexpected);
    CHECK_FALSE(f.changed_anything());
  }
}

TEST_CASE("Cancelling an invitation checks that it went", "[github][contributors]") {
  Fixture f;
  f.invited[7] = "dave";
  SECTION("cancelled") {
    CHECK(github::cancel_invitation(f.client, kRepo, {7, "dave"}) == CancelOutcome::Cancelled);
    CHECK(f.invited.empty());
  }
  SECTION("accepted first") {
    f.invited.clear();
    f.members.insert(4);
    CHECK(github::cancel_invitation(f.client, kRepo, {7, "Dave"}) == CancelOutcome::AcceptedFirst);
    CHECK(f.members.contains(4));
  }
  SECTION("still there") {
    f.ignored.insert("DELETE " + kBase + "/invitations/7");
    CHECK(github::cancel_invitation(f.client, kRepo, {7, "dave"}) == CancelOutcome::StillThere);
  }
  SECTION("the connection drops, but it was cancelled") {
    f.failures["DELETE " + kBase + "/invitations/7"] = 0;
    f.invited.clear();
    CHECK(github::cancel_invitation(f.client, kRepo, {7, "dave"}) == CancelOutcome::Cancelled);
  }
  SECTION("what happened can't be read") {
    f.failures["GET " + kBase + "/invitations"] = 0;
    CHECK(github::cancel_invitation(f.client, kRepo, {7, "dave"}) == CancelOutcome::Unconfirmed);
  }
  SECTION("refused") {
    f.failures["DELETE " + kBase + "/invitations/7"] = 403;
    CHECK(error_of([&] {
            github::cancel_invitation(f.client, kRepo, {7, "dave"});
          }) == ErrorKind::Forbidden);
  }
}

TEST_CASE("Removing someone removes their devices and nobody else's", "[github][contributors]") {
  Fixture f;
  auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.status == RemovalStatus::Removed);
  CHECK(removal.devices_removed.size() == 2);
  CHECK(removal.devices_left.size() == 0);
  CHECK_FALSE(removal.error.has_value());
  CHECK(f.members == std::set<long long>{1, 3});
  CHECK(f.forgotten == std::vector<long long>{20, 21});
  CHECK(f.keys.size() == 2);
  CHECK(f.keys.contains(30));
  // Added by hand: it only mentions bob, so it isn't Holder's to judge.
  CHECK(f.keys.contains(90));
}

TEST_CASE("Removal goes to the account's login now", "[github][contributors]") {
  Fixture f;
  // Bob renamed, and someone else took the login.
  f.accounts[2] = "robert";
  f.accounts[4] = "bob";
  f.members.insert(4);
  CHECK(github::remove_contributor(f.client, kRepo, 2, f.records).devices_removed.size() == 2);
  CHECK(f.members == std::set<long long>{1, 3, 4});
}

TEST_CASE("A removal that can't start changes nothing", "[github][contributors]") {
  Fixture f;
  SECTION("the owner") {
    CHECK(
        github::remove_contributor(f.client, kRepo, 1, f.records).status == RemovalStatus::IsOwner
    );
  }
  SECTION("yourself, on an organization's repository") {
    f.owner = 50;
    f.signed_in = 2;
    CHECK(
        github::remove_contributor(f.client, kRepo, 2, f.records).status ==
        RemovalStatus::IsYourself
    );
  }
  SECTION("GitHub refuses") {
    f.failures["DELETE " + kBase + "/collaborators/bob"] = 403;
    CHECK(error_of([&] {
            github::remove_contributor(f.client, kRepo, 2, f.records);
          }) == ErrorKind::Forbidden);
    CHECK(f.members.contains(2));
    CHECK(f.keys.size() == 4);
    return;
  }
  SECTION("GitHub can't say who the account is") {
    f.failures["GET /user/2"] = 500;
    CHECK(error_of([&] {
            github::remove_contributor(f.client, kRepo, 2, f.records);
          }) == ErrorKind::Unexpected);
  }
  CHECK_FALSE(f.changed_anything());
  CHECK(f.keys.size() == 4);
}

TEST_CASE("Devices are kept while their person may still have access", "[github][contributors]") {
  Fixture f;
  auto status = RemovalStatus::Removed;
  SECTION("GitHub still lists them") {
    f.ignored.insert("DELETE " + kBase + "/collaborators/bob");
    status = RemovalStatus::StillThere;
  }
  SECTION("they can push through an organization") {
    f.elsewhere["bob"] = "write";
    status = RemovalStatus::AccessElsewhere;
  }
  SECTION("the connection dropped as they were removed, and GitHub hadn't") {
    f.failures["DELETE " + kBase + "/collaborators/bob"] = 0;
    status = RemovalStatus::StillThere;
  }
  SECTION("the connection dropped, and stays down") {
    f.failures["DELETE " + kBase + "/collaborators/bob"] = 0;
    f.failures["GET " + kBase + "/collaborators"] = 0;
    status = RemovalStatus::Unconfirmed;
  }
  SECTION("the list can't be read again") {
    f.failures["GET " + kBase + "/collaborators"] = 0;
    status = RemovalStatus::Unconfirmed;
  }
  SECTION("what they can do now can't be read") {
    f.failures["GET " + kBase + "/collaborators/bob/permission"] = 404;
  }
  const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.status == status);
  CHECK(removal.devices_removed.size() == 0);
  if (status == RemovalStatus::Unconfirmed || status == RemovalStatus::Removed)
    CHECK(removal.error.has_value());
  CHECK(f.keys.size() == 4);
  CHECK(f.forgotten.empty());
}

TEST_CASE("A removal says which devices are left", "[github][contributors]") {
  Fixture f;
  SECTION("one key won't go, and the other still does") {
    f.failures["DELETE " + kBase + "/keys/20"] = 500;
    const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
    CHECK(removal.devices_removed.size() == 1);
    CHECK(removal.devices_left.size() == 1);
    CHECK(removal.error->kind == ErrorKind::Unexpected);
    CHECK(f.forgotten == std::vector<long long>{21});
    // It then shows up as a device that can still sync.
    const auto left = github::devices_still_syncing(f.client, kRepo);
    REQUIRE(left.size() == 1);
    CHECK(left[0].deploy_key_id == 20);
    CHECK(left[0].login == "bob");
    CHECK(left[0].device_name == "Pixel 6");
  }
  SECTION("the connection drops: the rest aren't tried") {
    f.failures["DELETE " + kBase + "/keys/20"] = 0;
    const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
    CHECK(removal.devices_left.size() == 2);
    CHECK(removal.error->kind == ErrorKind::Offline);
    CHECK_FALSE(f.sent("DELETE " + kBase + "/keys/21"));
  }
  SECTION("their records can't be removed") {
    f.forget_fails = 2;
    const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
    CHECK(removal.devices_removed.size() == 2);
    CHECK(removal.devices_not_forgotten.size() == 2);
  }
  SECTION("a deleted account's keys outlive it") {
    f.accounts.erase(2);
    f.members.erase(2);
    const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
    CHECK(removal.status == RemovalStatus::Removed);
    CHECK(removal.account_gone);
    CHECK(removal.devices_removed.size() == 2);
  }
}

TEST_CASE(
    "A removal GitHub did before the connection dropped is finished",
    "[github][contributors]"
) {
  Fixture f;
  f.failures["DELETE " + kBase + "/collaborators/bob"] = 0;
  f.members.erase(2);
  const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.status == RemovalStatus::Removed);
  CHECK(removal.devices_removed == std::vector<long long>{20, 21});
  CHECK_FALSE(removal.error.has_value());
}

TEST_CASE(
    "A removal goes by the project's records too, but not to delete",
    "[github][contributors]"
) {
  Fixture f;
  f.record(20, 2, "alice/notes");
  f.record(90, 2, "Alice/Notes"); // by hand on GitHub
  f.record(19, 2, std::nullopt); // removed from GitHub before, but not here
  f.record(18, 2, "alice/other");
  f.record(30, 2, "alice/notes"); // Carol's, whatever the record says
  f.record(17, 3, "alice/notes");
  const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.devices_removed == std::vector<long long>{20, 21});
  CHECK(removal.devices_unsure == std::vector<long long>{90});
  CHECK(removal.devices_not_forgotten.empty());
  CHECK(f.forgotten == std::vector<long long>{20, 21, 19});
  CHECK(f.keys.contains(90));
  CHECK(f.keys.contains(30));
}

TEST_CASE("Devices recorded under a repository's earlier name count", "[github][contributors]") {
  Fixture f;
  f.record(90, 2, "alice/diary"); // still on GitHub, by hand
  f.record(19, 2, "alice/diary"); // gone from GitHub
  f.record(18, 2, "alice/other");
  const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.devices_unsure == std::vector<long long>{90});
  CHECK(f.forgotten == std::vector<long long>{20, 21, 19});
  REQUIRE(f.recorded.size() == 2);
  CHECK(f.recorded[1].deploy_key_id == 18);
}

TEST_CASE("A removal says when the project's records can't be read", "[github][contributors]") {
  Fixture f;
  f.records_readable = false;
  const auto removal = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(removal.status == RemovalStatus::Removed);
  CHECK(removal.devices_removed.size() == 2);
  CHECK(removal.records_unread);
  f.records_readable = true;
  CHECK_FALSE(github::remove_contributor(f.client, kRepo, 2, f.records).records_unread);
}

TEST_CASE("Repeating a removal finishes it", "[github][contributors]") {
  Fixture f;
  f.record(20, 2, "alice/notes");
  f.forget_fails = 2;
  CHECK(
      github::remove_contributor(f.client, kRepo, 2, f.records).devices_not_forgotten ==
      std::vector<long long>{20, 21}
  );
  f.forget_fails = 0;
  const auto again = github::remove_contributor(f.client, kRepo, 2, f.records);
  CHECK(again.status == RemovalStatus::Removed);
  CHECK(again.devices_not_forgotten.empty());
  CHECK(f.recorded.empty());
}

TEST_CASE("The devices Holder added are listed as GitHub has them", "[github][contributors]") {
  Fixture f;
  const auto record = [&](long long id, const char* login, const char* name) -> auto& {
    auto& device = f.recorded.emplace_back();
    device.deploy_key_id = id;
    device.key_fingerprint = "SHA256:recorded";
    device.host_login = login;
    device.device_name = name;
    device.added_at = 5;
    return device;
  };
  record(21, "carol", "Carol's"); // a record can say anything: the key's title is used
  record(90, "bob", "Phone"); // named only by its record, so shown by its title
  record(70, "dave", "Tablet"); // its key is gone
  record(71, "dave", "Other").repository = "alice/elsewhere";
  record(72, "erin", "Renamed").repository = f.name_before;

  const auto found = github::list_devices(f.client, kRepo, f.records);
  CHECK_FALSE(found.records_unread);
  std::vector<long long> ids;
  for (const auto& device : found.devices)
    ids.push_back(device.deploy_key_id);
  REQUIRE(ids == std::vector<long long>{90, 21, 20, 30, 70, 72});
  const auto& unnamed = found.devices[0];
  CHECK(unnamed.title == "bob's build server");
  CHECK_FALSE(unnamed.login);
  CHECK_FALSE(unnamed.device_name);
  const auto& laptop = found.devices[1];
  CHECK(laptop.login == "bob");
  CHECK(laptop.device_name == "Laptop");
  CHECK(laptop.key_fingerprint != "SHA256:recorded");
  CHECK(laptop.added_at == 5);
  CHECK_FALSE(found.devices[2].added_at);
  const auto& gone = found.devices[4];
  CHECK_FALSE(gone.title);
  CHECK(gone.login == "dave");
  CHECK(gone.key_fingerprint == "SHA256:recorded");

  f.records_readable = false;
  const auto without = github::list_devices(f.client, kRepo, f.records);
  CHECK(without.records_unread);
  CHECK(without.devices.size() == 3);
  CHECK_FALSE(f.changed_anything());
}

TEST_CASE("Removing one device leaves the person's others", "[github][contributors]") {
  Fixture f;
  SECTION("removed") {
    CHECK(github::remove_device(f.client, kRepo, 20, f.records) == DeviceRemoval::Removed);
    CHECK(f.forgotten == std::vector<long long>{20});
    CHECK(f.keys.contains(21));
    CHECK(f.members.contains(2));
  }
  SECTION("its key was already gone, so its record goes") {
    f.keys.erase(20);
    CHECK(github::remove_device(f.client, kRepo, 20, f.records) == DeviceRemoval::Removed);
    CHECK(f.forgotten == std::vector<long long>{20});
  }
  SECTION("GitHub answers not found, but still lists the key") {
    f.failures["DELETE " + kBase + "/keys/20"] = 404;
    CHECK(github::remove_device(f.client, kRepo, 20, f.records) == DeviceRemoval::StillThere);
    CHECK(f.forgotten.empty());
  }
  SECTION("not recorded") {
    f.forget_fails = 1;
    CHECK(github::remove_device(f.client, kRepo, 20, f.records) == DeviceRemoval::Removed);
  }
  SECTION("its record can't be removed") {
    f.forget_fails = 2;
    CHECK(github::remove_device(f.client, kRepo, 20, f.records) == DeviceRemoval::NotForgotten);
  }
}

TEST_CASE("Devices that can still sync are found and checked again", "[github][contributors]") {
  Fixture f;
  CHECK(github::devices_still_syncing(f.client, kRepo).empty());
  f.members.erase(2); // removed on GitHub's own site
  REQUIRE(github::devices_still_syncing(f.client, kRepo).size() == 2);

  SECTION("also of someone still listed who can only read now") {
    f.members.insert(2);
    f.read_only.insert(2);
    CHECK(github::devices_still_syncing(f.client, kRepo).size() == 2);
  }
  SECTION("not when they can push through an organization") {
    f.elsewhere["bob"] = "write";
    CHECK(github::devices_still_syncing(f.client, kRepo).empty());
  }
  SECTION("not when GitHub can't say") {
    f.failures["GET /user/2"] = 500;
    CHECK(github::devices_still_syncing(f.client, kRepo).empty());
    f.failures["GET /user/2"] = 0;
    CHECK(error_of([&] {
            github::devices_still_syncing(f.client, kRepo);
          }) == ErrorKind::Offline);
  }
  SECTION("removed while their person still can't push") {
    CHECK(
        github::remove_leftover_device(f.client, kRepo, 20, f.records) == LeftoverRemoval::Removed
    );
    CHECK_FALSE(f.keys.contains(20));
    CHECK(github::remove_leftover_device(f.client, kRepo, 20, f.records) == LeftoverRemoval::Gone);
    // Asked again, it still removes a record that was left.
    CHECK(f.forgotten == std::vector<long long>{20, 20});
    f.forget_fails = 2;
    CHECK(
        github::remove_leftover_device(f.client, kRepo, 21, f.records) ==
        LeftoverRemoval::NotForgotten
    );
  }
  SECTION("kept when access was given back, or the key names nobody") {
    f.members.insert(2);
    CHECK(github::remove_leftover_device(f.client, kRepo, 20, f.records) == LeftoverRemoval::Kept);
    CHECK(github::remove_leftover_device(f.client, kRepo, 90, f.records) == LeftoverRemoval::Kept);
    CHECK_FALSE(f.changed_anything());
  }
  SECTION("still there when GitHub won't delete it") {
    f.failures["DELETE " + kBase + "/keys/20"] = 404;
    CHECK(
        github::remove_leftover_device(f.client, kRepo, 20, f.records) ==
        LeftoverRemoval::StillThere
    );
  }
}
