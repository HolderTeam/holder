#pragma once

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace holder::git {

// A Git server as SSH recognises it: by the key it proves it has.
struct ServerKey {
  std::string host;
  int port = 22;
  std::string key; // "ssh-ed25519 AAAA..."

  bool operator==(const ServerKey&) const = default;
};

// The file libgit2 looks for servers' keys in: ~/.ssh/known_hosts, or the same under the folder
// configure_git_home set.
std::filesystem::path known_servers_file();

// Whether [file] has a different key for the server, and not this one.
bool known_by_another_key(const std::filesystem::path& file, const ServerKey& server);

// Whether [file] has this very key for the server.
bool known_by_this_key(const std::filesystem::path& file, const ServerKey& server);

// The kinds of key [file] has for the server, such as "ssh-ed25519".
std::set<std::string> known_kinds(
    const std::filesystem::path& file,
    const std::string& host,
    int port
);

// Trusts the server's key from now on, in place of any others in [file] for that host and port.
// Throws std::invalid_argument for what isn't a host, a port or a whole key.
void trust_server(const std::filesystem::path& file, const ServerKey& server);

// Every key [file] has for the server, in order.
std::vector<std::string> known_keys(
    const std::filesystem::path& file,
    const std::string& host,
    int port
);

// Trusts these keys too, but only for a server [file] says nothing about, not even with a pattern
// or a marker such as @revoked. Throws as trust_server does.
void trust_new_server(
    const std::filesystem::path& file,
    const std::string& host,
    int port,
    const std::vector<std::string>& keys
);

// While it lives, libgit2 finds these keys for [name], another spelling of the server's [own_name],
// and so asks the server for one of their kinds. Nothing trusts them, not ssh either: the other
// functions here pass over them. Any left by a crash go before the next connection.
class KeysToAskFor {
 public:
  KeysToAskFor(
      std::filesystem::path file,
      const std::string& own_name,
      const std::string& name,
      int port,
      const std::vector<std::string>& keys
  );
  ~KeysToAskFor();
  KeysToAskFor(const KeysToAskFor&) = delete;
  KeysToAskFor& operator=(const KeysToAskFor&) = delete;

 private:
  std::filesystem::path file_;
  std::vector<std::string> lines_;
};

// Takes out what a crash left of KeysToAskFor. If it can't, that's only logged.
void forget_keys_to_ask_for(const std::filesystem::path& file);

// Takes this very key for the server out of [file] again.
void forget_server_key(const std::filesystem::path& file, const ServerKey& server);

} // namespace holder::git
