#pragma once

#include "git/GitCredentialProvider.h"
#include "git/PushResult.h"
#include "git/RemoteProbe.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace holder::git {

// The remote a fetch or push was bound to isn't what the repository's configuration now names:
// it was changed after the caller checked it, so nothing was transferred.
class RemoteChangedError : public std::runtime_error {
 public:
  RemoteChangedError()
      : std::runtime_error("The project's remote changed while syncing.") {}
};

// The transfer was ended because Holder is closing, so it says nothing about the remote.
class TransferStoppedError : public std::runtime_error {
 public:
  TransferStoppedError()
      : std::runtime_error("Holder closed before syncing finished.") {}
};

// A fetch brought more than RemoteTransfer::most_bytes, and was stopped.
class TransferTooBigError : public std::runtime_error {
 public:
  TransferTooBigError()
      : std::runtime_error("The Git server sent far more than was expected.") {}
};

// What a connection to a server uses.
struct RemoteAccess {
  std::shared_ptr<GitCredentialProvider> credentials;
  // Called each time Git gets further with a transfer, and never while it only waits. It runs
  // inside libgit2, so it mustn't throw.
  std::function<void()> on_progress = {};
};

// The most that is looked at under one name, as others may be able to add to them for ever.
inline constexpr std::size_t kMostRefs = 1000;
// For a fetch with a limit: a commit, a folder and a file for each.
inline constexpr std::size_t kMostObjects = 3 * kMostRefs;
inline constexpr std::size_t kLargestPiece = 256 * 1024;

// Which repository and remote a transfer is for.
struct RemoteTransfer {
  std::string git_directory; // As libgit2 gives it: UTF-8.
  std::string remote;
  // Only this address, after Git's insteadOf rewrites. See GitRepo::fetch_remote.
  std::optional<std::string> expected_url = std::nullopt;
  RemoteAccess access;
  // What to transfer instead of the branches, as Git writes it: "+refs/a/x:refs/a/x". A fetch can
  // leave out where to put it, and then it's only noted in FETCH_HEAD. So can one of everything
  // under a name, "refs/a/*", up to kMostRefs.
  std::vector<std::string> refspecs = {};
  // Stops a fetch once the server has sent more than this. It's for small things from people who
  // may mean harm, so it also stops at more than kMostObjects, or one that takes more than
  // kLargestPiece to unpack, from a server: a few bytes can stand for a lot of work. Without it
  // there's no limit.
  std::optional<std::size_t> most_bytes = std::nullopt;
};

// Everything Git does over a network, and nothing it does without one. It takes a repository's
// folder, not an open one, and leaves the branch, index, working tree and configuration alone, so
// another process can do it (#1072).
class RemoteGit {
 public:
  virtual ~RemoteGit() = default; // LCOV_EXCL_LINE

  // Brings the remote's commits and updates refs/remotes/<remote>/*. Returns the remote's default
  // branch, or nothing when it names none.
  virtual std::optional<std::string> fetch(const RemoteTransfer& transfer) = 0;

  // The names on the server that start with [prefix], up to kMostRefs. Brings nothing.
  virtual std::vector<std::string> list(
      const RemoteTransfer& transfer,
      const std::string& prefix
  ) = 0;

  // Pushes HEAD to [branch], unless the transfer has refspecs of its own.
  virtual PushResult push(const RemoteTransfer& transfer, const std::string& branch) = 0;

  // Whether [url] answers, and has any branches.
  virtual RemoteProbeResult probe(const std::string& url, const RemoteAccess& access) = 0;

  // The key an SSH server shows when asked for one of the same kinds as [keys]. Nothing when it has
  // none of them, or can't be asked. Goes no further, and trusts nothing.
  virtual std::optional<std::string> key_like(
      const std::string& host,
      int port,
      const std::vector<std::string>& keys
  );
};

// Uses libgit2 in this process, on the calling thread.
std::shared_ptr<RemoteGit> in_process_remote_git();

// Who does the network operations of every GitRepo made while this lives, instead of this process.
// One at a time: what it replaces comes back afterwards.
class RemoteGitScope {
 public:
  explicit RemoteGitScope(std::shared_ptr<RemoteGit> remote_git);
  ~RemoteGitScope();
  RemoteGitScope(const RemoteGitScope&) = delete;
  RemoteGitScope& operator=(const RemoteGitScope&) = delete;

 private:
  std::shared_ptr<RemoteGit> previous_;
};

std::shared_ptr<RemoteGit> default_remote_git();

RemoteProbeStatus classify_remote_probe_error(const std::string& message);
PushStatus classify_push_error(const std::string& message);

// libgit2's credential callback, whose payload is a GitCredentialProvider.
int acquire_git_credential(
    git_credential** out,
    const char* url,
    const char* username_from_url,
    unsigned int allowed_types,
    void* provider
);

} // namespace holder::git
