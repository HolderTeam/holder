#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core/ActivityTracker.h"
#include "github/DeviceRequestMonitor.h"
#include "http_test_helpers.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <thread>

namespace contract = holder::contract;
namespace github = holder::github;
using github::ErrorKind;
using nlohmann::json;

namespace {

const std::string kKey =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";

json request_issue(int number, const std::string& repository) {
  const auto body = contract::write_device_request_issue(
                        {kKey, "Phone " + std::to_string(number), repository}
  )
                        .body;
  return {
      {"number", number},
      {"user", {{"id", 2}, {"login", "bob"}}},
      {"state", "open"},
      {"labels", {{{"name", "holder:device-request"}}}},
      {"body", body},
  };
}

// GitHub as Alice sees it: her repositories, their issues, and what is done to them.
struct Fixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  github::SharingSettings settings{dir / "sharing.json"};
  std::vector<github::SharedProject> projects{{"p1", "git@github.com:alice/notes.git"}};
  bool signed_in = true;
  long long account_id = 1;
  std::map<std::string, std::string> access{{"alice/notes", "admin"}, {"alice/more", "admin"}};
  std::map<std::string, std::vector<json>> issues;
  std::map<std::string, json> keys; // by repository, each a list
  std::string requester = "bob";
  std::string bob_can = "write";
  std::vector<long long> forgotten;
  std::map<std::string, github::HttpResponse> failures; // by "METHOD /path", without its query
  std::string edited_at; // empty for never
  std::vector<std::string> requests;
  std::vector<std::pair<std::string, contract::ProjectDevice>> recorded;
  bool record_fails = false;
  long long clock = 1000;

  github::HttpResponse respond(const github::HttpRequest& request) {
    const auto path = request.target.substr(0, request.target.find('?'));
    const auto name = request.method + " " + path;
    requests.push_back(name);
    if (const auto failure = failures.find(name); failure != failures.end()) {
      if (failure->second.status == 0) throw github::TransportError("no connection");
      return failure->second;
    }
    const auto ok = [](const json& body, int status = 200) {
      return github::HttpResponse{status, body.dump(), {}, false};
    };
    if (name == "GET /user") return ok({{"id", 1}, {"login", "alice"}});
    if (name == "GET /user/2") return ok({{"id", 2}, {"login", requester}});
    if (name == "POST /graphql") {
      const auto edited = edited_at.empty() ? json() : json(edited_at);
      return ok({{"data", {{"repository", {{"issue", {{"lastEditedAt", edited}}}}}}}});
    }
    for (const auto& [repo, level] : access) {
      const auto base = "/repos/" + repo;
      if (path == base)
        return ok({{"permissions", {{"admin", level == "admin"}, {"push", level != "read"}}}});
      if (name == "GET " + base + "/issues") return ok(issues[repo]);
      if (name == "GET " + base + "/collaborators/bob/permission")
        return ok({{"permission", bob_can}});
      auto& on_repo = keys.try_emplace(repo, json::array()).first->second;
      if (name == "GET " + base + "/keys") return ok(on_repo);
      for (const auto& key : on_repo)
        if (name == "DELETE " + base + "/keys/" + std::to_string(key["id"].get<int>())) {
          std::erase(on_repo.get_ref<json::array_t&>(), json(key));
          return {204, "", {}, false};
        }
      if (name == "POST " + base + "/keys") {
        const auto asked = json::parse(request.body);
        for (const auto& key : on_repo)
          if (key["key"] == asked["key"])
            return ok({{"errors", {{{"message", "key is already in use"}}}}}, 422);
        on_repo.push_back({{"id", 10}, {"title", asked["title"]}, {"key", asked["key"]}});
        return ok(on_repo.back(), 201);
      }
      for (auto& issue : issues[repo]) {
        const auto at = base + "/issues/" + std::to_string(issue["number"].get<int>());
        if (name == "GET " + at) return ok(issue);
        if (name == "POST " + at + "/comments") return ok(json::object(), 201);
        if (name == "PATCH " + at) {
          std::erase(issues[repo], json(issue));
          return ok(json::object());
        }
      }
    }
    return {404, "", {}, false};
  }

  github::DeviceRequestMonitor monitor() {
    return {
        settings,
        {.client = [this]() -> std::optional<github::SignedInClient> {
           if (!signed_in) return std::nullopt;
           return github::SignedInClient{
               account_id,
               github::GitHubClient(
                   [this](const github::HttpRequest& request, const std::string&) {
                     return respond(request);
                   },
                   [] {
                     return std::string("token");
                   }
               )
           };
         },
         .projects =
             [this] {
               return projects;
             },
         .record =
             [this](const std::string& project_id, const contract::ProjectDevice& device, std::optional<long long>) {
               if (record_fails) throw std::runtime_error("project is locked");
               recorded.emplace_back(project_id, device);
             },
         .records =
             [this](const std::string&) {
               return github::DeviceRecords{
                   [] {
                     return std::vector<contract::ProjectDevice>();
                   },
                   [this](long long id) {
                     forgotten.push_back(id);
                   }
               };
             },
         .now =
             [this] {
               return clock;
             }}
    };
  }

  long count(const std::string& name) const { return std::ranges::count(requests, name); }
};

} // namespace

TEST_CASE("A GitHub repository is recognised in a project's remote", "[github][requests]") {
  for (const auto* remote :
       {"git@github.com:alice/notes.git",
        "git@github.com:alice/notes",
        "git@github.com:alice/notes.git/",
        "ssh://git@github.com/alice/notes.git",
        "ssh://git@ssh.github.com:443/alice/notes.git",
        "https://github.com/alice/notes",
        "https://alice@github.com/alice/notes.git",
        "https://alice:token@GitHub.com:443/alice/notes.git",
        "SSH://git@GitHub.com:22/alice/notes.git",
        "org-1@github.com:alice/notes.git"}) {
    CAPTURE(remote);
    CHECK(github::github_repository(remote) == "alice/notes");
  }
  for (const auto* remote :
       {"",
        "/srv/git/notes",
        "git@gitlab.com:alice/notes.git",
        "https://github.com.example/alice/notes",
        "https://github.com@example.com/alice/notes",
        "https://github.com:8443/alice/notes",
        "git@example.com:github.com/notes",
        "/srv/git@github.com:alice/notes",
        "file:///github.com/alice/notes",
        "https://example.com/github.com/alice/notes",
        "git@github.com:notes",
        "git@github.com:alice/team/notes"}) {
    CAPTURE(remote);
    CHECK_FALSE(github::github_repository(remote).has_value());
  }
}

TEST_CASE("Projects on other hosts are never asked about on GitHub", "[github][requests]") {
  Fixture f;
  f.projects = {{"p1", "git@gitlab.com:alice/notes.git"}, {"p2", "/srv/git/notes"}};
  auto monitor = f.monitor();
  monitor.check();
  CHECK(f.requests.empty());
  CHECK_FALSE(monitor.requests().problem.has_value());
}

TEST_CASE("Device requests wait for the owner unless told otherwise", "[github][requests]") {
  Fixture f;
  f.issues["alice/notes"] = {request_issue(3, "alice/notes"), request_issue(4, "alice/notes")};
  f.issues["alice/notes"][1]["body"] = "Please add my laptop";
  auto monitor = f.monitor();
  CHECK_FALSE(monitor.requests().checked_at.has_value());
  CHECK(monitor.check() == 300);

  auto found = monitor.requests();
  CHECK(found.checked_at == 1000);
  REQUIRE(found.pending.size() == 2);
  CHECK(found.pending[0].project_id == "p1");
  CHECK(found.pending[0].repository == "alice/notes");
  CHECK(found.pending[0].issue_number == 3);
  CHECK(found.pending[0].author.login == "bob");
  CHECK(found.pending[0].request->device_name == "Phone 3");
  CHECK_FALSE(found.pending[1].request.has_value());
  CHECK(f.recorded.empty());
  CHECK(f.count("POST /repos/alice/notes/keys") == 0);

  // Dealt with elsewhere, such as on the owner's phone.
  f.issues["alice/notes"].clear();
  monitor.check();
  CHECK(monitor.requests().pending.empty());

  // Signed out, there is nothing to show, and nothing is asked.
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  monitor.check();
  f.signed_in = false;
  const auto sent = f.requests.size();
  monitor.check();
  CHECK(monitor.requests().pending.empty());
  CHECK(f.requests.size() == sent);
}

TEST_CASE("Another account doesn't see the last one's requests", "[github][requests]") {
  Fixture f;
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  auto monitor = f.monitor();
  monitor.check();
  REQUIRE(monitor.requests().pending.size() == 1);
  f.account_id = 9;
  f.failures["GET /repos/alice/notes"] = {};
  monitor.check();
  CHECK(monitor.requests().pending.empty());
  CHECK_FALSE(monitor.requests().checked_at.has_value());
  CHECK(monitor.requests().problem == ErrorKind::Offline);
}

TEST_CASE("Only a repository's admin is asked about its devices", "[github][requests]") {
  Fixture f;
  f.access["alice/notes"] = "write";
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  f.settings.set_automatic_approval("p1", "alice/notes", true);
  auto monitor = f.monitor();
  monitor.check();
  CHECK(monitor.requests().pending.empty());
  CHECK(f.count("GET /repos/alice/notes/issues") == 0);
}

TEST_CASE("Automatic approval adds devices where it is on", "[github][requests]") {
  Fixture f;
  f.projects.push_back({"p2", "git@github.com:alice/more.git"});
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  f.issues["alice/more"] = {request_issue(5, "alice/more")};
  f.settings.set_automatic_approval("p1", "Alice/Notes", true);
  auto monitor = f.monitor();

  SECTION("and nowhere else") {
    monitor.check();
    const auto found = monitor.requests();
    REQUIRE(found.added.size() == 1);
    CHECK(found.added[0].project_id == "p1");
    CHECK(found.added[0].login == "bob");
    CHECK(found.added[0].device_name == "Phone 3");
    REQUIRE(f.recorded.size() == 1);
    CHECK(f.recorded[0].first == "p1");
    CHECK(f.recorded[0].second.deploy_key_id == 10);
    REQUIRE(found.pending.size() == 1);
    CHECK(found.pending[0].project_id == "p2");
  }
  SECTION("but not a request that was edited") {
    f.edited_at = "2026-12-24T00:00:00Z";
    monitor.check();
    CHECK(monitor.requests().pending.size() == 2);
    CHECK(f.recorded.empty());
  }
  SECTION("again, when a device couldn't be recorded") {
    f.record_fails = true;
    monitor.check();
    REQUIRE(monitor.requests().pending.size() == 2);
    // The owner can see that it can sync already, and that the other can't.
    CHECK(monitor.requests().pending[0].has_access);
    CHECK_FALSE(monitor.requests().pending[1].has_access);
    CHECK(monitor.requests().added.empty());
    f.record_fails = false;
    monitor.check();
    CHECK(monitor.requests().pending.size() == 1);
    CHECK(f.recorded.size() == 1);
  }
  SECTION("once, when the request can't be closed at first") {
    f.failures["PATCH /repos/alice/notes/issues/3"] = {500, "", {}, false};
    monitor.check();
    monitor.check();
    CHECK(f.recorded.size() == 1);
    REQUIRE(monitor.requests().pending.size() == 2);
    CHECK(monitor.requests().pending[0].has_access);
    CHECK(f.count("POST /repos/alice/notes/issues/3/comments") == 0);
    f.failures.clear();
    monitor.check();
    CHECK(monitor.requests().pending.size() == 1);
    CHECK(monitor.requests().added.size() == 1);
    CHECK(f.recorded.size() == 1);
    CHECK(f.count("POST /repos/alice/notes/issues/3/comments") == 1);
  }
  SECTION("but not again once the owner has removed the key") {
    f.failures["PATCH /repos/alice/notes/issues/3"] = {500, "", {}, false};
    monitor.check();
    REQUIRE(monitor.requests().pending[0].has_access);
    f.failures.clear();
    const auto added = f.keys["alice/notes"];
    f.keys["alice/notes"] = json::array();
    monitor.check();
    monitor.check();
    // Not told it can sync, and not added back: it's up to the owner now.
    REQUIRE(monitor.requests().pending.size() == 2);
    CHECK_FALSE(monitor.requests().pending[0].has_access);
    CHECK(f.count("PATCH /repos/alice/notes/issues/3") == 1);
    CHECK(f.keys["alice/notes"].empty());
    f.keys["alice/notes"] = added;
    f.keys["alice/notes"][0]["read_only"] = true;
    monitor.check();
    CHECK(f.count("PATCH /repos/alice/notes/issues/3") == 1);
  }
  SECTION("but not with a key someone added by hand") {
    f.keys["alice/notes"] = json::array({{{"id", 9}, {"title", "Build server"}, {"key", kKey}}});
    monitor.check();
    CHECK(f.recorded.empty());
    CHECK(f.keys["alice/notes"][0]["title"] == "Build server");
    REQUIRE(monitor.requests().pending.size() == 2);
    CHECK(monitor.requests().pending[0].has_access);
  }
  SECTION("and a limit on the last step holds everything else back") {
    f.issues["alice/notes"].push_back(request_issue(4, "alice/notes"));
    f.failures["PATCH /repos/alice/notes/issues/3"] = {429, "", 900, false};
    CHECK(monitor.check() == 900);
    CHECK(monitor.requests().problem == ErrorKind::RateLimited);
    CHECK(monitor.requests().added.size() == 1);
    REQUIRE(monitor.requests().pending.size() == 2);
    CHECK(monitor.requests().pending[0].has_access);
    CHECK(monitor.requests().pending[1].issue_number == 4);
    CHECK(f.count("GET /repos/alice/more") == 0);
  }
  SECTION("but not for an app, which doesn't stop the other checks") {
    f.requester = "some-app[bot]";
    monitor.check();
    CHECK(monitor.requests().pending.size() == 2);
    CHECK_FALSE(monitor.requests().problem.has_value());
    CHECK(f.recorded.empty());
  }
  SECTION("and one request's trouble doesn't hide another") {
    f.issues["alice/notes"].push_back(request_issue(4, "alice/notes"));
    f.failures["GET /repos/alice/notes/issues/3"] = {500, "", {}, false};
    monitor.check();
    CHECK(monitor.requests().added.size() == 1);
    CHECK(monitor.requests().pending.size() == 2);
    CHECK_FALSE(monitor.requests().problem.has_value());
  }
}

TEST_CASE("Devices of people who can't push any more are removed", "[github][requests]") {
  Fixture f;
  const auto title = [](long long id, const std::string& login) {
    return contract::describe_device_key(
               {{kKey, "Phone", std::nullopt}, "alice/notes", contract::GitHostAccount{id, login}}
    ).title;
  };
  f.keys["alice/notes"] = json::array(
      {{{"id", 10}, {"title", title(2, "bob")}, {"key", kKey}},
       {{"id", 11}, {"title", "Build server"}, {"key", "ssh-ed25519 other"}}}
  );
  const std::string gone = "DELETE /repos/alice/notes/keys/10";
  const std::string asked = "GET /repos/alice/notes/collaborators/bob/permission";
  auto monitor = f.monitor();
  monitor.check();
  CHECK(f.count(gone) == 0);
  monitor.check();
  CHECK(f.count(asked) == 1); // not at every check
  f.clock += 1800;
  f.bob_can = "read";
  monitor.check();
  f.clock += 10; // such as someone pressing Refresh
  monitor.check();
  CHECK(f.count(gone) == 0);

  SECTION("once a later check agrees") {
    f.clock += 300;
    monitor.check();
    CHECK(f.count(gone) == 1);
    CHECK(f.forgotten == std::vector<long long>{10});
    REQUIRE(f.keys["alice/notes"].size() == 1); // never one Holder didn't add
    const auto removed = monitor.requests().removed;
    REQUIRE(removed.size() == 1);
    CHECK(removed[0].project_id == "p1");
    CHECK(removed[0].login == "bob");
    CHECK(removed[0].device_name == "Phone");
    CHECK(removed[0].removed_at == f.clock);
    f.clock += 1800;
    monitor.check();
    CHECK(f.count(gone) == 1);
  }
  SECTION("unless they can again") {
    f.bob_can = "write";
    f.clock += 300;
    monitor.check();
    f.bob_can = "none";
    f.clock += 1800;
    monitor.check(); // so the wait starts again
    CHECK(f.count(gone) == 0);
  }
  SECTION("unless GitHub can't say") {
    f.failures[asked] = {500, "", {}, false};
    f.clock += 300;
    monitor.check();
    CHECK(f.count(gone) == 0);
    CHECK(monitor.requests().removed.empty());
  }
  SECTION("and tried again when GitHub fails") {
    f.failures[gone] = {500, "", {}, false};
    f.clock += 300;
    monitor.check();
    CHECK(monitor.requests().removed.empty());
    CHECK(f.forgotten.empty());
    f.failures.clear();
    f.clock += 300;
    monitor.check();
    CHECK(monitor.requests().removed.size() == 1);
  }
  SECTION("only by the repository's admin") {
    f.access["alice/notes"] = "write";
    f.clock += 300;
    monitor.check();
    CHECK(f.count(gone) == 0);
  }
}

TEST_CASE("A check that can't finish keeps what it knew", "[github][requests]") {
  Fixture f;
  f.projects.push_back({"p2", "git@github.com:alice/more.git"});
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  f.issues["alice/more"] = {request_issue(5, "alice/more")};
  auto monitor = f.monitor();
  monitor.check();
  REQUIRE(monitor.requests().pending.size() == 2);
  f.clock = 2000;
  const auto sent = f.requests.size();

  SECTION("offline: the rest isn't tried") {
    f.failures["GET /repos/alice/notes"] = {};
    monitor.check();
    CHECK(monitor.requests().problem == ErrorKind::Offline);
    CHECK(f.requests.size() == sent + 1);
  }
  SECTION("rate limited: the next check waits as long as GitHub asks") {
    f.failures["GET /repos/alice/notes"] = {429, "", 900, false};
    CHECK(monitor.check() == 900);
    CHECK(monitor.requests().problem == ErrorKind::RateLimited);
  }
  SECTION("one repository's trouble: the others are still checked") {
    f.failures["GET /repos/alice/notes/issues"] = {500, "", {}, false};
    f.issues["alice/more"].push_back(request_issue(6, "alice/more"));
    monitor.check();
    CHECK(monitor.requests().problem == ErrorKind::Unexpected);
    CHECK(monitor.requests().pending.size() == 3);
    f.failures.clear();
    monitor.check();
    CHECK_FALSE(monitor.requests().problem.has_value());
    CHECK(monitor.requests().checked_at == 2000);
    return;
  }
  CHECK(monitor.requests().pending.size() == 2);
  CHECK(monitor.requests().checked_at == 1000);
}

TEST_CASE("A repository GitHub doesn't show is reported", "[github][requests]") {
  Fixture f;
  f.projects.push_back({"p2", "git@github.com:alice/private.git"});
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  auto monitor = f.monitor();
  monitor.check();
  const auto found = monitor.requests();
  REQUIRE(found.hidden.size() == 1);
  CHECK(found.hidden[0].project_id == "p2");
  CHECK(found.hidden[0].repository == "alice/private");
  CHECK_FALSE(found.problem.has_value());
  CHECK(found.pending.size() == 1);

  // Still known while the check can't get that far.
  f.failures["GET /repos/alice/notes"] = {};
  monitor.check();
  CHECK(monitor.requests().hidden.size() == 1);
  f.failures.clear();
  f.access["alice/private"] = "admin"; // the App was installed
  monitor.check();
  CHECK(monitor.requests().hidden.empty());
}

TEST_CASE(
    "Automatic approval is off until chosen, per project and repository",
    "[github][requests]"
) {
  const auto file = holder::test::make_temp_dir() / "server" / "sharing.json";
  {
    github::SharingSettings settings(file);
    CHECK_FALSE(settings.automatic_approval("p1", "alice/notes"));
    settings.set_automatic_approval("p1", "alice/notes", true);
    settings.set_automatic_approval("p1", "alice/notes", true);
    settings.set_automatic_approval("p2", "alice/more", true);
  }
  github::SharingSettings settings(file);
  CHECK(settings.automatic_approval("p1", "ALICE/notes"));
  // A project whose remote changes has to be asked about again.
  CHECK_FALSE(settings.automatic_approval("p1", "alice/more"));
  CHECK_FALSE(settings.automatic_approval("p2", "alice/notes"));
  settings.set_automatic_approval("p1", "alice/notes", false);
  CHECK_FALSE(settings.automatic_approval("p1", "alice/notes"));
  CHECK(settings.automatic_approval("p2", "alice/more"));

  // Off when the choice can't be read, and a file this Holder doesn't know isn't replaced.
  for (const auto* text : {"not json", R"({"version":2,"automatic_approval":[]})"}) {
    std::ofstream(file) << text;
    CHECK_FALSE(settings.automatic_approval("p2", "alice/more"));
    CHECK_THROWS_AS(settings.set_automatic_approval("p2", "a/b", true), std::runtime_error);
  }
}

TEST_CASE("Only an approval keeps an idle daemon running", "[github][requests]") {
  Fixture f;
  f.issues["alice/notes"] = {request_issue(3, "alice/notes")};
  auto monitor = f.monitor();
  // It counts from when it's first used, which here would be inside the check.
  holder::core::activity().touch();
  const auto idle_after_check = [&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    monitor.check();
    return holder::core::activity().idle(std::chrono::milliseconds(500), 0);
  };
  CHECK(idle_after_check());
  f.settings.set_automatic_approval("p1", "alice/notes", true);
  CHECK_FALSE(idle_after_check());
  CHECK(f.recorded.size() == 1);
}

TEST_CASE("The request monitor stops with the daemon", "[github][requests]") {
  Fixture f;
  auto monitor = f.monitor();
  holder::core::SignalHandler signals;
  signals.request_stop();
  monitor.run(signals);
  CHECK(f.requests.empty());
}
