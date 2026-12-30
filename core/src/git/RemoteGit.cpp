#include "git/RemoteGit.h"

#include "git/GitErrors.h"
#include "git/GitHubHostTrust.h"
#include "git/KnownServers.h"
#include "git/RemoteAddress.h"

#include <git2.h>
#include <sodium.h>
#if __has_include(<git2/sys/errors.h>)
#include <git2/sys/errors.h>
#endif // Older libgit2 releases have git_error_set_str in the public error header.

#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <utility>

namespace holder::git {
namespace {

bool contains_icase(const std::string& haystack, const std::string& needle) {
  std::string h = haystack;
  std::string n = needle;
  std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) {
    return std::tolower(c);
  });
  std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) {
    return std::tolower(c);
  });
  return h.find(n) != std::string::npos;
}

// How Git over HTTPS is refused: GitHub answers 404 for a private repository the account can't see.
bool refused_over_http(const std::string& message) {
  return contains_icase(message, "status code: 401") || contains_icase(message, "status code: 403");
}

bool missing_over_http(const std::string& message) {
  return contains_icase(message, "status code: 404");
}

// As GitHub, Forgejo and Gitea, GitLab, git itself, Gogs and Gitolite say it over SSH. Gitolite
// says the same when it only hides the repository, as GitHub and GitLab do.
bool names_no_repository(const std::string& message) {
  return contains_icase(message, "not found") ||
         contains_icase(message, "cannot find repository") ||
         contains_icase(message, "could not be found") ||
         contains_icase(message, "does not appear to be a git repository") ||
         contains_icase(message, "repository does not exist") ||
         contains_icase(message, "denied by fallthru");
}

} // namespace

RemoteProbeStatus classify_remote_probe_error(const std::string& message) {
  if (refused_over_http(message)) return RemoteProbeStatus::AuthFailed;
  if (missing_over_http(message)) return RemoteProbeStatus::NotFound;
  if (contains_icase(message, "authentication") || contains_icase(message, "permission denied") ||
      contains_icase(message, "publickey") || contains_icase(message, "access denied")) {
    return RemoteProbeStatus::AuthFailed;
  }
  if (names_no_repository(message)) {
    return RemoteProbeStatus::NotFound;
  }
  if (contains_icase(message, "unsupported url protocol") ||
      contains_icase(message, "invalid argument: 'port'") ||
      contains_icase(message, "invalid url") || contains_icase(message, "malformed")) {
    return RemoteProbeStatus::InvalidRemoteUrl;
  }
  if (contains_icase(message, "could not resolve host") ||
      contains_icase(message, "failed to resolve address") ||
      contains_icase(message, "connection refused") ||
      contains_icase(message, "failed to connect") || contains_icase(message, "timed out") ||
      contains_icase(message, "timeout") || contains_icase(message, "failed getting banner")) {
    return RemoteProbeStatus::NetworkError;
  }
  return RemoteProbeStatus::UnknownError;
}

PushStatus classify_push_error(const std::string& message) {
  if (refused_over_http(message)) return PushStatus::AuthFailed;
  if (missing_over_http(message)) return PushStatus::NotFound;
  if (contains_icase(message, "authentication") || contains_icase(message, "permission denied") ||
      contains_icase(message, "publickey") || contains_icase(message, "access denied")) {
    return PushStatus::AuthFailed;
  }
  if (names_no_repository(message)) {
    return PushStatus::NotFound;
  }
  if (contains_icase(message, "non-fast-forward") || contains_icase(message, "non fast forward") ||
      contains_icase(message, "fetch first")) {
    return PushStatus::NonFastForward;
  }
  if (contains_icase(message, "could not resolve host") ||
      contains_icase(message, "failed to resolve address") ||
      contains_icase(message, "connection refused") ||
      contains_icase(message, "failed to connect") || contains_icase(message, "timed out") ||
      contains_icase(message, "timeout") || contains_icase(message, "failed getting banner")) {
    return PushStatus::NetworkError;
  }
  return PushStatus::UnknownError;
}

int acquire_git_credential(
    git_credential** out,
    const char* url,
    const char* username_from_url,
    unsigned int allowed_types,
    void* provider
) {
  auto* credentials = static_cast<GitCredentialProvider*>(provider);
  if (credentials == nullptr) return GIT_PASSTHROUGH; // LCOV_EXCL_LINE
  return credentials->acquire(out, url, username_from_url, allowed_types) ? 0 : GIT_PASSTHROUGH;
}

namespace {

using Remote = std::unique_ptr<git_remote, decltype(&git_remote_free)>;
using Repository = std::unique_ptr<git_repository, decltype(&git_repository_free)>;

Remote take(git_remote* remote) { return {remote, git_remote_free}; }

Repository open_repository(const std::string& git_directory) {
  git_repository* repo = nullptr;
  const int rc = git_repository_open(&repo, git_directory.c_str());
  if (rc != 0) throw git_err("git_repository_open failed", rc);
  return {repo, git_repository_free};
}

// One use of a server. libgit2's callbacks point at this, so it stays where it is.
class Connection {
 public:
  explicit Connection(const RemoteAccess& access)
      : access_(access) {
    if (access_.credentials) access_.credentials->begin_operation();
  }
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  git_remote_callbacks callbacks() {
    git_remote_callbacks callbacks{};
    const int rc = git_remote_init_callbacks(&callbacks, GIT_REMOTE_CALLBACKS_VERSION);
    if (rc != 0) throw git_err("git_remote_init_callbacks failed", rc); // LCOV_EXCL_LINE
    callbacks.payload = this;
    callbacks.certificate_check = [](git_cert* shown, int valid, const char* host, void* self) {
      const int trusted = check_github_host_certificate(shown, valid, host, nullptr);
      if (trusted == GIT_PASSTHROUGH && valid == 0) of(self).refused_key_ = key_of(shown);
      return trusted;
    };
    // LCOV_EXCL_START - libgit2 only calls it when a server asks who this is, as local ones never
    // do.
    callbacks.credentials = [](git_credential** out,
                               const char* url,
                               const char* username,
                               unsigned int allowed_types,
                               void* self) {
      return acquire_git_credential(out, url, username, allowed_types, of(self).credentials());
    };
    // LCOV_EXCL_STOP
    if (!access_.on_progress) return callbacks;
    callbacks.sideband_progress = [](const char*, int, void* self) {
      return of(self).progress();
    };
    callbacks.transfer_progress = [](const git_indexer_progress*, void* self) {
      return of(self).progress();
    };
    callbacks.pack_progress = [](int, std::uint32_t, std::uint32_t, void* self) {
      return of(self).progress();
    };
    callbacks.push_transfer_progress = [](unsigned int, unsigned int, std::size_t, void* self) {
      return of(self).progress();
    };
    return callbacks;
  }

  // The same, for a push: also notes whether it changes anything.
  git_remote_callbacks push_callbacks() {
    auto push = callbacks();
    push.push_negotiation = [](const git_push_update** updates, std::size_t count, void* self) {
      // Negotiation compares actual remote refs with the requested refs, without
      // a separate fetch or relying on potentially stale remote-tracking refs.
      for (std::size_t i = 0; i < count; ++i) {
        if (!git_oid_equal(&updates[i]->src, &updates[i]->dst)) of(self).changed_ = true;
      }
      return 0;
    };
    return push;
  }

  GitCredentialProvider* credentials() const { return access_.credentials.get(); }
  bool changed() const { return changed_; }

  // After connecting to [url] failed: whether that was because of the server's key. If so, says it
  // plainly as Git's error too.
  RemoteProbeStatus server_problem(const char* url) {
    const auto address = url == nullptr ? std::nullopt : ssh_server(url);
    if (saw_no_key(url)) find_other_kind_of_key(*address);
    if (!refused_key_ || !address) return RemoteProbeStatus::UnknownError;
    server_ = ServerKey{address->first, address->second, *refused_key_};
    const bool known = known_by_another_key(known_servers_file(), *server_);
    git_error_set_str(
        GIT_ERROR_SSH,
        (known ? server_->host + " has a different key from the one this device knows it by, so "
                                 "Holder didn't connect. Someone may be pretending to be it."
               : "This device hasn't connected to " + server_->host +
                     " before, and nobody has said to trust its key yet.")
            .c_str()
    );
    return known ? RemoteProbeStatus::ServerChanged : RemoteProbeStatus::UnknownServer;
  }
  const std::optional<ServerKey>& server() const { return server_; }

  // Whether connecting to a server this device knows failed before it showed a key. Either it no
  // longer has a kind of key libgit2 asked for, or the connection was cut.
  bool saw_no_key(const char* url) const {
    const auto address = url == nullptr ? std::nullopt : ssh_server(url);
    return !refused_key_ && address &&
           contains_icase(git_error_message_or_default(""), "unable to exchange encryption keys") &&
           !known_kinds(known_servers_file(), address->first, address->second).empty();
  }

 private:
  static Connection& of(void* self) { return *static_cast<Connection*>(self); }

  // libgit2 asks a server only for the kinds of key known_hosts has for it. One that no longer has
  // any of them can't agree on one, and nobody sees the key it has now. So this connects once more
  // by a name known_hosts doesn't have, only to see that key, and goes no further.
  // A key of a kind known_hosts has can't be why it failed, so then the error stays.
  void find_other_kind_of_key(const std::pair<std::string, int>& server) {
    const auto error = git_error_message_or_default("git_remote_connect failed");
    const auto kinds = known_kinds(known_servers_file(), server.first, server.second);
    // Before 1.9, libgit2 asks a server known by an RSA key only for signatures that current ones
    // refuse, so this happens when nothing has changed.
    int major = 0;
    int minor = 0;
    int patch = 0;
    git_libgit2_version(&major, &minor, &patch);
    if (std::pair(major, minor) < std::pair(1, 9) && kinds.contains("ssh-rsa")) return;
    struct Look {
      const std::string& host;
      std::optional<std::string> key;
    } look{server.first, std::nullopt};
    for (const auto& name : other_spellings(server.first)) {
      const auto url = "ssh://git@" +
                       (name.find(':') == std::string::npos ? name : "[" + name + "]") + ":" +
                       std::to_string(server.second) + "/";
      git_remote* made = nullptr;
      if (git_remote_create_detached(&made, url.c_str()) != 0) continue; // LCOV_EXCL_LINE
      const std::unique_ptr<git_remote, decltype(&git_remote_free)> remote(made, git_remote_free);
      git_remote_callbacks callbacks{};
      const int rc = git_remote_init_callbacks(&callbacks, GIT_REMOTE_CALLBACKS_VERSION);
      if (rc != 0) throw git_err("git_remote_init_callbacks failed", rc); // LCOV_EXCL_LINE
      callbacks.payload = &look;
      callbacks.certificate_check = [](git_cert* shown, int, const char*, void* self) {
        auto& found = *static_cast<Look*>(self);
        // Never one of GitHub's, whose keys can't be replaced.
        if (check_github_host_certificate(shown, 0, found.host.c_str(), nullptr) == GIT_PASSTHROUGH)
          found.key = key_of(shown);
        return static_cast<int>(GIT_ECERTIFICATE);
      };
      git_remote_connect(remote.get(), GIT_DIRECTION_FETCH, &callbacks, nullptr, nullptr);
      if (look.key) break;
    }
    if (look.key && !kinds.contains(look.key->substr(0, look.key->find(' '))))
      refused_key_ = look.key;
    git_error_set_str(GIT_ERROR_SSH, error.c_str());
  }

  // "ssh-ed25519 AAAA...": the key itself starts with its type, after four bytes of length.
  static std::optional<std::string> key_of(const git_cert* shown) {
    if (shown == nullptr || shown->cert_type != GIT_CERT_HOSTKEY_LIBSSH2) return std::nullopt;
    const auto* key = reinterpret_cast<const git_cert_hostkey*>(shown);
    if ((key->type & GIT_CERT_SSH_RAW) == 0 || key->hostkey_len < 4) return std::nullopt;
    const auto* bytes = reinterpret_cast<const unsigned char*>(key->hostkey);
    const std::size_t type = (std::size_t{bytes[0]} << 24U) | (std::size_t{bytes[1]} << 16U) |
                             (std::size_t{bytes[2]} << 8U) | std::size_t{bytes[3]};
    if (type > key->hostkey_len - 4) return std::nullopt;
    std::string base64(
        sodium_base64_ENCODED_LEN(key->hostkey_len, sodium_base64_VARIANT_ORIGINAL),
        '\0'
    );
    sodium_bin2base64(
        base64.data(),
        base64.size(),
        bytes,
        key->hostkey_len,
        sodium_base64_VARIANT_ORIGINAL
    );
    base64.resize(std::strlen(base64.c_str()));
    return std::string(key->hostkey + 4, type) + " " + base64;
  }

  int progress() const {
    access_.on_progress();
    return 0;
  }

  const RemoteAccess& access_;
  bool changed_ = false;
  std::optional<std::string> refused_key_;
  std::optional<ServerKey> server_;
};

std::string local_head_commit_or_empty(git_repository* repo) {
  git_reference* head = nullptr;
  const int rc = git_repository_head(&head, repo);
  if (rc != 0 || head == nullptr) {
    return {};
  }

  const git_oid* oid = git_reference_target(head);
  std::string out;
  if (oid != nullptr) {
    const char* text = git_oid_tostr_s(oid);
    if (text != nullptr) {
      out = text;
    }
  }
  git_reference_free(head);
  return out;
}

// Connects [remote], first as the person signed in when the provider has an address for that. If
// they're refused there, it goes on to the remote's own address, as someone's SSH key may still let
// them in. [callbacks] have to be the ones the transfer then uses: it goes on with this connection.
int connect_either_way(
    git_remote* remote,
    git_direction direction,
    const git_remote_callbacks& callbacks,
    GitCredentialProvider* provider
) {
  const auto connect = [&] {
    return git_remote_connect(remote, direction, &callbacks, nullptr, nullptr);
  };
  const char* saved = direction == GIT_DIRECTION_PUSH ? git_remote_pushurl(remote) : nullptr;
  // A push address someone set by hand is theirs to keep.
  if (provider == nullptr || saved != nullptr || git_remote_url(remote) == nullptr)
    return connect();
  const std::string own = git_remote_url(remote);
  const auto signed_in = provider->signed_in_url(own);
  if (!signed_in) return connect();

  int rc = git_remote_set_instance_url(remote, signed_in->c_str());
  if (rc != 0) return rc; // LCOV_EXCL_LINE
  rc = connect();
  if (rc == 0) return 0;
  const auto error = git_error_message_or_default("git_remote_connect failed");
  const auto status = classify_remote_probe_error(error);
  if (rc != GIT_EAUTH && status != RemoteProbeStatus::AuthFailed &&
      status != RemoteProbeStatus::NotFound)
    return rc;
  provider->begin_operation();
  const int restored = git_remote_set_instance_url(remote, own.c_str());
  if (restored != 0) return restored; // LCOV_EXCL_LINE
  const int own_rc = connect();
  if (own_rc != 0) {
    const auto own_error = git_error_message_or_default("git_remote_connect failed");
    if (own_rc == GIT_EAUTH ||
        classify_remote_probe_error(own_error) == RemoteProbeStatus::AuthFailed)
      git_error_set_str(
          GIT_ERROR_NET,
          "access denied: the account signed in here can't reach this repository"
      );
  }
  return own_rc;
}

int connect_remote(
    git_remote* remote,
    git_direction direction,
    const git_remote_callbacks& callbacks,
    Connection& connection,
    RemoteProbeStatus* server_problem = nullptr
) {
  if (const char* url = git_remote_url(remote); url != nullptr) {
    const int set = git_remote_set_instance_url(remote, with_known_name(url).c_str());
    if (set != 0) return set; // LCOV_EXCL_LINE
  }
  if (const char* url = git_remote_pushurl(remote); url != nullptr) {
    const int set = git_remote_set_instance_pushurl(remote, with_known_name(url).c_str());
    if (set != 0) return set; // LCOV_EXCL_LINE
  }
  int rc = connect_either_way(remote, direction, callbacks, connection.credentials());
  if (rc == 0) return 0;
  const char* push_url = direction == GIT_DIRECTION_PUSH ? git_remote_pushurl(remote) : nullptr;
  const char* used = push_url != nullptr ? push_url : git_remote_url(remote);
  // Connecting again can replace the remote's own copy.
  const std::string url = used == nullptr ? "" : used;
  if (connection.saw_no_key(url.c_str())) {
    // A connection that was only cut works the second time.
    rc = connect_either_way(remote, direction, callbacks, connection.credentials());
    if (rc == 0) return 0;
  }
  const auto problem = connection.server_problem(url.c_str());
  if (server_problem != nullptr) *server_problem = problem;
  return rc;
}

std::string trim_ref_prefix(const std::string& refname, const std::string& prefix) {
  if (refname.rfind(prefix, 0) == 0) {
    return refname.substr(prefix.size());
  }
  return refname; // LCOV_EXCL_LINE
}

// Whether [remote], as looked up, still has the address [expected], which the caller took from
// effective_remote_url: both are after Git's insteadOf rewrites. It's fixed from the lookup on,
// so a check here holds for the whole transfer. Only the main address is compared: a push
// address someone set by hand is theirs to keep.
bool remote_goes_to(const git_remote* remote, const std::optional<std::string>& expected) {
  if (!expected) return true;
  const char* url = git_remote_url(remote);
  return url != nullptr && *expected == url;
}

RemoteProbeResult probe_connection(git_remote* remote, const RemoteAccess& access) {
  Connection connection(access);
  const auto callbacks = connection.callbacks();
  auto server_problem = RemoteProbeStatus::UnknownError;
  const int connect_rc =
      connect_remote(remote, GIT_DIRECTION_FETCH, callbacks, connection, &server_problem);
  if (connect_rc != 0) {
    const std::string error = git_error_message_or_default("git_remote_connect failed");
    return {
        .status = connection.server() ? server_problem : classify_remote_probe_error(error),
        .remote_has_head = false,
        .error_message = error,
        .server = connection.server(),
    };
  }

  const git_remote_head** heads = nullptr;
  size_t heads_len = 0;
  const int ls_rc = git_remote_ls(&heads, &heads_len, remote);
  if (ls_rc !=
      0) { // LCOV_EXCL_START - transport failure classification needs libgit2 transport injection.
    const std::string error = git_error_message_or_default("git_remote_ls failed");
    const auto status = classify_remote_probe_error(error);
    git_remote_disconnect(remote);
    return {
        .status = status,
        .remote_has_head = false,
        .error_message = error,
    };
  }
  // LCOV_EXCL_STOP

  git_remote_disconnect(remote);
  return {
      .status = RemoteProbeStatus::Reachable,
      .remote_has_head = heads_len > 0,
      .error_message = {},
  };
}

// Looks up the transfer's remote, still going where the caller checked. Nothing if there's none.
Remote find_remote(git_repository* repo, const RemoteTransfer& transfer, int& rc) {
  git_remote* found = nullptr;
  rc = git_remote_lookup(&found, repo, transfer.remote.c_str());
  auto remote = take(rc == 0 ? found : nullptr);
  if (remote && !remote_goes_to(remote.get(), transfer.expected_url)) throw RemoteChangedError();
  return remote;
}

class InProcessRemoteGit final : public RemoteGit {
 public:
  std::optional<std::string> fetch(const RemoteTransfer& transfer) override {
    const auto repo = open_repository(transfer.git_directory);
    // Before the remote, which points at it.
    Connection connection(transfer.access);
    int rc = 0;
    const auto remote = find_remote(repo.get(), transfer, rc);
    if (rc != 0) throw git_err("git_remote_lookup failed", rc);

    git_fetch_options options{};
    rc = git_fetch_options_init(&options, GIT_FETCH_OPTIONS_VERSION);
    if (rc != 0) throw git_err("git_fetch_options_init failed", rc); // LCOV_EXCL_LINE
    options.callbacks = connection.callbacks();
    rc = connect_remote(remote.get(), GIT_DIRECTION_FETCH, options.callbacks, connection);
    if (rc == 0) rc = git_remote_fetch(remote.get(), nullptr, &options, nullptr);
    if (rc != 0) throw git_err("git_remote_fetch failed", rc);

    // Only known while connected.
    std::optional<std::string> branch;
    git_buf name = GIT_BUF_INIT;
    if (git_remote_default_branch(&name, remote.get()) == 0 && name.ptr && name.size > 0)
      branch = trim_ref_prefix(name.ptr, "refs/heads/");
    git_buf_dispose(&name);
    return branch;
  }

  PushResult push(const RemoteTransfer& transfer, const std::string& branch) override {
    const auto repo = open_repository(transfer.git_directory);
    PushResult result;
    result.local_head_commit = local_head_commit_or_empty(repo.get());
    const auto failed = [&](const std::string& what) {
      result.error_message = git_error_message_or_default(what);
      result.status = classify_push_error(result.error_message);
      return result;
    };

    // Before the remote, which points at it.
    Connection connection(transfer.access);
    int rc = 0;
    const auto remote = find_remote(repo.get(), transfer, rc);
    if (rc == GIT_ENOTFOUND) {
      result.status = PushStatus::RemoteUnset;
      result.error_message = "Remote not configured: " + transfer.remote;
      return result;
    }
    if (rc != 0) {
      result.error_message = git_error_message_or_default("git_remote_lookup failed");
      return result;
    }

    git_reference* head = nullptr;
    rc = git_repository_head(&head, repo.get());
    git_reference_free(head);
    if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND) {
      result.status = PushStatus::UpToDate;
      return result;
    }
    if (rc != 0) return failed("git_repository_head failed"); // LCOV_EXCL_LINE

    // Push current local HEAD to the resolved remote branch. This avoids failures
    // when local and remote branch names differ.
    const std::string refspec_text = "HEAD:refs/heads/" + branch;
    char* strings[] = {const_cast<char*>(refspec_text.c_str())};
    const git_strarray refspecs{strings, 1};
    git_push_options options{};
    rc = git_push_options_init(&options, GIT_PUSH_OPTIONS_VERSION);
    if (rc != 0) throw git_err("git_push_options_init failed", rc); // LCOV_EXCL_LINE
    options.callbacks = connection.push_callbacks();
    rc = connect_remote(remote.get(), GIT_DIRECTION_PUSH, options.callbacks, connection);
    if (rc == 0) rc = git_remote_push(remote.get(), &refspecs, &options);
    if (rc != 0) return failed("git_remote_push failed");
    result.status = connection.changed() ? PushStatus::Pushed : PushStatus::UpToDate;
    return result;
  }

  RemoteProbeResult probe(const std::string& url, const RemoteAccess& access) override {
    git_remote* remote = nullptr;
    if (git_remote_create_detached(&remote, url.c_str()) !=
        0) { // LCOV_EXCL_START - libgit2 parser failure needs backend injection.
      return {
          RemoteProbeStatus::InvalidRemoteUrl,
          false,
          git_error_message_or_default("Invalid remote URL.")
      };
    } // LCOV_EXCL_STOP
    const auto guard = take(remote);
    return probe_connection(remote, access);
  }
};

} // namespace

std::shared_ptr<RemoteGit> in_process_remote_git() {
  return std::make_shared<InProcessRemoteGit>();
}

namespace {

std::mutex default_mutex;

std::shared_ptr<RemoteGit>& default_locked() {
  static std::shared_ptr<RemoteGit> remote_git = in_process_remote_git();
  return remote_git;
}

} // namespace

RemoteGitScope::RemoteGitScope(std::shared_ptr<RemoteGit> remote_git) {
  const std::lock_guard lock(default_mutex);
  previous_ = std::exchange(default_locked(), std::move(remote_git));
}

RemoteGitScope::~RemoteGitScope() {
  const std::lock_guard lock(default_mutex);
  default_locked() = std::move(previous_);
}

std::shared_ptr<RemoteGit> default_remote_git() {
  const std::lock_guard lock(default_mutex);
  return default_locked();
}

} // namespace holder::git
