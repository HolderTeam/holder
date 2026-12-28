#include "git/GitRepo.h"

#include "platform/Fs.h"

#include "git/CommitAuthor.h"
#include "git/GitHubHostTrust.h"
#include "git/GitLocks.h"
#include "git/GitSocketStream.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "model/GitLockedError.h"

#include <exception>
#include <git2.h>
#if __has_include(<git2/sys/errors.h>)
#include <git2/sys/errors.h>
#endif // Older libgit2 releases have git_error_set_str in the public error header.
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace fs = std::filesystem;

namespace holder::git {

// libgit2 words a TLS connection that reached the time limit as some form of "SSL error: Resource
// temporarily unavailable".
static std::string readable(const std::string& message) {
  static const std::string would_block = std::generic_category().message(EAGAIN);
  return message.starts_with("SSL error:") && message.ends_with(would_block)
             ? "The server stopped answering: timed out"
             : message;
}

// Always thrown; a locked repository throws its own error from here, so callers can name it.
static std::runtime_error git_err(const std::string& what, int rc) {
  const git_error* e = git_error_last();
  std::string msg = what + " (rc=" + std::to_string(rc) + ")";
  if (e && e->message) {
    msg += ": ";
    msg += readable(e->message);
  }
  if (rc == GIT_ELOCKED) throw holder::model::GitLockedError(msg);
  return std::runtime_error(msg);
}

static std::string oid_to_hex(const git_oid& oid) { return std::string(git_oid_tostr_s(&oid)); }

static const git_oid* tree_entry_oid_or_null(
    git_tree* tree,
    const std::filesystem::path& relative_path,
    git_tree_entry** out_entry
) {
  *out_entry = nullptr;
  if (tree == nullptr) return nullptr;
  const auto path = relative_path.generic_string();
  const int rc = git_tree_entry_bypath(out_entry, tree, path.c_str());
  if (rc == GIT_ENOTFOUND) return nullptr;
  if (rc != 0) throw git_err("git_tree_entry_bypath failed", rc);
  return git_tree_entry_id(*out_entry);
}

static bool commit_changes_path(
    git_repository* repo,
    git_commit* commit,
    const std::filesystem::path& relative_path
) {
  git_tree* tree = nullptr;
  int rc = git_commit_tree(&tree, commit);
  if (rc != 0) throw git_err("git_commit_tree failed", rc);

  git_tree* parent_tree = nullptr;
  git_commit* parent = nullptr;
  if (git_commit_parentcount(commit) > 0) {
    rc = git_commit_parent(&parent, commit, 0);
    if (rc == 0) rc = git_commit_tree(&parent_tree, parent);
    if (rc != 0) {
      git_tree_free(tree);
      git_commit_free(parent);
      throw git_err("git_commit parent tree lookup failed", rc);
    }
  }

  git_tree_entry* entry = nullptr;
  git_tree_entry* parent_entry = nullptr;
  const git_oid* oid = tree_entry_oid_or_null(tree, relative_path, &entry);
  const git_oid* parent_oid = tree_entry_oid_or_null(parent_tree, relative_path, &parent_entry);
  const bool changed = (oid == nullptr) != (parent_oid == nullptr) ||
                       (oid != nullptr && parent_oid != nullptr &&
                        git_oid_equal(oid, parent_oid) == 0);

  git_tree_entry_free(entry);
  git_tree_entry_free(parent_entry);
  git_tree_free(parent_tree);
  git_commit_free(parent);
  git_tree_free(tree);
  (void)repo;
  return changed;
}

// Every changed path, or with a pathspec only those at or under it.
static std::vector<std::string> commit_changed_paths(
    git_repository* repo,
    git_commit* commit,
    const std::string& pathspec = {}
) {
  git_tree* tree = nullptr;
  int rc = git_commit_tree(&tree, commit);
  if (rc != 0) throw git_err("git_commit_tree failed", rc);

  git_tree* parent_tree = nullptr;
  git_commit* parent = nullptr;
  if (git_commit_parentcount(commit) > 0) {
    rc = git_commit_parent(&parent, commit, 0);
    if (rc == 0) rc = git_commit_tree(&parent_tree, parent);
    if (rc != 0) {
      git_tree_free(tree);
      git_commit_free(parent);
      throw git_err("git_commit parent tree lookup failed", rc);
    }
  }

  git_diff_options options{};
  rc = git_diff_options_init(&options, GIT_DIFF_OPTIONS_VERSION);
  char* spec = const_cast<char*>(pathspec.c_str());
  if (!pathspec.empty()) {
    options.pathspec = {&spec, 1};
    options.flags |= GIT_DIFF_DISABLE_PATHSPEC_MATCH;
  }
  git_diff* diff = nullptr;
  if (rc == 0) rc = git_diff_tree_to_tree(&diff, repo, parent_tree, tree, &options);
  git_tree_free(parent_tree);
  git_commit_free(parent);
  git_tree_free(tree);
  if (rc != 0) throw git_err("git_diff_tree_to_tree failed", rc);

  std::vector<std::string> paths;
  const auto count = git_diff_num_deltas(diff);
  for (size_t i = 0; i < count; ++i) {
    const auto* delta = git_diff_get_delta(diff, i);
    if (delta->old_file.path != nullptr) paths.emplace_back(delta->old_file.path);
    if (delta->new_file.path != nullptr &&
        (delta->old_file.path == nullptr ||
         std::string_view(delta->new_file.path) != delta->old_file.path)) {
      // Rename detection is not requested for this diff, so libgit2 emits
      // separate add/delete deltas. Keep support for rename-enabled backends.
      paths.emplace_back(delta->new_file.path); // LCOV_EXCL_LINE
    }
  }
  git_diff_free(diff);
  if (!pathspec.empty())
    std::erase_if(paths, [&](const std::string& path) {
      return path != pathspec && !path.starts_with(pathspec + "/");
    });
  std::sort(paths.begin(), paths.end());
  paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
  return paths;
} // LCOV_EXCL_LINE - excluded rename arm leaves a synthetic end counter.

static GitHistoryCommit history_commit_from(
    git_repository* repo,
    git_commit* commit,
    const git_oid& oid
) {
  GitHistoryCommit item;
  item.oid = oid_to_hex(oid);
  const auto parent_count = git_commit_parentcount(commit);
  item.parent_oids.reserve(parent_count);
  for (unsigned int i = 0; i < parent_count; ++i) {
    item.parent_oids.push_back(oid_to_hex(*git_commit_parent_id(commit, i)));
  }
  if (const auto* author = git_commit_author(commit); author != nullptr) {
    if (author->name != nullptr) item.author_name = author->name;
    if (author->email != nullptr) item.author_email = author->email;
    item.authored_at = static_cast<long long>(author->when.time);
  }
  item.committed_at = static_cast<long long>(git_commit_time(commit));
  if (const auto* message = git_commit_message(commit); message != nullptr) item.message = message;
  item.changed_paths = commit_changed_paths(repo, commit);
  return item;
}

static std::string git_error_message_or_default(const std::string& fallback) {
  const git_error* e = git_error_last();
  if (e && e->message) return readable(e->message);
  return fallback; // LCOV_EXCL_LINE
}

static bool contains_icase(const std::string& haystack, const std::string& needle) {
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
static bool refused_over_http(const std::string& message) {
  return contains_icase(message, "status code: 401") || contains_icase(message, "status code: 403");
}

static bool missing_over_http(const std::string& message) {
  return contains_icase(message, "status code: 404");
}

static RemoteProbeStatus classify_remote_probe_error(const std::string& message) {
  if (refused_over_http(message)) return RemoteProbeStatus::AuthFailed;
  if (missing_over_http(message)) return RemoteProbeStatus::NotFound;
  if (contains_icase(message, "authentication") || contains_icase(message, "permission denied") ||
      contains_icase(message, "publickey") || contains_icase(message, "access denied")) {
    return RemoteProbeStatus::AuthFailed;
  }
  if (contains_icase(message, "repository not found") || contains_icase(message, "not found")) {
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

static PushStatus classify_push_error(const std::string& message) {
  if (refused_over_http(message)) return PushStatus::AuthFailed;
  if (missing_over_http(message)) return PushStatus::NotFound;
  if (contains_icase(message, "authentication") || contains_icase(message, "permission denied") ||
      contains_icase(message, "publickey") || contains_icase(message, "access denied")) {
    return PushStatus::AuthFailed;
  }
  if (contains_icase(message, "repository not found") || contains_icase(message, "not found")) {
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

// LCOV_EXCL_START
static PushResult push_head_error_result(git_remote* remote, const std::string& local_head_commit) {
  const std::string error = git_error_message_or_default("git_repository_head failed");
  git_remote_free(remote);
  return {
      .status = classify_push_error(error),
      .ahead_count = 0,
      .behind_count = 0,
      .local_head_commit = local_head_commit,
      .error_message = error,
  };
}
// LCOV_EXCL_STOP

static std::string configured_default_branch_name() {
  const char* env_branch = std::getenv("GIT_DEFAULT_BRANCH");
  if (env_branch && env_branch[0] != '\0') {
    return std::string(env_branch);
  }

  git_config* cfg = nullptr;
  if (git_config_open_default(&cfg) != 0 || cfg == nullptr) {
    return {};
  }

  git_buf value = GIT_BUF_INIT;
  const int rc = git_config_get_string_buf(&value, cfg, "init.defaultBranch");
  std::string out;
  if (rc == 0 && value.ptr && value.size > 0) {
    out.assign(value.ptr, value.size); // LCOV_EXCL_LINE
  }
  git_buf_dispose(&value);
  git_config_free(cfg);
  return out;
}

static std::string local_head_symbolic_branch_name(git_repository* repo) {
  git_reference* head_ref = nullptr;
  const int rc = git_reference_lookup(&head_ref, repo, "HEAD");
  if (rc != 0 || head_ref == nullptr) {
    return {}; // LCOV_EXCL_LINE
  }

  const char* sym_target = git_reference_symbolic_target(head_ref);
  std::string out;
  if (sym_target != nullptr) {
    static constexpr const char* kHeadsPrefix = "refs/heads/";
    const std::string target(sym_target);
    if (target.rfind(kHeadsPrefix, 0) == 0) {
      out = target.substr(std::char_traits<char>::length(kHeadsPrefix));
    } else {
      out = target; // LCOV_EXCL_LINE
    }
  }
  git_reference_free(head_ref);
  return out;
}

static std::string resolve_branch_name(git_repository* repo, const std::string& requested_branch) {
  if (!requested_branch.empty()) return requested_branch;

  auto head_branch = local_head_symbolic_branch_name(repo);
  if (!head_branch.empty()) return head_branch;

  auto configured = configured_default_branch_name();
  if (!configured.empty()) return configured;

  // Holder fallback branch when no local/default Git branch is discoverable.
  return "cards";
}

static std::string local_head_commit_or_empty(git_repository* repo) {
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

static int git_credential_acquire_cb(
    git_credential** out,
    const char* url,
    const char* username_from_url,
    unsigned int allowed_types,
    void* payload
) {
  auto* provider = static_cast<GitCredentialProvider*>(payload);
  if (provider == nullptr) return GIT_PASSTHROUGH; // LCOV_EXCL_LINE

  return provider->acquire(out, url, username_from_url, allowed_types) ? 0 : GIT_PASSTHROUGH;
}

static git_remote_callbacks make_remote_callbacks(GitCredentialProvider* provider) {
  if (provider != nullptr) provider->begin_operation();
  git_remote_callbacks callbacks{};
  const int rc = git_remote_init_callbacks(&callbacks, GIT_REMOTE_CALLBACKS_VERSION);
  if (rc != 0) throw git_err("git_remote_init_callbacks failed", rc); // LCOV_EXCL_LINE
  callbacks.credentials = git_credential_acquire_cb;
  callbacks.certificate_check = check_github_host_certificate;
  callbacks.payload = provider;
  return callbacks;
}

struct PushCallbackPayload {
  GitCredentialProvider* credentials;
  bool changed = false;
};

static git_remote_callbacks make_push_callbacks(PushCallbackPayload& payload) {
  auto callbacks = make_remote_callbacks(payload.credentials);
  callbacks.payload = &payload;
  callbacks.credentials =
      [](git_credential** out, // LCOV_EXCL_START - thin adapter over the covered
                               // git_credential_acquire_cb; libgit2 only calls it when a push
                               // transport asks for credentials, which local file remotes never do.
         const char* url,
         const char* username,
         unsigned int allowed_types,
         void* data) {
        auto& push = *static_cast<PushCallbackPayload*>(data);
        return git_credential_acquire_cb(out, url, username, allowed_types, push.credentials);
      }; // LCOV_EXCL_STOP
  callbacks.push_negotiation = [](const git_push_update** updates, size_t count, void* data) {
    auto& push = *static_cast<PushCallbackPayload*>(data);
    // Negotiation compares actual remote refs with the requested refs, without
    // a separate fetch or relying on potentially stale remote-tracking refs.
    for (size_t i = 0; i < count; ++i) {
      if (!git_oid_equal(&updates[i]->src, &updates[i]->dst)) push.changed = true;
    }
    return 0;
  };
  return callbacks;
}

// Connects [remote], first as the person signed in when the provider has an address for that. If
// they're refused there, it goes on to the remote's own address, as someone's SSH key may still let
// them in. [callbacks] have to be the ones the transfer then uses: it goes on with this connection.
static int connect_remote(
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

static std::string trim_ref_prefix(const std::string& refname, const std::string& prefix) {
  if (refname.rfind(prefix, 0) == 0) {
    return refname.substr(prefix.size());
  }
  return refname; // LCOV_EXCL_LINE
}

static bool reference_exists(git_repository* repo, const std::string& refname) {
  git_reference* ref = nullptr;
  const int rc = git_reference_lookup(&ref, repo, refname.c_str());
  if (rc == 0) {
    git_reference_free(ref);
    return true;
  }
  return false; // LCOV_EXCL_LINE
}

// Whether the last fetch brought no branches from [name], as from a repository just made and
// still empty, which has nothing to pull.
static bool remote_has_no_branches(git_repository* repo, const std::string& name) {
  git_reference_iterator* refs = nullptr;
  const std::string glob = "refs/remotes/" + name + "/*";
  if (git_reference_iterator_glob_new(&refs, repo, glob.c_str()) != 0)
    return false; // LCOV_EXCL_LINE
  git_reference* ref = nullptr;
  const bool none = git_reference_next(&ref, refs) == GIT_ITEROVER;
  if (ref != nullptr) git_reference_free(ref);
  git_reference_iterator_free(refs);
  return none;
}

static git_oid remote_branch_target_oid_or_throw(
    git_repository* repo,
    const std::string& remote_name,
    const std::string& branch
) {
  const std::string refname = "refs/remotes/" + remote_name + "/" + branch;
  git_reference* ref = nullptr;
  const int rc = git_reference_lookup(&ref, repo, refname.c_str());
  if (rc != 0) throw git_err("git_reference_lookup failed for " + refname, rc);
  const git_oid* oid = git_reference_target(ref);
  if (!oid) {
    git_reference_free(ref); // LCOV_EXCL_LINE
    throw std::runtime_error("Remote reference has no target: " + refname); // LCOV_EXCL_LINE
  }
  git_oid out{};
  git_oid_cpy(&out, oid);
  git_reference_free(ref);
  return out;
}

static void check_pull_worktree(git_repository* repo, bool diverged = false) {
  git_status_options options{};
  int rc = git_status_options_init(&options, GIT_STATUS_OPTIONS_VERSION);
  if (rc != 0) throw git_err("git_status_options_init failed", rc); // LCOV_EXCL_LINE
  options.flags = diverged ? GIT_STATUS_OPT_INCLUDE_UNTRACKED : 0;
  git_status_list* list = nullptr;
  rc = git_status_list_new(&list, repo, &options);
  if (rc != 0) throw git_err("git_status_list_new failed", rc);
  const std::unique_ptr<git_status_list, decltype(&git_status_list_free)> guard(
      list,
      git_status_list_free
  );
  constexpr int index_changes = GIT_STATUS_INDEX_NEW | GIT_STATUS_INDEX_MODIFIED |
                                GIT_STATUS_INDEX_DELETED | GIT_STATUS_INDEX_RENAMED |
                                GIT_STATUS_INDEX_TYPECHANGE | GIT_STATUS_CONFLICTED;
  for (std::size_t i = 0; i < git_status_list_entrycount(list); ++i) {
    const auto status = git_status_byindex(list, i)->status;
    if (status & index_changes) {
      throw PullBlockedByLocalChanges(
          "Pull blocked by staged or unresolved Git changes. Finish or unstage them before retrying."
      );
    }
    if (status & (GIT_STATUS_WT_DELETED | GIT_STATUS_WT_TYPECHANGE)) {
      throw PullBlockedByLocalChanges(
          "Pull blocked by a local deletion or file type change. Review it and commit or restore the affected path before retrying."
      );
    }
    if (diverged) {
      throw PullBlockedByLocalChanges(
          "Pull cannot merge diverged branches while the working tree has local changes. Commit reviewed changes or back them up and clean the working tree before retrying."
      );
    }
  }
}

// Writes core.symlinks=false in the repository's own config, replacing every earlier entry: with
// two, Git takes the last, so setting only the first would leave a later "true" in force.
static int set_symlinks_off(git_repository* repo) {
  git_config* config = nullptr;
  int rc = git_repository_config(&config, repo);
  if (rc != 0) return rc; // LCOV_EXCL_LINE
  git_config* local = nullptr;
  rc = git_config_open_level(&local, config, GIT_CONFIG_LEVEL_LOCAL);
  if (rc == 0) {
    git_config_delete_multivar(local, "core.symlinks", ".*");
    rc = git_config_set_bool(local, "core.symlinks", 0);
    git_config_free(local);
  }
  git_config_free(config);
  return rc;
}

// Checkout writes files from other devices: it goes ahead only with symlinks confirmed off, so a
// committed link can only arrive as a plain file (see GitRepo::refuse_symlinks_on_checkout).
static bool symlinks_off(git_repository* repo) {
  git_config* config = nullptr;
  if (git_repository_config(&config, repo) != 0) return false; // LCOV_EXCL_LINE
  int value = 1;
  const bool read = git_config_get_bool(&value, config, "core.symlinks") == 0;
  git_config_free(config);
  return read && value == 0;
}

static constexpr const char* kSymlinksStillOn =
    "Holder couldn't turn off symlinks for this project, so it won't check out files";

// A last check where files are checked out; GitRepo::confirm_symlinks_off has already made sure
// the handle itself sees the setting.
static void require_symlinks_off(git_repository* repo) {
  if (!symlinks_off(repo)) throw std::runtime_error(kSymlinksStillOn);
}

static void checkout_commit_oid(git_repository* repo, const git_oid& oid) {
  require_symlinks_off(repo);
  git_object* commit_obj = nullptr;
  int rc = git_object_lookup(&commit_obj, repo, &oid, GIT_OBJECT_COMMIT);
  if (rc != 0) throw git_err("git_object_lookup failed", rc);

  git_checkout_options checkout_opts{};
  rc = git_checkout_options_init(&checkout_opts, GIT_CHECKOUT_OPTIONS_VERSION);
  if (rc != 0) throw git_err("git_checkout_options_init failed", rc); // LCOV_EXCL_LINE
  checkout_opts.checkout_strategy = GIT_CHECKOUT_SAFE | GIT_CHECKOUT_RECREATE_MISSING |
                                    GIT_CHECKOUT_DONT_OVERWRITE_IGNORED;
  std::string blocking_path;
  checkout_opts.notify_flags = GIT_CHECKOUT_NOTIFY_CONFLICT;
  checkout_opts.notify_payload = &blocking_path;
  checkout_opts.notify_cb = [](git_checkout_notify_t,
                               const char* path,
                               const git_diff_file*,
                               const git_diff_file*,
                               const git_diff_file*,
                               void* payload) {
    try {
      if (path) *static_cast<std::string*>(payload) = path;
    } catch (const std::bad_alloc&) {
      // The checkout must still stop even if the path cannot be captured.
    }
    return static_cast<int>(GIT_ECONFLICT);
  };
  rc = git_checkout_tree(repo, commit_obj, &checkout_opts);
  git_object_free(commit_obj);
  if (rc == GIT_ECONFLICT) {
    throw PullBlockedByLocalChanges(
        "Pull would overwrite a local file" +
        (blocking_path.empty() ? std::string{} : " (" + blocking_path + ")") +
        ". Review and commit valid changes, or back up your work. Restore tracked files or move "
        "untracked files aside before retrying."
    );
  }
  if (rc != 0) throw git_err("git_checkout_tree failed", rc);
}

enum class ChangeType { AddedOrModified, Deleted };
struct ChangedPath {
  std::string path;
  ChangeType type;
};

// Relative paths that differ between two commits' trees -- used to classify a diverged pull's
// changes into "local-only", "remote-only" and "both" (the conflict set), never to attempt a
// line-level content merge. A null from_oid compares against an empty tree.
static std::vector<ChangedPath> diff_changed_paths(
    git_repository* repo,
    const git_oid* from_oid,
    const git_oid& to_oid
) {
  git_commit* from_commit = nullptr;
  int rc = 0;
  if (from_oid != nullptr) {
    rc = git_commit_lookup(&from_commit, repo, from_oid);
    if (rc != 0) throw git_err("git_commit_lookup (diff from) failed", rc);
  }
  git_commit* to_commit = nullptr;
  rc = git_commit_lookup(&to_commit, repo, &to_oid);
  if (rc != 0) {
    // LCOV_EXCL_START -- to_oid was already resolved once by the caller; a lookup failure here
    // means the object database changed or was corrupted between the two calls.
    git_commit_free(from_commit);
    throw git_err("git_commit_lookup (diff to) failed", rc);
    // LCOV_EXCL_STOP
  }

  git_tree* from_tree = nullptr;
  if (from_commit != nullptr) rc = git_commit_tree(&from_tree, from_commit);
  if (rc != 0) {
    // LCOV_EXCL_START
    git_commit_free(from_commit);
    git_commit_free(to_commit);
    throw git_err("git_commit_tree (diff from) failed", rc);
    // LCOV_EXCL_STOP
  }
  git_tree* to_tree = nullptr;
  rc = git_commit_tree(&to_tree, to_commit);
  if (rc != 0) {
    // LCOV_EXCL_START
    git_tree_free(from_tree);
    git_commit_free(from_commit);
    git_commit_free(to_commit);
    throw git_err("git_commit_tree (diff to) failed", rc);
    // LCOV_EXCL_STOP
  }

  git_diff_options diff_opts{};
  rc = git_diff_options_init(&diff_opts, GIT_DIFF_OPTIONS_VERSION);
  git_diff* diff = nullptr;
  if (rc == 0) rc = git_diff_tree_to_tree(&diff, repo, from_tree, to_tree, &diff_opts);

  git_tree_free(from_tree);
  git_tree_free(to_tree);
  git_commit_free(from_commit);
  git_commit_free(to_commit);
  if (rc != 0) throw git_err("git_diff_tree_to_tree failed", rc); // LCOV_EXCL_LINE

  std::vector<ChangedPath> result;
  const size_t n = git_diff_num_deltas(diff);
  for (size_t i = 0; i < n; ++i) {
    const git_diff_delta* delta = git_diff_get_delta(diff, i);
    const char* path = delta->new_file.path ? delta->new_file.path : delta->old_file.path;
    const auto type = delta->status == GIT_DELTA_DELETED ? ChangeType::Deleted
                                                         : ChangeType::AddedOrModified;
    result.push_back({std::string(path), type});
  }
  git_diff_free(diff);
  return result;
}

namespace {

void apply_stall_limit(std::chrono::milliseconds limit) {
  // Instead of libgit2's own limit, which would keep waking SSH there without ending its wait.
  if (git_sockets_need_limit()) return limit_git_sockets(limit);
  if (git_libgit2_opts(GIT_OPT_SET_SERVER_TIMEOUT, static_cast<int>(limit.count())) != 0)
    throw std::runtime_error("cannot limit how long Git waits for a server"); // LCOV_EXCL_LINE
}

// libgit2's global init is refcounted, and the 0->1 / 1->0 transitions run and
// tear down real subsystem setup (default homedir, TLS, Windows sockets). With
// one GitRepo per Git operation, a balanced init/shutdown per instance drives
// that refcount back to zero between operations -- after which a later
// git_repository_open fails outright on Windows. Initialize once for the
// process and never shut down; this matches configure_git_home's own
// permanent reference and the requirement noted there.
void ensure_libgit2_initialized() {
  static const int once = [] {
    const int references = git_libgit2_init();
    apply_stall_limit(kGitStallLimit);
    return references;
  }();
  (void)once;
}

} // namespace

void set_git_stall_limit(std::chrono::milliseconds limit) {
  ensure_libgit2_initialized();
  apply_stall_limit(limit);
}

GitRepo::GitRepo()
    : credential_provider_(std::make_shared<SshAgentAndFileCredentialProvider>()) {
  ensure_libgit2_initialized();
}

GitRepo::~GitRepo() {
  if (repo_) {
    git_repository_free(reinterpret_cast<git_repository*>(repo_));
    repo_ = nullptr;
  }
}

void GitRepo::set_credential_provider(std::shared_ptr<GitCredentialProvider> provider) {
  credential_provider_ = std::move(provider);
}

void GitRepo::ensure_open() const {
  if (!repo_) throw std::runtime_error("GitRepo not opened");
}

void GitRepo::open_or_init(const fs::path& repo_dir) {
  if (repo_) {
    git_repository_free(reinterpret_cast<git_repository*>(repo_));
    repo_ = nullptr;
  }

  repo_dir_ = repo_dir;
  std::error_code ec;
  fs::create_directories(repo_dir_, ec);
  if (ec)
    throw std::runtime_error(
        "Failed to create repo dir: " + repo_dir_.string() + " (" + ec.message() + ")"
    );

  git_repository* r = nullptr;

  // Try open first
  int rc = git_repository_open(&r, repo_dir_.string().c_str());
  if (rc == 0) {
    repo_ = r;
    clear_leftover_locks(r);
    refuse_symlinks_on_checkout();
    spdlog::info("Opened existing git repo: {}", repo_dir_.string());
    return;
  }

  // Otherwise init
  git_repository_init_options opts{};
  rc = git_repository_init_options_init(&opts, GIT_REPOSITORY_INIT_OPTIONS_VERSION);
  if (rc != 0) throw git_err("git_repository_init_options_init failed", rc); // LCOV_EXCL_LINE
  opts.flags = GIT_REPOSITORY_INIT_MKPATH; // make dirs
  opts.mode = GIT_REPOSITORY_INIT_SHARED_UMASK;

  rc = git_repository_init_ext(&r, repo_dir_.string().c_str(), &opts);
  if (rc != 0) throw git_err("git_repository_init_ext failed", rc);

  repo_ = r;
  refuse_symlinks_on_checkout();
  spdlog::info("Initialized new git repo: {}", repo_dir_.string());
}

void GitRepo::open_for_writing(const fs::path& repo_dir) {
  open_or_init(repo_dir);
  require_unlocked();
}

void GitRepo::require_unlocked() {
  ensure_open();
  holder::git::require_unlocked(reinterpret_cast<git_repository*>(repo_));
}

// A project's files come from every device that syncs it: a committed symlink is checked out as a
// small file holding its target, never as a link that could lead outside the project.
void GitRepo::refuse_symlinks_on_checkout() {
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_config* config = nullptr;
  int rc = git_repository_config(&config, repo);
  if (rc != 0) throw git_err("git_repository_config failed", rc); // LCOV_EXCL_LINE
  int current = 1;
  const bool off = git_config_get_bool(&current, config, "core.symlinks") == 0 && current == 0;
  git_config_free(config);
  if (!off) rc = set_symlinks_off(repo);
  // Another open of the same repository may hold the config's lock; it's setting the same value,
  // and the writes below refuse links anyway, so opening carries on.
  if (rc != 0)
    spdlog::warn("Couldn't set core.symlinks=false for {}", repo_dir_.string()); // LCOV_EXCL_LINE
}

void GitRepo::open_existing(const fs::path& repo_dir) {
  open_existing_without_config_changes(repo_dir);
  refuse_symlinks_on_checkout();
}

void GitRepo::open_existing_without_config_changes(const fs::path& repo_dir) {
  if (repo_) {
    git_repository_free(reinterpret_cast<git_repository*>(repo_));
    repo_ = nullptr;
  }

  repo_dir_ = repo_dir;
  git_repository* r = nullptr;
  const int rc = git_repository_open(&r, repo_dir_.string().c_str());
  if (rc != 0) throw git_err("git_repository_open failed", rc);
  repo_ = r;
  clear_leftover_locks(r);
}

std::vector<std::string> GitRepo::clear_locks() {
  ensure_open();
  return clear_all_locks(reinterpret_cast<git_repository*>(repo_));
}

std::optional<fs::path> GitRepo::working_directory() const {
  ensure_open();
  const auto* path = git_repository_workdir(reinterpret_cast<git_repository*>(repo_));
  if (!path) return std::nullopt;
  const std::string_view utf8(path);
  return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

void GitRepo::write_file(const fs::path& relative_path, const std::string& content) {
  ensure_open();

  // repo workdir:
  const char* wd = git_repository_workdir(reinterpret_cast<git_repository*>(repo_));
  if (!wd) throw std::runtime_error("Repository has no working directory (bare?)");

  holder::core::require_no_link_below(fs::path(wd), relative_path);
  fs::path full = fs::path(wd) / relative_path;

  std::error_code ec;
  fs::create_directories(full.parent_path(), ec);
  if (ec)
    // LCOV_EXCL_START
    throw std::runtime_error(
        "Failed to create dirs: " + full.parent_path().string() + " (" + ec.message() + ")"
    );
  // LCOV_EXCL_STOP

  holder::core::RealFs{}.write_file(full, content);

  spdlog::info("Wrote file: {}", full.string());
}

void GitRepo::stage_path(const fs::path& relative_path) {
  ensure_open();

  git_index* index = nullptr;
  int rc = git_repository_index(&index, reinterpret_cast<git_repository*>(repo_));
  if (rc != 0) throw git_err("git_repository_index failed", rc);

  // libgit2 expects POSIX paths inside repo
  std::string p = relative_path.generic_string();

  rc = git_index_add_bypath(index, p.c_str());
  if (rc != 0) {
    git_index_free(index);
    throw git_err("git_index_add_bypath failed for " + p, rc);
  }

  rc = git_index_write(index);
  git_index_free(index);
  if (rc != 0) throw git_err("git_index_write failed", rc);

  spdlog::info("Staged path: {}", p);
}

void GitRepo::stage_paths(const std::vector<fs::path>& relative_paths) {
  ensure_open();
  if (relative_paths.empty()) return;

  git_index* index = nullptr;
  int rc = git_repository_index(&index, reinterpret_cast<git_repository*>(repo_));
  if (rc != 0) throw git_err("git_repository_index failed", rc);

  for (const auto& relative_path : relative_paths) {
    const std::string p = relative_path.generic_string();
    rc = git_index_add_bypath(index, p.c_str());
    if (rc != 0) {
      git_index_free(index);
      throw git_err("git_index_add_bypath failed for " + p, rc);
    }
  }

  rc = git_index_write(index);
  git_index_free(index);
  if (rc != 0) throw git_err("git_index_write failed", rc); // LCOV_EXCL_LINE

  spdlog::info("Staged {} paths", relative_paths.size());
}

void GitRepo::remove_path(const fs::path& relative_path) { remove_paths({relative_path}); }

void GitRepo::remove_paths(const std::vector<fs::path>& relative_paths) {
  ensure_open();
  if (relative_paths.empty()) return;

  git_index* index = nullptr;
  int rc = git_repository_index(&index, reinterpret_cast<git_repository*>(repo_));
  if (rc != 0) throw git_err("git_repository_index failed", rc);

  for (const auto& relative_path : relative_paths) {
    const std::string p = relative_path.generic_string();
    rc = git_index_remove_bypath(index, p.c_str());
    if (rc != 0) {
      git_index_free(index); // LCOV_EXCL_LINE
      throw git_err("git_index_remove_bypath failed for " + p, rc); // LCOV_EXCL_LINE
    }
  }

  rc = git_index_write(index);
  git_index_free(index);
  if (rc != 0) throw git_err("git_index_write failed", rc);

  spdlog::info("Removed {} paths", relative_paths.size());
}

void GitRepo::make_signature(void** out_sig) const {
  ensure_open();
  git_signature* sig = nullptr;

  std::string remote_url;
  git_remote* origin = nullptr;
  if (git_remote_lookup(&origin, reinterpret_cast<git_repository*>(repo_), "origin") == 0) {
    const char* url = git_remote_url(origin);
    remote_url = url ? url : "";
    git_remote_free(origin);
  }
  int rc = 0;
  if (const auto author = commit_author_for(remote_url)) {
    // A name set in Git is the person's own, and says more than their username, which the address
    // carries anyway. Read by itself: git_signature_default finds nothing without an address too.
    std::string own_name;
    git_config* config = nullptr;
    if (git_repository_config(&config, reinterpret_cast<git_repository*>(repo_)) == 0) {
      git_buf own = GIT_BUF_INIT;
      if (git_config_get_string_buf(&own, config, "user.name") == 0)
        own_name.assign(own.ptr, own.size);
      git_buf_dispose(&own);
      git_config_free(config);
    }
    // Git refuses a name it can't write, such as an empty one or one with < or > in it.
    rc = git_signature_now(&sig, own_name.c_str(), author->email.c_str());
    if (rc != 0) rc = git_signature_now(&sig, author->name.c_str(), author->email.c_str());
    if (rc == 0) {
      *out_sig = sig;
      return;
    }
  }

  // Try user's git config (user.name/user.email)
  rc = git_signature_default(&sig, reinterpret_cast<git_repository*>(repo_));
  if (rc == 0 && sig) {
    *out_sig = sig;
    return;
  }

  // Fallback: placeholders (v0.1). Cards can later help set real identity.
  rc = git_signature_now(&sig, "Holder", "holder@localhost");
  if (rc != 0) throw git_err("git_signature_now failed", rc);

  *out_sig = sig;
}

void GitRepo::commit(const std::string& message) {
  ensure_open();

  git_index* index = nullptr;
  int rc = git_repository_index(&index, reinterpret_cast<git_repository*>(repo_));
  if (rc != 0) throw git_err("git_repository_index failed", rc);

  git_oid tree_oid{};
  rc = git_index_write_tree(&tree_oid, index);
  if (rc != 0) {
    git_index_free(index); // LCOV_EXCL_LINE
    throw git_err("git_index_write_tree failed", rc); // LCOV_EXCL_LINE
  }

  rc = git_index_write(index);
  git_index_free(index);
  if (rc != 0) throw git_err("git_index_write failed", rc);

  git_tree* tree = nullptr;
  rc = git_tree_lookup(&tree, reinterpret_cast<git_repository*>(repo_), &tree_oid);
  if (rc != 0) throw git_err("git_tree_lookup failed", rc);

  git_signature* sig = nullptr;
  make_signature(reinterpret_cast<void**>(&sig));

  // Determine if HEAD exists (initial commit vs subsequent)
  git_reference* head_ref = nullptr;
  rc = git_repository_head(&head_ref, reinterpret_cast<git_repository*>(repo_));

  git_oid commit_oid{};

  // No commits yet (either HEAD missing or branch is unborn)
  if (rc == GIT_ENOTFOUND || rc == GIT_EUNBORNBRANCH) {
    rc = git_commit_create_v(
        &commit_oid,
        reinterpret_cast<git_repository*>(repo_),
        "HEAD",
        sig,
        sig,
        nullptr,
        message.c_str(),
        tree,
        0
    );

    git_tree_free(tree);
    git_signature_free(sig);

    if (rc != 0) throw git_err("git_commit_create_v (initial) failed", rc);

    spdlog::info("Created initial commit.");
    return;
  }

  if (rc != 0) {
    git_tree_free(tree);
    git_signature_free(sig);
    throw git_err("git_repository_head failed", rc);
  }

  // Lookup parent commit
  const git_oid* parent_oid = git_reference_target(head_ref);
  if (!parent_oid) {
    git_reference_free(head_ref); // LCOV_EXCL_LINE
    git_tree_free(tree); // LCOV_EXCL_LINE
    git_signature_free(sig); // LCOV_EXCL_LINE
    throw std::runtime_error("HEAD has no target oid"); // LCOV_EXCL_LINE
  }

  git_commit* parent = nullptr;
  rc = git_commit_lookup(&parent, reinterpret_cast<git_repository*>(repo_), parent_oid);
  git_reference_free(head_ref);
  if (rc != 0) {
    git_tree_free(tree);
    git_signature_free(sig);
    throw git_err("git_commit_lookup failed", rc);
  }

  rc = git_commit_create_v(
      &commit_oid,
      reinterpret_cast<git_repository*>(repo_),
      "HEAD",
      sig,
      sig,
      nullptr,
      message.c_str(),
      tree,
      1,
      parent
  );

  git_commit_free(parent);
  git_tree_free(tree);
  git_signature_free(sig);

  if (rc != 0) throw git_err("git_commit_create_v failed", rc);

  spdlog::info("Created commit: {}", message);
}

void GitRepo::set_remote(const std::string& name, const std::string& url) {
  ensure_open();

  git_remote* remote = nullptr;
  const int lookup =
      git_remote_lookup(&remote, reinterpret_cast<git_repository*>(repo_), name.c_str());
  if (lookup == 0) {
    git_remote_free(remote);
    const int rc =
        git_remote_set_url(reinterpret_cast<git_repository*>(repo_), name.c_str(), url.c_str());
    if (rc != 0) throw git_err("git_remote_set_url failed", rc);
    spdlog::info("Updated git remote {} -> {}", name, url);
    return;
  }
  if (lookup != GIT_ENOTFOUND) {
    throw git_err("git_remote_lookup failed", lookup); // LCOV_EXCL_LINE
  }

  const int rc = git_remote_create(
      &remote,
      reinterpret_cast<git_repository*>(repo_),
      name.c_str(),
      url.c_str()
  );
  if (rc != 0) throw git_err("git_remote_create failed", rc);
  git_remote_free(remote);
  spdlog::info("Created git remote {} -> {}", name, url);
}

void GitRepo::remove_remote(const std::string& name) {
  ensure_open();

  const int rc = git_remote_delete(reinterpret_cast<git_repository*>(repo_), name.c_str());
  if (rc == GIT_ENOTFOUND) {
    return;
  }
  if (rc != 0) throw git_err("git_remote_delete failed", rc);
  spdlog::info("Removed git remote {}", name);
}

static RemoteProbeResult probe_connection(git_remote* remote, GitCredentialProvider* credentials) {
  const std::unique_ptr<git_remote, decltype(&git_remote_free)> guard(remote, git_remote_free);
  auto callbacks = make_remote_callbacks(credentials);
  const int connect_rc = connect_remote(remote, GIT_DIRECTION_FETCH, callbacks, credentials);
  if (connect_rc != 0) {
    const std::string error = git_error_message_or_default("git_remote_connect failed");
    const auto status = classify_remote_probe_error(error);
    return {
        .status = status,
        .remote_has_head = false,
        .error_message = error,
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

RemoteProbeResult GitRepo::probe_remote(const std::string& name) {
  ensure_open();
  git_remote* remote = nullptr;
  const int lookup =
      git_remote_lookup(&remote, reinterpret_cast<git_repository*>(repo_), name.c_str());
  if (lookup == GIT_ENOTFOUND) {
    return {RemoteProbeStatus::RemoteUnset, false, "Remote not configured: " + name};
  }
  if (lookup != 0) { // LCOV_EXCL_START - libgit2 lookup failure needs backend injection.
    return {
        RemoteProbeStatus::UnknownError,
        false,
        git_error_message_or_default("git_remote_lookup failed")
    };
  } // LCOV_EXCL_STOP
  return probe_connection(remote, credential_provider_.get());
}

RemoteProbeResult GitRepo::probe_remote_url(const std::string& url) {
  if (url.empty()) return {RemoteProbeStatus::RemoteUnset, false, "Remote URL is not configured."};
  git_remote* remote = nullptr;
  if (git_remote_create_detached(&remote, url.c_str()) !=
      0) { // LCOV_EXCL_START - libgit2 parser failure needs backend injection.
    return {
        RemoteProbeStatus::InvalidRemoteUrl,
        false,
        git_error_message_or_default("Invalid remote URL.")
    };
  } // LCOV_EXCL_STOP
  return probe_connection(remote, credential_provider_.get());
}

namespace {
// Whether [remote], as looked up, still has the address [expected], which the caller took from
// effective_remote_url: both are after Git's insteadOf rewrites. It's fixed from the lookup on,
// so a check here holds for the whole transfer. Only the main address is compared: a push
// address someone set by hand is theirs to keep.
bool remote_goes_to(const git_remote* remote, const std::optional<std::string>& expected) {
  if (!expected) return true;
  const char* url = git_remote_url(remote);
  return url != nullptr && *expected == url;
}
} // namespace

std::optional<std::string> GitRepo::effective_remote_url(const std::string& name) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_remote* remote = nullptr;
  const int rc = git_remote_lookup(&remote, repo, name.c_str());
  if (rc == GIT_ENOTFOUND) return std::nullopt;
  if (rc != 0) throw git_err("git_remote_lookup failed", rc); // LCOV_EXCL_LINE
  const char* url = git_remote_url(remote);
  std::optional<std::string> result = url ? std::optional<std::string>(url) : std::nullopt;
  git_remote_free(remote);
  return result;
}

void GitRepo::visit_head_files(
    const fs::path& repo_dir,
    const std::string& folder,
    const std::function<void(const std::string& path, std::string_view bytes)>& visit
) {
  struct Walk {
    git_repository* repo = nullptr;
    git_object* tree = nullptr;
    std::string folder;
    const std::function<void(const std::string&, std::string_view)>* visit = nullptr;
    std::exception_ptr error;

    Walk() { git_libgit2_init(); }
    ~Walk() {
      git_object_free(tree);
      git_repository_free(repo);
      git_libgit2_shutdown();
    }
    Walk(const Walk&) = delete;
    Walk& operator=(const Walk&) = delete;
  } walk;
  walk.folder = folder;
  walk.visit = &visit;
  int rc = git_repository_open_ext(
      &walk.repo,
      repo_dir.string().c_str(),
      GIT_REPOSITORY_OPEN_NO_SEARCH,
      nullptr
  );
  if (rc == GIT_ENOTFOUND) return;
  if (rc != 0) throw git_err("git_repository_open failed", rc);
  rc = git_revparse_single(&walk.tree, walk.repo, ("HEAD:" + folder).c_str());
  if (rc == GIT_ENOTFOUND) return;
  if (rc != 0) throw git_err("git_revparse_single failed", rc);
  if (git_object_type(walk.tree) != GIT_OBJECT_TREE) return;
  rc = git_tree_walk(
      reinterpret_cast<git_tree*>(walk.tree),
      GIT_TREEWALK_PRE,
      [](const char* parent, const git_tree_entry* entry, void* payload) {
        auto& found = *static_cast<Walk*>(payload);
        if (git_tree_entry_type(entry) != GIT_OBJECT_BLOB) return 0;
        git_blob* blob = nullptr;
        if (const int failed = git_blob_lookup(&blob, found.repo, git_tree_entry_id(entry)))
          return failed;
        try {
          (*found.visit)(
              found.folder + "/" + parent + git_tree_entry_name(entry),
              {static_cast<const char*>(git_blob_rawcontent(blob)), git_blob_rawsize(blob)}
          );
        } catch (...) {
          found.error = std::current_exception();
        }
        git_blob_free(blob);
        return found.error ? -1 : 0;
      },
      &walk
  );
  if (walk.error) std::rethrow_exception(walk.error);
  if (rc != 0) throw git_err("git_tree_walk failed", rc);
}

std::optional<std::string> GitRepo::saved_remote_url(
    const fs::path& repo_dir,
    const std::string& name
) {
  git_libgit2_init();
  std::optional<std::string> result;
  git_repository* repo = nullptr;
  git_config* config = nullptr;
  git_config* snapshot = nullptr;
  const char* url = nullptr;
  // Never a repository further up: a project folder without its own has no remote.
  if (git_repository_open_ext(
          &repo,
          repo_dir.string().c_str(),
          GIT_REPOSITORY_OPEN_NO_SEARCH,
          nullptr
      ) == 0 &&
      git_repository_config(&config, repo) == 0 && git_config_snapshot(&snapshot, config) == 0 &&
      git_config_get_string(&url, snapshot, ("remote." + name + ".url").c_str()) == 0 &&
      url != nullptr && *url != '\0')
    result = url;
  git_config_free(snapshot);
  git_config_free(config);
  git_repository_free(repo);
  git_libgit2_shutdown();
  return result;
}

PushResult GitRepo::push_branch(
    const std::string& name,
    const std::string& branch,
    bool set_upstream,
    const std::optional<std::string>& expected_url
) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  const auto local_head_commit = local_head_commit_or_empty(repo);
  const auto resolved_branch = resolve_branch_name(repo, branch);
  if (resolved_branch.empty()) {
    return {
        .status = PushStatus::UnknownError,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = local_head_commit,
        .error_message =
            "No branch configured. Set GIT_DEFAULT_BRANCH or git config init.defaultBranch.", // LCOV_EXCL_LINE
    }; // LCOV_EXCL_LINE
  }

  git_remote* remote = nullptr;
  const int lookup = git_remote_lookup(&remote, repo, name.c_str());
  if (lookup == GIT_ENOTFOUND) {
    return {
        .status = PushStatus::RemoteUnset,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = local_head_commit,
        .error_message = "Remote not configured: " + name,
    }; // LCOV_EXCL_LINE - gcov artefact: designated-initializer closer is executed but never
       // counted.
  }
  if (lookup != 0) {
    return {
        .status = PushStatus::UnknownError,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = local_head_commit,
        .error_message = git_error_message_or_default("git_remote_lookup failed"), // LCOV_EXCL_LINE
    }; // LCOV_EXCL_LINE
  }
  if (!remote_goes_to(remote, expected_url)) {
    git_remote_free(remote);
    throw RemoteChangedError();
  }

  git_reference* head = nullptr;
  int rc = git_repository_head(&head, repo);
  if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND) {
    git_remote_free(remote);
    return {
        .status = PushStatus::UpToDate,
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = local_head_commit,
        .error_message = {},
    }; // LCOV_EXCL_LINE - gcov artefact: designated-initializer closer is executed but never
       // counted.
  }
  if (rc != 0) {
    return push_head_error_result(remote, local_head_commit); // LCOV_EXCL_LINE
  }
  git_reference_free(head);

  // Push current local HEAD to the resolved remote branch. This avoids failures
  // when local and remote branch names differ.
  const std::string refspec_text = "HEAD:refs/heads/" + resolved_branch;
  char* strings[] = {const_cast<char*>(refspec_text.c_str())};
  git_strarray refspecs{strings, 1};
  git_push_options push_opts{};
  rc = git_push_options_init(&push_opts, GIT_PUSH_OPTIONS_VERSION);
  if (rc != 0) throw git_err("git_push_options_init failed", rc); // LCOV_EXCL_LINE
  PushCallbackPayload push_payload{credential_provider_.get()};
  push_opts.callbacks = make_push_callbacks(push_payload);
  rc = connect_remote(remote, GIT_DIRECTION_PUSH, push_opts.callbacks, credential_provider_.get());
  if (rc == 0) rc = git_remote_push(remote, &refspecs, &push_opts);
  if (rc != 0) {
    const std::string error = git_error_message_or_default("git_remote_push failed");
    git_remote_free(remote);
    return {
        .status = classify_push_error(error),
        .ahead_count = 0,
        .behind_count = 0,
        .local_head_commit = local_head_commit,
        .error_message = error,
    }; // LCOV_EXCL_LINE - gcov artefact: designated-initializer closer is executed but never
       // counted.
  }

  if (set_upstream) {
    git_reference* local_branch = nullptr;
    const std::string local_ref_name = "refs/heads/" + resolved_branch;
    if (git_reference_lookup(&local_branch, repo, local_ref_name.c_str()) == 0) {
      const std::string upstream = name + "/" + resolved_branch;
      // Best-effort: ignore failure here; push already succeeded.
      (void)git_branch_set_upstream(local_branch, upstream.c_str());
      git_reference_free(local_branch);
    }
  }

  git_remote_free(remote);
  return {
      .status = push_payload.changed ? PushStatus::Pushed : PushStatus::UpToDate,
      .ahead_count = 0,
      .behind_count = 0,
      .local_head_commit = local_head_commit,
      .error_message = {},
  }; // LCOV_EXCL_LINE - gcov artefact: designated-initializer closer is executed but never counted.
}

void GitRepo::pull_remote_ff_only(const std::string& name) {
  fetch_remote(name);
  pull_fetched_ff_only(name);
}

void GitRepo::fetch_remote(
    const std::string& name,
    const std::optional<std::string>& expected_url
) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  fetched_default_branch_.erase(name);

  git_remote* remote = nullptr;
  int rc = git_remote_lookup(&remote, repo, name.c_str());
  if (rc != 0) throw git_err("git_remote_lookup failed", rc);
  if (!remote_goes_to(remote, expected_url)) {
    git_remote_free(remote);
    throw RemoteChangedError();
  }

  git_fetch_options fetch_opts{};
  rc = git_fetch_options_init(&fetch_opts, GIT_FETCH_OPTIONS_VERSION);
  if (rc != 0) throw git_err("git_fetch_options_init failed", rc); // LCOV_EXCL_LINE
  fetch_opts.callbacks = make_remote_callbacks(credential_provider_.get());
  rc =
      connect_remote(remote, GIT_DIRECTION_FETCH, fetch_opts.callbacks, credential_provider_.get());
  if (rc == 0) rc = git_remote_fetch(remote, nullptr, &fetch_opts, nullptr);
  if (rc != 0) {
    git_remote_free(remote);
    throw git_err("git_remote_fetch failed", rc);
  }

  std::string remote_branch;
  git_buf default_branch_buf = GIT_BUF_INIT;
  rc = git_remote_default_branch(&default_branch_buf, remote);
  if (rc == 0 && default_branch_buf.ptr && default_branch_buf.size > 0) {
    remote_branch = trim_ref_prefix(default_branch_buf.ptr, "refs/heads/");
  }
  git_buf_dispose(&default_branch_buf);
  git_remote_free(remote);
  if (!remote_branch.empty()) fetched_default_branch_[name] = remote_branch;
}

std::string GitRepo::fetched_remote_branch(const std::string& name) const {
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  std::string remote_branch;
  if (const auto fetched = fetched_default_branch_.find(name);
      fetched != fetched_default_branch_.end()) {
    remote_branch = fetched->second;
  }

  if (remote_branch.empty()) {
    const auto configured = configured_default_branch_name();
    if (!configured.empty() && reference_exists(repo, "refs/remotes/" + name + "/" + configured)) {
      remote_branch = configured; // LCOV_EXCL_LINE
    } else if (reference_exists(repo, "refs/remotes/" + name + "/cards")) {
      remote_branch = "cards";
    } else if (reference_exists(repo, "refs/remotes/" + name + "/main")) { // LCOV_EXCL_LINE
      remote_branch = "main"; // LCOV_EXCL_LINE
    } else if (reference_exists(repo, "refs/remotes/" + name + "/master")) { // LCOV_EXCL_LINE
      remote_branch = "master"; // LCOV_EXCL_LINE
    } else {
      // LCOV_EXCL_START
      throw std::runtime_error("Unable to determine remote default branch for " + name);
      // LCOV_EXCL_STOP
    }
  }

  return remote_branch;
}

std::string GitRepo::fetched_remote_oid_hex(const std::string& name) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  const git_oid oid = remote_branch_target_oid_or_throw(repo, name, fetched_remote_branch(name));
  return oid_to_hex(oid);
}

// Before a pull reads the index or the working tree: libgit2 caches core.symlinks on the handle
// the first time it needs it, so a setting repaired later would be ignored by checkout. When it has
// to be repaired here, the repository is opened again, and the new handle reads it as it is now.
void GitRepo::confirm_symlinks_off() {
  ensure_open();
  if (symlinks_off(reinterpret_cast<git_repository*>(repo_))) return;
  set_symlinks_off(reinterpret_cast<git_repository*>(repo_));
  git_repository_free(reinterpret_cast<git_repository*>(repo_));
  repo_ = nullptr;
  git_repository* reopened = nullptr;
  const int rc = git_repository_open(&reopened, repo_dir_.string().c_str());
  if (rc != 0) throw git_err("git_repository_open failed", rc); // LCOV_EXCL_LINE
  repo_ = reopened;
  if (!symlinks_off(reopened)) throw std::runtime_error(kSymlinksStillOn);
}

void GitRepo::pull_fetched_ff_only(const std::string& name) {
  confirm_symlinks_off();
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  int rc = 0;
  if (fetched_default_branch_.find(name) == fetched_default_branch_.end() &&
      remote_has_no_branches(repo, name)) {
    spdlog::info("Pull {} skipped (the remote has no branches yet)", name);
    return;
  }
  const std::string remote_branch = fetched_remote_branch(name);
  const git_oid remote_oid = remote_branch_target_oid_or_throw(repo, name, remote_branch);
  check_pull_worktree(repo);

  git_reference* head = nullptr;
  rc = git_repository_head(&head, repo);
  if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND) {
    // Leave the branch unborn if checkout fails, so a retry still checks out the tree.
    checkout_commit_oid(repo, remote_oid);
    const std::string local_ref = "refs/heads/" + remote_branch;
    git_reference* created = nullptr;
    rc = git_reference_create(&created, repo, local_ref.c_str(), &remote_oid, 1, "pull bootstrap");
    if (rc != 0) throw git_err("git_reference_create failed", rc);
    git_reference_free(created);

    rc = git_repository_set_head(repo, local_ref.c_str());
    if (rc != 0) throw git_err("git_repository_set_head failed", rc);

    spdlog::info("Pulled {} (initialized branch {})", name, remote_branch);
    return;
  }
  if (rc != 0) throw git_err("git_repository_head failed", rc);

  git_reference* head_resolved = nullptr;
  rc = git_reference_resolve(&head_resolved, head);
  git_reference_free(head);
  if (rc != 0) throw git_err("git_reference_resolve failed", rc);

  const git_oid* local_oid_ptr = git_reference_target(head_resolved);
  if (!local_oid_ptr) {
    git_reference_free(head_resolved); // LCOV_EXCL_LINE
    throw std::runtime_error("HEAD has no target OID"); // LCOV_EXCL_LINE
  }
  git_oid local_oid{};
  git_oid_cpy(&local_oid, local_oid_ptr);

  if (git_oid_equal(&local_oid, &remote_oid) != 0) {
    git_reference_free(head_resolved);
    spdlog::info("Pull {} skipped (already up to date)", name);
    return;
  }

  const int ff_ok = git_graph_descendant_of(repo, &remote_oid, &local_oid);
  if (ff_ok != 1) {
    git_reference_free(head_resolved);
    // Local being strictly ahead (remote hasn't moved since local's last pull) isn't a
    // divergence -- there's nothing to pull, and it's a routine state (e.g. right after a local
    // commit that hasn't been pushed yet), not an error.
    if (git_graph_descendant_of(repo, &local_oid, &remote_oid) == 1) {
      spdlog::info("Pull {} skipped (local already ahead)", name);
      return;
    }
    throw NonFastForwardPullError(oid_to_hex(local_oid), oid_to_hex(remote_oid), name);
  }

  // Check out before moving the branch: a safe checkout compares the working tree with HEAD, so
  // HEAD must still be the old commit for files the remote changed or removed to be updated or
  // deleted. Checked out after the move, they were left stale, and a card trashed on another
  // device left its live file beside the trashed one. A checkout that fails leaves HEAD alone.
  try {
    checkout_commit_oid(repo, remote_oid);
  } catch (...) {
    git_reference_free(head_resolved);
    throw;
  }

  git_reference* updated = nullptr;
  rc = git_reference_set_target(&updated, head_resolved, &remote_oid, "pull: fast-forward");
  git_reference_free(head_resolved);
  if (rc != 0) throw git_err("git_reference_set_target failed", rc);

  const char* updated_name = git_reference_name(updated);
  rc = git_repository_set_head(repo, updated_name);
  git_reference_free(updated);
  if (rc != 0) throw git_err("git_repository_set_head failed", rc);

  spdlog::info("Pulled {} (fast-forward)", name);
}

GitRepo::DivergedMergeResult GitRepo::merge_remote_taking_theirs_for_conflicts(
    const std::string& name,
    const std::string& local_oid_hex,
    const std::string& remote_oid_hex
) {
  return merge_diverged(name, local_oid_hex, remote_oid_hex, false);
}

GitRepo::DivergedMergeResult GitRepo::merge_unrelated_remote_taking_theirs(
    const std::string& name,
    const std::string& local_oid_hex,
    const std::string& remote_oid_hex
) {
  return merge_diverged(name, local_oid_hex, remote_oid_hex, true);
}

GitRepo::DivergedMergeResult GitRepo::merge_diverged(
    const std::string& name,
    const std::string& local_oid_hex,
    const std::string& remote_oid_hex,
    bool allow_unrelated
) {
  confirm_symlinks_off();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  check_pull_worktree(repo, true);

  git_oid local_oid{};
  if (git_oid_fromstr(&local_oid, local_oid_hex.c_str()) != 0) {
    throw std::runtime_error("invalid local oid: " + local_oid_hex); // LCOV_EXCL_LINE
  }
  git_oid remote_oid{};
  if (git_oid_fromstr(&remote_oid, remote_oid_hex.c_str()) != 0) {
    throw std::runtime_error("invalid remote oid: " + remote_oid_hex); // LCOV_EXCL_LINE
  }

  git_oid merge_base_oid{};
  int rc = git_merge_base(&merge_base_oid, repo, &local_oid, &remote_oid);
  const bool unrelated = rc == GIT_ENOTFOUND;
  if (unrelated && !allow_unrelated) {
    throw UnrelatedHistoriesError(
        "This project's history and the remote's have no commit in common, so Holder won't "
        "combine them. Check that the remote belongs to this project."
    );
  }
  if (!unrelated && rc != 0) throw git_err("git_merge_base failed", rc);
  const git_oid* base = unrelated ? nullptr : &merge_base_oid;

  const auto local_changes = diff_changed_paths(repo, base, local_oid);
  const auto remote_changes = diff_changed_paths(repo, base, remote_oid);

  std::set<std::string> remote_changed_set;
  for (const auto& c : remote_changes)
    remote_changed_set.insert(c.path);

  std::vector<std::string> conflicted;
  std::vector<ChangedPath> local_only;
  for (const auto& c : local_changes) {
    if (remote_changed_set.count(c.path) != 0) {
      // Without a shared commit every path is "changed" on both sides; the same content is not
      // a conflict, and the remote's copy is already the result.
      if (unrelated && read_blob_at(local_oid_hex, c.path) == read_blob_at(remote_oid_hex, c.path))
        continue;
      conflicted.push_back(c.path);
    } else {
      local_only.push_back(c);
    }
  }

  std::vector<std::string> removed;
  const auto add_removed = [&removed](const std::vector<ChangedPath>& changes) {
    for (const auto& c : changes) {
      if (c.type == ChangeType::Deleted) removed.push_back(c.path);
    }
  };
  add_removed(local_only);
  add_removed(remote_changes);

  const char* wd = git_repository_workdir(repo);
  if (!wd)
    throw std::runtime_error("Repository has no working directory (bare?)"); // LCOV_EXCL_LINE

  // An ignored file recreated at a locally deleted path is invisible to the status check.
  for (const auto& c : local_only) {
    if (c.type == ChangeType::Deleted && fs::exists(fs::symlink_status(fs::path(wd) / c.path))) {
      throw PullBlockedByLocalChanges(
          "Pull would overwrite a local file (" + c.path +
          "). Back it up and clear the affected path before retrying."
      );
    }
  }

  // Remote is the baseline: correct as-is for remote-only changes, and (deliberately, per this
  // strategy) for conflicted paths too -- the pre-merge local content at those paths is not
  // lost, just no longer live here; the caller reads it via read_blob_at(local_oid_hex, path)
  // to preserve it separately (e.g. as a duplicate card) if it wants to.
  checkout_commit_oid(repo, remote_oid);

  for (const auto& c : local_only) {
    if (c.type == ChangeType::Deleted) {
      std::error_code ec;
      fs::remove(fs::path(wd) / c.path, ec);
      remove_path(c.path);
    } else {
      const auto content = read_blob_at(local_oid_hex, c.path);
      if (content.has_value()) {
        write_file(c.path, *content);
        stage_path(c.path);
      }
    }
  }

  git_commit* local_parent = nullptr;
  rc = git_commit_lookup(&local_parent, repo, &local_oid);
  if (rc != 0) throw git_err("git_commit_lookup (local parent) failed", rc); // LCOV_EXCL_LINE
  git_commit* remote_parent = nullptr;
  rc = git_commit_lookup(&remote_parent, repo, &remote_oid);
  if (rc != 0) {
    git_commit_free(local_parent); // LCOV_EXCL_LINE
    throw git_err("git_commit_lookup (remote parent) failed", rc); // LCOV_EXCL_LINE
  }

  git_index* index = nullptr;
  rc = git_repository_index(&index, repo);
  if (rc != 0) {
    git_commit_free(local_parent); // LCOV_EXCL_LINE
    git_commit_free(remote_parent); // LCOV_EXCL_LINE
    throw git_err("git_repository_index failed", rc); // LCOV_EXCL_LINE
  }

  git_oid tree_oid{};
  rc = git_index_write_tree(&tree_oid, index);
  if (rc != 0) {
    git_index_free(index); // LCOV_EXCL_LINE
    git_commit_free(local_parent); // LCOV_EXCL_LINE
    git_commit_free(remote_parent); // LCOV_EXCL_LINE
    throw git_err("git_index_write_tree failed", rc); // LCOV_EXCL_LINE
  }
  rc = git_index_write(index);
  git_index_free(index);
  if (rc != 0) {
    git_commit_free(local_parent); // LCOV_EXCL_LINE
    git_commit_free(remote_parent); // LCOV_EXCL_LINE
    throw git_err("git_index_write failed", rc); // LCOV_EXCL_LINE
  }

  // Unrelated local history that adds nothing the remote lacks is left behind: the branch takes
  // the remote's commit, so the remote's history continues without the local commits in it.
  if (unrelated && git_oid_equal(&tree_oid, git_commit_tree_id(remote_parent)) != 0) {
    git_commit_free(local_parent);
    git_commit_free(remote_parent);
    git_reference* head = nullptr;
    rc = git_repository_head(&head, repo);
    if (rc != 0) throw git_err("git_repository_head failed", rc); // LCOV_EXCL_LINE
    git_reference* moved = nullptr;
    rc = git_reference_set_target(&moved, head, &remote_oid, "pull: adopt unrelated remote");
    git_reference_free(head);
    if (rc != 0) throw git_err("git_reference_set_target failed", rc); // LCOV_EXCL_LINE
    git_reference_free(moved);
    spdlog::info("Pulled {} (adopted the remote's unrelated history)", name);
    return {conflicted, "", {}};
  }

  git_tree* merged_tree = nullptr;
  rc = git_tree_lookup(&merged_tree, repo, &tree_oid);
  if (rc != 0) {
    git_commit_free(local_parent); // LCOV_EXCL_LINE
    git_commit_free(remote_parent); // LCOV_EXCL_LINE
    throw git_err("git_tree_lookup failed", rc); // LCOV_EXCL_LINE
  }

  git_signature* sig = nullptr;
  make_signature(reinterpret_cast<void**>(&sig));

  const std::string message = "Merge " + name + ": keep remote for " +
                              std::to_string(conflicted.size()) + " conflicting card(s)";

  git_oid merge_commit_oid{};
  rc = git_commit_create_v(
      &merge_commit_oid,
      repo,
      "HEAD",
      sig,
      sig,
      nullptr,
      message.c_str(),
      merged_tree,
      2,
      local_parent,
      remote_parent
  );

  git_tree_free(merged_tree);
  git_signature_free(sig);
  git_commit_free(local_parent);
  git_commit_free(remote_parent);

  if (rc != 0) throw git_err("git_commit_create_v (merge) failed", rc); // LCOV_EXCL_LINE

  spdlog::info( // LCOV_EXCL_START - diagnostic-only merge log line.
      "Merged {} (kept remote for {} conflicting path(s), preserved {} local-only change(s))",
      name,
      conflicted.size(),
      local_only.size()
  ); // LCOV_EXCL_STOP

  return {conflicted, unrelated ? std::string{} : oid_to_hex(merge_base_oid), removed};
}

bool GitRepo::path_is_clean(const fs::path& relative_path) {
  ensure_open();
  const auto path = relative_path.generic_string();
  unsigned int status{};
  const int rc = git_status_file(&status, reinterpret_cast<git_repository*>(repo_), path.c_str());
  if (rc == GIT_ENOTFOUND) return false;
  if (rc != 0) throw git_err("git_status_file failed", rc);
  return status == GIT_STATUS_CURRENT;
}

std::string GitRepo::blob_id(const std::string& bytes) {
  ensure_libgit2_initialized();
  git_oid oid{};
  const int rc = git_odb_hash(&oid, bytes.data(), bytes.size(), GIT_OBJECT_BLOB);
  if (rc != 0) throw git_err("git_odb_hash failed", rc); // LCOV_EXCL_LINE
  return oid_to_hex(oid);
}

std::optional<std::string> GitRepo::read_blob(const std::string& oid_hex) {
  ensure_open();
  git_oid oid{};
  if (oid_hex.size() != GIT_OID_HEXSZ || git_oid_fromstr(&oid, oid_hex.c_str()) != 0)
    return std::nullopt;
  git_blob* blob = nullptr;
  const int rc = git_blob_lookup(&blob, reinterpret_cast<git_repository*>(repo_), &oid);
  if (rc == GIT_ENOTFOUND) return std::nullopt;
  if (rc != 0) throw git_err("git_blob_lookup failed", rc); // LCOV_EXCL_LINE
  std::string out(
      static_cast<const char*>(git_blob_rawcontent(blob)),
      static_cast<std::size_t>(git_blob_rawsize(blob))
  );
  git_blob_free(blob);
  return out;
}

void GitRepo::keep_blob(const std::string& bytes) {
  ensure_open();
  git_oid oid{};
  const int rc = git_blob_create_from_buffer(
      &oid,
      reinterpret_cast<git_repository*>(repo_),
      bytes.data(),
      bytes.size()
  );
  if (rc != 0) throw git_err("git_blob_create_from_buffer failed", rc); // LCOV_EXCL_LINE
}

std::optional<std::string> GitRepo::read_blob_at(
    const std::string& commit_oid_hex,
    const fs::path& relative_path
) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);

  git_oid commit_oid{};
  if (git_oid_fromstr(&commit_oid, commit_oid_hex.c_str()) != 0) {
    throw std::runtime_error("invalid commit oid: " + commit_oid_hex); // LCOV_EXCL_LINE
  }

  git_commit* commit = nullptr;
  int rc = git_commit_lookup(&commit, repo, &commit_oid);
  if (rc != 0) throw git_err("git_commit_lookup failed", rc); // LCOV_EXCL_LINE

  git_tree* tree = nullptr;
  rc = git_commit_tree(&tree, commit);
  git_commit_free(commit);
  if (rc != 0) throw git_err("git_commit_tree failed", rc); // LCOV_EXCL_LINE

  const std::string p = relative_path.generic_string();
  git_tree_entry* entry = nullptr;
  rc = git_tree_entry_bypath(&entry, tree, p.c_str());
  git_tree_free(tree);
  if (rc == GIT_ENOTFOUND) return std::nullopt;
  if (rc != 0) throw git_err("git_tree_entry_bypath failed", rc); // LCOV_EXCL_LINE

  git_blob* blob = nullptr;
  rc = git_blob_lookup(&blob, repo, git_tree_entry_id(entry));
  git_tree_entry_free(entry);
  if (rc != 0) throw git_err("git_blob_lookup failed", rc); // LCOV_EXCL_LINE

  const char* data = static_cast<const char*>(git_blob_rawcontent(blob));
  const auto size = static_cast<size_t>(git_blob_rawsize(blob));
  std::string content(data, size);
  git_blob_free(blob);
  return content;
}

std::optional<std::string> GitRepo::head_oid() {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_oid oid{};
  const int rc = git_reference_name_to_id(&oid, repo, "HEAD");
  if (rc == GIT_ENOTFOUND || rc == GIT_EUNBORNBRANCH) return std::nullopt;
  if (rc != 0) throw git_err("git_reference_name_to_id failed", rc);
  return oid_to_hex(oid);
}

bool GitRepo::head_contains_commit(const std::string& commit_oid_hex) {
  const auto head = head_oid();
  if (!head) return false;
  if (*head == commit_oid_hex) return true;
  git_oid tip{}, source{};
  git_oid_fromstr(&tip, head->c_str());
  if (git_oid_fromstr(&source, commit_oid_hex.c_str()) != 0) return false;
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_commit* commit = nullptr;
  const int lookup_rc = git_commit_lookup(&commit, repo, &source);
  if (lookup_rc == GIT_ENOTFOUND || lookup_rc == GIT_EINVALIDSPEC) return false;
  if (lookup_rc != 0) throw git_err("git_commit_lookup failed", lookup_rc);
  git_commit_free(commit);
  const int rc = git_graph_descendant_of(repo, &tip, &source);
  if (rc == GIT_ENOTFOUND) return false;
  if (rc < 0) throw git_err("git_graph_descendant_of failed", rc);
  return rc == 1;
}

namespace {

struct CommitFree {
  void operator()(git_commit* commit) const { git_commit_free(commit); }
};
using CommitPtr = std::unique_ptr<git_commit, CommitFree>;

CommitPtr head_commit(git_repository* repo) {
  git_oid head{};
  int rc = git_reference_name_to_id(&head, repo, "HEAD");
  if (rc == GIT_ENOTFOUND || rc == GIT_EUNBORNBRANCH) return {};
  if (rc != 0) throw git_err("git_reference_name_to_id failed", rc); // LCOV_EXCL_LINE

  git_commit* raw = nullptr;
  rc = git_commit_lookup(&raw, repo, &head);
  if (rc != 0) throw git_err("git_commit_lookup failed", rc); // LCOV_EXCL_LINE
  return CommitPtr(raw);
}

// The blob at relative_path in commit, or nullopt when the path is absent.
std::optional<git_oid> blob_in_commit(
    git_commit* commit,
    const std::filesystem::path& relative_path
) {
  git_tree* tree = nullptr;
  int rc = git_commit_tree(&tree, commit);
  if (rc != 0) throw git_err("git_commit_tree failed", rc); // LCOV_EXCL_LINE
  git_tree_entry* entry = nullptr;
  const auto* id = tree_entry_oid_or_null(tree, relative_path, &entry);
  std::optional<git_oid> out;
  if (id != nullptr) out = *id;
  git_tree_entry_free(entry);
  git_tree_free(tree);
  return out;
}

git_oid blob_introduction(
    CommitPtr commit,
    const git_oid& blob,
    const std::filesystem::path& relative_path
) {
  for (;;) {
    CommitPtr same_parent;
    const auto parents = git_commit_parentcount(commit.get());
    for (unsigned int i = 0; i < parents && !same_parent; ++i) {
      git_commit* parent = nullptr;
      const int rc = git_commit_parent(&parent, commit.get(), i);
      // At a shallow boundary this is the earliest available snapshot of the blob.
      if (rc == GIT_ENOTFOUND && git_repository_is_shallow(git_commit_owner(commit.get())))
        continue;
      if (rc != 0) throw git_err("git_commit_parent failed", rc); // LCOV_EXCL_LINE
      CommitPtr owned(parent);
      const auto parent_blob = blob_in_commit(parent, relative_path);
      if (parent_blob && git_oid_equal(&*parent_blob, &blob)) same_parent = std::move(owned);
    }
    if (!same_parent) return *git_commit_id(commit.get());
    commit = std::move(same_parent);
  }
}

bool starts_with(const char* text, std::string_view prefix) {
  return text != nullptr && std::string_view(text).starts_with(prefix);
}

} // namespace

std::optional<std::string> GitRepo::blob_oid_at(
    const std::string& commit_oid_hex,
    const fs::path& relative_path
) {
  ensure_open();
  git_oid oid{};
  if (git_oid_fromstr(&oid, commit_oid_hex.c_str()) != 0) return std::nullopt;
  git_commit* raw = nullptr;
  const int rc = git_commit_lookup(&raw, reinterpret_cast<git_repository*>(repo_), &oid);
  if (rc == GIT_ENOTFOUND) return std::nullopt;
  if (rc != 0) throw git_err("git_commit_lookup failed", rc);
  const CommitPtr commit(raw);
  const auto blob = blob_in_commit(commit.get(), relative_path);
  return blob ? std::optional{oid_to_hex(*blob)} : std::nullopt;
}

std::optional<std::string> GitRepo::current_blob_revision(const std::filesystem::path& relative_path
) {
  ensure_open();
  auto commit = head_commit(reinterpret_cast<git_repository*>(repo_));
  if (!commit) return std::nullopt;
  const auto blob = blob_in_commit(commit.get(), relative_path);
  if (!blob) return std::nullopt;
  return oid_to_hex(blob_introduction(std::move(commit), *blob, relative_path));
}

ChangeOrigin GitRepo::latest_change_origin(const std::filesystem::path& relative_path) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);
  auto commit = head_commit(repo);
  if (!commit) return ChangeOrigin::Unknown;
  const auto blob = blob_in_commit(commit.get(), relative_path);
  if (!blob) return ChangeOrigin::Unknown;

  const auto on_disk = repo_dir_ / relative_path;
  if (std::filesystem::is_regular_file(on_disk)) {
    git_oid disk{};
    // Applies the filters Git would, such as core.autocrlf, as when staging the file.
    const auto rel = relative_path.generic_string();
    const int rc = git_repository_hashfile(&disk, repo, rel.c_str(), GIT_OBJECT_BLOB, nullptr);
    if (rc != 0) throw git_err("git_repository_hashfile failed", rc); // LCOV_EXCL_LINE
    if (!git_oid_equal(&disk, &*blob)) return ChangeOrigin::ThisDevice;
  }

  const auto introduced = blob_introduction(std::move(commit), *blob, relative_path);

  git_reflog* reflog = nullptr;
  const int rc = git_reflog_read(&reflog, repo, "HEAD");
  if (rc != 0) throw git_err("git_reflog_read failed", rc); // LCOV_EXCL_LINE
  const auto count = git_reflog_entrycount(reflog);
  auto origin = ChangeOrigin::Unknown;
  if (count > 0) {
    origin = ChangeOrigin::AnotherDevice;
    for (std::size_t i = 0; i < count; ++i) {
      const auto* entry = git_reflog_entry_byindex(reflog, i);
      if (git_oid_equal(git_reflog_entry_id_new(entry), &introduced)) {
        if (starts_with(git_reflog_entry_message(entry), "commit")) {
          origin = ChangeOrigin::ThisDevice;
          break;
        }
      }
    }
    if (origin == ChangeOrigin::AnotherDevice) {
      // Index count - 1 is the oldest entry. Anything it already contained predates the log.
      const auto* oldest = git_reflog_entry_byindex(reflog, count - 1);
      const auto* start = git_reflog_entry_id_new(oldest);
      if (git_oid_equal(start, &introduced) ||
          git_graph_descendant_of(repo, start, &introduced) == 1)
        origin = ChangeOrigin::Unknown;
    }
  }
  git_reflog_free(reflog);
  return origin;
}

std::vector<std::string> GitRepo::commit_parent_oids(const std::string& commit_oid_hex) {
  ensure_open();
  auto* repo = reinterpret_cast<git_repository*>(repo_);

  git_oid oid{};
  if (git_oid_fromstr(&oid, commit_oid_hex.c_str()) !=
      0) { // LCOV_EXCL_START - invalid OIDs are rejected at API boundary.
    throw std::invalid_argument("commit_oid_hex is invalid");
  } // LCOV_EXCL_STOP

  git_commit* commit = nullptr;
  const int rc = git_commit_lookup(&commit, repo, &oid);
  if (rc != 0) throw git_err("git_commit_lookup failed", rc);

  std::vector<std::string> parent_oids;
  const auto parent_count = git_commit_parentcount(commit);
  parent_oids.reserve(parent_count);
  for (unsigned int i = 0; i < parent_count; ++i) {
    parent_oids.push_back(oid_to_hex(*git_commit_parent_id(commit, i)));
  }
  git_commit_free(commit);
  return parent_oids;
} // LCOV_EXCL_LINE - gcov artefact: function exit is executed but never counted.

GitHistoryPage GitRepo::history_for_paths(
    const std::vector<fs::path>& relative_paths,
    std::size_t limit,
    const std::optional<std::string>& cursor_oid,
    std::size_t max_scanned_commits
) {
  ensure_open();
  GitHistoryPage page;
  if (relative_paths.empty() || limit == 0 || max_scanned_commits == 0) return page;

  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_revwalk* walk = nullptr;
  int rc = git_revwalk_new(&walk, repo);
  if (rc != 0) throw git_err("git_revwalk_new failed", rc);
  git_revwalk_sorting(walk, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME);
  rc = git_revwalk_push_head(walk);
  if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND || git_repository_is_empty(repo) == 1) {
    git_revwalk_free(walk);
    return page;
  }
  if (rc != 0) {
    git_revwalk_free(walk);
    throw git_err("git_revwalk_push_head failed", rc);
  }

  bool cursor_seen = !cursor_oid.has_value();
  std::size_t scanned_commits = 0;
  git_oid oid{};
  while ((rc = git_revwalk_next(&oid, walk)) == 0) {
    const auto oid_text = oid_to_hex(oid);
    if (!cursor_seen) {
      cursor_seen = oid_text == *cursor_oid;
      continue;
    }
    if (scanned_commits == max_scanned_commits) {
      page.scan_limited = true;
      break;
    }
    page.scanned_commits = ++scanned_commits;
    page.scan_cursor = oid_text;

    git_commit* commit = nullptr;
    const int lookup_rc = git_commit_lookup(&commit, repo, &oid);
    if (lookup_rc != 0) {
      // A successful revwalk_next has already resolved this object. Lookup can
      // fail only if another process deletes/corrupts it between the two calls.
      git_revwalk_free(walk); // LCOV_EXCL_LINE
      throw git_err("git_commit_lookup failed", lookup_rc); // LCOV_EXCL_LINE
    }

    std::vector<std::string> touched;
    try {
      for (const auto& path : relative_paths) {
        if (!commit_changes_path(repo, commit, path)) continue;
        for (auto& changed : commit_changed_paths(repo, commit, path.generic_string()))
          touched.push_back(std::move(changed));
      }
    } catch (...) {
      git_commit_free(commit);
      git_revwalk_free(walk);
      throw;
    }
    if (touched.empty()) {
      git_commit_free(commit);
      continue;
    }

    if (page.commits.size() == limit) {
      page.has_more = true;
      git_commit_free(commit);
      break;
    }

    GitHistoryCommit item;
    item.oid = oid_text;
    item.changed_paths = std::move(touched);
    const auto parent_count = git_commit_parentcount(commit);
    item.parent_oids.reserve(parent_count);
    for (unsigned int i = 0; i < parent_count; ++i) {
      item.parent_oids.push_back(oid_to_hex(*git_commit_parent_id(commit, i)));
    }
    if (const auto* author = git_commit_author(commit); author != nullptr) {
      if (author->name != nullptr) item.author_name = author->name;
      if (author->email != nullptr) item.author_email = author->email;
      item.authored_at = static_cast<long long>(author->when.time);
    }
    item.committed_at = static_cast<long long>(git_commit_time(commit));
    if (const auto* message = git_commit_message(commit); message != nullptr)
      item.message = message;
    page.commits.push_back(std::move(item));
    git_commit_free(commit);
  }

  git_revwalk_free(walk);
  if (rc != GIT_ITEROVER && rc != 0) throw git_err("git_revwalk_next failed", rc);
  if (cursor_oid.has_value() && !cursor_seen) {
    throw std::invalid_argument("history cursor is not reachable from HEAD");
  }
  return page;
}

GitHistoryPage GitRepo::history_all(
    std::size_t limit,
    const std::optional<std::string>& cursor_oid,
    std::size_t max_scanned_commits
) {
  ensure_open();
  GitHistoryPage page;
  if (limit == 0 || max_scanned_commits == 0) return page;

  auto* repo = reinterpret_cast<git_repository*>(repo_);
  git_revwalk* walk = nullptr;
  int rc = git_revwalk_new(&walk, repo);
  if (rc != 0) throw git_err("git_revwalk_new failed", rc);
  git_revwalk_sorting(walk, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME);
  rc = git_revwalk_push_head(walk);
  if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND || git_repository_is_empty(repo) == 1) {
    git_revwalk_free(walk);
    return page;
  }
  if (rc != 0) {
    git_revwalk_free(walk);
    throw git_err("git_revwalk_push_head failed", rc);
  }

  bool cursor_seen = !cursor_oid.has_value();
  std::size_t scanned_commits = 0;
  git_oid oid{};
  while ((rc = git_revwalk_next(&oid, walk)) == 0) {
    const auto oid_text = oid_to_hex(oid);
    if (!cursor_seen) {
      cursor_seen = oid_text == *cursor_oid;
      continue;
    }
    if (scanned_commits == max_scanned_commits) {
      page.scan_limited = true;
      break;
    }
    page.scanned_commits = ++scanned_commits;
    page.scan_cursor = oid_text;

    git_commit* commit = nullptr;
    const int lookup_rc = git_commit_lookup(&commit, repo, &oid);
    if (lookup_rc != 0) {
      // Same atomic object-database invariant as history_for_paths above.
      git_revwalk_free(walk); // LCOV_EXCL_LINE
      throw git_err("git_commit_lookup failed", lookup_rc); // LCOV_EXCL_LINE
    }
    if (page.commits.size() == limit) {
      page.has_more = true;
      git_commit_free(commit);
      break;
    }
    try {
      page.commits.push_back(history_commit_from(repo, commit, oid));
    } catch (...) {
      git_commit_free(commit);
      git_revwalk_free(walk);
      throw;
    }
    git_commit_free(commit);
  }

  git_revwalk_free(walk);
  if (rc != GIT_ITEROVER && rc != 0) throw git_err("git_revwalk_next failed", rc);
  if (cursor_oid.has_value() && !cursor_seen) {
    throw std::invalid_argument("history cursor is not reachable from HEAD");
  }
  return page;
}

int GitRepo::credential_callback_for_tests(
    unsigned int allowed_types,
    const char* username_from_url,
    bool* out_credential_created
) {
  SshAgentAndFileCredentialProvider provider;
  git_credential* cred = nullptr;
  const int rc = git_credential_acquire_cb(
      &cred,
      "ssh://example.invalid/repo.git",
      username_from_url,
      allowed_types,
      &provider
  );
  if (out_credential_created) {
    *out_credential_created = (cred != nullptr);
  }
  if (cred != nullptr) {
    git_credential_free(cred); // LCOV_EXCL_LINE
  }
  return rc;
}

RemoteProbeStatus GitRepo::classify_remote_probe_error_for_tests(const std::string& message) {
  return classify_remote_probe_error(message);
}

PushStatus GitRepo::classify_push_error_for_tests(const std::string& message) {
  return classify_push_error(message);
}

std::string GitRepo::configured_default_branch_name_for_tests() {
  return configured_default_branch_name();
}

} // namespace holder::git
