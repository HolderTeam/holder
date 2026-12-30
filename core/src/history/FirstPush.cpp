#include "history/FirstPush.h"

#include "ai/AiMessageFile.h"
#include "card/ConflictCopy.h"
#include "git/GitErrors.h"
#include "git/GitRepo.h"
#include "history/HistoryNames.h"
#include "identity/Uuid.h"
#include "platform/Fs.h"
#include "project/ProjectManifest.h"
#include "project/ProjectSettings.h"

#include <git2.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace holder::history {
namespace {

namespace fs = std::filesystem;
using holder::git::git_err;

// In the Git folder: this project's commits have been somewhere else.
constexpr const char* kSharedNote = "holder-shared";

template <class T, void (*Free)(T*)> struct Freed {
  void operator()(T* value) const { Free(value); }
};
template <class T, void (*Free)(T*)> using Owned = std::unique_ptr<T, Freed<T, Free>>;
using Repository = Owned<git_repository, git_repository_free>;
using Commit = Owned<git_commit, git_commit_free>;
using Tree = Owned<git_tree, git_tree_free>;
using Reference = Owned<git_reference, git_reference_free>;

void check(int rc, const char* what) {
  if (rc < 0) throw git_err(std::string("replacing older commits: ") + what + " failed", rc);
}

std::string utf8(const fs::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}

fs::path git_folder(git_repository* repo) {
  const std::string text = git_repository_path(repo);
  return fs::path(std::u8string(text.begin(), text.end()));
}

Repository open(const fs::path& root) {
  git_repository* repo = nullptr;
  const int rc =
      git_repository_open_ext(&repo, utf8(root).c_str(), GIT_REPOSITORY_OPEN_NO_SEARCH, nullptr);
  if (rc == GIT_ENOTFOUND) return nullptr;
  check(rc, "open");
  return Repository(repo);
}

bool any_remote_branch(git_repository* repo) {
  git_reference_iterator* raw = nullptr;
  check(git_reference_iterator_glob_new(&raw, repo, "refs/remotes/*"), "listing branches");
  const Owned<git_reference_iterator, git_reference_iterator_free> refs(raw);
  const char* name = nullptr;
  const int rc = git_reference_next_name(&name, refs.get());
  if (rc == GIT_ITEROVER) return false;
  check(rc, "listing branches");
  return true;
}

// Which kinds of thing a message can name.
enum class Named { Card, Resource, Location };

struct Wording {
  const char* start;
  Named named;
};

// Every wording that is followed by a name, in this version of Holder and older ones.
constexpr std::array kWordings{
    Wording{"Add card ", Named::Card},
    Wording{"Update card ", Named::Card},
    Wording{"Move card ", Named::Card},
    Wording{"Delete card ", Named::Card},
    Wording{"Restore card ", Named::Card},
    Wording{"Permanently delete card ", Named::Card},
    Wording{"Update links for ", Named::Card},
    Wording{"Update milestones for ", Named::Card},
    Wording{"Add milestone for ", Named::Card},
    Wording{"Update milestone for ", Named::Card},
    Wording{"Remove milestone from ", Named::Card},
    Wording{"Keep both versions of ", Named::Card},
    Wording{"Resolve conflict for ", Named::Card},
    Wording{"Attach ", Named::Resource},
    Wording{"Update resource ", Named::Resource},
    Wording{"Remove resource ", Named::Resource},
    Wording{"Update storage location ", Named::Location},
    Wording{"Remove storage location ", Named::Location},
};

// What can follow the name.
const std::regex& ending() {
  static const std::regex found(
      R"(( and [0-9]+ (more|descendants?)| as its own card| \(conflicted copy\))$)"
  );
  return found;
}

std::optional<Named> kind_of(const std::string& path) {
  if (path.starts_with("cards/") || path.starts_with("trash/cards/")) return Named::Card;
  if (path.starts_with("resources/")) return Named::Resource;
  if (path.starts_with("locations/")) return Named::Location;
  return std::nullopt;
}

class Cleaning {
 public:
  Cleaning(git_repository* repo, const holder::model::Project& project, bool keep_names)
      : repo_(repo),
        project_(project),
        keep_names_(keep_names) {
    reader_.open_existing(project.root_path);
  }

  std::size_t run() {
    git_reference* raw = nullptr;
    const int rc = git_repository_head(&raw, repo_);
    if (rc == GIT_EUNBORNBRANCH || rc == GIT_ENOTFOUND) return 0;
    check(rc, "HEAD");
    const Reference head(raw);
    const git_oid before = *git_reference_target(head.get());

    git_revwalk* walking = nullptr;
    check(git_revwalk_new(&walking, repo_), "history");
    const Owned<git_revwalk, git_revwalk_free> walk(walking);
    check(git_revwalk_sorting(walk.get(), GIT_SORT_TOPOLOGICAL | GIT_SORT_REVERSE), "history");
    check(git_revwalk_push(walk.get(), &before), "history");
    git_oid oid{};
    int next = 0;
    while ((next = git_revwalk_next(&oid, walk.get())) == 0)
      replace(oid);
    if (next != GIT_ITEROVER) check(next, "history");

    if (changed_ == 0 || on_a_remote(first_)) return 0;
    const auto after = now(before);
    // The project's files and Git's list of them match the last commit, so its files can't change.
    if (!git_oid_equal(
            git_commit_tree_id(find(before).get()),
            git_commit_tree_id(find(after).get())
        ))
      throw std::runtime_error("the last commit still has an unencrypted AI message");
    git_reference* moved = nullptr;
    // Only if nothing else has committed meanwhile. Git's log of the branch keeps the old commits.
    check(
        git_reference_create_matching(
            &moved,
            repo_,
            git_reference_name(head.get()),
            &after,
            1,
            &before,
            "Encrypt older commits before the first push"
        ),
        "moving the branch"
    );
    git_reference_free(moved);
    return changed_;
  }

 private:
  static std::string hex(const git_oid& oid) {
    char text[GIT_OID_HEXSZ + 1]{};
    return git_oid_tostr(text, sizeof(text), &oid);
  }

  git_oid now(const git_oid& old) const {
    const auto found = replaced_.find(hex(old));
    return found == replaced_.end() ? old : found->second;
  }

  Commit find(const git_oid& oid) const {
    git_commit* raw = nullptr;
    check(git_commit_lookup(&raw, repo_, &oid), "commit");
    return Commit(raw);
  }

  bool on_a_remote(const git_oid& commit) const {
    git_reference_iterator* raw = nullptr;
    check(git_reference_iterator_glob_new(&raw, repo_, "refs/remotes/*"), "listing branches");
    const Owned<git_reference_iterator, git_reference_iterator_free> refs(raw);
    const char* name = nullptr;
    int next = 0;
    while ((next = git_reference_next_name(&name, refs.get())) == 0) {
      git_oid tip{};
      check(git_reference_name_to_id(&tip, repo_, name), "remote branch");
      if (git_oid_equal(&tip, &commit)) return true;
      const int found = git_graph_descendant_of(repo_, &tip, &commit);
      check(found, "comparing histories");
      if (found == 1) return true;
    }
    if (next != GIT_ITEROVER) check(next, "listing branches");
    return false;
  }

  void replace(const git_oid& oid) {
    const auto commit = find(oid);
    const std::string old_message = git_commit_message_raw(commit.get());
    const auto message = keep_names_ ? old_message : reworded(commit.get(), old_message);
    const auto files = encrypted(*git_commit_tree_id(commit.get()), "");
    bool same = message == old_message &&
                git_oid_equal(&files, git_commit_tree_id(commit.get())) != 0;
    if (!same && ++changed_ == 1) first_ = oid;
    std::vector<Commit> parents;
    std::vector<const git_commit*> parent_list;
    for (unsigned int i = 0; i < git_commit_parentcount(commit.get()); ++i) {
      const auto* parent = git_commit_parent_id(commit.get(), i);
      const auto parent_now = now(*parent);
      if (!git_oid_equal(parent, &parent_now)) same = false;
      parents.push_back(find(parent_now));
      parent_list.push_back(parents.back().get());
    }
    if (same) return;
    git_tree* raw = nullptr;
    check(git_tree_lookup(&raw, repo_, &files), "files");
    const Tree tree(raw);
    git_oid made{};
    check(
        git_commit_create(
            &made,
            repo_,
            nullptr,
            git_commit_author(commit.get()),
            git_commit_committer(commit.get()),
            git_commit_message_encoding(commit.get()),
            message.c_str(),
            tree.get(),
            parent_list.size(),
            parent_list.data()
        ),
        "commit"
    );
    replaced_.emplace(hex(oid), made);
  }

  // A folder with the AI messages below it encrypted; [path] is empty for the whole project.
  // The same folder is in many commits, so each is looked at once.
  git_oid encrypted(const git_oid& folder, const std::string& path) {
    const auto known = folders_.find({hex(folder), path});
    if (known != folders_.end()) return known->second;
    git_tree* raw = nullptr;
    check(git_tree_lookup(&raw, repo_, &folder), "files");
    const Tree tree(raw);
    git_treebuilder* building = nullptr;
    check(git_treebuilder_new(&building, repo_, tree.get()), "files");
    const Owned<git_treebuilder, git_treebuilder_free> made(building);
    bool same = true;
    for (std::size_t i = 0; i < git_tree_entrycount(tree.get()); ++i) {
      const auto* entry = git_tree_entry_byindex(tree.get(), i);
      const std::string name = git_tree_entry_name(entry);
      const auto here = path + name;
      const auto old = *git_tree_entry_id(entry);
      auto replaced = old;
      if (git_tree_entry_type(entry) == GIT_OBJECT_TREE) {
        if (here == "trash" || holder::ai::is_ai_message_path(here + "/"))
          replaced = encrypted(old, here + "/");
      } else if (git_tree_entry_type(entry) == GIT_OBJECT_BLOB && here.ends_with(".md") &&
                 holder::ai::is_ai_message_path(here)) {
        replaced = encrypted_message(old);
      }
      if (git_oid_equal(&old, &replaced)) continue;
      same = false;
      check(
          git_treebuilder_insert(
              nullptr,
              made.get(),
              name.c_str(),
              &replaced,
              git_tree_entry_filemode_raw(entry)
          ),
          "files"
      );
    }
    git_oid out = folder;
    if (!same) check(git_treebuilder_write(&out, made.get()), "files");
    folders_.emplace(std::pair{hex(folder), path}, out);
    return out;
  }

  git_oid encrypted_message(const git_oid& old) {
    const auto known = messages_.find(hex(old));
    if (known != messages_.end()) return known->second;
    git_blob* raw = nullptr;
    check(git_blob_lookup(&raw, repo_, &old), "AI message");
    const Owned<git_blob, git_blob_free> blob(raw);
    const std::string text(
        static_cast<const char*>(git_blob_rawcontent(blob.get())),
        static_cast<std::size_t>(git_blob_rawsize(blob.get()))
    );
    git_oid out = old;
    if (!holder::ai::is_ai_message_encrypted(text)) {
      const auto bytes = holder::ai::encode_ai_message_file(project_, text);
      check(git_blob_create_from_buffer(&out, repo_, bytes.data(), bytes.size()), "AI message");
    }
    messages_.emplace(hex(old), out);
    return out;
  }

  std::string reworded(const git_commit* commit, const std::string& message) const {
    // Names of devices, and of the project, were never needed.
    if (message.starts_with("Record device ")) return "Record a device";
    if (message.starts_with("Remove device record ")) return "Remove a device record";
    for (const auto& [start, end, instead] : std::initializer_list<std::array<const char*, 3>>{
             {"Merge project ",
              " changed on two devices",
              "Merge project settings changed on two devices"},
             {"Keep ",
              " edited on another device out of Trash",
              "Keep 1 card edited on another device out of Trash"},
             {"Restore ",
              " edited here that another device moved to Trash",
              "Restore 1 card edited here that another device moved to Trash"},
             {"Merge changes to ",
              " made on two devices",
              "Merge changes to 1 card made on two devices"}
         }) {
      if (!message.starts_with(start) || !message.ends_with(end)) continue;
      static const std::regex nameless(R"([0-9]+ cards?|settings|files)");
      const std::string text = start;
      const auto length = message.size() - text.size() - std::string(end).size();
      return std::regex_match(message.substr(text.size(), length), nameless) ? message : instead;
    }
    if (message.starts_with("Restore resource metadata ")) return with_new_ids(message);
    for (const auto& wording : kWordings) {
      if (message.starts_with(wording.start))
        return wording.start +
               id_for(commit, message.substr(std::string(wording.start).size()), wording.named);
    }
    if (std::smatch end; message.starts_with("Keep ") &&
                         std::regex_search(message, end, ending()) &&
                         end.str(1) == " as its own card")
      return "Keep " + id_for(commit, message.substr(5), Named::Card);
    return message;
  }

  // What to say in place of [rest]: a name, and what may follow it.
  std::string id_for(const git_commit* commit, const std::string& rest, Named named) const {
    std::string name = rest;
    std::string end;
    if (std::smatch found; std::regex_search(rest, found, ending())) {
      end = found.str(1);
      name = rest.substr(0, rest.size() - end.size());
    }
    if (holder::identity::is_valid_uuid(name)) return rest;

    const auto ids = changed(commit, named);
    std::vector<std::string> commits{hex(*git_commit_id(commit))};
    if (git_commit_parentcount(commit) > 0)
      commits.push_back(hex(*git_commit_parent_id(commit, 0)));
    // The whole first: a name can itself end like that.
    for (const std::string* wanted : std::initializer_list<const std::string*>{&rest, &name}) {
      for (const auto& id : ids) {
        for (const auto& at : commits) {
          if (name_at(reader_, project_, at, id) != *wanted) continue;
          const bool copy = wanted->ends_with(holder::card::kConflictCopySuffix);
          return id + (wanted == &name ? end : copy ? holder::card::kConflictCopySuffix : "");
        }
      }
    }
    // It can't be told which; the name goes all the same.
    return (ids.size() == 1 ? ids.front() : "(unknown)") + end;
  }

  std::vector<std::string> changed(const git_commit* commit, Named named) const {
    const auto tree_of = [](const git_commit* of) {
      git_tree* raw = nullptr;
      check(git_commit_tree(&raw, of), "files");
      return Tree(raw);
    };
    const auto tree = tree_of(commit);
    Tree before;
    if (git_commit_parentcount(commit) > 0)
      before = tree_of(find(*git_commit_parent_id(commit, 0)).get());
    git_diff* raw = nullptr;
    check(git_diff_tree_to_tree(&raw, repo_, before.get(), tree.get(), nullptr), "changes");
    const Owned<git_diff, git_diff_free> diff(raw);
    std::vector<std::string> ids;
    for (std::size_t i = 0; i < git_diff_num_deltas(diff.get()); ++i) {
      const std::string path = git_diff_get_delta(diff.get(), i)->new_file.path;
      if (kind_of(path) != named) continue;
      const auto id = fs::path(path).stem().string();
      if (std::ranges::find(ids, id) == ids.end()) ids.push_back(id);
    }
    return ids;
  }

  // "Restore resource metadata <id> from <commit>": the commit has another ID now.
  std::string with_new_ids(std::string message) const {
    if (message.size() < GIT_OID_HEXSZ) return message;
    const auto at = message.size() - GIT_OID_HEXSZ;
    if (const auto found = replaced_.find(message.substr(at)); found != replaced_.end())
      message.replace(at, GIT_OID_HEXSZ, hex(found->second));
    return message;
  }

  git_repository* repo_;
  const holder::model::Project& project_;
  mutable holder::git::GitRepo reader_;
  bool keep_names_;
  std::map<std::string, git_oid> replaced_; // By the old commit's ID.
  std::map<std::pair<std::string, std::string>, git_oid> folders_; // By the old ID and the path.
  std::map<std::string, git_oid> messages_; // By the old ID.
  std::size_t changed_ = 0;
  git_oid first_{}; // The oldest commit with something to hide.
};

bool names_chosen(const holder::model::Project& project) {
  try {
    return holder::project::read_project_settings(project).card_titles_in_git_history;
  } catch (const std::exception& error) {
    // As in name_in_git_history. The pull may be what repairs them.
    spdlog::warn("Taking names out of older commits, as settings can't be read: {}", error.what());
    return false;
  }
}

std::size_t clean(const holder::model::Project& project) {
  // Its commits are replaced by the remote's in its first pull.
  if (fs::exists(fs::path(project.root_path) / holder::project::kPendingRecoveryPath)) return 0;
  const auto repo = open(project.root_path);
  // A project that is being joined has nothing yet, not even settings.
  if (!repo || git_repository_head_unborn(repo.get()) == 1) return 0;
  const bool keep_names = names_chosen(project);
  const auto changed = Cleaning(repo.get(), project, keep_names).run();
  if (changed > 0)
    spdlog::info("Replaced {} commits with unencrypted names or AI messages", changed);
  return changed;
}

} // namespace

bool may_be_shared(const fs::path& root) {
  const auto repo = open(root);
  if (!repo) return false;
  const auto folder = git_folder(repo.get());
  const auto note = folder / kSharedNote;
  std::error_code ec;
  if (fs::exists(note, ec)) return true;
  // Git's list of what the last fetch brought outlives the remote it came from.
  const auto fetched = fs::file_size(folder / "FETCH_HEAD", ec);
  if ((ec || fetched == 0) && !any_remote_branch(repo.get())) return false;
  holder::core::RealFs().write_file(note, "");
  return true;
}

std::size_t clean_before_first_push(const holder::model::Project& project) {
  if (project.privacy_mode != "encrypted_git" || may_be_shared(project.root_path)) return 0;
  return clean(project);
}

std::size_t clean_before_first_pull(const holder::model::Project& project) {
  if (project.privacy_mode != "encrypted_git") return 0;
  return clean(project);
}

} // namespace holder::history
