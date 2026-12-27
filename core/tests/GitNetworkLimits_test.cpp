// What Git does with a server that stops answering. Not on Windows, whose HTTP transport in libgit2
// has no such limit.
#ifndef _WIN32
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core_test_helpers.h"
#include "git/GitRepo.h"

#include <arpa/inet.h>
#include <git2.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>

namespace {

using namespace std::chrono_literals;

#ifndef MSG_NOSIGNAL // macOS
constexpr int MSG_NOSIGNAL = 0;
#endif

struct ShortLimits {
  ShortLimits() { holder::git::set_git_stall_limit(300ms); }
  ~ShortLimits() { holder::git::set_git_stall_limit(holder::git::kGitStallLimit); }
};

// Connections are taken by the system; what happens to them is up to the test.
struct Server {
  int listener = ::socket(AF_INET, SOCK_STREAM, 0);
  int port = 0;
  Server() {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof(address);
    auto* raw = reinterpret_cast<sockaddr*>(&address);
    REQUIRE(::bind(listener, raw, size) == 0);
    REQUIRE(::listen(listener, 8) == 0);
    REQUIRE(::getsockname(listener, raw, &size) == 0);
    port = ntohs(address.sin_port);
  }
  ~Server() { ::close(listener); }
  std::string url(const std::string& scheme) const {
    return scheme + "://127.0.0.1:" + std::to_string(port) + "/project.git";
  }
};

} // namespace

TEST_CASE("Git gives up on a server that never answers", "[git][network]") {
  const ShortLimits limits;
  auto server = std::make_unique<Server>();
  const auto dir = holder::test::make_temp_dir();
  holder::git::GitRepo repo;
  repo.open_or_init(dir);
  repo.write_file("card.md", "text");
  repo.stage_path("card.md");
  repo.commit("Card");

  std::string scheme = "http";
  SECTION("over HTTP") {}
  SECTION("in the TLS handshake") { scheme = "https"; }
  int major = 0, minor = 0, revision = 0;
  git_libgit2_version(&major, &minor, &revision);
  // Older ones wait without end over SSH.
  if (std::tuple(major, minor, revision) >= std::tuple(1, 9, 3)) {
    SECTION("over SSH") { scheme = "ssh"; }
  }
  const auto url = server->url(scheme);
  repo.set_remote("origin", url);

  auto calls = std::async(std::launch::async, [&] {
    const auto probe = repo.probe_remote_url(url);
    const auto push = repo.push_branch("origin", "", false);
    std::string fetch_error;
    try {
      repo.fetch_remote("origin");
    } catch (const std::exception& error) {
      fetch_error = error.what();
    }
    return std::tuple(probe, push, fetch_error);
  });
  const bool ended = calls.wait_for(30s) == std::future_status::ready;
  // Before any check, so that a failure ends the test rather than leaving it waiting.
  server.reset();
  const auto [probe, push, fetch_error] = calls.get();
  INFO(probe.error_message << " | " << push.error_message << " | " << fetch_error);
  CHECK(ended);
  CHECK(probe.status == holder::git::RemoteProbeStatus::NetworkError);
  CHECK(push.status == holder::git::PushStatus::NetworkError);
  CHECK_FALSE(fetch_error.empty());
}

TEST_CASE("Git waits for a slow server that keeps answering", "[git][network]") {
  const ShortLimits limits;
  const Server server;
  // An empty repository, as a server announces it.
  const std::string body = std::string("001e# service=git-upload-pack\n0000") + "004b" +
                           std::string(40, '0') + " capabilities^{}" + '\0' + "multi_ack ofs\n" +
                           "0000";
  const std::string answer = "HTTP/1.1 200 OK\r\n"
                             "Content-Type: application/x-git-upload-pack-advertisement\r\n"
                             "Content-Length: " +
                             std::to_string(body.size()) + "\r\n\r\n" + body;
  auto slow = std::async(std::launch::async, [&] {
    const int client = ::accept(server.listener, nullptr, nullptr);
    char request[4096];
    (void)!::recv(client, request, sizeof(request), 0);
    // Longer altogether than the limit, though never still for as long.
    for (std::size_t at = 0; at < answer.size(); at += 16) {
      std::this_thread::sleep_for(60ms);
      const auto part = std::string_view(answer).substr(at, 16);
      if (::send(client, part.data(), part.size(), MSG_NOSIGNAL) < 0) break;
    }
    ::close(client);
  });
  const auto started = std::chrono::steady_clock::now();
  const auto probe = holder::git::GitRepo().probe_remote_url(server.url("http"));
  const auto took = std::chrono::steady_clock::now() - started;
  slow.get();
  INFO(probe.error_message);
  CHECK(probe.status == holder::git::RemoteProbeStatus::Reachable);
  CHECK(took > 300ms);
}
#endif
