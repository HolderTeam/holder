#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "github_test_helpers.h"
#include "http_test_helpers.h"
#include "storage_http_test_server.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <stdexcept>
#include <thread>

namespace github = holder::github;
using github::ErrorKind;
using holder::test::FakeGitHub;
using nlohmann::json;
using Server = holder::test::StorageHttpTestServer;

namespace {

const std::string kRepo = "alice/notes";

template <class Call> github::GitHubError error_of(Call call) {
  try {
    call();
  } catch (const github::GitHubError& error) {
    return error;
  }
  throw std::runtime_error("expected a GitHubError");
}

std::string keys_page(int first, int count) {
  auto page = json::array();
  for (int id = first; id < first + count; ++id)
    page.push_back({{"id", id}, {"title", "Key"}, {"key", "ssh-ed25519 K" + std::to_string(id)}});
  return page.dump();
}

} // namespace

TEST_CASE("GitHub's refusals say what to do about them", "[github]") {
  const auto refused = [](github::HttpResponse response) {
    FakeGitHub fake;
    fake.answers.push_back(std::move(response));
    auto client = fake.client();
    return error_of([&] {
      client.authenticated_user();
    });
  };
  CHECK(refused({401, "", {}, false}).kind == ErrorKind::Unauthorized);
  CHECK(refused({403, "", {}, false}).kind == ErrorKind::Forbidden);
  CHECK(refused({404, "", {}, false}).kind == ErrorKind::NotFound);
  CHECK(refused({500, "", {}, false}).kind == ErrorKind::Unexpected);
  CHECK(refused({500, "", {}, false}).status == 500);
  CHECK(refused({429, "", 30, false}).kind == ErrorKind::RateLimited);
  CHECK(refused({429, "", 30, false}).retry_after_seconds == 30);
  // GitHub also answers 403 once a limit is used up.
  CHECK(refused({403, "", {}, true}).kind == ErrorKind::RateLimited);
  CHECK(refused({403, "", 60, false}).kind == ErrorKind::RateLimited);
  CHECK(
      refused({403, R"({"message":"You have exceeded a secondary rate limit."})", {}, false})
          .kind == ErrorKind::RateLimited
  );
  // An answer that isn't what GitHub documents.
  CHECK(refused({200, "<html>", {}, false}).kind == ErrorKind::Unexpected);
  CHECK(refused({200, "{}", {}, false}).kind == ErrorKind::Unexpected);

  FakeGitHub offline;
  auto client = offline.client();
  CHECK(error_of([&] {
          client.authenticated_user();
        }).kind == ErrorKind::Offline);
}

TEST_CASE("A renamed repository is still found by its old name", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  const auto moved = [&](int status, const std::string& location) {
    fake.answers.push_back({status, "{}", {}, false, location});
  };
  SECTION("each page of a list, and changes too") {
    moved(301, "https://api.github.com/repositories/5/keys");
    fake.answer(200, keys_page(1, 100));
    moved(301, "https://api.github.com/repositories/5/keys?per_page=100&page=2");
    fake.answer(200, keys_page(101, 1));
    CHECK(client.deploy_keys(kRepo).size() == 101);
    CHECK(fake.requests[1].target == "/repositories/5/keys?per_page=100&page=1");
    CHECK(fake.requests[3].target == "/repositories/5/keys?per_page=100&page=2");
    moved(307, "/repositories/5/keys/7");
    fake.answer(204);
    CHECK(client.delete_deploy_key(kRepo, 7));
    CHECK(fake.requests.back().method == "DELETE");
    CHECK(fake.requests.back().target == "/repositories/5/keys/7");
  }
  SECTION("but nowhere else, and not for ever") {
    for (const auto* elsewhere :
         {"https://example.com/repos/alice/notes",
          "https://api.github.com.example/x",
          "//example.com/x",
          "/a b",
          ""}) {
      CAPTURE(elsewhere);
      const auto sent = fake.requests.size();
      moved(301, elsewhere);
      CHECK(error_of([&] {
              client.repository_access(kRepo);
            }).status == 301);
      CHECK(fake.requests.size() == sent + 1);
    }
    for (int i = 0; i < 4; ++i)
      moved(302, "/repos/alice/notes");
    CHECK(error_of([&] {
            client.repository_access(kRepo);
          }).status == 302);
    CHECK(fake.answers.empty());
  }
}

TEST_CASE("Access GitHub doesn't mention is unknown", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(200, R"({"id":5,"owner":{"id":1,"login":"alice"}})");
  CHECK(client.repository_access(kRepo) == github::RepositoryAccess::Unknown);
}

TEST_CASE("Only names GitHub could have go into a request's path", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  for (const auto* repo : {"notes", "alice/..", "alice/notes/keys", "alice/no tes", "alice/n?x=1"})
    CHECK_THROWS_AS(client.deploy_keys(repo), std::invalid_argument);
  for (const auto* login : {"", "bob/permission", "../x", "bob?a=1"})
    CHECK_THROWS_AS(client.permission(kRepo, login), std::invalid_argument);
  CHECK_THROWS_AS(client.issue_edited("notes", 1), std::invalid_argument);
  CHECK(fake.requests.empty());
}

TEST_CASE("Repository access comes from the account's permissions there", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  const auto access = [&](int status, const std::string& body) {
    fake.answer(status, body);
    return client.repository_access(kRepo);
  };
  using Access = github::RepositoryAccess;
  CHECK(access(200, R"({"permissions":{"admin":true,"push":true}})") == Access::Admin);
  CHECK(access(200, R"({"permissions":{"admin":false,"push":true}})") == Access::Write);
  CHECK(access(200, R"({"permissions":{"pull":true}})") == Access::Read);
  CHECK(access(404, "") == Access::NotVisible);
  CHECK(error_of([&] {
          access(403, "");
        }).kind == ErrorKind::Forbidden);
  CHECK(error_of([&] {
          access(200, "<html>");
        }).kind == ErrorKind::Unexpected);
  CHECK(fake.requests[0].target == "/repos/alice/notes");
  // Asked for anew each time, so an expired token can be replaced between requests.
  CHECK(fake.tokens[0] == "token-1");
  CHECK(fake.tokens[1] == "token-2");
}

TEST_CASE("Lists are read to their last page", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(200, keys_page(1, 100));
  fake.answer(200, keys_page(101, 3));
  CHECK(client.deploy_keys(kRepo).size() == 103);
  CHECK(fake.requests[1].target == "/repos/alice/notes/keys?per_page=100&page=2");

  // A failure part-way is a failure, never a short list.
  fake.answer(200, keys_page(1, 100));
  fake.answer(500);
  CHECK(error_of([&] {
          client.deploy_keys(kRepo);
        }).kind == ErrorKind::Unexpected);
}

TEST_CASE("Collaborators are invited, listed and removed", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(201, "{}");
  CHECK(client.invite(kRepo, "bob") == github::InviteResult::Invited);
  CHECK(fake.requests.back().method == "PUT");
  CHECK(fake.requests.back().target == "/repos/alice/notes/collaborators/bob");
  CHECK(json::parse(fake.requests.back().body) == json{{"permission", "push"}});
  fake.answer(204);
  CHECK(client.invite(kRepo, "bob") == github::InviteResult::AlreadyHasAccess);

  fake.answer(200, R"([{"id":1,"login":"alice"},{"id":2,"login":"bob"}])");
  const auto people = client.collaborators(kRepo);
  REQUIRE(people.size() == 2);
  CHECK(people[1].id == 2);
  CHECK(
      fake.requests.back().target ==
      "/repos/alice/notes/collaborators?affiliation=direct&per_page=100&page=1"
  );

  fake.answer(200, R"([{"id":42,"invitee":{"login":"carol"}},{"id":43,"invitee":null}])");
  const auto invitations = client.invitations(kRepo);
  REQUIRE(invitations.size() == 1);
  CHECK(invitations[0].id == 42);

  fake.answer(200, R"({"permission":"write"})");
  CHECK(client.permission(kRepo, "bob") == "write");
  fake.answer(200, R"({"id":2,"login":"bobby"})");
  CHECK(client.login_for(2) == "bobby");
  fake.answer(404);
  CHECK_FALSE(client.login_for(2).has_value());
  fake.answer(500);
  CHECK(error_of([&] {
          client.login_for(2);
        }).status == 500);

  for (const int status : {204, 404}) {
    fake.answer(status);
    CHECK_NOTHROW(client.remove_collaborator(kRepo, "bob"));
    fake.answer(status);
    CHECK_NOTHROW(client.cancel_invitation(kRepo, 42));
  }
  CHECK(fake.requests.back().target == "/repos/alice/notes/invitations/42");
  fake.answer(403);
  CHECK_THROWS_AS(client.remove_collaborator(kRepo, "bob"), github::GitHubError);
  fake.answer(403);
  CHECK_THROWS_AS(client.cancel_invitation(kRepo, 42), github::GitHubError);
}

TEST_CASE("Adding a deploy key again finds the one already there", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  const std::string in_use = R"({"errors":[{"message":"key is already in use"}]})";
  fake.answer(201, R"({"id":7,"title":"T","key":"ssh-ed25519 AAAA","read_only":false})");
  const auto added = client.add_deploy_key(kRepo, "T", "ssh-ed25519 AAAA");
  CHECK(added.id == 7);
  CHECK_FALSE(added.existing.has_value());
  CHECK(json::parse(fake.requests.back().body)["read_only"] == false);

  fake.answer(422, in_use);
  fake.answer(200, keys_page(1, 100));
  fake.answer(200, R"([{"id":107,"title":"Mine","key":"ssh-ed25519 AAAA","read_only":true}])");
  const auto again = client.add_deploy_key(kRepo, "T", "ssh-ed25519 AAAA me@laptop");
  CHECK(again.id == 107);
  REQUIRE(again.existing.has_value());
  CHECK(again.existing->title == "Mine");
  CHECK(again.existing->read_only);

  // On some other repository, it can never work here.
  fake.answer(422, in_use);
  fake.answer(200, "[]");
  const auto elsewhere = error_of([&] {
    client.add_deploy_key(kRepo, "T", "ssh-ed25519 AAAA");
  });
  CHECK(elsewhere.kind == ErrorKind::KeyInUse);
  fake.answer(422, R"({"message":"key is invalid"})");
  CHECK(error_of([&] {
          client.add_deploy_key(kRepo, "T", "x");
        }).kind == ErrorKind::Unexpected);

  fake.answer(204);
  CHECK(client.delete_deploy_key(kRepo, 7));
  fake.answer(404);
  CHECK_FALSE(client.delete_deploy_key(kRepo, 7));
  fake.answer(403);
  CHECK_THROWS_AS(client.delete_deploy_key(kRepo, 7), github::GitHubError);
}

TEST_CASE("Issues are filed, listed, read and closed", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(201, R"({"number":3})");
  CHECK(client.create_issue(kRepo, "Title", "Body", "holder:device-request") == 3);
  CHECK(
      json::parse(fake.requests.back().body) ==
      json{{"title", "Title"}, {"body", "Body"}, {"labels", {"holder:device-request"}}}
  );

  fake.answer(200, R"([
    {"number":3,"user":{"id":2,"login":"bob"},"state":"open","state_reason":null,
     "labels":[{"name":"holder:device-request"}],"body":null},
    {"number":4,"user":{"id":2,"login":"bob"},"state":"open","labels":[],"pull_request":{}},
    {"number":5,"user":null,"state":"open","labels":[],"body":"x"}])");
  const auto open = client.open_issues(kRepo, "holder:device-request");
  REQUIRE(open.size() == 2);
  CHECK(open[0].author.id == 2);
  CHECK(open[0].labels == std::vector<std::string>{"holder:device-request"});
  CHECK(open[0].body.empty());
  CHECK(open[1].author.id == 0);
  CHECK(
      fake.requests.back().target == "/repos/alice/notes/issues?state=open&labels="
                                     "holder%3Adevice-request&per_page=100&page=1"
  );

  const auto closed_as = [&](const std::string& reason) {
    fake.answer(
        200,
        R"({"number":3,"user":{"id":2,"login":"bob"},"state":"closed","labels":[],"state_reason":")" +
            reason + "\"}"
    );
    return client.issue(kRepo, 3);
  };
  CHECK(closed_as("completed").completed);
  CHECK_FALSE(closed_as("completed").open);
  CHECK_FALSE(closed_as("not_planned").completed);

  fake.answer(200, "{}");
  fake.answer(201, "{}");
  client.close_issue(kRepo, 3, "Done.", true);
  CHECK(json::parse(fake.requests.back().body)["body"] == "Done.");
  const auto close = fake.requests[fake.requests.size() - 2];
  CHECK(close.method == "PATCH");
  CHECK(json::parse(close.body)["state_reason"] == "completed");
  // No comment when it wasn't closed, so trying again leaves one, not two.
  const auto sent = fake.requests.size();
  fake.answer(500);
  CHECK_THROWS_AS(client.close_issue(kRepo, 3, "No.", false), github::GitHubError);
  CHECK(fake.requests.size() == sent + 1);
  // Closed is what matters, even if the comment fails.
  fake.answer(200, "{}");
  fake.answer(500);
  CHECK_NOTHROW(client.close_issue(kRepo, 3, "No.", false));
}

TEST_CASE("An issue passes as unedited only when GitHub clearly says so", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  const auto edited = [&](const std::string& body) {
    fake.answer(200, body);
    return client.issue_edited(kRepo, 3);
  };
  CHECK(edited(R"({"data":{"repository":{"issue":{"lastEditedAt":null}}}})") == false);
  CHECK(
      edited(R"({"data":{"repository":{"issue":{"lastEditedAt":"2026-12-06T01:00:00Z"}}}})") == true
  );
  CHECK_FALSE(edited(R"({"data":{"repository":null},"errors":[{"message":"x"}]})").has_value());
  CHECK_FALSE(edited(R"({"data":{"repository":{"issue":{}}}})").has_value());
  CHECK_FALSE(edited(R"({"data":{"repository":null}})").has_value());
  CHECK_FALSE(
      edited(R"({"data":{"repository":{"issue":{"lastEditedAt":null}}},"errors":[{}]})").has_value()
  );
  const auto variables = json::parse(fake.requests.back().body)["variables"];
  CHECK(variables == json{{"owner", "alice"}, {"repo", "notes"}, {"number", 3}});
}

TEST_CASE("GitHub requests go over verified TLS with the token in a header", "[github]") {
  holder::test::EnvGuard trust{"SSL_CERT_FILE", Server::certificate_file()};
  Server server(
      [](const Server::Request&) {
        return std::string("HTTP/1.1 403 Forbidden\r\nRetry-After: 60\r\n"
                           "X-RateLimit-Remaining: 0\r\nContent-Length: 2\r\n\r\n{}");
      },
      true
  );
  const auto send = github::https_transport({std::chrono::seconds(10), server.address()});
  const auto response = send({"POST", "/graphql", "{\"a\":1}"}, "secret");
  CHECK(response.status == 403);
  CHECK(response.body == "{}");
  CHECK(response.retry_after_seconds == 60);
  CHECK(response.rate_limit_used_up);
  send({"GET", "/user", ""}, "secret");
  server.stop();
  server.rethrow_error();

  REQUIRE(server.requests().size() == 2);
  const auto& post = server.requests()[0];
  CHECK(post["Host"] == "api.github.com");
  CHECK(post["Authorization"] == "Bearer secret");
  CHECK(post["User-Agent"] == "holder");
  CHECK(post["Accept"] == "application/vnd.github+json");
  CHECK(post.body() == "{\"a\":1}");
  CHECK(server.requests()[1].method_string() == "GET");
}

TEST_CASE("A GitHub connection that isn't trusted or doesn't answer fails", "[github]") {
  SECTION("untrusted certificate") {
    holder::test::EnvGuard trust{"SSL_CERT_FILE", "/nonexistent"};
    Server server(
        [](const Server::Request&) {
          return Server::response(200, "{}");
        },
        true
    );
    const auto send = github::https_transport({std::chrono::seconds(10), server.address()});
    CHECK_THROWS_AS(send({"GET", "/user", ""}, "secret"), github::TransportError);
    server.stop();
    CHECK(server.requests().empty());
  }
  SECTION("no answer in time") {
    // Accepts connections, as the system does for a listening socket, and never speaks.
    boost::asio::io_context context;
    boost::asio::ip::tcp::acceptor silent(context, {boost::asio::ip::make_address("127.0.0.1"), 0});
    const auto send = github::https_transport(
        {std::chrono::milliseconds(100), silent.local_endpoint()}
    );
    CHECK_THROWS_AS(send({"GET", "/user", ""}, "secret"), github::TransportError);
  }
}
