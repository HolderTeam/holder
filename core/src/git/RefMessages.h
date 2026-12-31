#pragma once

#include "git/RemoteGit.h"

#include <git2.h>

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace holder::git {

// Short messages left on a Git server for another device, each on a ref of its own. They are
// outside refs/heads, so nobody gets one by cloning or fetching the repository. The server can
// keep what it was sent, even after it's removed.
//
// Everything here waits for the network, and throws std::runtime_error with the server's or
// libgit2's reason (classify_remote_probe_error).
class RefMessages {
 public:
  struct Message {
    std::string text;
    long long sent_at = 0; // By the sender's clock.
  };
  static constexpr std::size_t kLongest = 64 * 1024;
  // The most that is brought at once, as others can leave anything there.
  static constexpr std::size_t kMostBytes = 4 * 1024 * 1024;

  // For the messages under [prefix], such as "refs/holder/join/x". It works in [folder], which it
  // makes and removes.
  RefMessages(
      std::filesystem::path folder,
      const std::string& address,
      std::string prefix,
      RemoteAccess access
  );
  ~RefMessages();
  RefMessages(const RefMessages&) = delete;
  RefMessages& operator=(const RefMessages&) = delete;

  // Replaces one with the same name, so it can be sent again after an error.
  void send(const std::string& name, const std::string& text, long long now);
  // What is there now under [part], or everything, by name, up to a thousand. Others can write
  // there too: what this couldn't have sent has no message. Throws git::TransferTooBigError when
  // it's more than kMostBytes together.
  std::map<std::string, std::optional<Message>> read_all(const std::string& part = {});
  // Only the messages.
  std::map<std::string, Message> read(const std::string& part = {});
  // One that has already gone is no error.
  void remove(const std::vector<std::string>& names);
  // Only the names, without bringing what they lead to, so nothing is too big for it.
  std::vector<std::string> names();
  // Whatever is there, even if it isn't a message.
  void remove_all();

 private:
  // Brings what is there now under [part]: its names on the server, and their commits.
  std::map<std::string, git_oid> fetch(const std::string& part);
  RemoteTransfer transfer(std::vector<std::string> refspecs) const;

  std::filesystem::path folder_;
  std::string address_;
  std::string prefix_;
  RemoteAccess access_;
  std::shared_ptr<RemoteGit> remote_git_;
};

} // namespace holder::git
