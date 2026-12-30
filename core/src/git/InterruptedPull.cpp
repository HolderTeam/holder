#include "git/InterruptedPull.h"

#include "git/GitErrors.h"
#include "git/GitLocks.h"
#include "git/RepoLocks.h"
#include "platform/Fs.h"

#include <git2.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace holder::git {
namespace {

constexpr const char* kNote = "holder-pull";
constexpr const char* kSetAside = "holder-interrupted-pull";
constexpr const char* kKeptBranch = "holder/after-interrupted-pull";

template <typename T, void (*Free)(T*)> using Owned = std::unique_ptr<T, decltype(Free)>;
using Repository = Owned<git_repository, git_repository_free>;
using Commit = Owned<git_commit, git_commit_free>;
using Tree = Owned<git_tree, git_tree_free>;

void check(int rc, const char* what) {
  if (rc < 0) throw git_err(std::string("undoing an interrupted pull: ") + what, rc);
}

std::mutex& under_way_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::multiset<fs::path>& under_way() {
  static std::multiset<fs::path> roots;
  return roots;
}

fs::path utf8_path(const char* text) {
  const std::string bytes(text);
  return std::u8string(bytes.begin(), bytes.end());
}

std::string utf8(const fs::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}

// This can be the first use of libgit2, which finds no repository until it's started. It counts its
// users; one is kept for good, as GitRepo does.
int open_repository(git_repository** repo, const fs::path& root) {
  static const int started = git_libgit2_init();
  (void)started;
  return git_repository_open_ext(repo, utf8(root).c_str(), GIT_REPOSITORY_OPEN_NO_SEARCH, nullptr);
}

// The usual layout needs no opening, and this is asked before every change.
std::optional<fs::path> note_path(const fs::path& root) {
  std::error_code ec;
  if (fs::is_directory(root / ".git", ec)) return root / ".git" / kNote;
  if (!fs::exists(root / ".git", ec)) return std::nullopt;
  // A repository that can't be opened is for whoever uses it next to complain about.
  git_repository* raw = nullptr;
  if (open_repository(&raw, root) != 0) return std::nullopt;
  const Repository repo(raw, git_repository_free);
  return utf8_path(git_repository_path(repo.get())) / kNote;
}

void write_note(const fs::path& path, const nlohmann::json& note) {
  const holder::core::RealFs files;
  const fs::path temporary = path.string() + ".tmp";
  const auto text = note.dump();
  files.write_file(temporary, text);
  if (files.read_file(temporary) != text) throw std::runtime_error("the pull can't be noted");
  files.rename(temporary, path);
}

std::string hex(const git_oid& oid) {
  char text[GIT_OID_HEXSZ + 1]{};
  git_oid_tostr(text, sizeof(text), &oid);
  return text;
}

bool is_note(const nlohmann::json& note) {
  const auto id = [&](const char* field) {
    git_oid oid{};
    return note.contains(field) && note[field].is_string() &&
           git_oid_fromstr(&oid, note[field].get_ref<const std::string&>().c_str()) == 0;
  };
  if (!note.is_object() || note.value("version", nlohmann::json()) != 1 || !id("remote") ||
      !note.contains("undone") || !note["undone"].is_boolean() || !note.contains("local"))
    return false;
  return note["local"].is_null() ||
         (id("local") && note.contains("branch") && note["branch"].is_string() &&
          note.contains("fast_forward") && note["fast_forward"].is_boolean());
}

git_oid parse_oid(const nlohmann::json& text) {
  git_oid oid{};
  check(git_oid_fromstr(&oid, text.get<std::string>().c_str()), "commit ID");
  return oid;
}

Commit find_commit(git_repository* repo, const git_oid& oid) {
  git_commit* commit = nullptr;
  check(git_commit_lookup(&commit, repo, &oid), "commit");
  return {commit, git_commit_free};
}

Tree tree_of(git_repository* repo, const git_oid& oid) {
  const auto commit = find_commit(repo, oid);
  git_tree* tree = nullptr;
  check(git_commit_tree(&tree, commit.get()), "tree");
  return {tree, git_tree_free};
}

// The messages of the commits that settle a merge: see sync/PullConflictResolution.cpp and
// sync/ProjectFileMerge.cpp. In an encrypted project a copy goes by its ID, with the same ending.
bool settles_a_pull(std::string message) {
  while (!message.empty() && message.back() == '\n')
    message.pop_back();
  const auto is = [&](const char* start, const char* end) {
    return message.starts_with(start) && message.ends_with(end);
  };
  return is("Keep ", " edited on another device out of Trash") ||
         is("Restore ", " edited here that another device moved to Trash") ||
         is("Merge changes to ", " made on two devices") ||
         is("Merge project ", " changed on two devices") || is("Add card ", " (conflicted copy)");
}

// Whether everything on the branch since [local] was made by the pull.
bool made_by_pull(git_repository* repo, git_oid head, const git_oid& local, const git_oid& remote) {
  while (!git_oid_equal(&head, &local)) {
    // A recovered project can take the remote's history in place of its own.
    if (git_oid_equal(&head, &remote)) return true;
    const auto commit = find_commit(repo, head);
    if (git_commit_parentcount(commit.get()) == 2)
      return git_oid_equal(git_commit_parent_id(commit.get(), 0), &local) &&
             git_oid_equal(git_commit_parent_id(commit.get(), 1), &remote);
    if (git_commit_parentcount(commit.get()) != 1 ||
        !settles_a_pull(git_commit_message(commit.get())))
      return false;
    head = *git_commit_parent_id(commit.get(), 0);
  }
  return true;
}

std::optional<std::string> entry_id(git_tree* tree, const std::string& path) {
  git_tree_entry* found = nullptr;
  if (git_tree_entry_bypath(&found, tree, path.c_str()) != 0) return std::nullopt;
  const Owned<git_tree_entry, git_tree_entry_free> entry(found, git_tree_entry_free);
  return hex(*git_tree_entry_id(entry.get()));
}

// Whether the file holds the tree's version, or the start of it: a write can be cut short.
bool holds(git_repository* repo, const fs::path& file, git_tree* tree, const std::string& path) {
  git_tree_entry* found = nullptr;
  if (git_tree_entry_bypath(&found, tree, path.c_str()) != 0) return false;
  const Owned<git_tree_entry, git_tree_entry_free> entry(found, git_tree_entry_free);
  git_oid oid{};
  // Through Git's filters, which can change line endings on the way in and out.
  if (git_repository_hashfile(&oid, repo, path.c_str(), GIT_OBJECT_BLOB, nullptr) == 0 &&
      git_oid_equal(&oid, git_tree_entry_id(entry.get())))
    return true;
  git_blob* raw = nullptr;
  if (git_blob_lookup(&raw, repo, git_tree_entry_id(entry.get())) != 0) return false;
  const Owned<git_blob, git_blob_free> blob(raw, git_blob_free);
  const std::string_view whole(
      static_cast<const char*>(git_blob_rawcontent(blob.get())),
      static_cast<std::size_t>(git_blob_rawsize(blob.get()))
  );
  const auto text = holder::core::RealFs().read_file(file);
  if (whole.starts_with(text)) return true;
  // A checkout writes it through the filters, so the start of it can have other line endings.
  git_buf written = GIT_BUF_INIT;
  const Owned<git_buf, git_buf_dispose> disposed(&written, git_buf_dispose);
  git_blob_filter_options options{};
  check(git_blob_filter_options_init(&options, GIT_BLOB_FILTER_OPTIONS_VERSION), "options");
  return git_blob_filter(&written, blob.get(), path.c_str(), &options) == 0 &&
         std::string_view(written.ptr, written.size).starts_with(text);
}

// Whether a link on the way to the file could lead outside the project.
bool behind_link(const fs::path& root, const std::string& path) {
  try {
    holder::core::require_no_link_below(root, utf8_path(path.c_str()));
    return false;
  } catch (const std::exception&) {
    return true;
  }
}

std::vector<std::string> changed_paths(git_diff* diff) {
  std::set<std::string> paths;
  for (std::size_t i = 0; i < git_diff_num_deltas(diff); ++i) {
    const auto* delta = git_diff_get_delta(diff, i);
    paths.insert(delta->old_file.path);
    paths.insert(delta->new_file.path);
  }
  return {paths.begin(), paths.end()};
}

// A diverged pull starts with nothing uncommitted, so every difference is its own doing, except
// what another program did since. Files the pull doesn't write are left alone. In those it does,
// what it can't be known to have written is set aside.
std::vector<std::string> undo_merge(
    git_repository* repo,
    const fs::path& root,
    git_tree* local,
    git_tree* head,
    git_tree* remote
) {
  git_diff_options options{};
  check(git_diff_options_init(&options, GIT_DIFF_OPTIONS_VERSION), "options");
  options.flags = GIT_DIFF_INCLUDE_UNTRACKED | GIT_DIFF_RECURSE_UNTRACKED_DIRS;
  git_diff* raw = nullptr;
  check(git_diff_tree_to_workdir(&raw, repo, local, &options), "changes");
  const Owned<git_diff, git_diff_free> diff(raw, git_diff_free);
  std::vector<std::string> undone;
  for (const auto& path : changed_paths(diff.get())) {
    const auto file = root / utf8_path(path.c_str());
    std::error_code ec;
    const auto status = fs::symlink_status(file, ec);
    if (fs::is_directory(status)) continue;
    if (fs::is_regular_file(status) &&
        path.substr(path.rfind('/') + 1).starts_with(holder::core::kStagingPrefix) &&
        !behind_link(root, path)) {
      // A file it was still writing.
      fs::remove(file);
      continue;
    }
    const auto here = entry_id(local, path);
    if (here == entry_id(head, path) && here == entry_id(remote, path) &&
        (here || !(path.starts_with("cards/") || path.starts_with("trash/"))))
      continue; // Not a file the pull writes: only a conflict copy is new to every commit.
    undone.push_back(path);
    const bool link = fs::is_symlink(status);
    if (!fs::exists(status) ||
        (!link && (holds(repo, file, local, path) || holds(repo, file, head, path) ||
                   holds(repo, file, remote, path))))
      continue;
    const auto aside = utf8_path(git_repository_path(repo)) / kSetAside / utf8_path(path.c_str());
    fs::create_directories(aside.parent_path());
    fs::remove(aside);
    fs::copy(file, aside, fs::copy_options::copy_symlinks);
    // Git would write through it.
    if (link) fs::remove(file);
    spdlog::warn("Set aside {} from an interrupted pull: {}", path, aside.string());
  }
  for (const auto& path : undone)
    holder::core::require_no_link_below(root, utf8_path(path.c_str()));
  return undone;
}

// Uncommitted changes don't stop a fast-forward, so only files it had begun to write are its own.
std::vector<std::string> undo_fast_forward(
    git_repository* repo,
    const fs::path& root,
    git_tree* local,
    git_tree* remote
) {
  git_diff* raw = nullptr;
  check(git_diff_tree_to_tree(&raw, repo, local, remote, nullptr), "changes");
  const Owned<git_diff, git_diff_free> diff(raw, git_diff_free);
  auto paths = changed_paths(diff.get());
  std::erase_if(paths, [&](const std::string& path) {
    if (behind_link(root, path)) return true;
    const auto file = root / utf8_path(path.c_str());
    std::error_code ec;
    const auto status = fs::symlink_status(file, ec);
    if (!fs::exists(status)) return false;
    return !fs::is_regular_file(status) || !holds(repo, file, remote, path);
  });
  return paths;
}

void check_out(git_repository* repo, git_tree* tree, std::vector<std::string> paths) {
  if (!paths.empty()) {
    std::vector<char*> names;
    names.reserve(paths.size());
    for (auto& path : paths)
      names.push_back(path.data());
    git_checkout_options options{};
    check(git_checkout_options_init(&options, GIT_CHECKOUT_OPTIONS_VERSION), "options");
    options.checkout_strategy = GIT_CHECKOUT_FORCE | GIT_CHECKOUT_REMOVE_UNTRACKED |
                                GIT_CHECKOUT_DISABLE_PATHSPEC_MATCH;
    options.paths = {names.data(), names.size()};
    check(
        git_checkout_tree(repo, reinterpret_cast<const git_object*>(tree), &options),
        "restoring files"
    );
  }
  // The files can already be right with the pull's versions still staged.
  git_index* raw = nullptr;
  check(git_repository_index(&raw, repo), "index");
  const Owned<git_index, git_index_free> index(raw, git_index_free);
  check(git_index_read_tree(index.get(), tree), "index");
  check(git_index_write(index.get()), "index");
}

// A project's first pull starts with nothing at the paths it writes, and nothing staged.
void undo_first(git_repository* repo, const fs::path& root, git_tree* remote) {
  git_diff* raw = nullptr;
  check(git_diff_tree_to_tree(&raw, repo, nullptr, remote, nullptr), "changes");
  const Owned<git_diff, git_diff_free> diff(raw, git_diff_free);
  for (const auto& path : changed_paths(diff.get())) {
    const auto file = root / utf8_path(path.c_str());
    std::error_code ec;
    if (behind_link(root, path) || !fs::is_regular_file(fs::symlink_status(file, ec)) ||
        !holds(repo, file, remote, path))
      continue;
    fs::remove(file);
    // Folders it leaves empty go too.
    for (auto folder = file.parent_path(); folder != root && fs::remove(folder, ec) && !ec;)
      folder = folder.parent_path();
  }
  git_index* opened = nullptr;
  check(git_repository_index(&opened, repo), "index");
  const Owned<git_index, git_index_free> index(opened, git_index_free);
  check(git_index_clear(index.get()), "index");
  check(git_index_write(index.get()), "index");
}

void keep_as_branch(git_repository* repo, const git_oid& head) {
  const auto commit = find_commit(repo, head);
  std::string name = kKeptBranch;
  for (int next = 2;; ++next) {
    git_reference* made = nullptr;
    const int rc = git_branch_create(&made, repo, name.c_str(), commit.get(), 0);
    git_reference_free(made);
    if (rc != GIT_EEXISTS) {
      check(rc, "branch");
      break;
    }
    name = kKeptBranch + ("-" + std::to_string(next));
  }
  spdlog::error(
      "Another program changed this project after a pull was interrupted. The pull has to be "
      "undone, so those changes are now in the Git branch {}.",
      name
  );
}

} // namespace

void note_pull(
    git_repository* repo,
    const git_oid* local,
    const git_oid& remote,
    bool fast_forward
) {
  nlohmann::json note{
      {"version", 1},
      {"branch", nullptr},
      {"local", nullptr},
      {"remote", hex(remote)},
      {"fast_forward", fast_forward},
      {"undone", false}
  };
  if (local != nullptr) {
    git_reference* raw = nullptr;
    const int rc = git_repository_head(&raw, repo);
    if (rc != 0) throw git_err("git_repository_head failed", rc);
    const Owned<git_reference, git_reference_free> head(raw, git_reference_free);
    note["branch"] = git_reference_name(head.get());
    note["local"] = hex(*local);
  }
  write_note(utf8_path(git_repository_path(repo)) / kNote, note);
}

void forget_pull(const fs::path& root) {
  const auto path = note_path(root);
  if (!path) return;
  const holder::core::RealFs files;
  if (files.exists(*path)) files.remove(*path);
}

bool pull_interrupted(const fs::path& root) {
  const auto path = note_path(root);
  std::error_code ec;
  if (!path || !fs::exists(*path, ec)) return false;
  const std::lock_guard lock(under_way_mutex());
  return !under_way().contains(canonical_repo_key(root));
}

void undo_interrupted_pull(const fs::path& root) {
  if (!pull_interrupted(root)) return;
  const auto path = *note_path(root);
  auto note = nlohmann::json::parse(holder::core::RealFs().read_file(path), nullptr, false);
  if (!is_note(note)) {
    // It can't say what to undo, and mustn't keep the project from being used.
    const fs::path damaged = path.string() + ".damaged";
    holder::core::RealFs().rename(path, damaged);
    spdlog::error(
        "An interrupted pull can't be undone, as its note is damaged: {}",
        damaged.string()
    );
    return;
  }
  if (note.at("undone").get<bool>()) return;

  git_repository* repo = nullptr;
  check(open_repository(&repo, root), "open");
  const Repository owner(repo, git_repository_free);
  // Nothing else has opened the project yet, and the pull may have been stopped mid-write.
  clear_leftover_locks(repo);
  const auto remote = parse_oid(note.at("remote"));
  if (note.at("local").is_null()) {
    // With a commit checked out, it finished.
    if (git_repository_head_unborn(repo) == 1) undo_first(repo, root, tree_of(repo, remote).get());
    // Nothing was indexed yet.
    forget_pull(root);
    return;
  }
  const auto local = parse_oid(note.at("local"));
  const bool fast_forward = note.at("fast_forward").get<bool>();
  const auto branch = note.at("branch").get<std::string>();
  git_oid head{};
  check(git_reference_name_to_id(&head, repo, branch.c_str()), "branch");
  git_reference* raw = nullptr;
  check(git_repository_head(&raw, repo), "HEAD");
  const bool checked_out = git_reference_name(raw) == branch;
  git_reference_free(raw);

  const auto before = tree_of(repo, local);
  const auto after = tree_of(repo, remote);
  if (fast_forward) {
    if (!checked_out || !git_oid_equal(&head, &local)) {
      // It finished, or the branch has moved on. Nothing of this device's is missing either way.
      forget_pull(root);
      return;
    }
    check_out(repo, before.get(), undo_fast_forward(repo, root, before.get(), after.get()));
  } else {
    if (!made_by_pull(repo, head, local, remote)) keep_as_branch(repo, head);
    if (checked_out) {
      const auto now = tree_of(repo, head);
      check_out(repo, before.get(), undo_merge(repo, root, before.get(), now.get(), after.get()));
    }
    // Last: until then the pull's own commits say which files are its own.
    git_reference* moved = nullptr;
    const int rc = git_reference_create(
        &moved,
        repo,
        branch.c_str(),
        &local,
        1,
        "holder: undo an interrupted pull"
    );
    git_reference_free(moved);
    check(rc, "branch");
  }
  note["undone"] = true;
  write_note(path, note);
  spdlog::warn("Undid an interrupted pull, which starts again next time: {}", root.string());
}

PullUnderWay::PullUnderWay(const fs::path& root)
    : root_(canonical_repo_key(root)) {
  const std::lock_guard lock(under_way_mutex());
  under_way().insert(root_);
}

PullUnderWay::~PullUnderWay() {
  const std::lock_guard lock(under_way_mutex());
  under_way().erase(under_way().find(root_));
}

} // namespace holder::git
