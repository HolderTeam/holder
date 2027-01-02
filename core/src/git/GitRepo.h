#pragma once
#include "git/CommitAuthor.h"
#include "git/GitCredentialProvider.h"
#include "git/PushResult.h"
#include "git/RemoteGit.h"
#include "git/RemoteProbe.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace holder::git {

class RevisionReferenceResolver;

enum class HistoryDetail { Full, AuthorOnly };

struct GitHistoryCommit {
  std::string oid;
  std::vector<std::string> parent_oids;
  std::string author_name;
  std::string author_email;
  long long authored_at = 0;
  long long committed_at = 0;
  std::string message;
  // Paths changed against the first parent (or an empty tree for the initial
  // commit). A rename contributes both paths so consumers can retain both
  // affected Holder objects. history_for_paths() lists only the requested
  // paths that the commit changed, and for a requested folder the files under it.
  std::vector<std::string> changed_paths;
};

struct GitHistoryPage {
  std::vector<GitHistoryCommit> commits;
  bool has_more = false;
  // The walk stopped after its bounded number of examined commits. scan_cursor is
  // the last examined commit and can be used to continue without pretending the
  // absence of a matching card commit is a complete history result.
  bool scan_limited = false;
  std::optional<std::string> scan_cursor;
  // How many commits the walk examined, so a caller reading several pages can keep one budget.
  std::size_t scanned_commits = 0;
};

// Thrown by pull_remote_ff_only when local and remote have diverged (neither is an ancestor of
// the other). Carries both OIDs (hex) so a caller that wants to resolve the divergence -- rather
// than just surface the failure -- doesn't have to re-derive them via its own branch/ref lookup.
class NonFastForwardPullError : public std::runtime_error {
 public:
  NonFastForwardPullError(std::string local_oid, std::string remote_oid, std::string remote)
      : std::runtime_error("Non-fast-forward pull is not supported"),
        local_oid_hex(std::move(local_oid)),
        remote_oid_hex(std::move(remote_oid)),
        remote_name(std::move(remote)) {}

  std::string local_oid_hex;
  std::string remote_oid_hex;
  std::string remote_name;
};

class PullBlockedByLocalChanges : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Thrown by merge_remote_taking_theirs_for_conflicts when local and remote share no commit.
class UnrelatedHistoriesError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

enum class ChangeOrigin { ThisDevice, AnotherDevice, Unknown };

// How long Git waits for a server that has stopped sending and taking data. There is no limit on a
// whole transfer. The system may hold 4 MB that Git has sent and a slow connection hasn't, and
// nothing seems to move while that goes out: with a shorter limit, a large push from such a place
// would never succeed.
//
// Connecting is left to the system, as libgit2's own limit stops it trying a server's other
// addresses. libgit2 doesn't apply this one to HTTP on Windows.
inline constexpr std::chrono::milliseconds kGitStallLimit = std::chrono::minutes(5);
// For the whole process.
void set_git_stall_limit(std::chrono::milliseconds limit);

class GitRepo {
 public:
  GitRepo();
  ~GitRepo();

  GitRepo(const GitRepo&) = delete;
  GitRepo& operator=(const GitRepo&) = delete;

  // Installs the credential provider used for subsequent network operations
  // (probe/push/pull). Defaults to an SshAgentAndFileCredentialProvider, so
  // this only needs to be called to install a different one (e.g. a
  // platform-keystore-backed signer on Android).
  void set_credential_provider(std::shared_ptr<GitCredentialProvider> provider);

  // Who does the network operations, instead of libgit2 in this process.
  void set_remote_git(std::shared_ptr<RemoteGit> remote_git);

  // Open existing or init a new repo at repo_dir (non-bare, has working tree).
  void open_or_init(const std::filesystem::path& repo_dir);

  // open_or_init for a change: refuses a locked repository before anything is written.
  void open_for_writing(const std::filesystem::path& repo_dir);

  // Open an existing repository without creating directories or initializing Git state.
  // Use this for read-only operations such as history inspection.
  void open_existing(const std::filesystem::path& repo_dir);
  // Inspect an existing repository before permitting any local config changes.
  void open_existing_without_config_changes(const std::filesystem::path& repo_dir);
  std::optional<std::filesystem::path> working_directory() const;
  // Refuses a locked repository, for a change that opened it in another way than open_for_writing.
  void require_unlocked();

  // Without a preview, the very same pair used by commit and merge. An explicit
  // choice lives in this checkout and never changes Git's own defaults.
  SaveAuthor save_author(std::optional<AuthorMode> preview = std::nullopt) const;
  SaveAuthor set_save_author(const AuthorChoice& choice);
  // Only for the owner's encrypted Home. Never use a shared project's files as a source.
  std::optional<SaveAuthorSetting> save_author_setting() const;
  void inherit_save_author(const std::string& value);

  // Removes the repository's lock files on request, whatever holds them (GitLocks.h).
  std::vector<std::string> clear_locks();

  // Write a file under the repo working tree (creates directories).
  void write_file(const std::filesystem::path& relative_path, const std::string& content);

  // Stage (add) a path (relative to repo root).
  void stage_path(const std::filesystem::path& relative_path);
  // Stage (add) many paths in one open/write of the index, instead of stage_path's
  // open-add-write per call -- stage_path's per-call git_index_write rewrites the whole index
  // file every time, which is O(n^2) over a large batch. Use this instead of looping
  // stage_path when staging more than a handful of paths at once (see
  // CardStore::create_batch, added for tens-of-thousands-of-cards snapshot restore).
  void stage_paths(const std::vector<std::filesystem::path>& relative_paths);
  // Stage a deletion (relative to repo root).
  void remove_path(const std::filesystem::path& relative_path);
  // Stage many deletions in one open/write of the index, as stage_paths does.
  void remove_paths(const std::vector<std::filesystem::path>& relative_paths);

  // Create a commit from current index (tree).
  // If it's the first commit, parent list is empty.
  void commit(const std::string& message, std::string* saved_oid = nullptr);

  // Ensure a remote exists with the given URL (create or update).
  void set_remote(const std::string& name, const std::string& url);

  // Remove a remote if it exists.
  void remove_remote(const std::string& name);

  // Pull from remote into current branch (fast-forward only). Throws NonFastForwardPullError
  // (not a plain std::runtime_error) if local and remote have diverged. The same as
  // fetch_remote followed by pull_fetched_ff_only.
  void pull_remote_ff_only(const std::string& name);
  // The network half of a pull: brings the remote's commits into the object database and
  // updates refs/remotes/<name>/*, and nothing else. The branch, index and working tree are
  // untouched, so a caller can run it without the project's lock while cards are saved.
  // With [expected_url], only from that address: if the remote now names another, it throws
  // RemoteChangedError before contacting anything. libgit2 reads the address once, at lookup,
  // so a change after that can't redirect the transfer.
  void fetch_remote(
      const std::string& name,
      const std::optional<std::string>& expected_url = std::nullopt
  );
  // The local half: fast-forwards the current branch to what the last fetch_remote brought,
  // or throws NonFastForwardPullError as pull_remote_ff_only does. No network. A remote with
  // no branches yet, such as a repository just made, has nothing to pull.
  void pull_fetched_ff_only(const std::string& name);
  // The commit the last fetch_remote brought for the branch pull_fetched_ff_only would take,
  // without changing anything.
  std::string fetched_remote_oid_hex(const std::string& name);
  // The address a fetch or push to [name] goes to: its configured address after Git's
  // url.<base>.insteadOf rewrites. Nothing when there's no such remote.
  std::optional<std::string> effective_remote_url(const std::string& name);
  // Probe remote reachability and whether it has a default HEAD.
  RemoteProbeResult probe_remote(const std::string& name);
  // Uses a detached remote and the configured credentials; no repository is needed
  // and no configuration, refs, or files are changed.
  RemoteProbeResult probe_remote_url(const std::string& url);
  // Calls [visit] with the path and bytes of each file below [folder] in the last commit of the
  // repository at [repo_dir]. Changes nothing; does nothing when there is no such commit or folder.
  static void visit_head_files(
      const std::filesystem::path& repo_dir,
      const std::string& folder,
      const std::function<void(const std::string& path, std::string_view bytes)>& visit
  );
  // The same for every file in one commit. False when the repository doesn't have that commit.
  static bool visit_files_at(
      const std::filesystem::path& repo_dir,
      const std::string& commit_oid_hex,
      const std::function<void(const std::string& path, std::string_view bytes)>& visit
  );
  // The address the repository at [repo_dir] has saved for a remote, as written: Git's insteadOf
  // rewrites are not applied. Changes nothing; nullopt when there is no repository or no address.
  static std::optional<std::string> saved_remote_url(
      const std::filesystem::path& repo_dir,
      const std::string& name
  );

  // Push local branch to remote. With [expected_url], only to that address, as fetch_remote.
  PushResult push_branch(
      const std::string& name,
      const std::string& branch,
      bool set_upstream,
      const std::optional<std::string>& expected_url = std::nullopt
  );

  struct DivergedMergeResult {
    // Relative paths changed on both sides since the merge-base -- the file-level "conflict"
    // set. Remote's version wins for these in the resulting commit; a caller that wants to
    // preserve the pre-merge local version (e.g. as a duplicate card) can read it via
    // read_blob_at(local_oid_hex, path), using the local_oid_hex from the
    // NonFastForwardPullError this followed.
    std::vector<std::string> conflicted_paths;
    // The last commit both sides share, for reading each conflicted card's common version;
    // empty when they share none.
    std::string merge_base_oid_hex;
    // Files either side removed that the resulting commit doesn't have.
    std::vector<std::string> removed_paths;
  };

  // Resolves a diverged pull at the file level: remote's version wins for any path touched on
  // both sides since the merge-base; paths touched only locally are preserved; paths touched
  // only remotely are taken as-is. Deliberately never attempts a line-level content merge for a
  // path touched on both sides, even if the touched lines don't overlap -- see conflicted_paths.
  // Cards are combined afterwards from their parsed (and decrypted) versions, field by field and
  // line by line, by holder::sync::resolve_pull_conflicts.
  // Creates a real two-parent merge commit (parents: local_oid_hex, remote_oid_hex) and updates
  // HEAD to it. Throws UnrelatedHistoriesError when the two share no commit.
  DivergedMergeResult merge_remote_taking_theirs_for_conflicts(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  );

  // As merge_remote_taking_theirs_for_conflicts, but histories that share no commit are merged
  // as if from an empty tree: a path on both sides with different content is a conflict, and one
  // with the same content is not. When local adds nothing the remote lacks, HEAD moves to the
  // remote commit instead of a merge, and merge_base_oid_hex is empty. Only for a recovered
  // project whose first pull has not succeeded, whose local commits can't be another project's.
  DivergedMergeResult merge_unrelated_remote_taking_theirs(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex
  );

  // Reads a file's content at a specific historical commit, without touching the working tree,
  // index, or HEAD. Returns nullopt if the path doesn't exist at that commit.
  std::optional<std::string> read_blob_at(
      const std::string& commit_oid_hex,
      const std::filesystem::path& relative_path
  );

  // The ID Git gives a blob of exactly these bytes, whether or not a repository holds one.
  static std::string blob_id(const std::string& bytes);

  // A blob's bytes by its full ID, from any commit or none; nullopt when the repository has none.
  std::optional<std::string> read_blob(const std::string& oid_hex);

  // Keeps bytes as a blob, exactly as they are, so read_blob can find them.
  void keep_blob(const std::string& bytes);

  // Object ID of the file at a commit, without reading its contents. Missing commits and
  // paths return nullopt.
  std::optional<std::string> blob_oid_at(
      const std::string& commit_oid_hex,
      const std::filesystem::path& relative_path
  );

  // Return commits reachable from HEAD, newest first, whose tree changes at least one of the
  // supplied paths, which may be files or folders. cursor_oid is the last examined commit from a
  // previous page; when supplied, results begin after it. One extra matching commit is read to
  // determine has_more. The walk examines at most max_scanned_commits revisions and reports a
  // continuation when it stops.
  GitHistoryPage history_for_paths(
      const std::vector<std::filesystem::path>& relative_paths,
      std::size_t limit,
      const std::optional<std::string>& cursor_oid,
      std::size_t max_scanned_commits = 10'000
  );

  // Return all commits reachable from HEAD, newest first. Each item includes
  // its changed paths against its first parent. Pagination and scan bounds have
  // the same semantics as history_for_paths().
  // AuthorOnly skips messages, parents and tree diffs when reviewing author observations.
  GitHistoryPage history_all(
      std::size_t limit,
      const std::optional<std::string>& cursor_oid,
      std::size_t max_scanned_commits = 10'000,
      HistoryDetail detail = HistoryDetail::Full
  );

  // Return the commit's parents in Git order. The first item is the first
  // parent used by ordinary first-parent comparisons; a root commit returns
  // an empty vector.
  std::vector<std::string> commit_parent_oids(const std::string& commit_oid_hex);

  // Current commit OID, or nullopt for an unborn repository.
  std::optional<std::string> head_oid();
  // The last commit that this device and the remote both have, as far as the last sync knows. None
  // before the first one.
  std::optional<std::string> last_synced_oid(const std::string& remote_name);

  // The last commit that all of [commits] come after, or that is one of them. Those that aren't in
  // the history of HEAD don't count. None if that is none of them.
  std::optional<std::string> where_all_began(const std::vector<std::string>& commits);

  // Makes [folder] a repository of its own with what was last fetched from [remote_name] checked
  // out, which has no remote. It uses this one's objects, so it can't outlive it.
  void copy_fetched(const std::string& remote_name, const std::filesystem::path& folder);
  // Takes [commit] from such a copy and makes it HEAD, with its files, in place of what is here.
  // That stays as refs/holder/restored. It is noted as a pull, so until forget_pull
  // (git/InterruptedPull.h) it is undone if Holder is stopped.
  void replace_with(const std::filesystem::path& copy, const std::string& commit);

  // Calls visit for each version that any of these files ever had, newest first, in the history of
  // HEAD and of what was last fetched from [remote_name], if that isn't empty. One that it had
  // again later comes twice.
  void visit_versions(
      const std::set<std::string>& paths,
      const std::string& remote_name,
      const std::function<void(const std::string& path, std::string_view bytes)>& visit
  );

  // Commit that introduced the file's content at HEAD. Follow a parent that already had
  // the same blob, including through merges. Return nullopt if the path is absent at HEAD.
  std::optional<std::string> current_blob_revision(const std::filesystem::path& relative_path);

  // Whether HEAD is this full commit ID or descends from it.
  bool head_contains_commit(const std::string& commit_oid_hex);

  // Moves the branch, the index and the files to a commit. Whatever wasn't committed is lost.
  void go_to_commit(const std::string& commit_oid_hex);

  // The files that differ from HEAD, or that aren't in Git. Not those that keep no pull from
  // merging (git/Leftovers.h), or that Git ignores.
  std::vector<std::string> uncommitted_files();

  // Whether a tracked path is unchanged in the index and working tree under Git's filters.
  bool path_is_clean(const std::filesystem::path& relative_path);

  // Which device made the latest change to a file, as this clone's HEAD reflog records it. The
  // change is the commit that introduced the file's current content: a merge that kept one
  // parent's content is followed back to that parent. A commit this clone made ("commit…" in the
  // reflog) is ThisDevice; one that arrived by a pull is AnotherDevice. A change older than the
  // reflog, as after a fresh clone or once old entries expire, is Unknown, as is a file missing
  // from HEAD. Content in the working tree that differs from HEAD is ThisDevice.
  ChangeOrigin latest_change_origin(const std::filesystem::path& relative_path);

  // Test hook: invoke the internal credential callback and report whether a credential was
  // produced.
  static int credential_callback_for_tests(
      unsigned int allowed_types,
      const char* username_from_url,
      bool* out_credential_created
  );
  static RemoteProbeStatus classify_remote_probe_error_for_tests(const std::string& message);
  static PushStatus classify_push_error_for_tests(const std::string& message);
  static std::string configured_default_branch_name_for_tests();
  GitCredentialProvider* credential_provider_for_tests() const {
    return credential_provider_.get();
  }

  std::filesystem::path repo_dir() const { return repo_dir_; }

 private:
  friend class RevisionReferenceResolver;

  void ensure_open() const;
  RemoteTransfer transfer_with(
      const std::string& name,
      const std::optional<std::string>& expected_url
  ) const;
  void refuse_symlinks_on_checkout();
  void confirm_symlinks_off();

  DivergedMergeResult merge_diverged(
      const std::string& name,
      const std::string& local_oid_hex,
      const std::string& remote_oid_hex,
      bool allow_unrelated
  );

  // Create author/committer signature.
  // Whoever CommitAuthor.h names, else git config if present, else placeholders.
  void make_signature(void** out_sig) const; // out_sig is git_signature*
  std::string fetched_remote_branch(const std::string& name) const;

  void* repo_ = nullptr; // git_repository*
  std::filesystem::path repo_dir_;
  std::shared_ptr<GitCredentialProvider> credential_provider_;
  std::shared_ptr<RemoteGit> remote_git_;
  // The default branch each remote advertised at its last fetch_remote, which is only known
  // while connected, for pull_fetched_ff_only.
  std::map<std::string, std::string> fetched_default_branch_;
};

} // namespace holder::git
