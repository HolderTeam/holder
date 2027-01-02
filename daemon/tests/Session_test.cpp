#include "api/Session.h"
#include "api/support/HttpBodyLimits.h"

#include "ai/Conversations.h"
#include "http_test_helpers.h"
#include "platform/Db.h"

#include <catch2/catch_test_macros.hpp>

#include <boost/asio.hpp>
#include <boost/beast/http.hpp>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <future>
#include <mutex>
#include <set>
#include <string>
#include <thread>

namespace {

using tcp = boost::asio::ip::tcp;

struct SocketPair {
  boost::asio::io_context ioc;
  boost::asio::executor_work_guard<boost::asio::io_context::executor_type> work_guard;
  tcp::socket client;
  tcp::socket server;
  std::thread io_thread;

  SocketPair()
      : work_guard(boost::asio::make_work_guard(ioc)),
        client(ioc),
        server(ioc) {
    tcp::acceptor acceptor(ioc, tcp::endpoint(boost::asio::ip::address_v4::loopback(), 0));
    client.connect(acceptor.local_endpoint());
    server = acceptor.accept();
    io_thread = std::thread([this]() {
      ioc.run();
    });
  }

  ~SocketPair() {
    boost::system::error_code ec;
    client.close(ec);
    ec.clear();
    server.close(ec);
    work_guard.reset();
    ioc.stop();
    if (io_thread.joinable()) {
      io_thread.join();
    }
  }
};

} // namespace

TEST_CASE(
    "Session generates distinct UUIDs with seeded and invalid seed settings",
    "[session][uuid]"
) {
  namespace http = boost::beast::http;
  const auto root = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(root / "holder.db");
  holder::test::create_project(db, "project", (root / "project").string());
  std::string seed = "1337";
  SECTION("a valid seed advances the generator between requests") {}
  SECTION("an invalid seed falls back to random UUID generation") { seed = "invalid"; }
  holder::test::EnvGuard seed_env("HOLDER_UUID_SEED", seed);
  boost::asio::io_context io;
  const std::string token = "uuid-test";
  std::set<std::string> ids;
  for (int i = 0; i < 2; ++i) {
    holder::api::Session::Request req{http::verb::post, "/ai/threads", 11};
    req.set(http::field::authorization, "Bearer " + token);
    req.body() = R"({"project_id":"project","title":"Generated thread"})";
    req.prepare_payload();
    const auto now = std::chrono::steady_clock::now();
    holder::api::Session::PreparedRequest
        prepared{tcp::socket(io), std::move(req), now, "/ai/threads", ""};
    holder::api::Session session(std::move(prepared), db, token, now, nullptr, nullptr);
    auto response = session.execute();
    REQUIRE(response.has_value());
    INFO(response->res.body());
    REQUIRE(response->res.result() == http::status::created);
    const auto id =
        nlohmann::json::parse(response->res.body()).at("data").at("thread_id").get<std::string>();
    REQUIRE(id.size() == 36);
    CHECK(id[14] == '4');
    CHECK(std::string("89ab").find(id[19]) != std::string::npos);
    CHECK(ids.insert(id).second);
    const auto stored = holder::ai::find_conversation(db, id);
    REQUIRE(stored.has_value());
    CHECK(stored->project_id == "project");
    CHECK(stored->title == "Generated thread");
  }
}

TEST_CASE("Session handles end_of_stream read and returns", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  pair.client.shutdown(tcp::socket::shutdown_send);

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());
}

TEST_CASE("Session handles generic read error and returns", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  // Send invalid HTTP bytes so beast reports a read error that is not end_of_stream.
  const std::array<char, 12> bad = {'n', 'o', 't', '-', 'h', 't', 't', 'p', '\r', '\n', '\r', '\n'};
  boost::asio::write(pair.client, boost::asio::buffer(bad));
  pair.client.shutdown(tcp::socket::shutdown_send);

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());
}

TEST_CASE("Session handles write error and returns", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  // Send a valid request, then force client-side RST so server write fails.
  const std::string req = "GET /health HTTP/1.1\r\n"
                          "Host: localhost\r\n"
                          "Authorization: Bearer testtoken\r\n"
                          "Connection: close\r\n"
                          "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));
  pair.client.set_option(boost::asio::socket_base::linger(true, 0));
  pair.client.close();

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());
}

TEST_CASE("Session handles normal request/response path", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  // No auth header: should produce a normal 401 response and hit final request log path.
  const std::string req = "GET /health HTTP/1.1\r\n"
                          "Host: localhost\r\n"
                          "Connection: close\r\n"
                          "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());

  boost::system::error_code ec;
  std::string response;
  std::array<char, 1024> buf{};
  for (;;) {
    const auto n = pair.client.read_some(boost::asio::buffer(buf), ec);
    if (ec) {
      break;
    }
    response.append(buf.data(), n);
  }
  REQUIRE(ec == boost::asio::error::eof);
  REQUIRE(response.find("401 Unauthorized") != std::string::npos);
}

TEST_CASE("Session bypasses bearer auth for the Google Drive OAuth callback route", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  // No Authorization header at all -- this is the browser hitting Google's redirect
  // directly, which never carries the daemon's own token (see Session.cpp's own comment
  // on this exact route). No pending OAuth attempt exists for "no-such-location", so this
  // should reach GoogleDriveOAuthRoutes' own "Connection expired" response, not a 401 --
  // proving the bypass is wired, without needing real Google credentials or a real
  // browser round trip.
  const std::string req =
      "GET /locations/no-such-location/oauth/google-drive/callback?state=x&code=y "
      "HTTP/1.1\r\n"
      "Host: localhost\r\n"
      "Connection: close\r\n"
      "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());

  boost::system::error_code ec;
  std::string response;
  std::array<char, 1024> buf{};
  for (;;) {
    const auto n = pair.client.read_some(boost::asio::buffer(buf), ec);
    if (ec) {
      break;
    }
    response.append(buf.data(), n);
  }
  REQUIRE(ec == boost::asio::error::eof);
  REQUIRE(response.find("401 Unauthorized") == std::string::npos);
  REQUIRE(response.find("Connection expired") != std::string::npos);
}

TEST_CASE("Session still requires bearer auth for other /locations routes", "[session]") {
  SocketPair pair;
  holder::platform::Db db;
  const std::string token = "testtoken";

  // A path that merely starts with /locations/ but isn't the callback's exact
  // .../oauth/google-drive/callback suffix must still hit the normal auth gate --
  // guards against the bypass in Session.cpp being accidentally broadened.
  const std::string req = "GET /locations/some-id/binding HTTP/1.1\r\n"
                          "Host: localhost\r\n"
                          "Connection: close\r\n"
                          "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));

  holder::api::Session session(
      std::move(pair.server),
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr
  );
  REQUIRE_NOTHROW(session.run());

  boost::system::error_code ec;
  std::string response;
  std::array<char, 1024> buf{};
  for (;;) {
    const auto n = pair.client.read_some(boost::asio::buffer(buf), ec);
    if (ec) {
      break;
    }
    response.append(buf.data(), n);
  }
  REQUIRE(ec == boost::asio::error::eof);
  REQUIRE(response.find("401 Unauthorized") != std::string::npos);
}

TEST_CASE("Session write_prepared_response cancel hook terminates in-flight write", "[session]") {
  namespace http = boost::beast::http;

  SocketPair pair;
  pair.client.set_option(boost::asio::socket_base::receive_buffer_size(1024));

  holder::api::Session::Request req;
  req.method(http::verb::get);
  req.target("/health");
  req.version(11);

  holder::api::Session::Response res;
  res.result(http::status::ok);
  res.version(11);
  res.set(http::field::content_type, "text/plain");
  res.keep_alive(false);
  res.body() = std::string(std::size_t{8} * 1024 * 1024, 'x');
  res.prepare_payload();

  holder::api::Session::PreparedResponse prepared{
      std::move(pair.server),
      std::move(req),
      std::move(res),
      std::chrono::steady_clock::now(),
      holder::api::Session::RequestLane::Foreground,
  };

  std::mutex mutex;
  std::condition_variable cv;
  holder::api::Session::IoHandlePtr active;
  bool done = false;

  auto future = std::async(std::launch::async, [&]() {
    holder::api::Session::write_prepared_response(
        std::move(prepared),
        [&](const holder::api::Session::IoHandlePtr& io_handle) {
          {
            std::lock_guard<std::mutex> lock(mutex);
            active = io_handle;
          }
          cv.notify_one();
        },
        [&](const holder::api::Session::IoHandlePtr&) {
          {
            std::lock_guard<std::mutex> lock(mutex);
            done = true;
          }
          cv.notify_one();
        }
    );
  });

  {
    std::unique_lock<std::mutex> lock(mutex);
    REQUIRE(cv.wait_for(lock, std::chrono::seconds(1), [&]() {
      return static_cast<bool>(active);
    }));
  }

  active->cancel();

  REQUIRE(future.wait_for(std::chrono::seconds(1)) == std::future_status::ready);

  {
    std::unique_lock<std::mutex> lock(mutex);
    REQUIRE(cv.wait_for(lock, std::chrono::seconds(1), [&]() {
      return done;
    }));
  }
}

TEST_CASE("Session prepare_request classifies card writes as save lane", "[session]") {
  for (const std::string target :
       {"/projects/project-123/cards/card-123",
        "/projects/project-123/cards",
        "/projects/project-123/cards/card-123/tags/work",
        "/ai/runs/run-1/cards",
        "/ai/runs/run-1/connections",
        "/ai/runs/run-1/plan",
        "/ai/runs/run-1/edit"}) {
    CAPTURE(target);
    SocketPair pair;
    const std::string req = (target.starts_with("/ai/") ? "POST " : "PATCH ") + target +
                            " HTTP/1.1\r\n"
                            "Host: localhost\r\n"
                            "Content-Length: 2\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "{}";
    boost::asio::write(pair.client, boost::asio::buffer(req));

    auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE(prepared.has_value());
    REQUIRE(prepared->path == target);
    REQUIRE(prepared->lane == holder::api::Session::RequestLane::Save);
  }
}

TEST_CASE("Session rejects oversized request bodies with HTTP 413", "[session]") {
  namespace http = boost::beast::http;
  using namespace holder::api::support;
  const auto reject = [](const std::string& target, std::size_t content_length) {
    CAPTURE(target, content_length);
    SocketPair pair;
    // A declared oversized body should be rejected before any body bytes arrive.
    const auto request = "POST " + target + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: " +
                         std::to_string(content_length) + "\r\nConnection: close\r\n\r\n";
    boost::asio::write(pair.client, boost::asio::buffer(request));
    pair.client.shutdown(tcp::socket::shutdown_send);
    const auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE_FALSE(prepared.has_value());

    boost::beast::flat_buffer buffer;
    http::response<http::string_body> response;
    http::read(pair.client, buffer, response);
    REQUIRE(response.result() == http::status::payload_too_large);
    CHECK(nlohmann::json::parse(response.body()).at("error").at("code") == "payload_too_large");
  };
  reject("/projects/project-123/translations", translation_save_body_limit + 1);
  reject("/projects/project-123/cards", default_request_body_limit + 1);
  reject("/text/tokenize", text_body_limit + 1);
  reject("/text/segment", text_body_limit + 1);
  reject("/text/keyphrases", text_body_limit + 1);
}

TEST_CASE("Session prepare_request classifies links reads as background lane", "[session]") {
  SocketPair pair;

  const std::string req = "GET /projects/project-123/cards/card-123/links HTTP/1.1\r\n"
                          "Host: localhost\r\n"
                          "Connection: close\r\n"
                          "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));

  auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
  REQUIRE(prepared.has_value());
  REQUIRE(prepared->path == "/projects/project-123/cards/card-123/links");
  REQUIRE(prepared->lane == holder::api::Session::RequestLane::Background);
}

TEST_CASE("Moving a card to another project holds up no saves", "[session]") {
  const auto lane = [](const std::string& path) {
    SocketPair pair;
    boost::asio::write(
        pair.client,
        boost::asio::buffer(
            "POST " + path + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n" +
            "Connection: close\r\n\r\n"
        )
    );
    auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE(prepared.has_value());
    return prepared->lane;
  };
  using Lane = holder::api::Session::RequestLane;
  CHECK(lane("/projects/project-123/cards/card-123/move-to-project") == Lane::Background);
  CHECK(lane("/projects/project-123/cards/card-123/move") == Lane::Save);
}

TEST_CASE("Session prepare_request classifies history reads as foreground lane", "[session]") {
  for (const auto& path :
       {"/projects/project-123/history", "/projects/project-123/history/cards/card-123"}) {
    SocketPair pair;
    const std::string req = "GET " + std::string(path) +
                            " HTTP/1.1\r\n"
                            "Host: localhost\r\n"
                            "Connection: close\r\n"
                            "\r\n";
    boost::asio::write(pair.client, boost::asio::buffer(req));

    auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE(prepared.has_value());
    REQUIRE(prepared->path == path);
    REQUIRE(prepared->lane == holder::api::Session::RequestLane::Foreground);
  }
}

TEST_CASE("Session prepare_request sorts sync, model and AI conversation requests", "[session]") {
  using Lane = holder::api::Session::RequestLane;
  for (const auto& [request, lane] : std::vector<std::pair<std::string, Lane>>{
           {"POST /projects/project-123/git/pull", Lane::Sync},
           {"POST /projects/project-123/git/push", Lane::Sync},
           {"POST /projects/project-123/git/sync", Lane::Sync},
           {"POST /projects/project-123/git/sync-if-due", Lane::Sync},
           {"POST /recovery-token/import", Lane::Sync},
           {"POST /projects/project-123/recovery-token/import", Lane::Foreground},
           {"POST /projects/project-123/git/test-remote", Lane::Background},
           {"POST /ai/runs", Lane::Model},
           {"POST /ai/nudges/evaluate", Lane::Background},
           {"GET /ai/threads", Lane::Foreground},
           {"GET /ai/messages", Lane::Foreground},
           {"GET /ai/runs", Lane::Foreground},
           {"GET /ai/runs/run-123", Lane::Foreground},
           {"GET /ai/runs/run-123/events", Lane::Background},
           {"GET /ai/status", Lane::Background},
           {"GET /ai/nudges", Lane::Background},
       }) {
    SocketPair pair;
    boost::asio::write(
        pair.client,
        boost::asio::buffer(
            request +
            " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}"
        )
    );
    const auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    INFO(request);
    REQUIRE(prepared.has_value());
    CHECK(prepared->lane == lane);
  }
}

TEST_CASE("Session prepare_request classifies term statistics as derived lane", "[session]") {
  for (const auto* path :
       {"/search/term-statistics",
        "/search/card-keyphrases",
        "/search/card-connections",
        "/search/similar-cards"}) {
    SocketPair pair;
    const std::string req = "POST " + std::string(path) +
                            " HTTP/1.1\r\n"
                            "Host: localhost\r\n"
                            "Content-Length: 2\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "{}";
    boost::asio::write(pair.client, boost::asio::buffer(req));

    auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE(prepared.has_value());
    REQUIRE(prepared->lane == holder::api::Session::RequestLane::Derived);
    CHECK(std::string(holder::api::Session::lane_name(prepared->lane)) == "derived");
  }
}

TEST_CASE("Session prepare_request classifies MCP derived tools as derived lane", "[session]") {
  const auto lane_for = [](const std::string& tool) {
    SocketPair pair;
    const std::string req = "POST /mcp HTTP/1.1\r\n"
                            "Host: localhost\r\n"
                            "Mcp-Name: " +
                            tool +
                            "\r\n"
                            "Content-Length: 2\r\n"
                            "Connection: close\r\n"
                            "\r\n"
                            "{}";
    boost::asio::write(pair.client, boost::asio::buffer(req));
    auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
    REQUIRE(prepared.has_value());
    return prepared->lane;
  };
  using Lane = holder::api::Session::RequestLane;
  CHECK(lane_for("get_term_statistics") == Lane::Derived);
  CHECK(lane_for("get_card_keyphrases") == Lane::Derived);
  CHECK(lane_for("suggest_card_connections") == Lane::Derived);
  CHECK(lane_for("find_similar_cards") == Lane::Derived);
  CHECK(lane_for("search_cards") == Lane::Foreground);
  // Encoded as the endpoint also accepts them.
  CHECK(lane_for("=?base64?Z2V0X3Rlcm1fc3RhdGlzdGljcw==?=") == Lane::Derived);
  CHECK(lane_for("=?base64?Z2V0X2NhcmRfa2V5cGhyYXNlcw==?=") == Lane::Derived);
  CHECK(lane_for("=?base64?c2VhcmNoX2NhcmRz?=") == Lane::Foreground);
}

TEST_CASE("Session prepare_request classifies project reads as foreground lane", "[session]") {
  SocketPair pair;

  const std::string req = "GET /projects HTTP/1.1\r\n"
                          "Host: localhost\r\n"
                          "Connection: close\r\n"
                          "\r\n";
  boost::asio::write(pair.client, boost::asio::buffer(req));

  auto prepared = holder::api::Session::prepare_request(std::move(pair.server));
  REQUIRE(prepared.has_value());
  REQUIRE(prepared->path == "/projects");
  REQUIRE(prepared->lane == holder::api::Session::RequestLane::Foreground);
}
