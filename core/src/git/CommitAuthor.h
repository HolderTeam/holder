#pragma once

#include <functional>
#include <optional>
#include <string>

namespace holder::git {

struct CommitAuthor {
  std::string name;
  std::string email;
  bool operator==(const CommitAuthor&) const = default;
};

enum class AuthorMode { Automatic, Anonymous, Git, Github, Custom, Pseudonym };
enum class AuthorSource { Host, Git, Github, Custom, Pseudonym, Anonymous, Unavailable, Invalid };

struct AuthorChoice {
  AuthorMode mode;
  CommitAuthor author;
  std::optional<std::string> expected_revision;
};

// Private, versioned selection for a new checkout belonging to the same owner.
struct SaveAuthorSetting {
  std::string revision;
  std::string encoded;
};

struct SaveAuthor {
  AuthorMode mode;
  AuthorSource source;
  CommitAuthor author;
  std::optional<std::string> revision;
};

// Who is making changes to a project with this remote (empty when it has none), if the host knows:
// someone signed in to the service it's on, for example. Called for each commit, from any thread.
using CommitAuthorSource =
    std::function<std::optional<CommitAuthor>(const std::string& remote_url)>;

// Supplies the host account for automatic credit while it lives. One at a time: what it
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
