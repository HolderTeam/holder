#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "core_test_helpers.h"
#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "git/RemoteGit.h"

#include <git2.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

using holder::git::known_by_another_key;
using holder::git::ServerKey;
using holder::git::trust_server;

namespace {

const std::string kOne =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl";
const std::string kOther =
    "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIAfuCHKVTjquxvt6CM6tdG4SLp1Btn/nOeHHE5UOzRdf";

std::string read(const std::filesystem::path& file) {
  std::ostringstream out;
  out << std::ifstream(file).rdbuf();
  return out.str();
}

} // namespace

TEST_CASE("Where an SSH remote connects", "[git][ssh-trust]") {
  using holder::git::ssh_server;
  using Server = std::pair<std::string, int>;
  CHECK(ssh_server("git@Git.Example.com:alice/notes.git") == Server{"git.example.com", 22});
  CHECK(ssh_server("ssh://git@example.com:2222/notes.git") == Server{"example.com", 2222});
  CHECK(ssh_server("ssh://git@[::1]:2222/notes.git") == Server{"::1", 2222});
  CHECK(ssh_server("ssh://example.com/notes.git") == Server{"example.com", 22});
  for (const auto* other :
       {"https://example.com/notes.git",
        "/home/alice/notes",
        "",
        "ssh://example.com:x/notes",
        "ssh://example.com:99999/notes",
        "ssh:///notes"}) {
    CAPTURE(other);
    CHECK_FALSE(ssh_server(other));
  }
}

TEST_CASE("An SSH server's name is looked up in lower case", "[git][ssh-trust]") {
  using holder::git::with_known_name;
  CHECK(with_known_name("Git@Git.Example.com:Alice/N.git") == "Git@git.example.com:Alice/N.git");
  CHECK(
      with_known_name("ssh://Git@Git.Example.com:2222/Alice@Home/N.git") ==
      "ssh://Git@git.example.com:2222/Alice@Home/N.git"
  );
  CHECK(with_known_name("SSH://LocalHost/N") == "SSH://localhost/N");
  CHECK(with_known_name("ssh://[FE80::1%Eth0]:2222/N") == "ssh://[fe80::1%Eth0]:2222/N");
  for (const std::string other : {"https://Example.com/N", "/home/Alice/N", ""})
    CHECK(with_known_name(other) == other);
}

TEST_CASE("Other spellings of an SSH server's name", "[git][ssh-trust]") {
  using holder::git::other_spellings;
  using Names = std::vector<std::string>;
  CHECK(other_spellings("git.example.com") == Names{"GIT.EXAMPLE.COM"});
  CHECK(other_spellings("192.168.1.5") == Names{"::ffff:c0a8:105", "0xc0.168.1.5"});
  for (const auto* other : {"1.2.3", "1.2.3.4.5", "1.2.3.256", "1..2.3", "1.2.3."})
    CHECK(other_spellings(other).empty());
  CHECK(other_spellings("fe80::1%eth0") == Names{"FE80::1%eth0"});
  CHECK(other_spellings("::1") == Names{"::01"});
  CHECK(other_spellings("2001:4860::8888").empty());
}

TEST_CASE("Trusting a server's key", "[git][ssh-trust]") {
  const auto file = holder::test::make_temp_dir() / ".ssh" / "known_hosts";
  const ServerKey server{"git.example.com", 2222, kOne};

  CHECK_FALSE(known_by_another_key(file, server));
  trust_server(file, server);
  CHECK(read(file) == "[git.example.com]:2222 " + kOne + "\n");
  trust_server(file, server);
  CHECK(read(file) == "[git.example.com]:2222 " + kOne + "\n");
  CHECK_FALSE(known_by_another_key(file, server));
  CHECK(known_by_another_key(file, {"GIT.example.com", 2222, kOther}));
  // Another port is another server.
  CHECK_FALSE(known_by_another_key(file, {"git.example.com", 22, kOther}));

  SECTION("a new key replaces only that server's") {
    std::ofstream(file) << "# mine\ngit.example.com,[git.example.com]:2222 " << kOne
                        << "\nother.example " << kOne;
    trust_server(file, {"git.example.com", 2222, kOther});
    CHECK(
        read(file) == "# mine\ngit.example.com " + kOne + "\nother.example " + kOne +
                          "\n[git.example.com]:2222 " + kOther + "\n"
    );
  }
  SECTION("what isn't a server's key is refused") {
    const auto before = read(file);
    for (const ServerKey& bad :
         {ServerKey{"", 22, kOne},
          ServerKey{"a b", 22, kOne},
          ServerKey{"a\nb", 22, kOne},
          ServerKey{"a,b", 22, kOne},
          ServerKey{"*", 22, kOne},
          ServerKey{"a", 0, kOne},
          ServerKey{"a", 65536, kOne},
          ServerKey{"a", 22, "ssh-ed25519"},
          ServerKey{"a", 22, "ssh-ed25519 AAAA"},
          ServerKey{"a", 22, kOne + "\nb " + kOther}})
      CHECK_THROWS_AS(trust_server(file, bad), std::invalid_argument);
    CHECK(read(file) == before);
  }
}

TEST_CASE("A server whose name is hashed is recognised", "[git][ssh-trust]") {
  const auto file = holder::test::make_temp_dir() / "known_hosts";
  // From ssh-keygen -H, for [git.example.com]:2222.
  std::ofstream(file) << "|1|uMjJBUtcd3pNg6VN35OI+SuUtvI=|wvti8S0DP92qwdSXFMEV+O1vtiQ= " << kOne
                      << "\n";
  CHECK(known_by_another_key(file, {"git.example.com", 2222, kOther}));
  CHECK_FALSE(known_by_another_key(file, {"git.example.com", 2222, kOne}));
  CHECK_FALSE(known_by_another_key(file, {"example.com", 2222, kOther}));
  trust_server(file, {"git.example.com", 2222, kOther});
  CHECK(read(file) == "[git.example.com]:2222 " + kOther + "\n");
}

#ifndef _WIN32
namespace {

const char* found_sshd() {
  for (const auto* path : {"/usr/sbin/sshd", "/usr/bin/sshd"})
    if (access(path, X_OK) == 0) return path;
  return nullptr;
}

// A real SSH server on this computer, with a key of its own. Nobody can sign in to it.
class Server {
 public:
  Server(const std::filesystem::path& folder, int port, const std::string& type = "ed25519")
      : port_(port) {
    std::filesystem::create_directories(folder);
    const auto key = folder / "key";
    const auto made = "ssh-keygen -q -t " + type + " -N '' -f '" + key.string() + "' </dev/null";
    REQUIRE(std::system(made.c_str()) == 0);
    std::ifstream(key.string() + ".pub") >> type_ >> key_;
    std::ofstream(folder / "config")
        << "ListenAddress 127.0.0.1\nPort " << port << "\nHostKey " << key.string()
        << "\nPidFile none\nUsePAM no\nPasswordAuthentication no\n"
        << "KbdInteractiveAuthentication no\nAuthorizedKeysFile none\n";
    const auto config = (folder / "config").string();
    child_ = fork();
    REQUIRE(child_ >= 0);
    if (child_ == 0) {
      const auto* sshd = found_sshd();
      execl(sshd, sshd, "-D", "-q", "-f", config.c_str(), nullptr);
      _exit(127);
    }
  }
  ~Server() {
    kill(child_, SIGTERM);
    waitpid(child_, nullptr, 0);
  }
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  holder::git::RemoteProbeResult probe(const std::string& host = "127.0.0.1") const {
    const auto url = "ssh://git@" + host + ":" + std::to_string(port_) + "/notes.git";
    for (int i = 0;; ++i) {
      auto result = holder::git::in_process_remote_git()->probe(url, {});
      if (result.status != holder::git::RemoteProbeStatus::NetworkError || i == 100) return result;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }
  std::string key() const { return type_ + " " + key_; }

 private:
  int port_;
  pid_t child_ = -1;
  std::string type_;
  std::string key_;
};

} // namespace

TEST_CASE("A new SSH server is trusted once, and never with another key", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = 20000 + getpid() % 20000;
  {
    const Server server(root / "one", port);
    const auto first = server.probe();
    INFO(first.error_message);
    REQUIRE(first.status == Status::UnknownServer);
    CHECK(first.server == ServerKey{"127.0.0.1", port, server.key()});
    CHECK(first.error_message.find("hasn't connected to 127.0.0.1 before") != std::string::npos);
    // Nothing is trusted without being asked for.
    CHECK(server.probe().status == Status::UnknownServer);

    holder::contract::trust_git_server("127.0.0.1", port, first.server->key);
    const auto trusted = server.probe();
    INFO(trusted.error_message);
    CHECK_FALSE(trusted.server);
    CHECK(trusted.status != Status::UnknownServer);
    CHECK(trusted.status != Status::ServerChanged);

    // Trusted however its name is written.
    const auto by_name = server.probe("LocalHost");
    INFO(by_name.error_message);
    REQUIRE(by_name.status == Status::UnknownServer);
    CHECK(by_name.server == ServerKey{"localhost", port, server.key()});
    holder::contract::trust_git_server("LocalHost", port, by_name.server->key);
    CHECK_FALSE(server.probe("LocalHost").server);
    CHECK_FALSE(server.probe("localhost").server);
  }
  const Server impostor(root / "two", port);
  const auto changed = impostor.probe();
  INFO(changed.error_message);
  REQUIRE(changed.status == Status::ServerChanged);
  CHECK(changed.server == ServerKey{"127.0.0.1", port, impostor.key()});
  CHECK(impostor.probe().status == Status::ServerChanged);
  holder::contract::trust_git_server("127.0.0.1", port, changed.server->key);
  CHECK_FALSE(impostor.probe().server);
  CHECK_THROWS_AS(
      holder::contract::trust_git_server("127.0.0.1", port, "nonsense"),
      holder::contract::InvalidArgument
  );
}

TEST_CASE(
    "A server that changes its kind of key says so, and can be accepted",
    "[git][ssh-trust]"
) {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  const std::string host = GENERATE("127.0.0.1", "localhost");
  CAPTURE(host);
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = 40000 + getpid() % 10000;
  {
    const Server before(root / "one", port, "rsa");
    const auto first = before.probe(host);
    INFO(first.error_message);
    REQUIRE(first.status == Status::UnknownServer);
    holder::contract::trust_git_server(host, port, first.server->key);
    CHECK_FALSE(before.probe(host).server);
  }
  const Server after(root / "two", port, "ed25519");
  const auto changed = after.probe(host);
  INFO(changed.error_message);
  REQUIRE(changed.status == Status::ServerChanged);
  CHECK(changed.server == ServerKey{host, port, after.key()});
  CHECK(changed.error_message.find("different key") != std::string::npos);
  // Seeing it trusts nothing.
  CHECK(after.probe(host).status == Status::ServerChanged);
  holder::contract::trust_git_server(host, port, changed.server->key);
  const auto trusted = after.probe(host);
  INFO(trusted.error_message);
  CHECK_FALSE(trusted.server);
  CHECK(trusted.status != Status::UnknownError);
}
#endif
