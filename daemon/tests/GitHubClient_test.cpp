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
              client.repository_info(kRepo);
            }).status == 301);
      CHECK(fake.requests.size() == sent + 1);
    }
    for (int i = 0; i < 4; ++i)
      moved(302, "/repos/alice/notes");
    CHECK(error_of([&] {
            client.repository_info(kRepo);
          }).status == 302);
    CHECK(fake.answers.empty());
  }
}

TEST_CASE("Access GitHub doesn't mention is unknown", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(200, R"({"id":5,"owner":{"id":1,"login":"alice"}})");
  CHECK(client.repository_info(kRepo).access == github::RepositoryAccess::Unknown);
}

TEST_CASE("Only names GitHub could have go into a request's path", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  for (const auto* repo : {"notes", "alice/..", "alice/notes/keys", "alice/no tes", "alice/n?x=1"})
    CHECK_THROWS_AS(client.deploy_keys(repo), std::invalid_argument);
  for (const auto* login : {"", "bob/permission", "../x", "bob?a=1"})
    CHECK_THROWS_AS(client.permission(kRepo, login), std::invalid_argument);
  CHECK(fake.requests.empty());
}

TEST_CASE("Repository access comes from the account's permissions there", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  const auto access = [&](int status, const std::string& body) {
    fake.answer(status, body);
    return client.repository_info(kRepo).access;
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

TEST_CASE("Deploy keys are listed and deleted", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  fake.answer(200, keys_page(1, 100));
  fake.answer(200, R"([{"id":107,"title":"Mine","key":"ssh-ed25519 AAAA","read_only":true}])");
  const auto keys = client.deploy_keys(kRepo);
  REQUIRE(keys.size() == 101);
  CHECK(keys.back().id == 107);
  CHECK(keys.back().title == "Mine");
  fake.answer(204);
  CHECK(client.delete_deploy_key(kRepo, 7));
  fake.answer(404);
  CHECK_FALSE(client.delete_deploy_key(kRepo, 7));
  fake.answer(403);
  CHECK_THROWS_AS(client.delete_deploy_key(kRepo, 7), github::GitHubError);
}

TEST_CASE("A GitHub repository is recognised in a project's remote", "[github]") {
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

TEST_CASE("A used-up limit says when it starts afresh", "[github]") {
  holder::test::EnvGuard trust{"SSL_CERT_FILE", Server::certificate_file()};
  std::string headers;
  const auto retry_after = [&] {
    Server server(
        [&](const Server::Request&) {
          return "HTTP/1.1 403 Forbidden\r\n" + headers + "Content-Length: 2\r\n\r\n{}";
        },
        true
    );
    const auto send = github::https_transport({std::chrono::seconds(10), server.address()});
    const auto response = send({"GET", "/user", ""}, "secret");
    server.stop();
    server.rethrow_error();
    return response.retry_after_seconds;
  };
  const auto resets_in = [](long long seconds) {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    return "X-RateLimit-Reset: " + std::to_string(now + seconds) + "\r\n";
  };
  headers = "X-RateLimit-Remaining: 0\r\n" + resets_in(1800);
  const auto wait = retry_after();
  REQUIRE(wait.has_value());
  CHECK(*wait > 1700);
  CHECK(*wait <= 1801);
  // The wait GitHub asks for outright comes first.
  headers += "Retry-After: 60\r\n";
  CHECK(retry_after() == 60);
  // A clock that's wrong doesn't stop the checks for days.
  headers = "X-RateLimit-Remaining: 0\r\n" + resets_in(900000);
  CHECK(retry_after() == 3600);
  headers = "X-RateLimit-Remaining: 0\r\n" + resets_in(-900);
  CHECK(retry_after() == 0);
  // Not used up, or not a time.
  headers = "X-RateLimit-Remaining: 7\r\n" + resets_in(1800);
  CHECK_FALSE(retry_after().has_value());
  headers = "X-RateLimit-Remaining: 0\r\nX-RateLimit-Reset: soon\r\n";
  CHECK_FALSE(retry_after().has_value());
}

TEST_CASE("Two names are one repository when a rename joins them", "[github]") {
  FakeGitHub fake;
  auto client = fake.client();
  CHECK(client.same_repository("alice/notes", "Alice/Notes"));
  CHECK_FALSE(client.same_repository("alice/notes", "not a name"));
  CHECK(fake.requests.empty());
  fake.answer(200, R"({"full_name":"alice/journal"})");
  fake.answer(200, R"({"full_name":"alice/journal"})");
  CHECK(client.same_repository("alice/notes", "alice/journal"));
  fake.answer(200, R"({"full_name":"alice/notes"})");
  fake.answer(404);
  CHECK_FALSE(client.same_repository("alice/notes", "alice/other"));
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
