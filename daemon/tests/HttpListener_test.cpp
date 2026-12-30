#include "http_test_helpers.h"

#include "api/Listener.h"
#include "card/CardStore.h"
#include "git/RepoLocks.h"
#include "index/FtsIndexer.h"
#include "llm/LocalModelRunner.h"
#include "llm/LocalRunnerClient.h"
#include "llm/RunnerRegistry.h"
#include "platform/Signal.h"
#include "privacy/SecretStore.h"
#include "project/ProjectRepo.h"

#include <atomic>
#include <boost/asio.hpp>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <future>
#include <latch>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using holder::test::create_project;
using holder::test::make_temp_dir;
using holder::test::open_db_with_schema;
using holder::test::wait_for_http_listener;

namespace {

// A secret store whose reads and removals run the test's hooks, so that tests can hold real
// routes open: GET /locations?project_id=P reads P's preferred location (foreground lane), and
// DELETE /ai/providers/credentials/P removes P's key (background lane).
class HookedSecretStore final : public holder::privacy::SecretStore {
 public:
  std::function<std::optional<holder::privacy::StoredSecret>(const std::string& account)> on_get;
  std::function<void(const std::string& account)> on_remove;

  std::optional<holder::privacy::StoredSecret> get(const std::string&, const std::string& account)
      const override {
    return on_get ? on_get(account) : std::nullopt;
  }
  std::vector<holder::privacy::SecretMetadata> list(const std::string&) const override {
    return {};
  }
  void set(
      const std::string&,
      const std::string&,
      const std::string&,
      const std::string&,
      long long,
      long long
  ) override {}
  void remove(const std::string&, const std::string& account) override {
    if (on_remove) on_remove(account);
  }
};

// Holds requests open until the test lets them go, so that a test can check what else gets through
// meanwhile without timing it. The limit only ends a test that would otherwise hang.
class HeldRequests {
 public:
  void hold() {
    std::unique_lock lock(mutex_);
    ++started_;
    changed_.notify_all();
    changed_.wait_for(lock, kLimit, [this] {
      return released_;
    });
    ++finished_;
  }
  bool wait_until_started(int count) {
    std::unique_lock lock(mutex_);
    return changed_.wait_for(lock, kLimit, [this, count] {
      return started_ >= count;
    });
  }
  int finished() {
    std::lock_guard lock(mutex_);
    return finished_;
  }
  void release() {
    std::lock_guard lock(mutex_);
    released_ = true;
    changed_.notify_all();
  }

 private:
  static constexpr std::chrono::seconds kLimit{10};
  std::mutex mutex_;
  std::condition_variable changed_;
  int started_ = 0;
  int finished_ = 0;
  bool released_ = false;
};

boost::asio::ip::tcp::socket connect_test_socket(
    boost::asio::io_context& ioc,
    const std::string& bind,
    unsigned short port
) {
  using tcp = boost::asio::ip::tcp;
  tcp::resolver resolver(ioc);
  auto endpoints = resolver.resolve(bind, std::to_string(port));
  tcp::socket socket(ioc);
  boost::asio::connect(socket, endpoints);
  return socket;
}

void write_raw_request(boost::asio::ip::tcp::socket& socket, const std::string& request) {
  boost::asio::write(socket, boost::asio::buffer(request));
}

/** Ensures listener.stop() and the runner thread's join() always run, even when a REQUIRE
 * fails partway through a test and unwinds the stack before reaching the test's own trailing
 * stop()/join() calls. Without this, std::thread's destructor calls std::terminate()
 * unconditionally on a still-joinable thread -- so an ordinary assertion failure crashed the
 * whole test process (visible as "Subprocess aborted" from CTest) instead of reporting a clean
 * failure. listener.stop() is idempotent (guarded by compare_exchange_strong), so a test that
 * still calls it explicitly before this guard destructs is unaffected. */
class ListenerRunGuard {
 public:
  ListenerRunGuard(holder::api::Listener& listener, std::thread thread)
      : listener_(listener),
        thread_(std::move(thread)) {}

  ListenerRunGuard(const ListenerRunGuard&) = delete;
  ListenerRunGuard& operator=(const ListenerRunGuard&) = delete;

  ~ListenerRunGuard() {
    listener_.stop();
    if (thread_.joinable()) thread_.join();
  }

 private:
  holder::api::Listener& listener_;
  std::thread thread_;
};

} // namespace

TEST_CASE(
    "HTTP request size limits preserve pagination and isolate rejected connections",
    "[http][listener]"
) {
  namespace http = boost::beast::http;
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  create_project(db, "p", (dir / "repo").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore store(db, &fts);
  const std::string first = "00000000-0000-4000-8000-000000000001";
  const std::string second = "00000000-0000-4000-8000-000000000002";
  holder::test::create_card_fixture(store, first, "p", "one", "one", 10);
  holder::test::create_card_fixture(store, second, "p", "two", "two", 20);

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, &store, &fts);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }
  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard guard(server, signals);

  const auto list = [&](const std::string& query) {
    return holder::test::http_json_request(
               bound.bind,
               bound.port,
               token,
               http::verb::get,
               "/projects/p/cards?limit=1" + query,
               nullptr,
               http::status::ok
    )
        .at("data");
  };
  const auto rejected = [&](const std::string& request, http::status status, const char* code) {
    boost::asio::io_context ioc;
    auto socket = connect_test_socket(ioc, bound.bind, bound.port);
    write_raw_request(socket, request);
    boost::beast::flat_buffer buffer;
    http::response<http::string_body> response;
    http::read(socket, buffer, response);
    REQUIRE(response.result() == status);
    CHECK(response[http::field::content_type] == "application/json");
    CHECK_FALSE(response.keep_alive());
    const auto payload = nlohmann::json::parse(response.body());
    CHECK(payload.at("ok") == false);
    CHECK(payload.at("error").at("code") == code);
    CHECK(payload.at("error").at("message").is_string());
    boost::system::error_code ec;
    char extra;
    CHECK(socket.read_some(boost::asio::buffer(&extra, 1), ec) == 0);
    CHECK((ec == boost::asio::error::eof || ec == boost::asio::error::connection_reset));

    CHECK(list("").at("items").at(0).at("card_id") == first);
  };

  SECTION("An 8,192-character cursor returns the next page") {
    const auto cursor = list("").at("next_cursor").get<std::string>();
    REQUIRE(cursor.size() < 8192);
    REQUIRE(cursor.size() % 2 == 0);
    // Pad the cursor's hex-encoded JSON with trailing whitespace, preserving its page position.
    // Percent-encode the padding on the wire as well.
    std::string query = "&cursor=" + cursor;
    for (auto size = cursor.size(); size < 8192; size += 2) {
      query += "%32%30";
    }
    const auto page = list(query);
    REQUIRE(page.at("items").size() == 1);
    CHECK(page.at("items").at(0).at("card_id") == second);
    CHECK(page.at("next_cursor").is_null());
  }

  SECTION("A target one byte over 128 KiB receives 414") {
    rejected(
        "GET /" + std::string(std::size_t{128} * 1024, 'x') +
            " HTTP/1.1\r\nHost: localhost\r\n\r\n",
        http::status::uri_too_long,
        "uri_too_long"
    );
  }

  SECTION("An oversized request line receives 414 without a line terminator") {
    rejected(
        "GET /" + std::string(128 * 1024 + 64 - 5, 'x'),
        http::status::uri_too_long,
        "uri_too_long"
    );
  }

  SECTION("The header budget is independent of the request line") {
    const std::string line = "GET /health HTTP/1.1\r\n";
    const std::string fields = "Host: localhost\r\nAuthorization: Bearer " + token +
                               "\r\nX-Padding: ";
    const std::string padding(std::size_t{16} * 1024 - fields.size() - 4, 'x');
    boost::asio::io_context ioc;
    auto socket = connect_test_socket(ioc, bound.bind, bound.port);
    write_raw_request(socket, line + fields + padding + "\r\n\r\n");
    boost::beast::flat_buffer buffer;
    http::response<http::string_body> response;
    http::read(socket, buffer, response);
    REQUIRE(response.result() == http::status::ok);

    rejected(
        line + fields + padding + "x\r\n\r\n",
        http::status::request_header_fields_too_large,
        "request_header_fields_too_large"
    );
  }
}

TEST_CASE("Listener start fails when port already in use", "[listener]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);

  const std::string token = "testtoken";
  holder::api::HttpServer server1("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::api::HttpServer::BoundInfo bound;
  try {
    bound = server1.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::api::HttpServer server2("127.0.0.1", bound.port, db, token, nullptr, nullptr);
  REQUIRE_THROWS(server2.start());
}

TEST_CASE("HttpServer run throws if start was not called", "[listener]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);

  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr);
  holder::core::SignalHandler signals;
  REQUIRE_THROWS(server.run(signals));
}

TEST_CASE("Slow background route does not block foreground route", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  HeldRequests slow_requests;

  HookedSecretStore secrets;
  secrets.on_remove = [&slow_requests](const std::string&) {
    slow_requests.hold();
  };

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      &secrets
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  auto slow_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::delete_,
        "/ai/providers/credentials/slow"
    );
  });

  REQUIRE(slow_requests.wait_until_started(1));

  const auto fast = holder::test::http_request_raw(
      bound.bind,
      bound.port,
      token,
      http::verb::get,
      "/locations?project_id=fast"
  );
  REQUIRE(fast.status == http::status::ok);
  REQUIRE(slow_requests.finished() == 0);
  slow_requests.release();

  const auto slow = slow_future.get();
  REQUIRE(slow.status == http::status::ok);

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE("Slow background route does not block save lane route", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  HeldRequests slow_requests;

  HookedSecretStore secrets;
  secrets.on_remove = [&slow_requests](const std::string&) {
    slow_requests.hold();
  };

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      &secrets
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  auto slow_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::delete_,
        "/ai/providers/credentials/slow"
    );
  });

  REQUIRE(slow_requests.wait_until_started(1));

  const auto saved = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::patch,
      "/projects/proj-1/cards/save-test",
      // The card does not exist, so the save fails at once; only its lane matters here.
      nlohmann::json{{"content", "x"}},
      http::status::not_found
  );
  REQUIRE(saved["ok"] == false);
  REQUIRE(slow_requests.finished() == 0);
  slow_requests.release();

  const auto slow = slow_future.get();
  REQUIRE(slow.status == http::status::ok);

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE("Listener worker-owned DB handles support concurrent mixed request load", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  create_project(db, "proj-1", (dir / "project").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);
  holder::test::EnvGuard fake_runner_env("HOLDER_MODEL_RUNNER_FAKE", "1");
  holder::llm::RunnerRegistry runner_registry(&db, nullptr);
  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      &card_store,
      &fts,
      nullptr,
      nullptr,
      &runner_registry
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  for (int i = 1; i <= 3; ++i) {
    const auto card_id = "card-" + std::to_string(i);
    holder::test::create_card_fixture(
        card_store,
        card_id,
        "proj-1",
        "Card " + std::to_string(i),
        "start",
        i
    );
  }

  auto list_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/projects/proj-1/cards?parent=roots"
    );
  });
  auto project_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/projects"
    );
  });
  auto status_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/ai/status"
    );
  });
  auto runner_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::post,
        "/ai/runners",
        nlohmann::json{
            {"name", "Concurrent Runner"},
            {"kind", "ollama"},
            {"base_url", "http://concurrent:11434"},
        }
    );
  });

  auto card_future = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/projects/proj-1/cards/card-1"
    );
  });

  const auto listed_response = list_future.get();
  const auto projects_response = project_future.get();
  const auto status_response = status_future.get();
  const auto runner_response = runner_future.get();
  const auto card_response = card_future.get();

  REQUIRE(listed_response.status == http::status::ok);
  REQUIRE(projects_response.status == http::status::ok);
  REQUIRE(status_response.status == http::status::ok);
  REQUIRE(runner_response.status == http::status::created);
  REQUIRE(card_response.status == http::status::ok);

  const auto listed = nlohmann::json::parse(listed_response.body);
  const auto projects = nlohmann::json::parse(projects_response.body);
  const auto status = nlohmann::json::parse(status_response.body);
  const auto runner = nlohmann::json::parse(runner_response.body);
  const auto card = nlohmann::json::parse(card_response.body);

  REQUIRE(listed["ok"] == true);
  REQUIRE(listed["data"]["items"].is_array());
  REQUIRE(projects["ok"] == true);
  REQUIRE(projects["data"].is_array());
  REQUIRE(status["ok"] == true);
  REQUIRE(status["data"]["runners"].is_array());
  REQUIRE(runner["ok"] == true);
  REQUIRE(runner["data"]["runner_id"].get<std::string>().rfind("manual-", 0) == 0);
  REQUIRE(card["ok"] == true);
  REQUIRE(card["data"]["card_id"] == "card-1");

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE("Listener stop cancels in-flight ingress read and returns promptly", "[listener]") {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::platform::Db db;
  db.open(db_path);
  const std::string token = "testtoken";
  holder::api::Listener
      listener("127.0.0.1", 0, db, token, std::chrono::steady_clock::now(), nullptr, nullptr);
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&listener, &signals]() {
    listener.run(signals);
  });
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  boost::asio::io_context ioc;
  tcp::resolver resolver(ioc);
  auto endpoints = resolver.resolve(bound.bind, std::to_string(bound.port));
  tcp::socket socket(ioc);
  boost::asio::connect(socket, endpoints);

  const std::string partial_request = "GET /health HTTP/1.1\r\n"
                                      "Host: " +
                                      bound.bind + "\r\n";
  boost::asio::write(socket, boost::asio::buffer(partial_request));

  for (int i = 0; i < 50 && listener.active_read_socket_count() < 1; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(listener.active_read_socket_count() >= 1);

  listener.stop();
  REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
  run_future.get();
}

TEST_CASE("Listener stop closes queued ingress sockets and returns promptly", "[listener]") {
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::platform::Db db;
  db.open(db_path);
  const std::string token = "testtoken";
  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 0;
  concurrency.save_workers = 1;
  concurrency.general_workers = 1;
  concurrency.writer_workers = 1;

  holder::api::Listener listener(

      "127.0.0.1",

      0,

      db,

      token,

      std::chrono::steady_clock::now(),

      nullptr,

      nullptr,

      nullptr,

      nullptr,

      nullptr,

      concurrency

  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&listener, &signals]() {
    listener.run(signals);
  });
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  boost::asio::io_context ioc;
  tcp::resolver resolver(ioc);
  auto endpoints = resolver.resolve(bound.bind, std::to_string(bound.port));
  tcp::socket queued_socket(ioc);
  boost::asio::connect(queued_socket, endpoints);

  const std::string partial_request = "GET /health HTTP/1.1\r\n"
                                      "Host: " +
                                      bound.bind + "\r\n";
  boost::asio::write(queued_socket, boost::asio::buffer(partial_request));

  for (int i = 0; i < 50 && listener.pending_socket_count() < 1; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(listener.pending_socket_count() >= 1);

  listener.stop();
  REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
  run_future.get();
}

TEST_CASE("Listener test hook can enqueue a pending socket", "[listener]") {
  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::platform::Db db;
  db.open(db_path);

  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 0;
  concurrency.save_workers = 1;
  concurrency.general_workers = 1;
  concurrency.writer_workers = 1;
  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      concurrency
  );

  listener.enqueue_pending_socket_for_test();
  REQUIRE(listener.pending_socket_count() == 1);

  listener.stop();
  REQUIRE(listener.pending_socket_count() == 0);
}

TEST_CASE("Listener drops accepted sockets when ingress queue is full", "[listener]") {
  using namespace std::chrono_literals;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::platform::Db db;
  db.open(db_path);

  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 0;
  concurrency.save_workers = 1;
  concurrency.general_workers = 1;
  concurrency.writer_workers = 1;
  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      concurrency
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  // With ingress workers disabled, prefill the queue so the next real connection
  // exercises the accept loop's overflow path regardless of startup timing.
  for (int i = 0; i < 64; ++i) {
    listener.enqueue_pending_socket_for_test();
  }
  REQUIRE(listener.pending_socket_count() == 64);

  holder::core::SignalHandler signals;
  ListenerRunGuard guard(listener, std::thread([&] {
                           listener.run(signals);
                         }));
  boost::asio::io_context ioc;
  const auto overflow_socket = connect_test_socket(ioc, bound.bind, bound.port);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (listener.dropped_socket_count_for_test() == 0 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  REQUIRE(listener.dropped_socket_count_for_test() == 1);
  CHECK(listener.pending_socket_count() == 64);
}

TEST_CASE("Listener rejects background requests when lane queue is full", "[listener]") {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);

  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 1;
  concurrency.save_workers = 1;
  concurrency.general_workers = 0;
  concurrency.writer_workers = 1;
  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      concurrency
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&listener, &signals]() {
    listener.run(signals);
  });
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  boost::asio::io_context ioc;
  std::vector<tcp::socket> sockets;
  sockets.reserve(64);
  const std::string queued_request = "GET /ai/queued HTTP/1.1\r\n"
                                     "Host: " +
                                     bound.bind +
                                     "\r\n"
                                     "Authorization: Bearer " +
                                     token +
                                     "\r\n"
                                     "Connection: close\r\n"
                                     "\r\n";
  // One connection at a time, waiting for each request to reach the lane queue. Sending all 64
  // at once races the single ingress worker: together with the readiness probe's connection
  // they can exceed the 64 accepted sockets allowed to wait, and one is dropped.
  for (std::size_t i = 0; i < 64; ++i) {
    sockets.emplace_back(connect_test_socket(ioc, bound.bind, bound.port));
    write_raw_request(sockets.back(), queued_request);
    for (int wait = 0; wait < 500 && listener.background_queue_count() < i + 1; ++wait) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(listener.background_queue_count() == i + 1);
  }
  REQUIRE(listener.background_queue_count() == 64);

  const auto overflow = holder::test::http_request_raw(
      bound.bind,
      bound.port,
      token,
      http::verb::get,
      "/ai/overflow"
  );
  REQUIRE(overflow.status == http::status::service_unavailable);
  REQUIRE(overflow.body.find("server_busy") != std::string::npos);

  listener.stop();
  REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
  run_future.get();
}

TEST_CASE("Derived requests queue on a lane of their own, and saves are user work", "[listener]") {
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");

  // No save or derived workers: requests stay queued where the listener put them.
  holder::api::ConcurrencyProfile concurrency;
  concurrency.save_workers = 0;
  concurrency.general_workers = 1;
  concurrency.derived_workers = 0;

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      concurrency
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&listener, &signals]() {
    listener.run(signals);
  });
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  const auto request = [&](const std::string& line) {
    return line + " HTTP/1.1\r\nHost: " + bound.bind + "\r\nAuthorization: Bearer " + token +
           "\r\nContent-Type: application/json\r\nContent-Length: 2\r\nConnection: "
           "close\r\n\r\n{}";
  };
  boost::asio::io_context ioc;
  auto derived = connect_test_socket(ioc, bound.bind, bound.port);
  write_raw_request(derived, request("POST /search/term-statistics"));
  for (int i = 0; i < 50 && listener.derived_queue_count() < 1; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(listener.derived_queue_count() == 1);
  CHECK(listener.background_queue_count() == 0);
  // Derived work waiting is not people's work.
  CHECK_FALSE(listener.user_work_waiting());

  auto save = connect_test_socket(ioc, bound.bind, bound.port);
  write_raw_request(save, request("PATCH /projects/proj-1/cards/save-test"));
  for (int i = 0; i < 50 && listener.save_queue_count() < 1; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(listener.save_queue_count() == 1);
  CHECK(listener.user_work_waiting());

  listener.stop();
  REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
  run_future.get();
}

TEST_CASE("Listener stop closes queued save requests and queued responses", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);

  SECTION("queued save requests are closed during stop") {
    holder::api::ConcurrencyProfile concurrency;
    concurrency.io_threads = 1;
    concurrency.ingress_workers = 1;
    concurrency.save_workers = 0;
    concurrency.general_workers = 1;
    concurrency.writer_workers = 1;

    const std::string token = "testtoken";
    holder::api::Listener listener(
        "127.0.0.1",
        0,
        db,
        token,
        std::chrono::steady_clock::now(),
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        concurrency
    );
    holder::api::Listener::BoundInfo bound;
    try {
      bound = listener.start();
    } catch (const std::exception& ex) {
      SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
    }

    holder::core::SignalHandler signals;
    auto run_future = std::async(std::launch::async, [&listener, &signals]() {
      listener.run(signals);
    });
    REQUIRE(wait_for_http_listener(bound.bind, bound.port));

    boost::asio::io_context ioc;
    auto socket = connect_test_socket(ioc, bound.bind, bound.port);
    const std::string save_request = "PATCH /projects/proj-1/cards/save-test HTTP/1.1\r\n"
                                     "Host: " +
                                     bound.bind +
                                     "\r\n"
                                     "Authorization: Bearer " +
                                     token +
                                     "\r\n"
                                     "Content-Type: application/json\r\n"
                                     "Content-Length: 2\r\n"
                                     "Connection: close\r\n"
                                     "\r\n{}";
    write_raw_request(socket, save_request);

    for (int i = 0; i < 50 && listener.save_queue_count() < 1; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(listener.save_queue_count() >= 1);

    listener.stop();
    REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
    run_future.get();
  }

  SECTION("queued responses are closed during stop") {
    holder::api::ConcurrencyProfile concurrency;
    concurrency.io_threads = 1;
    concurrency.ingress_workers = 1;
    concurrency.save_workers = 1;
    concurrency.general_workers = 1;
    concurrency.writer_workers = 0;

    const std::string token = "testtoken";
    holder::api::Listener listener(
        "127.0.0.1",
        0,
        db,
        token,
        std::chrono::steady_clock::now(),
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        concurrency
    );
    holder::api::Listener::BoundInfo bound;
    try {
      bound = listener.start();
    } catch (const std::exception& ex) {
      SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
    }

    holder::core::SignalHandler signals;
    auto run_future = std::async(std::launch::async, [&listener, &signals]() {
      listener.run(signals);
    });
    REQUIRE(wait_for_http_listener(bound.bind, bound.port));

    boost::asio::io_context ioc;
    auto socket = connect_test_socket(ioc, bound.bind, bound.port);
    const std::string request = "GET /health HTTP/1.1\r\n"
                                "Host: " +
                                bound.bind +
                                "\r\n"
                                "Authorization: Bearer " +
                                token +
                                "\r\n"
                                "Connection: close\r\n"
                                "\r\n";
    write_raw_request(socket, request);

    for (int i = 0; i < 50 && listener.response_queue_count() < 1; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    REQUIRE(listener.response_queue_count() >= 1);

    listener.stop();
    REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
    run_future.get();
  }
}

TEST_CASE("Listener stop drops queued background work and returns promptly", "[listener]") {
  using Clock = std::chrono::steady_clock;
  const auto started_at = Clock::now();
  const auto record = [started_at](const char* event) {
    const auto now = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - started_at);
    std::fprintf(
        stderr,
        "listener shutdown test +%lld ms: %s\n",
        static_cast<long long>(elapsed.count()),
        event
    );
    std::fflush(stderr);
    return now;
  };

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  holder::platform::Db db;
  db.open(db_path);
  std::promise<void> foreground_started;
  auto foreground_entered = foreground_started.get_future();
  std::latch foreground_gate{1};
  std::atomic<int> background_runs{0};

  HookedSecretStore secrets;
  secrets.on_get = [&](const std::string&) -> std::optional<holder::privacy::StoredSecret> {
    foreground_started.set_value();
    foreground_gate.wait();
    record("foreground handler completed");
    return std::nullopt;
  };
  secrets.on_remove = [&background_runs](const std::string&) {
    background_runs.fetch_add(1);
  };

  const std::string token = "testtoken";
  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 1;
  concurrency.save_workers = 1;
  concurrency.general_workers = 1;
  concurrency.writer_workers = 1;

  holder::api::Listener listener(

      "127.0.0.1",

      0,

      db,

      token,

      std::chrono::steady_clock::now(),

      nullptr,

      nullptr,

      &secrets,

      nullptr,

      nullptr,

      concurrency

  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&]() {
    listener.run(signals);
    record("listener run completed");
  });
  // Destroy this before the run future can wait for the general worker during unwinding.
  struct ShutdownGuard {
    holder::api::Listener& listener;
    std::latch& gate;
    bool released = false;

    void release_foreground() {
      if (!released) {
        gate.count_down();
        released = true;
      }
    }

    ~ShutdownGuard() {
      release_foreground();
      listener.stop();
    }
  } shutdown{listener, foreground_gate};
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  boost::asio::io_context ioc;
  const auto headers = "Host: " + bound.bind + "\r\nAuthorization: Bearer " + token +
                       "\r\nConnection: close\r\n\r\n";
  auto foreground_socket = connect_test_socket(ioc, bound.bind, bound.port);
  write_raw_request(foreground_socket, "GET /locations?project_id=slow HTTP/1.1\r\n" + headers);
  REQUIRE(foreground_entered.wait_for(std::chrono::seconds(3)) == std::future_status::ready);

  auto background_socket = connect_test_socket(ioc, bound.bind, bound.port);
  write_raw_request(
      background_socket,
      "DELETE /ai/providers/credentials/queued HTTP/1.1\r\n" + headers
  );

  const auto queue_deadline = Clock::now() + std::chrono::seconds(3);
  while (listener.background_queue_count() == 0 && Clock::now() < queue_deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(listener.background_queue_count() >= 1);
  record("background request observed queued");

  record("stop entered");
  listener.stop();
  const auto stopped_at = record("stop returned");
  record("releasing foreground handler");
  shutdown.release_foreground();
  const auto status = run_future.wait_until(stopped_at + std::chrono::seconds(3));
  if (status != std::future_status::ready) record("listener run missed its shutdown deadline");
  REQUIRE(status == std::future_status::ready);
  run_future.get();
  REQUIRE(background_runs.load() == 0);
}

TEST_CASE("Listener stop cancels in-flight writer response and returns promptly", "[listener]") {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  std::atomic<int> route_started{0};

  const std::string payload(std::size_t{2} * 1024 * 1024, 'x');
  HookedSecretStore secrets;
  // The preferred location ID is the response's large payload.
  secrets.on_get = [&route_started, &payload](const std::string&) {
    route_started.fetch_add(1);
    return std::optional<holder::privacy::StoredSecret>(holder::privacy::StoredSecret{{}, payload});
  };

  const std::string token = "testtoken";
  holder::api::ConcurrencyProfile concurrency;
  concurrency.io_threads = 1;
  concurrency.ingress_workers = 1;
  concurrency.save_workers = 1;
  concurrency.general_workers = 1;
  concurrency.writer_workers = 1;

  holder::api::Listener listener(

      "127.0.0.1",

      0,

      db,

      token,

      std::chrono::steady_clock::now(),

      nullptr,

      nullptr,

      &secrets,

      nullptr,

      nullptr,

      concurrency

  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  // A non-reading client with a tiny receive window keeps the response in the writer.
  // Windows also needs a zero send buffer: otherwise its overlapped sends complete at once.
  listener.set_accepted_send_buffer_size_for_test(0);

  holder::core::SignalHandler signals;
  auto run_future = std::async(std::launch::async, [&listener, &signals]() {
    listener.run(signals);
  });
  // Destroy this before run_future so assertion failures also stop the listener.
  struct StopGuard {
    holder::api::Listener& listener;
    ~StopGuard() { listener.stop(); }
  } stop_guard{listener};
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  boost::asio::io_context ioc;
  tcp::socket socket(ioc);
  socket.open(tcp::v4());
  socket.set_option(boost::asio::socket_base::receive_buffer_size(1024));
  // Connect the configured socket directly: the range overload of boost::asio::connect
  // closes and reopens the socket per endpoint, which discards the receive buffer size.
  socket.connect(tcp::endpoint(boost::asio::ip::make_address(bound.bind), bound.port));
  const std::string request = "GET /locations?project_id=large HTTP/1.1\r\n"
                              "Host: " +
                              bound.bind +
                              "\r\n"
                              "Authorization: Bearer " +
                              token +
                              "\r\n"
                              "Connection: close\r\n"
                              "\r\n";
  boost::asio::write(socket, boost::asio::buffer(request));

  // Route entry precedes JSON serialization, which is slow in coverage builds.
  // Only time shutdown once the response has actually reached the writer.
  const auto setup_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  while (listener.active_write_socket_count() == 0 &&
         std::chrono::steady_clock::now() < setup_deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(route_started.load() == 1);
  REQUIRE(listener.active_write_socket_count() == 1);

  listener.stop();
  REQUIRE(run_future.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
  run_future.get();
}

TEST_CASE("Listener serves card nudge and ai status routes without regression", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  create_project(db, "proj-1", (dir / "project").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);
  holder::llm::RunnerRegistry runner_registry(&db, nullptr);
  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      &card_store,
      &fts,
      nullptr,
      nullptr,
      &runner_registry
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  holder::test::create_card_fixture(card_store, "card-1", "proj-1", "Frog", "", 1);

  const auto status = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::get,
      "/ai/status",
      nlohmann::json::object(),
      http::status::ok
  );
  REQUIRE(status["ok"] == true);
  REQUIRE(status["data"]["runners"].is_array());

  const auto listed = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::get,
      "/ai/nudges?project_id=proj-1&card_id=card-1",
      nlohmann::json::object(),
      http::status::ok
  );
  REQUIRE(listed["ok"] == true);
  REQUIRE(listed["data"]["nudges"].is_array());

  const auto patched = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::patch,
      "/projects/proj-1/cards/card-1",
      nlohmann::json{
          {"title", "Frog Updated"},
          {"content", "Now has body"},
          {"updated_at", 2},
          {"overwrite", true},
      },
      http::status::ok
  );
  REQUIRE(patched["ok"] == true);

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE(
    "Multiple configured runners do not block card save path under background saturation",
    "[listener]"
) {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  create_project(db, "proj-1", (dir / "project").string());
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);
  holder::test::EnvGuard fake_runner_env("HOLDER_MODEL_RUNNER_FAKE", "1");
  holder::llm::RunnerRegistry runner_registry(&db, nullptr);
  HeldRequests slow_requests;

  HookedSecretStore secrets;
  secrets.on_remove = [&slow_requests](const std::string&) {
    slow_requests.hold();
  };

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      &card_store,
      &fts,
      &secrets,
      nullptr,
      &runner_registry
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  holder::test::create_card_fixture(card_store, "card-1", "proj-1", "Card", "start", 1);

  for (int i = 0; i < 3; ++i) {
    const auto created_runner = holder::test::http_json_request(
        bound.bind,
        bound.port,
        token,
        http::verb::post,
        "/ai/runners",
        nlohmann::json{
            {"name", "Runner " + std::to_string(i + 1)},
            {"kind", "ollama"},
            {"base_url", "http://runner" + std::to_string(i + 1) + ":11434"},
        },
        http::status::created
    );
    REQUIRE(created_runner["ok"] == true);
  }

  auto slow1 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::delete_,
        "/ai/providers/credentials/slow"
    );
  });
  auto slow2 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::delete_,
        "/ai/providers/credentials/slow"
    );
  });
  auto slow3 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::delete_,
        "/ai/providers/credentials/slow"
    );
  });

  // As many as background work may run at once by default; the third waits its turn.
  REQUIRE(slow_requests.wait_until_started(2));

  const auto patched = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::patch,
      "/projects/proj-1/cards/card-1",
      nlohmann::json{
          {"title", "Saved While Busy"},
          {"content", "updated"},
          {"updated_at", 2},
          {"overwrite", true},
      },
      http::status::ok
  );
  REQUIRE(patched["ok"] == true);
  REQUIRE(slow_requests.finished() == 0);
  slow_requests.release();

  REQUIRE(slow1.get().status == http::status::ok);
  REQUIRE(slow2.get().status == http::status::ok);
  REQUIRE(slow3.get().status == http::status::ok);

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE(
    "Queued save request jumps ahead of queued non-save work at dispatch time",
    "[listener]"
) {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  HeldRequests slow_requests;
  // Set the instant this handler actually runs -- proof that the general-worker pool has
  // dispatched it, independent of any wall-clock assumption about how long that takes to
  // happen.
  std::atomic<bool> fast_foreground_started{false};

  HookedSecretStore secrets;
  secrets.on_get = [&](const std::string& account) {
    if (account == "slow") {
      slow_requests.hold();
    } else {
      fast_foreground_started.store(true);
    }
    return std::optional<holder::privacy::StoredSecret>();
  };

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      &secrets
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  auto slow1 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });
  auto slow2 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });
  auto slow3 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });

  REQUIRE(slow_requests.wait_until_started(3));

  auto queued_foreground = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=fast"
    );
  });

  std::this_thread::sleep_for(std::chrono::milliseconds(30));

  const auto saved = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::patch,
      "/projects/proj-1/cards/save-priority",
      // The card does not exist, so the save fails at once; only its lane matters here.
      nlohmann::json{{"content", "x"}},
      http::status::not_found
  );
  REQUIRE(saved["ok"] == false);
  REQUIRE(slow_requests.finished() == 0);
  // The default ConcurrencyProfile has exactly 3 general workers, and the slow requests hold all of
  // them, so the fast foreground request cannot have been dispatched yet.
  REQUIRE_FALSE(fast_foreground_started.load());
  slow_requests.release();

  REQUIRE(slow1.get().status == http::status::ok);
  REQUIRE(slow2.get().status == http::status::ok);
  REQUIRE(slow3.get().status == http::status::ok);
  REQUIRE(queued_foreground.get().status == http::status::ok);

  // listener_guard's destructor stops the listener and joins its thread.
}

TEST_CASE(
    "Queued background request is dropped if client disconnects before execution",
    "[listener]"
) {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  const auto db_path = dir / "holder.db";
  auto db = open_db_with_schema(db_path);
  std::atomic<int> slow_foreground_started{0};
  std::atomic<int> canceled_background_runs{0};

  HookedSecretStore secrets;
  secrets.on_get = [&slow_foreground_started](const std::string&) {
    slow_foreground_started.fetch_add(1);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    return std::optional<holder::privacy::StoredSecret>();
  };
  secrets.on_remove = [&canceled_background_runs](const std::string&) {
    canceled_background_runs.fetch_add(1);
  };

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      &secrets
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }

  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  auto slow1 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });
  auto slow2 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });
  auto slow3 = std::async(std::launch::async, [&]() {
    return holder::test::http_request_raw(
        bound.bind,
        bound.port,
        token,
        http::verb::get,
        "/locations?project_id=slow"
    );
  });

  for (int i = 0; i < 50 && slow_foreground_started.load() < 3; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  REQUIRE(slow_foreground_started.load() == 3);

  {
    boost::asio::io_context ioc;
    tcp::resolver resolver(ioc);
    auto endpoints = resolver.resolve(bound.bind, std::to_string(bound.port));
    tcp::socket socket(ioc);
    boost::asio::connect(socket, endpoints);

    const std::string request = "DELETE /ai/providers/credentials/canceled HTTP/1.1\r\n"
                                "Host: " +
                                bound.bind +
                                "\r\n"
                                "Authorization: Bearer " +
                                token +
                                "\r\n"
                                "Connection: close\r\n"
                                "\r\n";
    boost::asio::write(socket, boost::asio::buffer(request));
    holder::test::close_http_socket(socket);
  }

  REQUIRE(slow1.get().status == http::status::ok);
  REQUIRE(slow2.get().status == http::status::ok);
  REQUIRE(slow3.get().status == http::status::ok);

  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  REQUIRE(canceled_background_runs.load() == 0);

  // listener_guard's destructor stops the listener and joins its thread.
}

// A sync waits for its server without a time limit, so one that never answers must not hold up
// anything but itself: not saves, in its own project or another, nor opening a card.
TEST_CASE("A sync whose server never answers holds up no save or other sync", "[listener]") {
  namespace http = boost::beast::http;
  using tcp = boost::asio::ip::tcp;

  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);

  boost::asio::io_context silent_ioc;
  tcp::acceptor silent_server(silent_ioc, {boost::asio::ip::make_address("127.0.0.1"), 0});
  const auto remote = "http://127.0.0.1:" + std::to_string(silent_server.local_endpoint().port()) +
                      "/project.git";

  holder::project::ProjectRepo projects(db);
  for (const std::string id : {"syncing", "other"}) {
    holder::model::Project project;
    project.project_id = id;
    project.name = id;
    project.root_path = (dir / id).string();
    project.created_at = 1;
    project.updated_at = 1;
    project.privacy_mode = "plain";
    if (id == "syncing") project.git_remote_url = remote;
    projects.create(project);
  }

  const std::string token = "testtoken";
  holder::api::Listener
      listener("127.0.0.1", 0, db, token, std::chrono::steady_clock::now(), &card_store, &fts);
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }
  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));

  const auto send = [&](http::verb method, const std::string& path, const nlohmann::json& body) {
    const bool creating = method == http::verb::post;
    return holder::test::http_json_request(
        bound.bind,
        bound.port,
        token,
        method,
        path,
        body,
        creating ? http::status::created : http::status::ok
    );
  };
  std::map<std::string, std::string> card_paths;
  std::map<std::string, std::string> revisions;
  for (const std::string id : {"syncing", "other"}) {
    const auto card = send(
        http::verb::post,
        "/projects/" + id + "/cards",
        {{"title", "Card"}, {"content", "# Card"}}
    )["data"];
    card_paths[id] = "/projects/" + id + "/cards/" + card["card_id"].get<std::string>();
    revisions[id] = send(http::verb::get, card_paths[id], nullptr)["data"]["revision"];
  }

  const auto pull = [&](const std::string& project) {
    return std::async(std::launch::async, [&, project]() {
      return holder::test::http_request_raw(
          bound.bind,
          bound.port,
          token,
          http::verb::post,
          "/projects/" + project + "/git/pull",
          "{}"
      );
    });
  };
  auto sync = pull("syncing");
  // Accepted and never answered: the sync is on the network until this closes.
  tcp::socket unanswered(silent_ioc);
  silent_server.accept(unanswered);
  // Waits for the first, and leaves the other worker to the other project.
  auto same_project = pull("syncing");
  for (int i = 0; i < 500 && listener.sync_queue_count() == 0; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  const auto syncs_waiting = listener.sync_queue_count();
  auto other_project = pull("other");
  const bool other_synced = other_project.wait_for(std::chrono::seconds(10)) ==
                            std::future_status::ready;

  std::vector<std::future<void>> requests;
  for (const std::string id : {"syncing", "other"}) {
    requests.push_back(std::async(std::launch::async, [&, id]() {
      const auto saved = send(
          http::verb::patch,
          card_paths[id],
          {{"content", "# Card\n\nMine"}, {"base_revision", revisions[id]}, {"updated_at", 2}}
      );
      if (saved["data"]["content"] != "# Card\n\nMine") throw std::runtime_error("not saved");
      send(http::verb::get, card_paths[id], nullptr);
    }));
  }
  std::size_t finished = 0;
  for (auto& request : requests)
    if (request.wait_for(std::chrono::seconds(10)) == std::future_status::ready) ++finished;
  const bool still_syncing = sync.wait_for(std::chrono::seconds(0)) != std::future_status::ready;

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  unanswered.close();
  silent_server.close();
  for (auto& request : requests)
    request.get();
  (void)sync.get();
  (void)same_project.get();
  (void)other_project.get();
  CHECK(still_syncing);
  CHECK(syncs_waiting == 1);
  CHECK(other_synced);
  CHECK(finished == requests.size());
}

// Attaching a file locks its project until the upload is done.
TEST_CASE("Saves in a locked project wait in order and hold up no other project", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);
  for (const std::string id : {"locked", "other"}) {
    create_project(db, id, (dir / id).string());
    holder::test::create_card_fixture(card_store, "card-" + id, id, "Card", "start", 1);
  }

  const std::string token = "testtoken";
  holder::api::Listener
      listener("127.0.0.1", 0, db, token, std::chrono::steady_clock::now(), &card_store, &fts);
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }
  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));
  REQUIRE(wait_for_http_listener(bound.bind, bound.port));

  const auto save = [&](const std::string& project, const std::string& content) {
    return std::async(std::launch::async, [&, project, content]() {
      return holder::test::http_request_raw(
          bound.bind,
          bound.port,
          token,
          http::verb::patch,
          "/projects/" + project + "/cards/card-" + project,
          {{"content", content}, {"overwrite", true}, {"updated_at", 2}}
      );
    });
  };

  const auto project_mutex = holder::git::repo_mutex_for(dir / "locked");
  std::unique_lock<std::recursive_mutex> upload(*project_mutex);
  // The first takes a worker and waits for the lock; the second must wait behind it.
  auto first = save("locked", "first");
  for (int i = 0; i < 500 && !(listener.user_work_waiting() && listener.save_queue_count() == 0);
       ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  auto second = save("locked", "second");
  for (int i = 0; i < 500 && listener.save_queue_count() == 0; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

  auto other = save("other", "saved");
  const bool other_saved = other.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  const auto queued = listener.save_queue_count();

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  upload.unlock();
  CHECK(first.get().status == http::status::ok);
  CHECK(second.get().status == http::status::ok);
  CHECK(other.get().status == http::status::ok);
  CHECK(other_saved);
  CHECK(queued == 1);
  const auto card = holder::test::http_json_request(
      bound.bind,
      bound.port,
      token,
      http::verb::get,
      "/projects/locked/cards/card-locked",
      nullptr,
      http::status::ok
  );
  CHECK(card["data"]["content"] == "second");
}

TEST_CASE("Stuck background work leaves workers free for the person at the screen", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  std::atomic<int> started{0};
  std::promise<void> release;
  const std::shared_future<void> released = release.get_future().share();

  HookedSecretStore secrets;
  secrets.on_remove = [&started, released](const std::string&) {
    started.fetch_add(1);
    released.wait();
  };

  holder::api::ConcurrencyProfile concurrency;
  int expected = 0;
  SECTION("several workers") {
    concurrency.general_workers = 3;
    concurrency.background_limit = 2;
    expected = 2;
  }
  SECTION("a limit as high as the workers") {
    concurrency.general_workers = 2;
    concurrency.background_limit = 9;
    expected = 1;
  }

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      nullptr,
      nullptr,
      &secrets,
      nullptr,
      nullptr,
      concurrency
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }
  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));

  const auto request = [&](http::verb method, const std::string& path) {
    return std::async(std::launch::async, [&, method, path]() {
      return holder::test::http_request_raw(bound.bind, bound.port, token, method, path);
    });
  };
  // One more than may run: the last stays queued however long the others take.
  std::vector<std::future<holder::test::HttpResult>> stuck;
  for (int i = 0; i < expected + 1; ++i)
    stuck.push_back(request(http::verb::delete_, "/ai/providers/credentials/stuck"));
  for (int i = 0; i < 500; ++i) {
    if (started.load() >= expected && listener.background_queue_count() > 0) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  const auto started_while_stuck = started.load();
  const auto queued_while_stuck = listener.background_queue_count();

  auto opened = request(http::verb::get, "/locations?project_id=fast");
  const bool opened_while_stuck = opened.wait_for(std::chrono::seconds(10)) ==
                                  std::future_status::ready;

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  release.set_value();
  for (auto& pending : stuck)
    (void)pending.get();
  CHECK(opened.get().status == http::status::ok);
  CHECK(opened_while_stuck);
  CHECK(started_while_stuck == expected);
  CHECK(queued_while_stuck == 1);
  CHECK(started.load() == expected + 1);
}

TEST_CASE("Nudges are answered at once, and a model improves them later", "[listener]") {
  namespace http = boost::beast::http;

  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore card_store(db, &fts);
  create_project(db, "proj-1", (dir / "proj-1").string());
  for (const std::string id : {"card-0", "card-1", "card-2"})
    holder::test::create_card_fixture(card_store, id, "proj-1", "Frog", "# Frog", 1);

  HeldRequests nudges;
  holder::llm::LocalModelRunner runner;
  holder::llm::RunnerStatus status;
  status.available = true;
  status.models.push_back({.name = "small", .digest = "", .size = 1, .modified_at = ""});
  runner.set_status_override_for_tests(status);
  runner.set_stream_generate_override_for_tests(
      [&](const std::string&,
          const std::string&,
          const std::string&,
          const std::function<void(const std::string&)>& on_chunk,
          std::string*) {
        nudges.hold();
        on_chunk("Write one line about the frog.");
        return true;
      }
  );
  holder::llm::LocalRunnerClient client(&runner);
  holder::llm::RunnerRegistry registry(&db, &client);

  const std::string token = "testtoken";
  holder::api::Listener listener(
      "127.0.0.1",
      0,
      db,
      token,
      std::chrono::steady_clock::now(),
      &card_store,
      &fts,
      nullptr,
      nullptr,
      &registry
  );
  holder::api::Listener::BoundInfo bound;
  try {
    bound = listener.start();
  } catch (const std::exception& ex) {
    SKIP(std::string("Socket bind not available in test environment: ") + ex.what());
  }
  holder::core::SignalHandler signals;
  std::thread listener_thread([&listener, &signals]() {
    listener.run(signals);
  });
  ListenerRunGuard listener_guard(listener, std::move(listener_thread));

  const auto send = [&](http::verb method, const std::string& path, const nlohmann::json& body) {
    return std::async(std::launch::async, [&, method, path, body]() {
      return holder::test::http_request_raw(bound.bind, bound.port, token, method, path, body);
    });
  };
  std::vector<std::future<holder::test::HttpResult>> pending;
  for (int i = 0; i < 3; ++i) {
    pending.push_back(send(
        http::verb::post,
        "/ai/nudges/evaluate",
        {{"kind", "card.title_only"},
         {"project_id", "proj-1"},
         {"card_id", "card-" + std::to_string(i)},
         {"created_at", 123},
         {"facts", {{"title", "Frog"}, {"body_empty", true}, {"doc_chars", 12}, {"body_chars", 0}}}}
    ));
  }
  const bool nudging = nudges.wait_until_started(1);
  const bool answered = std::ranges::all_of(pending, [](auto& nudge) {
    return nudge.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
  });

  // It names no model, so it is answered at once; it only has to get past the nudges.
  auto question = send(http::verb::post, "/ai/runs", nlohmann::json::object());
  const auto asked = question.get();
  const auto threads = send(http::verb::get, "/ai/threads?project_id=proj-1", nullptr).get();
  // No key is saved for it, so it gets no real answer, but nor does it wait for the local model.
  auto cloud_question = send(
      http::verb::post,
      "/ai/runs",
      {{"project_id", "proj-1"}, {"prompt", "Why?"}, {"provider", "chadjeopardy"}}
  );
  const bool cloud_answered = cloud_question.wait_for(std::chrono::seconds(5)) ==
                              std::future_status::ready;
  const int nudges_finished = nudges.finished();

  // Before any check, so that a failure ends the test rather than leaving it waiting.
  nudges.release();
  for (auto& nudge : pending) {
    const auto response = nudge.get();
    CHECK(response.status == http::status::ok);
    CHECK(response.body.find("still only has a title") != std::string::npos);
  }
  CHECK(nudging);
  CHECK(answered);
  CHECK(asked.status == http::status::bad_request);
  CHECK(cloud_answered);
  const auto cloud = cloud_question.get();
  INFO(cloud.body);
  CHECK(cloud.status != http::status::ok);
  CHECK(threads.status == http::status::ok);
  CHECK(nudges_finished == 0);

  for (const std::string id : {"card-0", "card-1", "card-2"}) {
    std::string listed;
    for (int i = 0; i < 500 && listed.find("one line about") == std::string::npos; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      const auto path = "/ai/nudges?project_id=proj-1&card_id=" + id;
      listed = send(http::verb::get, path, nullptr).get().body;
    }
    INFO(listed);
    CHECK(listed.find("Write one line about the frog.") != std::string::npos);
  }
}

TEST_CASE("Listener joins its workers and reports database initialization failures", "[listener]") {
  const auto dir = make_temp_dir();
  auto db = open_db_with_schema(dir / "holder.db");
  holder::llm::RunnerRegistry registry(&db, nullptr);
  const std::string token = "testtoken";
  holder::api::HttpServer server("127.0.0.1", 0, db, token, nullptr, nullptr, nullptr, &registry);
  holder::core::SignalHandler signals;
  server.start();
  // The root connection is valid, but each request worker must initialize its
  // own runner registry. Previously this exception escaped std::thread.
  db.exec("DROP TABLE ai_runners");
  REQUIRE_THROWS_AS(server.run(signals), std::runtime_error);
  CHECK_NOTHROW(server.stop());
}
