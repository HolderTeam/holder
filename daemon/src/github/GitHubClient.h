// The GitHub API calls behind sharing a project: who can work on its repository, the deploy keys
// of their devices, and the issues devices ask with. The rules for what to do with the answers are
// Core's (contract/interface/messages/device_requests.py).
#pragma once

#include "github/GitHubTransport.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace holder::github {

enum class ErrorKind {
  Unauthorized, // the token isn't good any more: sign in again
  Forbidden,
  NotFound, // or the account can't see it: GitHub gives the same answer for both
  RateLimited,
  Offline, // GitHub couldn't be reached; whether it acted is unknown
  KeyInUse, // the key is already on another repository or account, so can't work here
  KeyringUnavailable, // this device's secret store, which keeps the sign-in, couldn't be used
  Unexpected,
};

// Whether nothing else will work either until this is put right, or has passed.
bool stops_everything(ErrorKind kind);

struct GitHubError : std::runtime_error {
  GitHubError(ErrorKind error_kind, const std::string& message)
      : std::runtime_error(message),
        kind(error_kind) {}

  ErrorKind kind;
  int status = 0; // the HTTP status, or 0 when there was none
  std::optional<int> retry_after_seconds;
};

struct Account {
  long long id = 0; // never changes, unlike the login
  std::string login;
};

// What an account can do on a repository now, however it has access.
struct AccountAccess {
  std::optional<std::string> login; // now, or nothing once the account is deleted
  std::string permission; // admin, write, read or none
};

// Unknown when GitHub shows the repository but not what the account may do there.
enum class RepositoryAccess { Admin, Write, Read, NotVisible, Unknown };

struct RepositoryInfo {
  std::string name; // owner/repo now, which a rename can have changed since it was asked for
  RepositoryAccess access = RepositoryAccess::Unknown;
};

struct Invitation {
  long long id = 0;
  std::string login;
  bool expired = false; // it can't be accepted any more
};

// Where a person has allowed the app on their own account.
struct Installation {
  long long id = 0;
};

struct OwnRepository {
  std::string name; // owner/repo
  bool is_private = false;
};

enum class InviteResult { Invited, AlreadyHasAccess };

struct DeployKey {
  long long id = 0;
  std::string title;
  std::string key; // "type base64"
  bool read_only = false;
};

// GitHub's names are ASCII and ignore case.
std::string lower(std::string_view name);
bool same_name(std::string_view a, std::string_view b);

// Whether two public keys are the same, whatever comment each carries.
bool same_key(const std::string& a, const std::string& b);

struct AddedKey {
  long long id = 0;
  // The key as it already was on this repository, when nothing had to be added.
  std::optional<DeployKey> existing;
};

struct Issue {
  std::int32_t number = 0;
  Account author;
  bool open = false;
  bool completed = false; // closed as completed, rather than as not planned
  bool pull_request = false;
  std::vector<std::string> labels;
  std::string body;
};

// Every call throws GitHubError when it fails. A repository is owner/repo; one that isn't, or a
// login that can't be one, is std::invalid_argument and never reaches GitHub. A renamed repository
// can still be reached by its old name.
class GitHubClient {
 public:
  // [access_token] is asked for before each request, so it can refresh one that has expired.
  // [token_refused] is told when GitHub doesn't accept one, and whether that's the [second] time
  // for this request. It returns whether to ask for another and try again. [before_each] runs
  // ahead of every request and can throw GitHubError to stop there.
  GitHubClient(
      Transport transport,
      std::function<std::string()> access_token,
      std::function<bool(const std::string& token, bool second)> token_refused = {},
      std::function<void()> before_each = {}
  );

  Account authenticated_user();
  // With the name asked for when it isn't visible.
  RepositoryInfo repository_info(const std::string& repository);
  // Whether both names lead to the same repository now, as when one is from before a rename.
  bool same_repository(const std::string& a, const std::string& b);
  // A person or an organization.
  Account repository_owner(const std::string& repository);

  // The app on the account's own repositories, rather than on an organization's; nothing when it
  // isn't allowed there.
  std::optional<Installation> own_installation(long long account_id);
  // A private repository of the account's own, or nothing when it has one of that name already.
  std::optional<OwnRepository> create_repository(
      const std::string& name,
      const std::string& description
  );
  // Nothing when it isn't visible.
  std::optional<OwnRepository> own_repository(const std::string& repository);

  // The repository's own collaborators, with its owner; not those with access through an
  // organization, which only permission() tells.
  std::vector<Account> collaborators(const std::string& repository);
  // What the account can do now, however it has access: admin, write, read or none.
  std::string permission(const std::string& repository, const std::string& login);
  // The account's login now, or nothing once it's deleted.
  std::optional<std::string> login_for(long long account_id);
  // Both of those, by the account's ID. An app's account, such as name[bot], has no permission of
  // its own that could be asked about, so it counts as none.
  AccountAccess account_access(const std::string& repository, long long account_id);
  bool account_exists(const std::string& login);
  // Gives push access. It also changes an existing collaborator's role, so only for someone who
  // can't push yet.
  InviteResult invite(const std::string& repository, const std::string& login);
  std::vector<Invitation> invitations(const std::string& repository);
  // The invitation to [repository] waiting for the signed-in account, which can't see a private
  // repository before accepting it.
  std::optional<Invitation> my_invitation(const std::string& repository);
  // False when it's gone, as when it was cancelled or accepted meanwhile.
  bool accept_invitation(long long invitation_id);
  // Neither says whether there was anything to remove: list again to check.
  void remove_collaborator(const std::string& repository, const std::string& login);
  void cancel_invitation(const std::string& repository, long long invitation_id);

  std::vector<DeployKey> deploy_keys(const std::string& repository);
  // Adds a key with write access, or finds it when this repository already has it, so an
  // interrupted attempt can be repeated.
  AddedKey add_deploy_key(
      const std::string& repository,
      const std::string& title,
      const std::string& public_key
  );
  // Deletes a key and adds it again under another title, which GitHub can't change. The device is
  // cut off in between, so [before_each], a sign-out or a refresh can't stop it half-way.
  AddedKey replace_deploy_key(
      const std::string& repository,
      long long key_id,
      const std::string& title,
      const std::string& public_key
  );
  // False when the repository didn't have it.
  bool delete_deploy_key(const std::string& repository, long long key_id);

  std::int32_t create_issue(
      const std::string& repository,
      const std::string& title,
      const std::string& body,
      const std::string& label
  );
  // Open issues with the label, without the pull requests GitHub lists among them.
  std::vector<Issue> open_issues(const std::string& repository, const std::string& label);
  Issue issue(const std::string& repository, std::int32_t number);
  // Whether the issue was edited after it was filed; nothing when GitHub didn't clearly say.
  std::optional<bool> issue_edited(const std::string& repository, std::int32_t number);
  // Closes the issue, then leaves the comment. Only the closing has to succeed, so repeating this
  // after a failure never comments twice.
  void close_issue(
      const std::string& repository,
      std::int32_t number,
      const std::string& comment,
      bool completed
  );

 private:
  HttpResponse send(HttpRequest request);
  HttpResponse send_as_account(const HttpRequest& request);
  HttpResponse send_ok(const HttpRequest& request);

  Transport transport_;
  std::function<std::string()> access_token_;
  std::function<bool(const std::string&, bool)> token_refused_;
  std::function<void()> before_each_;
  std::optional<std::string> held_token_; // for requests that mustn't be separated
};

// A client that only ever acts as this account.
struct SignedInClient {
  long long account_id = 0;
  GitHubClient client;
};

} // namespace holder::github
