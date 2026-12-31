#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "core_test_helpers.h"
#include "git/EcdsaDerSigningCredentialProvider.h"
#include "git/GitRepo.h"
#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "git/RemoteGit.h"
#include "home/AddDevice.h"
#include "home/ShareHome.h"
#include "model/AccessDeniedError.h"
#include "model/ConflictError.h"

#include <git2.h>
#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <csignal>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using holder::git::known_by_another_key;
using holder::git::ServerKey;
using holder::git::trust_server;

namespace {

const std::string kEcdsa =
    "ecdsa-sha2-nistp256 AAAAE2VjZHNhLXNoYTItbmlzdHAyNTYAAAAIbmlzdHAyNTYAAABBBN6x4r/bIEYkg"
    "FXM+EWuFks8F6jvWt+ivKkG2n9XepKTYOEdZwSYLlSdyiz64WxPi+NpuEM3Y5k3PzTJ40dT6mQ=";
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

TEST_CASE("An SSH address by another name for its server", "[git][ssh-trust]") {
  using holder::git::with_server_name;
  CHECK(
      with_server_name("git@example.com:a@b/n.git", "EXAMPLE.COM") == "git@EXAMPLE.COM:a@b/n.git"
  );
  CHECK(with_server_name("example.com:n.git", "EXAMPLE.COM") == "EXAMPLE.COM:n.git");
  CHECK(with_server_name("git@10.0.0.1:n.git", "::ffff:a00:1") == "git@[::ffff:a00:1]:n.git");
  CHECK(
      with_server_name("ssh://git@example.com:2222/a@b/n.git", "EXAMPLE.COM") ==
      "ssh://git@EXAMPLE.COM:2222/a@b/n.git"
  );
  CHECK(with_server_name("ssh://example.com/n.git", "EXAMPLE.COM") == "ssh://EXAMPLE.COM/n.git");
  CHECK(with_server_name("ssh://git@[::1]:2222/n.git", "::01") == "ssh://git@[::01]:2222/n.git");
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

TEST_CASE("Forgetting one key of a server", "[git][ssh-trust]") {
  const auto file = holder::test::make_temp_dir() / "known_hosts";
  std::ofstream(file) << "# mine\na.example,git.example.com " << kOne << "\ngit.example.com "
                      << kOther << "\n";
  const auto before = read(file);
  holder::git::forget_server_key(file, {"git.example.com", 2222, kOne});
  CHECK(read(file) == before);
  holder::git::forget_server_key(file, {"git.example.com", 22, kOne});
  CHECK(read(file) == "# mine\na.example " + kOne + "\ngit.example.com " + kOther + "\n");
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

TEST_CASE("A key that is only asked for isn't trusted, not even after a crash", "[git]") {
  const auto file = holder::test::make_temp_dir() / ".ssh" / "known_hosts";
  holder::git::trust_server(file, {"other.example.com", 22, kOne});
  const auto before = read(file);
  {
    const holder::git::KeysToAskFor asking(file, "git.example.com", "GIT.EXAMPLE.COM", 22, {kOne});
    CHECK(read(file).size() > before.size());
    CHECK(holder::git::known_keys(file, "git.example.com", 22).empty());
    CHECK(holder::git::known_kinds(file, "git.example.com", 22).empty());
    std::filesystem::copy_file(file, file.parent_path() / "crashed");
  }
  CHECK(read(file) == before);

  std::filesystem::rename(file.parent_path() / "crashed", file);
  // It isn't in the way of trusting the server's real key.
  holder::git::trust_new_server(file, "git.example.com", 22, {kEcdsa});
  CHECK(holder::git::known_keys(file, "git.example.com", 22) == std::vector<std::string>{kEcdsa});
  const holder::git::KeysToAskFor again(file, "git.example.com", "GIT.EXAMPLE.COM", 22, {kOne});
  CHECK(std::ranges::count(read(file), '\n') == 3); // The crashed one is gone.
  // Another connection, or another one that asks, leaves it there.
  const auto asking = read(file);
  holder::git::forget_keys_to_ask_for(file);
  CHECK(read(file) == asking);
  { const holder::git::KeysToAskFor other(file, "example.com", "EXAMPLE.COM", 22, {kOne}); }
  CHECK(read(file) == asking);
}

#ifndef _WIN32
namespace {

// As a crash does.
void leave_keys_to_ask_for(
    const std::filesystem::path& file,
    const std::string& own_name,
    const std::string& name,
    int port,
    const std::string& key
) {
  std::string left;
  {
    const holder::git::KeysToAskFor asking(file, own_name, name, port, {key});
    left = read(file);
  }
  std::ofstream(file, std::ios::binary) << left;
}

const char* found_sshd() {
  for (const auto* path : {"/usr/sbin/sshd", "/usr/bin/sshd"})
    if (access(path, X_OK) == 0) return path;
  return nullptr;
}

// Asks a server known by an RSA key only for signatures that current ones refuse.
bool old_libgit2() {
  int major = 0;
  int minor = 0;
  int patch = 0;
  git_libgit2_version(&major, &minor, &patch);
  return major < 1 || (major == 1 && minor < 9);
}

// A real SSH server on this computer, with a key of its own. Nobody can sign in to it.
// While there is one, Git doesn't wait long for an answer.
class Server {
 public:
  Server(
      const std::filesystem::path& folder,
      int port,
      const std::vector<std::string>& types = {"ed25519"}
  )
      : port_(port) {
    holder::git::set_git_stall_limit(std::chrono::seconds(5));
    std::filesystem::create_directories(folder);
    std::string host_keys;
    for (const auto& type : types) {
      const auto key = folder / type;
      const auto made = "ssh-keygen -q -t " + type + " -N '' -f '" + key.string() + "' </dev/null";
      REQUIRE(std::system(made.c_str()) == 0);
      std::string kind;
      std::string base64;
      std::ifstream(key.string() + ".pub") >> kind >> base64;
      keys_.push_back(kind + " " + base64);
      host_keys += "\nHostKey " + key.string();
    }
    std::ofstream(folder / "config")
        << "ListenAddress 127.0.0.1\nPort " << port << host_keys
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
    holder::git::set_git_stall_limit(holder::git::kGitStallLimit);
  }
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;

  holder::git::RemoteProbeResult probe(const std::string& host = "127.0.0.1", int through = 0)
      const {
    const auto port = std::to_string(through == 0 ? port_ : through);
    const auto url = "ssh://git@" + host + ":" + port + "/notes.git";
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (true) {
      auto result = holder::git::in_process_remote_git()->probe(url, {});
      if (result.status != holder::git::RemoteProbeStatus::NetworkError ||
          std::chrono::steady_clock::now() > end)
        return result;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }
  std::string key(std::size_t which = 0) const { return keys_.at(which); }

 private:
  int port_;
  pid_t child_ = -1;
  std::vector<std::string> keys_;
};

// Counts how often another provider's key is offered.
class CountedOffers final : public holder::git::GitCredentialProvider {
 public:
  explicit CountedOffers(std::shared_ptr<GitCredentialProvider> key)
      : key_(std::move(key)) {}
  void begin_operation() override { key_->begin_operation(); }
  bool acquire(
      git_credential** out,
      const char* url,
      const char* username,
      unsigned int allowed_types
  ) override {
    const bool offered = key_->acquire(out, url, username, allowed_types);
    if (offered) ++made;
    return offered;
  }
  int made = 0;

 private:
  std::shared_ptr<GitCredentialProvider> key_;
};

int free_port() {
  const int found = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof(address);
  REQUIRE(bind(found, reinterpret_cast<sockaddr*>(&address), size) == 0);
  REQUIRE(getsockname(found, reinterpret_cast<sockaddr*>(&address), &size) == 0);
  close(found);
  return ntohs(address.sin_port);
}

// Passes connections on to a server, but cuts the first [cuts] while they agree on keys.
class Proxy {
 public:
  Proxy(int server_port, int cuts)
      : listening_(socket(AF_INET, SOCK_STREAM, 0)),
        // Writing to an end that has closed is only an error here.
        broken_pipe_(std::signal(SIGPIPE, SIG_IGN)) {
    auto address = local(0);
    REQUIRE(bind(listening_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    REQUIRE(listen(listening_, 8) == 0);
    socklen_t size = sizeof(address);
    REQUIRE(getsockname(listening_, reinterpret_cast<sockaddr*>(&address), &size) == 0);
    port_ = ntohs(address.sin_port);
    passing_ = std::thread([this, server_port, cuts] {
      for (int i = 0;; ++i) {
        const int client = accept(listening_, nullptr, nullptr);
        if (client < 0 || stopping_) {
          if (client >= 0) close(client);
          return;
        }
        ++connections_;
        pass(client, server_port, i < cuts);
      }
    });
  }
  ~Proxy() {
    stopping_ = true;
    // Wakes the thread.
    const int last = socket(AF_INET, SOCK_STREAM, 0);
    auto address = local(port_);
    connect(last, reinterpret_cast<sockaddr*>(&address), sizeof(address));
    passing_.join();
    close(last);
    close(listening_);
    std::signal(SIGPIPE, broken_pipe_);
  }
  Proxy(const Proxy&) = delete;
  Proxy& operator=(const Proxy&) = delete;
  int port() const { return port_; }
  int connections() const { return connections_; }

 private:
  static sockaddr_in local(int port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return address;
  }
  static void pass(int client, int server_port, bool cut) {
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    auto address = local(server_port);
    if (connect(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
      std::array<char, 4096> data{};
      // Past the server's greeting, and within its list of what it supports.
      ssize_t left = cut ? 400 : std::numeric_limits<ssize_t>::max();
      std::array<pollfd, 2> ends{{{client, POLLIN, 0}, {server, POLLIN, 0}}};
      for (bool open = true; open && left > 0;) {
        if (poll(ends.data(), ends.size(), 10000) <= 0) break;
        for (std::size_t from = 0; from < ends.size() && open; ++from) {
          if (ends[from].revents == 0) continue;
          auto count = ::read(ends[from].fd, data.data(), data.size());
          if (from == 1) count = std::min(count, left);
          open = count > 0 &&
                 send(ends[1 - from].fd, data.data(), static_cast<std::size_t>(count), 0) == count;
          if (from == 1) left -= count;
        }
      }
    }
    close(server);
    close(client);
  }

  int listening_;
  void (*broken_pipe_)(int);
  int port_ = 0;
  std::atomic<bool> stopping_ = false;
  std::atomic<int> connections_ = 0;
  std::thread passing_;
};

} // namespace

TEST_CASE("A key that a server refuses is offered once each time", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  const Server server(root / "one", port);
  const auto first = server.probe();
  REQUIRE(first.server);
  holder::contract::trust_git_server("127.0.0.1", port, first.server->key);

  const std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_EC_gen("P-256"), EVP_PKEY_free);
  std::vector<unsigned char> point(65);
  std::size_t size = 0;
  REQUIRE(
      EVP_PKEY_get_octet_string_param(
          key.get(),
          OSSL_PKEY_PARAM_PUB_KEY,
          point.data(),
          point.size(),
          &size
      ) == 1
  );
  std::vector<unsigned char> blob;
  const auto append = [&](const std::string& text) {
    blob.insert(blob.end(), {0, 0, 0, static_cast<unsigned char>(text.size())});
    blob.insert(blob.end(), text.begin(), text.end());
  };
  append("ecdsa-sha2-nistp256");
  append("nistp256");
  append(std::string(point.begin(), point.end()));

  const auto key_of_device = std::make_shared<holder::git::EcdsaDerSigningCredentialProvider>(
      "git",
      blob,
      [](const unsigned char*, std::size_t) {
        return std::vector<unsigned char>{};
      }
  );
  const auto offers = std::make_shared<CountedOffers>(key_of_device);
  const auto url = "ssh://git@127.0.0.1:" + std::to_string(port) + "/notes.git";
  for (int times = 1; times <= 2; ++times) {
    const auto refused = holder::git::in_process_remote_git()->probe(url, {offers});
    INFO(refused.error_message);
    CHECK(refused.status == Status::AuthFailed);
    CHECK(offers->made == times);
  }
}

TEST_CASE("A new SSH server is trusted once, and never with another key", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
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
  const int port = free_port();
  {
    const Server before(root / "one", port, {"ecdsa"});
    const auto first = before.probe(host);
    INFO(first.error_message);
    REQUIRE(first.status == Status::UnknownServer);
    holder::contract::trust_git_server(host, port, first.server->key);
    CHECK_FALSE(before.probe(host).server);
  }
  const Server after(root / "two", port);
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

TEST_CASE("A server shows the kind of key it's asked for", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  const std::string host = GENERATE("127.0.0.1", "localhost");
  CAPTURE(host);
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  const Server server(root / "one", port, {"ecdsa", "ed25519"});
  const auto git = holder::git::in_process_remote_git();
  REQUIRE(server.probe(host).status == holder::git::RemoteProbeStatus::UnknownServer);
  // Both kinds, though this device would see only one of them by itself.
  for (const std::size_t which : {0U, 1U})
    CHECK(git->key_like(host, port, {server.key(which)}) == server.key(which));
  // It says what the server has, not what was hoped for.
  CHECK(git->key_like(host, port, {kOne}) == server.key(1));
  // Nothing was trusted, and nothing is left of it.
  CHECK(read(holder::git::known_servers_file()).empty());
  CHECK(server.probe(host).status == holder::git::RemoteProbeStatus::UnknownServer);

  const int other_port = free_port();
  const Server only_ecdsa(root / "two", other_port, {"ecdsa"});
  REQUIRE(only_ecdsa.probe(host).server);
  CHECK_FALSE(git->key_like(host, other_port, {server.key(1)}));
}

TEST_CASE("A server known by an RSA key is refused with another one", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  const std::string host = GENERATE("127.0.0.1", "localhost");
  CAPTURE(host);
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  {
    const Server before(root / "one", port, {"rsa"});
    REQUIRE(before.probe(host).status == Status::UnknownServer);
    holder::contract::trust_git_server(host, port, before.key());
    const auto trusted = before.probe(host);
    INFO(trusted.error_message);
    CHECK(trusted.status == Status::AuthFailed);
  }
  // While it's off, the error has the name the person knows.
  const auto off = holder::git::in_process_remote_git()->probe(
      "ssh://git@" + host + ":" + std::to_string(port) + "/n",
      {}
  );
  INFO(off.error_message);
  CHECK(off.status == Status::NetworkError);
  CHECK(off.error_message.find(host) != std::string::npos);
  const Server after(root / "two", port, {"rsa"});
  const auto changed = after.probe(host);
  INFO(changed.error_message);
  REQUIRE(changed.status == Status::ServerChanged);
  CHECK(changed.server == ServerKey{host, port, after.key()});
}

TEST_CASE("A key that was only asked for doesn't let another server in", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  {
    const Server known(root / "one", port, {"rsa"});
    REQUIRE(known.probe("localhost").server);
    holder::contract::trust_git_server("localhost", port, known.key());
  }
  const std::string kind = GENERATE("rsa", "ed25519");
  CAPTURE(kind);
  const Server impostor(root / "two", port, {kind});
  REQUIRE(impostor.probe("127.0.0.1").server); // It's up.
  const auto file = holder::git::known_servers_file();
  // As after a crash. Before 1.9, libgit2 uses the other spelling for a server with an RSA key.
  leave_keys_to_ask_for(file, "localhost", "LOCALHOST", port, impostor.key());
  // ssh takes capitals for the same name.
  const auto ssh = [&](const std::string& list) {
    const auto command = "ssh -F none -o BatchMode=yes -o StrictHostKeyChecking=yes "
                         "-o GlobalKnownHostsFile=/dev/null -o UserKnownHostsFile='" +
                         list + "' -p " + std::to_string(port) + " nobody@localhost true 2>'" +
                         (root / "said").string() + "'";
    CHECK(std::system(command.c_str()) != 0);
    return read(root / "said");
  };
  CHECK(ssh(file.string()).find("Permission denied") == std::string::npos);
  // It would have got as far as signing in.
  const auto trusting = root / "trusting";
  std::ofstream(trusting) << "[localhost]:" << port << " " << impostor.key() << "\n";
  CHECK(ssh(trusting.string()).find("Permission denied") != std::string::npos);

  const auto probed = impostor.probe("localhost");
  INFO(probed.error_message);
  // Not as far as signing in, which is where it would be refused.
  CHECK(probed.status != holder::git::RemoteProbeStatus::AuthFailed);
  if (kind == "rsa") CHECK(probed.server == ServerKey{"localhost", port, impostor.key()});
}

TEST_CASE("An address can't use a key that was only asked for", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  const Server server(root / "one", port);
  REQUIRE(server.probe().server); // It's up.
  const auto file = holder::git::known_servers_file();
  const std::string name = "::ffff:7f00:1"; // 127.0.0.1, as Holder writes it to ask for a key.
  leave_keys_to_ask_for(file, "127.0.0.1", name, port, server.key());
  const auto probed = server.probe("[" + name + "]");
  INFO(probed.error_message);
  if (probed.status == holder::git::RemoteProbeStatus::NetworkError)
    SKIP("this system doesn't connect to IPv4 that way");
  CHECK(probed.status == holder::git::RemoteProbeStatus::UnknownServer);
  CHECK(read(file).empty());
}

TEST_CASE("A new device trusts a server's key only once it was shown", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  const Server server(root / "one", port, {"ed25519", "ecdsa"});
  const auto shown = server.probe();
  INFO(shown.error_message);
  REQUIRE(shown.server);
  const auto join = [&](const std::vector<std::string>& keys) {
    const auto address = "ssh://git@127.0.0.1:" + std::to_string(port) + "/home.git";
    holder::home::HomeJoining joining(
        holder::home::DeviceInvitation({address, keys}, 1'000'000).code()
    );
    joining.ask({}, root / "messages", "Alice's Pixel", 1'000'000);
  };
  const auto known = [&] {
    return holder::git::known_keys(holder::git::known_servers_file(), "127.0.0.1", port);
  };
  const bool shows_first = shown.server->key == server.key(0);
  SECTION("the one it shows, and only that one") {
    const auto key = shown.server->key;
    // Nobody can sign in to it, so that's as far as it goes.
    CHECK_THROWS_AS(join({kOther, key}), std::runtime_error);
    CHECK(known() == std::vector{key});
  }
  SECTION("its other one, which it only shows when it's asked for that kind") {
    const auto key = server.key(shows_first ? 1 : 0);
    CHECK_THROWS_AS(join({key}), holder::model::AccessDeniedError);
    CHECK(known() == std::vector{key});
  }
  SECTION("neither") {
    CHECK_THROWS_AS(join({kOther}), holder::model::ConflictError);
    CHECK(known().empty());
  }
}

TEST_CASE("A server on another port of a known one is a new server", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  using Status = holder::git::RemoteProbeStatus;
  // Such as a computer known by one key, and a Git server on it with another.
  const auto [known, own] = GENERATE(
      std::pair<std::string, std::string>{"rsa", "ed25519"},
      std::pair<std::string, std::string>{"rsa", "rsa"},
      std::pair<std::string, std::string>{"ed25519", "rsa"}
  );
  CAPTURE(known, own);
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();
  {
    const Server computer(root / "computer", port, {known});
    REQUIRE(computer.probe().server);
    holder::contract::trust_git_server("127.0.0.1", 22, computer.key());
  }
  const Server server(root / "server", port, {own});
  const auto found = server.probe();
  INFO(found.error_message);
  REQUIRE(found.status == Status::UnknownServer);
  CHECK(found.server == ServerKey{"127.0.0.1", port, server.key()});
  holder::contract::trust_git_server("127.0.0.1", port, server.key());
  const auto trusted = server.probe();
  INFO(trusted.error_message);
  CHECK(trusted.status == Status::AuthFailed);
}

TEST_CASE("A server that hasn't changed is never said to have", "[git][ssh-trust]") {
  if (found_sshd() == nullptr) SKIP("needs sshd");
  git_libgit2_init();
  if ((git_libgit2_features() & GIT_FEATURE_SSH) == 0) SKIP("needs libgit2 with SSH");
  const auto root = holder::test::make_temp_dir();
  holder::contract::configure_git_home(root.string());
  const int port = free_port();

  SECTION("known by an RSA key, whose signatures an old libgit2 can't agree on") {
    const bool also_another = GENERATE(false, true);
    CAPTURE(also_another);
    const Server server(
        root / "one",
        port,
        also_another ? std::vector<std::string>{"rsa", "ed25519"} : std::vector<std::string>{"rsa"}
    );
    REQUIRE(server.probe().server);
    holder::contract::trust_git_server("127.0.0.1", port, server.key());
    const auto again = server.probe();
    INFO(again.error_message);
    CHECK_FALSE(again.server);
    const bool past_the_key_check = again.status == holder::git::RemoteProbeStatus::AuthFailed;
    if (also_another && old_libgit2())
      CHECK(again.error_message.find("ssh-keygen -R") != std::string::npos);
    else
      CHECK(past_the_key_check);
  }
  SECTION("when the connection is cut") {
    const Server server(root / "one", port, {"ed25519", "ecdsa"});
    REQUIRE(server.probe().server);
    // Known by either key, though a new device would be shown only one of them.
    const auto known = GENERATE(std::size_t{0}, std::size_t{1});
    CAPTURE(known);
    const Proxy proxy(port, 1);
    holder::contract::trust_git_server("127.0.0.1", proxy.port(), server.key(known));
    const auto cut = server.probe("127.0.0.1", proxy.port());
    INFO(cut.error_message);
    CHECK_FALSE(cut.server);
    CHECK(cut.error_message.find("encryption keys") == std::string::npos);
    CHECK(proxy.connections() >= 2);
  }
  SECTION("when it is cut again") {
    const Server server(root / "one", port);
    REQUIRE(server.probe().server);
    const Proxy proxy(port, 2);
    holder::contract::trust_git_server("127.0.0.1", proxy.port(), server.key());
    const auto cut = server.probe("127.0.0.1", proxy.port());
    CHECK_FALSE(cut.server);
    CHECK(cut.error_message.find("encryption keys") != std::string::npos);
    CHECK(proxy.connections() >= 3);
  }
}
#endif
