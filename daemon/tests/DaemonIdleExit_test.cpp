#include "ProcessTestSupport.h"
#include "storage_http_test_server.h"

#include "platform/DetachedProcess.h"
#include "platform/Paths.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#ifndef _WIN32

#include <csignal>

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

namespace {

using holder::test::DaemonInfo;
using holder::test::IsolatedHome;
using namespace std::chrono_literals;

// Starts the real holderd with the given extra arguments, in the home's environment.
std::optional<holder::platform::DetachedProcess> start_daemon(
    const IsolatedHome& home,
    const std::vector<std::string>& extra
) {
  holder::platform::DetachedProcessRequest request;
  request.executable = HOLDER_BIN_PATH;
  request.args = {"--port", "0"};
  request.args.insert(request.args.end(), extra.begin(), extra.end());
  request.working_dir = IsolatedHome::source_root();
  request.log_path = home.root() / "holderd.log";
  std::string error;
  auto process = holder::platform::DetachedProcess::start(request, &error);
  INFO("starting holderd: " << error);
  return process;
}

bool exited(holder::platform::DetachedProcess& process, int* code = nullptr) {
  return process.has_exited(code);
}

// A GET /events stream held open until it is closed or destroyed.
class OpenEventStream {
 public:
  explicit OpenEventStream(const DaemonInfo& info)
      : stream_(ioc_) {
    namespace http = boost::beast::http;
    boost::asio::ip::tcp::resolver resolver(ioc_);
    stream_.expires_after(std::chrono::seconds(5));
    stream_.connect(resolver.resolve(info.bind, std::to_string(info.port)));
    http::request<http::empty_body> request{http::verb::get, "/events", 11};
    request.set(http::field::host, info.bind);
    request.set(http::field::authorization, "Bearer " + info.token);
    request.set(http::field::accept, "text/event-stream");
    http::write(stream_, request);
    boost::beast::flat_buffer buffer;
    http::response_parser<http::empty_body> parser;
    http::read_header(stream_, buffer, parser); // headers only; the body never ends
    status_ = parser.get().result();
    stream_.expires_never();
  }

  boost::beast::http::status status() const { return status_; }

  void close() {
    boost::system::error_code ignored;
    stream_.socket().shutdown(boost::asio::ip::tcp::socket::shutdown_both, ignored);
    stream_.socket().close(ignored);
  }

 private:
  boost::asio::io_context ioc_;
  boost::beast::tcp_stream stream_;
  boost::beast::http::status status_{};
};

} // namespace

TEST_CASE("holderd --idle-exit stops a daemon that nobody uses", "[idle][process]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "2"});
  REQUIRE(daemon.has_value());
  REQUIRE(home.wait_for_daemon_info(60s).has_value());

  int code = -1;
  REQUIRE(holder::test::wait_until(30s, [&]() {
    return exited(*daemon, &code);
  }));
  REQUIRE(code == 0);
  REQUIRE(
      holder::test::read_file(home.root() / "holderd.log").find("idle for 2 seconds") !=
      std::string::npos
  );
}

TEST_CASE(
    "holderd still exits cleanly when its final push cannot read projects",
    "[idle][process]"
) {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "2"});
  REQUIRE(daemon);
  home.track(daemon->pid());
  REQUIRE(home.wait_for_daemon_info(60s));
  {
    holder::platform::Db db;
    db.open(holder::core::Paths::resolve("holder").db_path());
    // Keep SQLite healthy while making the final push's project query fail.
    db.exec("ALTER TABLE projects RENAME TO withheld_projects");
  }
  int code = -1;
  REQUIRE(holder::test::wait_until(30s, [&] {
    return exited(*daemon, &code);
  }));
  CHECK(code == 0);
  const auto log = holder::test::read_file(home.root() / "holderd.log");
  INFO(log);
  CHECK(log.find("final push before exiting failed:") != std::string::npos);
  CHECK(log.find("no such table: projects") != std::string::npos);
  CHECK(log.find("idle for 2 seconds") != std::string::npos);
}

TEST_CASE("holderd without --idle-exit keeps running while unused", "[idle][process]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {});
  REQUIRE(daemon.has_value());
  REQUIRE(home.wait_for_daemon_info(60s).has_value());

  std::this_thread::sleep_for(3s);
  REQUIRE_FALSE(exited(*daemon));
  home.track(daemon->pid());
}

TEST_CASE("holderd outlives a Git server that hangs up during a push", "[process]") {
  namespace http = boost::beast::http;
  // It answers the first request as if to keep the connection open, then closes it.
  const std::string offer = "001f# service=git-receive-pack\n0000"
                            "004b" +
                            std::string(40, '0') + " capabilities^{}" + '\0' + "report-status\n" +
                            "0000";
  holder::test::StorageHttpTestServer server([&](const auto&) {
    return "HTTP/1.1 200 OK\r\nContent-Type: application/x-git-receive-pack-advertisement\r\n"
           "Content-Length: " +
           std::to_string(offer.size()) + "\r\n\r\n" + offer;
  });

  IsolatedHome home;
  auto daemon = start_daemon(home, {});
  REQUIRE(daemon.has_value());
  home.track(daemon->pid());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());
  const auto request = [&](http::verb method, const std::string& path, const nlohmann::json& body) {
    return holder::test::http_request_raw(info->bind, info->port, info->token, method, path, body);
  };
  const auto created =
      request(http::verb::post, "/projects", {{"name", "Pushed"}, {"privacy_mode", "plain"}});
  const auto project = "/projects/" +
                       nlohmann::json::parse(created.body)["data"]["project_id"].get<std::string>();
  const auto remote =
      request(http::verb::patch, project, {{"git_remote_url", server.endpoint() + "/project.git"}});
  REQUIRE(remote.status == http::status::ok);

  // Several, as a push that fails before it writes proves nothing.
  for (int i = 0; i < 3; ++i) {
    std::string answer;
    try {
      answer = request(http::verb::post, project + "/git/push", nlohmann::json::object()).body;
    } catch (const std::exception& error) {
      answer = error.what();
    }
    INFO(answer);
    REQUIRE_FALSE(exited(*daemon));
  }
}

TEST_CASE("holderd stops cleanly while an added model server never answers", "[process]") {
  namespace http = boost::beast::http;
  boost::asio::io_context ioc;
  // It accepts connections and says nothing.
  boost::asio::ip::tcp::acceptor silent(ioc, {boost::asio::ip::make_address("127.0.0.1"), 0});
  const auto port = std::to_string(silent.local_endpoint().port());

  IsolatedHome home;
  // Added in the first run, and checked when the second starts.
  for (const bool added : {false, true}) {
    auto daemon = start_daemon(home, {});
    REQUIRE(daemon.has_value());
    home.track(daemon->pid());
    std::optional<DaemonInfo> info;
    REQUIRE(holder::test::wait_until(60s, [&] {
      info = home.daemon_info();
      return info && info->pid == daemon->pid();
    }));
    if (added) {
      boost::asio::ip::tcp::socket connection(ioc);
      silent.accept(connection);
    } else {
      const auto answer = holder::test::http_request_raw(
          info->bind,
          info->port,
          info->token,
          http::verb::post,
          "/ai/runners",
          {{"name", "Silent"}, {"kind", "ollama"}, {"base_url", "http://127.0.0.1:" + port}}
      );
      REQUIRE(answer.status == http::status::created);
    }
    REQUIRE(::kill(static_cast<pid_t>(daemon->pid()), SIGTERM) == 0);
    int code = -1;
    REQUIRE(holder::test::wait_until(30s, [&] {
      return exited(*daemon, &code);
    }));
    CHECK(code == 0);
  }
}

TEST_CASE("requests keep a daemon with --idle-exit alive", "[idle][process]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "2"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());

  // Well past the idle limit, a request every half second keeps it up.
  const auto until = std::chrono::steady_clock::now() + 5s;
  while (std::chrono::steady_clock::now() < until) {
    const auto reply = holder::test::http_request_raw(
        info->bind,
        info->port,
        info->token,
        boost::beast::http::verb::get,
        "/health"
    );
    REQUIRE(reply.status == boost::beast::http::status::ok);
    REQUIRE_FALSE(exited(*daemon));
    std::this_thread::sleep_for(500ms);
  }

  // Once the requests stop, it goes.
  REQUIRE(holder::test::wait_until(30s, [&]() {
    return exited(*daemon);
  }));
}

TEST_CASE(
    "an open event stream keeps the daemon alive and a closing one restarts the quiet period",
    "[idle][process]"
) {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "2"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());

  OpenEventStream stream(*info);
  REQUIRE(stream.status() == boost::beast::http::status::ok);

  // Subscribed for more than twice the idle limit with no other activity.
  for (int i = 0; i < 9; ++i) {
    std::this_thread::sleep_for(500ms);
    REQUIRE_FALSE(exited(*daemon));
  }

  // A client that drops its stream and comes back gets a full quiet period to do so.
  stream.close();
  std::this_thread::sleep_for(700ms);
  REQUIRE_FALSE(exited(*daemon));

  // Nobody returns, so it stops.
  REQUIRE(holder::test::wait_until(30s, [&]() {
    return exited(*daemon);
  }));
}

// The idle period is long, so only a goodbye can explain a quick exit.
TEST_CASE(
    "a goodbye lets an idle daemon stop long before its idle period",
    "[idle][process][goodbye]"
) {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "30"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());

  const auto started = std::chrono::steady_clock::now();
  const auto reply = holder::test::http_request_raw(
      info->bind,
      info->port,
      info->token,
      boost::beast::http::verb::post,
      "/bye"
  );
  REQUIRE(reply.status == boost::beast::http::status::ok);
  REQUIRE(reply.content_type == "application/json");
  REQUIRE(nlohmann::json::parse(reply.body) == nlohmann::json{{"ok", true}});

  REQUIRE(holder::test::wait_until(15s, [&]() {
    return exited(*daemon);
  }));
  REQUIRE(std::chrono::steady_clock::now() - started < 15s);
  REQUIRE(
      holder::test::read_file(home.root() / "holderd.log").find("said goodbye") != std::string::npos
  );
}

TEST_CASE("a goodbye does not stop a daemon while a stream is open", "[idle][process][goodbye]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "30"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());

  OpenEventStream stream(*info);
  REQUIRE(stream.status() == boost::beast::http::status::ok);
  const auto reply = holder::test::http_request_raw(
      info->bind,
      info->port,
      info->token,
      boost::beast::http::verb::post,
      "/bye"
  );
  REQUIRE(reply.status == boost::beast::http::status::ok);

  // Another client is still subscribed, so longer than the grace passes and it stays.
  std::this_thread::sleep_for(5s);
  REQUIRE_FALSE(exited(*daemon));

  // Once that client leaves too, the goodbye is still in effect and the daemon stops quickly.
  stream.close();
  REQUIRE(holder::test::wait_until(15s, [&]() {
    return exited(*daemon);
  }));
}

TEST_CASE("any other request after a goodbye cancels it", "[idle][process][goodbye]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "30"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());
  home.track(daemon->pid());

  REQUIRE(
      holder::test::http_request_raw(
          info->bind,
          info->port,
          info->token,
          boost::beast::http::verb::post,
          "/bye"
      )
          .status == boost::beast::http::status::ok
  );
  // Something else turns up before the grace is over.
  std::this_thread::sleep_for(500ms);
  REQUIRE(
      holder::test::http_request_raw(
          info->bind,
          info->port,
          info->token,
          boost::beast::http::verb::get,
          "/health"
      )
          .status == boost::beast::http::status::ok
  );

  // Well past the grace, the daemon is still there, waiting out its full idle period.
  std::this_thread::sleep_for(5s);
  REQUIRE_FALSE(exited(*daemon));
}

TEST_CASE("a goodbye needs the bearer token", "[idle][process][goodbye]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "30"});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());
  home.track(daemon->pid());

  const auto reply = holder::test::http_request_raw(
      info->bind,
      info->port,
      "wrong-token",
      boost::beast::http::verb::post,
      "/bye"
  );
  REQUIRE(reply.status == boost::beast::http::status::unauthorized);
  std::this_thread::sleep_for(5s);
  REQUIRE_FALSE(exited(*daemon));
}

TEST_CASE("a goodbye to a daemon without --idle-exit changes nothing", "[idle][process][goodbye]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {});
  REQUIRE(daemon.has_value());
  const auto info = home.wait_for_daemon_info(60s);
  REQUIRE(info.has_value());
  home.track(daemon->pid());

  const auto reply = holder::test::http_request_raw(
      info->bind,
      info->port,
      info->token,
      boost::beast::http::verb::post,
      "/bye"
  );
  REQUIRE(reply.status == boost::beast::http::status::ok);
  std::this_thread::sleep_for(5s);
  REQUIRE_FALSE(exited(*daemon));
}

TEST_CASE("SIGTERM still stops a daemon started with --idle-exit at once", "[idle][process]") {
  IsolatedHome home;
  auto daemon = start_daemon(home, {"--idle-exit", "3600"});
  REQUIRE(daemon.has_value());
  REQUIRE(home.wait_for_daemon_info(60s).has_value());

  ::kill(static_cast<pid_t>(daemon->pid()), SIGTERM);
  int code = -1;
  REQUIRE(holder::test::wait_until(15s, [&]() {
    return exited(*daemon, &code);
  }));
  REQUIRE(code == 0);
}

TEST_CASE("holderd rejects invalid --idle-exit values", "[idle][process]") {
  IsolatedHome home;
  for (const char* bad : {"0", "-3", "abc", "86401", "99999999"}) {
    INFO("value: " << bad);
    const std::string command = "\"" + std::string(HOLDER_BIN_PATH) + "\" --port 0 --idle-exit " +
                                bad + " > /dev/null 2>&1";
    REQUIRE(holder::test::run_system_command(command) == 2);
  }
}

#endif
