#include "history/FirstPush.h"

#include "ai/AiMessageFile.h"
#include "card/ConflictCopy.h"
#include "git/GitErrors.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "history/HistoryNames.h"
#include "identity/Uuid.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectSettings.h"
#include "resource/ResourceManifest.h"
#include "resource/TranslationStore.h"

#include <git2.h>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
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
// There too: what each replaced commit's ID became, until the project's files have the new ones.
constexpr const char* kNewIds = "holder-new-commit-ids";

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

fs::path git_folder(git_repository* repo) { return path_from_utf8(git_repository_path(repo)); }

Repository open(const fs::path& root) {
  git_repository* repo = nullptr;
  const int rc = git_repository_open_ext(
      &repo,
      path_to_utf8(root).c_str(),
      GIT_REPOSITORY_OPEN_NO_SEARCH,
      nullptr
  );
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

// Without it every name would look like one that can't be read, and be lost for good. The keyring
// may only be locked.
void require_key(const holder::model::Project& project) {
  const auto key = project.project_key_id.value_or("");
  (void)holder::privacy::load_project_key_bytes(project.project_id, key);
}

class Cleaning {
 public:
  Cleaning(git_repository* repo, const holder::model::Project& project, bool keep_names)
      : repo_(repo),
        project_(project),
        keep_names_(keep_names) {}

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
    // The keyring may have locked itself while the names were read.
    require_key(project_);
    remember_new_ids();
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
  // Before the branch moves, so that point_translations_at_new_commits can finish after a stop.
  void remember_new_ids() const {
    const auto file = git_folder(repo_) / kNewIds;
    auto ids = nlohmann::json::object();
    // One from an earlier time that wasn't finished: its commits may just have been replaced too.
    if (fs::exists(file)) {
      const auto unfinished = nlohmann::json::parse(holder::core::RealFs().read_file(file));
      for (const auto& [old, then] : unfinished.items()) {
        const auto later = replaced_.find(then.get<std::string>());
        ids[old] = later == replaced_.end() ? then : nlohmann::json(hex(later->second));
      }
    }
    for (const auto& [old, made] : replaced_)
      if (old != hex(made)) ids[old] = hex(made);
    holder::core::RealFs().write_file(file, ids.dump());
  }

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

    const auto things = changed(commit, named);
    // The whole first: a name can itself end like that.
    for (const std::string* wanted : std::initializer_list<const std::string*>{&rest, &name}) {
      for (const auto& thing : things) {
        for (const auto& version : {thing.now, thing.before}) {
          if (!version || name_of(*version) != *wanted) continue;
          const bool copy = wanted->ends_with(holder::card::kConflictCopySuffix);
          return thing.id + (wanted == &name ? end : copy ? holder::card::kConflictCopySuffix : "");
        }
      }
    }
    // It can't be told which; the name goes all the same.
    return (things.size() == 1 ? things.front().id : "(unknown)") + end;
  }

  // A card, file or storage location a commit changed, with its file at that commit and before.
  struct Version {
    std::string path;
    git_oid file;
  };
  struct Changed {
    std::string id;
    std::optional<Version> before;
    std::optional<Version> now;
  };

  std::vector<Changed> changed(const git_commit* commit, Named named) const {
    std::vector<Changed> out;
    // The parent's folders were read for the parent, and are the ones kept.
    earlier_ = std::exchange(folders_read_, {});
    std::shared_ptr<git_tree> before;
    if (git_commit_parentcount(commit) > 0)
      before = folder(git_commit_tree_id(find(*git_commit_parent_id(commit, 0)).get()));
    find_changed(before.get(), folder(git_commit_tree_id(commit)).get(), "", named, out);
    return out;
  }

  // Most of a project's cards can be in one folder, too big for libgit2 to keep. Reading it once
  // for each commit, and not for each question about it, is most of what this has to be quick.
  std::shared_ptr<git_tree> folder(const git_oid* oid) const {
    auto& kept = folders_read_[hex(*oid)];
    if (kept) return kept;
    if (const auto found = earlier_.find(hex(*oid)); found != earlier_.end())
      return kept = found->second;
    git_tree* raw = nullptr;
    check(git_tree_lookup(&raw, repo_, oid), "files");
    return kept = std::shared_ptr<git_tree>(raw, git_tree_free);
  }

  void find_changed(
      const git_tree* before,
      const git_tree* after,
      const std::string& path,
      Named named,
      std::vector<Changed>& out
  ) const {
    const auto count = [](const git_tree* tree) {
      return tree == nullptr ? 0 : git_tree_entrycount(tree);
    };
    const auto opened = [&](const git_tree_entry* entry) -> std::shared_ptr<git_tree> {
      if (entry == nullptr || git_tree_entry_type(entry) != GIT_OBJECT_TREE) return nullptr;
      return folder(git_tree_entry_id(entry));
    };
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < count(before) || j < count(after)) {
      const auto* old = i < count(before) ? git_tree_entry_byindex(before, i) : nullptr;
      const auto* now = j < count(after) ? git_tree_entry_byindex(after, j) : nullptr;
      const int order = old == nullptr ? 1 : now == nullptr ? -1 : git_tree_entry_cmp(old, now);
      if (order > 0) old = nullptr;
      if (order < 0) now = nullptr;
      if (old != nullptr) ++i;
      if (now != nullptr) ++j;
      if (old != nullptr && now != nullptr &&
          git_oid_equal(git_tree_entry_id(old), git_tree_entry_id(now)))
        continue;
      const auto here = path + git_tree_entry_name(now != nullptr ? now : old);
      const auto old_folder = opened(old);
      const auto new_folder = opened(now);
      if (old_folder || new_folder) {
        find_changed(old_folder.get(), new_folder.get(), here + "/", named, out);
        continue;
      }
      if (kind_of(here) != named) continue;
      const auto id = path_to_utf8(path_from_utf8(here).stem());
      auto found = std::ranges::find(out, id, &Changed::id);
      // One that moves to the Trash is in two places.
      if (found == out.end()) found = out.insert(out.end(), Changed{id, {}, {}});
      if (old != nullptr) found->before = Version{here, *git_tree_entry_id(old)};
      if (now != nullptr) found->now = Version{here, *git_tree_entry_id(now)};
    }
  }

  std::optional<std::string> name_of(const Version& version) const {
    git_blob* raw = nullptr;
    check(git_blob_lookup(&raw, repo_, &version.file), "file");
    const Owned<git_blob, git_blob_free> blob(raw);
    return name_in(
        project_,
        version.path,
        {static_cast<const char*>(git_blob_rawcontent(blob.get())),
         static_cast<std::size_t>(git_blob_rawsize(blob.get()))}
    );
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
  bool keep_names_;
  std::map<std::string, git_oid> replaced_; // By the old commit's ID.
  std::map<std::pair<std::string, std::string>, git_oid> folders_; // By the old ID and the path.
  std::map<std::string, git_oid> messages_; // By the old ID.
  // The folders read for this commit and the one before it.
  mutable std::map<std::string, std::shared_ptr<git_tree>> folders_read_;
  mutable std::map<std::string, std::shared_ptr<git_tree>> earlier_;
  std::size_t changed_ = 0;
  git_oid first_{}; // The oldest commit with something to hide.
};

// Throws when that can't be read. For one commit it's enough to leave the name out then
// (name_in_git_history), but this is every commit, for good.
bool names_chosen(git_repository* repo, const holder::model::Project& project) {
  const std::string file = holder::project::kProjectManifestPath;
  if (!fs::exists(path_from_utf8(project.root_path) / path_from_utf8(file))) {
    git_object* committed = nullptr;
    const int rc = git_revparse_single(&committed, repo, ("HEAD:" + file).c_str());
    git_object_free(committed);
    // A project that never had settings: nobody chose names.
    if (rc == GIT_ENOTFOUND) return false;
    check(rc, "settings");
  }
  return holder::project::read_project_settings(project).card_titles_in_git_history;
}

std::size_t clean(const holder::model::Project& project) {
  // Its commits are replaced by the remote's in its first pull.
  if (fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath))
    return 0;
  const auto repo = open(path_from_utf8(project.root_path));
  // A project that is being joined has nothing yet, not even settings.
  if (!repo || git_repository_head_unborn(repo.get()) == 1) return 0;
  require_key(project);
  const bool keep_names = names_chosen(repo.get(), project);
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
  if (project.privacy_mode != "encrypted_git" || may_be_shared(path_from_utf8(project.root_path)))
    return 0;
  return clean(project);
}

std::size_t clean_before_first_pull(const holder::model::Project& project) {
  if (project.privacy_mode != "encrypted_git") return 0;
  return clean(project);
}

bool point_translations_at_new_commits(
    holder::git::GitOps& git,
    const holder::model::Project& project
) {
  const fs::path root = path_from_utf8(project.root_path);
  const auto repo = open(root);
  if (!repo) return false;
  const auto note = git_folder(repo.get()) / kNewIds;
  if (!fs::exists(note)) return false;
  require_key(project);
  const holder::core::RealFs files;
  const auto ids = nlohmann::json::parse(files.read_file(note));
  std::set<std::string> made;
  for (const auto& [old, now] : ids.items())
    made.insert(now.get<std::string>());

  holder::git::GitRepo history;
  history.open_existing(root);
  std::map<std::string, std::string> changed;
  std::vector<fs::path> paths;
  if (fs::exists(root / "resources")) {
    for (const auto& entry : fs::recursive_directory_iterator(root / "resources")) {
      if (entry.is_symlink() || !entry.is_regular_file() || entry.path().extension() != ".json" ||
          holder::privacy::never_committed(path_to_utf8(entry.path().filename())))
        continue;
      const auto path = path_to_generic_utf8(entry.path().lexically_relative(root));
      try {
        const auto key = project.project_key_id.value_or("");
        auto bundle = holder::resource::parse_resource_manifest(
            holder::privacy::decrypt_project_blob(
                project.project_id,
                key,
                files.read_file(entry.path())
            )
        );
        const auto source = holder::resource::translation_source(bundle.resource);
        if (!source) continue;
        if (made.contains(source->revision_oid)) {
          // Written before a stop, but not committed.
          if (!history.path_is_clean(path_from_utf8(path))) paths.push_back(path_from_utf8(path));
          continue;
        }
        const auto now = ids.find(source->revision_oid);
        if (now == ids.end()) continue;
        const auto revision = now->get<std::string>();
        // The branch may not have moved after all.
        if (!history.head_contains_commit(revision)) continue;
        holder::resource::set_translation_revision(bundle.resource, revision);
        changed[path] = holder::privacy::encrypt_project_blob(
            project.project_id,
            key,
            holder::resource::render_resource_manifest(bundle)
        );
        paths.push_back(path_from_utf8(path));
      } catch (const std::exception& error) {
        // One that can't be read has no translation to show anyway.
        spdlog::warn("Can't check which commit {} was made from: {}", path, error.what());
      }
    }
  }
  require_key(project); // It may have been locked meanwhile.
  if (paths.empty()) return true;
  git.open_for_writing(root);
  for (const auto& [path, text] : changed)
    git.write_file(path_from_utf8(path), text);
  git.stage_paths(paths);
  git.commit("Update translations");
  return true;
}

void forget_replaced_commits(const holder::model::Project& project) {
  if (const auto repo = open(path_from_utf8(project.root_path)))
    fs::remove(git_folder(repo.get()) / kNewIds);
}

} // namespace holder::history
