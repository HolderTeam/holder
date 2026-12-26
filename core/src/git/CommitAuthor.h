#pragma once

#include <functional>
#include <optional>
#include <string>

namespace holder::git {

struct CommitAuthor {
  std::string name;
  std::string email;
};

// Who is making changes to a project with this remote (empty when it has none), if the host knows:
// someone signed in to the service it's on, for example. Called for each commit, from any thread.
using CommitAuthorSource =
    std::function<std::optional<CommitAuthor>(const std::string& remote_url)>;

// Names the author of every commit this process makes while it lives. One at a time: what it
// replaces comes back afterwards. Without an answer, commits use Git's own settings, or "Holder".
class CommitAuthorScope {
 public:
  explicit CommitAuthorScope(CommitAuthorSource source);
  ~CommitAuthorScope();
  CommitAuthorScope(const CommitAuthorScope&) = delete;
  CommitAuthorScope& operator=(const CommitAuthorScope&) = delete;

 private:
  CommitAuthorSource previous_;
};

// Nothing without a source, or when it has no answer or fails: a change is never lost over a name.
std::optional<CommitAuthor> commit_author_for(const std::string& remote_url);

// The username in an address that a service gives an account to stand for it, such as
// 2+bob@users.noreply.github.com, 2-bob@users.noreply.gitlab.com or bob@noreply.codeberg.org.
std::optional<std::string> username_in(const std::string& email);

} // namespace holder::git
