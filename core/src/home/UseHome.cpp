#include "home/UseHome.h"

#include "api/Contract.h"
#include "card/CardFrontMatter.h"
#include "card/CardRepo.h"
#include "git/RepoLocks.h"
#include "home/Home.h"
#include "home/MergeHome.h"
#include "home/ProjectList.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "project/Rebuilder.h"
#include "project/RestoredBackups.h"
#include "sync/UnreadProject.h"

#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;

// In the Home that is taking another in: the other's ID. It never leaves the device.
constexpr const char* kTakingInPath = ".git/holder-taking-in-home";

std::string_view trimmed(std::string_view text) {
  const auto start = text.find_first_not_of(" \t\r\n");
  if (start == std::string_view::npos) return {};
  return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

bool has_rows(
    holder::platform::Db& db,
    const std::string& table,
    const std::string& id,
    const std::string& column = "project_id"
) {
  const auto sql = "SELECT 1 FROM " + table + " WHERE " + column + " = ? LIMIT 1;";
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &statement, nullptr) != SQLITE_OK)
    throw std::runtime_error("can't look in " + table + ": " + sqlite3_errmsg(db.handle()));
  sqlite3_bind_text(statement, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  const int result = sqlite3_step(statement);
  sqlite3_finalize(statement);
  if (result != SQLITE_ROW && result != SQLITE_DONE)
    throw std::runtime_error("can't look in " + table + ": " + sqlite3_errmsg(db.handle()));
  return result == SQLITE_ROW;
}

// Only when the keyring says that it doesn't have the key. One that is locked or can't be reached
// may still have it, so that is an error like any other.
bool key_is_gone(const Project& home) {
  if (!home.project_key_id) return false;
  try {
    (void)holder::privacy::load_project_key_bytes(home.project_id, *home.project_key_id);
  } catch (const holder::privacy::PrivacyError& error) {
    if (error.code() == holder::privacy::PrivacyErrorCode::KeyMaterialMissing) return true;
    throw;
  }
  return false;
}

// The welcome card can be in the Trash: putting it away isn't using Home.
bool is_untouched_welcome(const Project& home, const holder::model::Card& card) {
  const fs::path root = path_from_utf8(home.root_path);
  const auto file = holder::core::parse_card_for_change(
      holder::privacy::decrypt_project_blob(
          home.project_id,
          *home.project_key_id,
          holder::core::RealFs().read_file(
              (card.deleted_at ? root / "trash" : root) / card.rel_path
          )
      ),
      card
  );
  return trimmed(file.body) == trimmed(holder::contract::WELCOME_CARD) &&
         card.title == holder::project::welcome_card_title() && file.card.title == card.title &&
         file.links.empty() && file.milestones.empty() && file.tags.empty() &&
         file.other_fields.empty();
}

// Whether a Home holds only what Holder put there. Goes by its files, so that anything this doesn't
// know about counts as the person's own.
bool unused(holder::platform::Db& db, const Project& home) {
  if (home.git_remote_url && !home.git_remote_url->empty()) return false;
  if (!home.project_key_id) return false;
  const fs::path root = path_from_utf8(home.root_path);
  std::size_t card_files = 0;
  for (auto entry = fs::recursive_directory_iterator(root);
       entry != fs::recursive_directory_iterator();
       ++entry) {
    const auto path = path_to_generic_utf8(entry->path().lexically_relative(root));
    if (path == ".git") {
      entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_symlink()) return false;
    if (entry->is_directory()) continue;
    if (holder::privacy::never_committed(path_to_utf8(entry->path().filename()))) continue;
    if (path.starts_with("cards/") || path.starts_with("trash/cards/")) {
      ++card_files;
    } else if (path != ".holder/README.md" && path != holder::project::kProjectBootstrapPath &&
               path != holder::project::kProjectManifestPath && path != kHomeMarkPath &&
               !path.starts_with(std::string(kHomeDir) + "/" + kProjectRecords + "/")) {
      return false;
    }
  }
  // What can be added to the welcome card without changing its text. The file is checked below, but
  // may not have been read since someone changed it.
  for (const auto* table : {"card_links", "milestones", "card_tags", "ai_threads"})
    if (has_rows(db, table, home.project_id)) return false;
  const auto all = holder::card::CardRepo(db).list_all(home.project_id);
  return card_files == all.size() && std::ranges::all_of(all, [&](const auto& card) {
           return is_untouched_welcome(home, card);
         });
}

// The welcome cards nobody has changed, linked to or put anything under.
std::vector<std::string> untouched_welcomes(holder::platform::Db& db, const Project& home) {
  std::vector<std::string> out;
  for (const auto& card : holder::card::CardRepo(db).list_all(home.project_id))
    if (is_untouched_welcome(home, card) && !has_rows(db, "milestones", card.card_id, "card_id") &&
        !has_rows(db, "card_tags", card.card_id, "card_id") &&
        !has_rows(db, "card_links", card.card_id, "to_card_id") &&
        !has_rows(db, "cards", card.card_id, "parent_card_id") &&
        !has_rows(db, "ai_threads", card.card_id, "card_id"))
      out.push_back((card.deleted_at ? "trash/" : "") + card.rel_path);
  return out;
}

// Search has its own copy of the text.
void forget_search(holder::platform::Db& db, const std::string& project_id) {
  for (const auto* sql :
       {"UPDATE card_text_revisions SET search_row = NULL "
        "WHERE card_id IN (SELECT card_id FROM cards_fts WHERE project_id = ?);",
        "DELETE FROM cards_fts WHERE project_id = ?;",
        "DELETE FROM ai_fts WHERE project_id = ?;"}) {
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db.handle(), sql, -1, &statement, nullptr) != SQLITE_OK)
      throw std::runtime_error(sqlite3_errmsg(db.handle()));
    sqlite3_bind_text(statement, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
    const int result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (result != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db.handle()));
  }
}

std::optional<std::string> being_taken_in(const Project& home) {
  const auto note = path_from_utf8(home.root_path) / kTakingInPath;
  if (!fs::exists(note)) return std::nullopt;
  return holder::core::RealFs().read_file(note);
}

} // namespace

void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const Project&)>& before_removal,
    long long now,
    const std::function<void()>& send
) {
  const auto list_lock = hold_project_list();
  holder::project::ProjectRepo repo(db);
  holder::sync::read_unread_projects(db, fts);
  const auto projects = repo.list();
  const auto chosen = std::ranges::find(projects, project_id, &Project::project_id);
  if (chosen == projects.end()) throw std::invalid_argument("that project isn't here");
  if (fs::exists(path_from_utf8(chosen->root_path) / holder::project::kPendingRecoveryPath))
    throw holder::model::ConflictError("your Home hasn't been fetched yet");
  if (!is_marked_home(*chosen)) {
    // It may only look that way: nothing can be read while the keyring is locked.
    if (chosen->privacy_mode == "encrypted_git" && chosen->project_key_id)
      (void)holder::privacy::load_project_key_bytes(chosen->project_id, *chosen->project_key_id);
    throw std::invalid_argument("that project isn't a Home");
  }

  // Already Home if this has been done, or was stopped before the other one had gone.
  const bool already = is_home(*chosen);
  const auto started = being_taken_in(*chosen);
  const auto other = [&](const auto& matches) {
    return std::ranges::find_if(projects, [&](const Project& project) {
      return project.project_id != project_id && matches(project);
    });
  };
  auto own = started ? std::ranges::find(projects, *started, &Project::project_id) : other(is_home);
  // Started again in between, Holder may have settled on the chosen one already.
  if (!started && already && own == projects.end())
    own = other([&](const Project& project) {
      return is_marked_home(project) && unused(db, project);
    });
  const auto note = path_from_utf8(chosen->root_path) / kTakingInPath;
  const auto finish = [&](const std::string& from) {
    point_links_at(db, git, from, *chosen);
    forget_copying(*chosen);
    fs::remove(note);
  };
  const auto joined = [&] {
    std::error_code ignored;
    fs::remove(path_from_utf8(chosen->root_path) / kJoinedHomePath, ignored);
  };
  if (own == projects.end()) {
    prepare_home_author(*chosen, nullptr);
    make_home(git, *chosen);
    if (started) finish(*started);
    joined();
    return;
  }
  std::vector<std::string> added;
  bool can_undo = !started;
  const bool untouched = [&] {
    // Both from the start, as a card can be moving between them.
    const holder::git::TwoRepoLocks both(
        path_from_utf8(own->root_path),
        path_from_utf8(chosen->root_path)
    );
    // Held until it is gone: a card written meanwhile finds no project, instead of being lost.
    const auto operation = git.lock_operation(path_from_utf8(own->root_path));
    // Nothing in its folder can be read any more, so it can't sync either, wherever it did.
    const bool gone = key_is_gone(*own);
    if (!gone && holder::project::is_unread(path_from_utf8(own->root_path)))
      throw holder::model::ConflictError("this device's Home can't be read yet");
    const bool nothing_in_it = !gone && unused(db, *own);
    const auto arriving = git.lock_operation(path_from_utf8(chosen->root_path));
    prepare_home_author(*chosen, gone ? nullptr : &*own);
    try {
      if (!nothing_in_it) {
        const auto taken_in = gone ? std::nullopt : commit_taken_in(*own, *chosen);
        if (!gone && !taken_in && own->git_remote_url && !own->git_remote_url->empty()) {
          // Without this note, its other devices would keep it for good.
          if (!get_home_record(*own, kMovedRecords, chosen->project_id))
            throw holder::model::ConflictError(
                "this device's Home has to tell its other devices first, so try again"
            );
          try {
            check_is_sent(*own);
          } catch (const NotSentYet&) {
            if (!send) throw;
            send();
            check_is_sent(*own);
          }
        }
        // Its cards are in both until the end. This says to go on, if Holder is stopped before
        // that.
        holder::core::RealFs().write_file(note, own->project_id);
        if (taken_in) {
          can_undo = false; // It changes cards that are there.
          (void)copy_changes_into(git, *own, *chosen, *taken_in, now);
        } else {
          // That can take the chosen one back to an earlier commit.
          if (!gone && !holder::project::restored_backups(*own).empty()) can_undo = false;
          added = gone ? save_readable_into(db, git, *own, *chosen, now)
                       : copy_home_into(git, *own, *chosen, untouched_welcomes(db, *own), now);
        }
      }
      make_home(git, *chosen);
      // One that can't be read has nothing to hand over. The projects here are listed again.
      if (!gone) carry_over_project_list(db, git, *own, *chosen, now);
      if (before_removal) before_removal(*own);
      // Its folder may stay, with the same cards. A phone that loses its database looks for
      // projects by their folders, and would read them twice.
      holder::project::mark_deleted_here(path_from_utf8(own->root_path));
      holder::platform::Tx transaction(db);
      forget_search(db, own->project_id);
      repo.remove(own->project_id);
      holder::project::ProjectSyncRepo(db).remove(own->project_id);
      if (!nothing_in_it) holder::store::Rebuilder(db, fts).rebuild_project_in_transaction(*chosen);
      transaction.commit();
    } catch (...) {
      // Two Homes would leave the next start to choose.
      std::error_code ignored;
      if (!already) fs::remove(path_from_utf8(chosen->root_path) / kThisDevicesHomePath, ignored);
      holder::project::clear_deleted_here(path_from_utf8(own->root_path));
      // An earlier attempt left copies that can't be told from the Home's own cards, and it doesn't
      // sync while they are in both. So the note stays, and the next start tries again.
      if (!can_undo) throw;
      try {
        remove_copies(git, *chosen, added);
        fs::remove(note, ignored);
      } catch (const std::exception& error) {
        spdlog::warn("Can't undo merging Home yet: {}", error.what());
      }
      throw;
    }
    std::error_code error;
    if (nothing_in_it) {
      fs::remove_all(path_from_utf8(own->root_path), error);
      if (error) spdlog::warn("Can't delete the Home that was replaced: {}", error.message());
    } else {
      // The folder stays, with its history, but it is nobody's Home any more.
      fs::remove(path_from_utf8(own->root_path) / kThisDevicesHomePath, error);
    }
    return nothing_in_it;
  }();
  if (!untouched) finish(own->project_id);
  joined();
}

bool home_stays(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto home = std::ranges::find_if(projects, is_home);
  return home != projects.end() && home->git_remote_url && !home->git_remote_url->empty() &&
         !key_is_gone(*home);
}

bool has_own_content(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  return std::ranges::any_of(projects, [&](const Project& project) {
    if (is_home(project)) return !unused(db, project);
    // One that only came with a code isn't the person's yet.
    return !fs::exists(path_from_utf8(project.root_path) / kJoinedHomePath);
  });
}

bool key_came_along(const Project& project) {
  std::ifstream note(path_from_utf8(project.root_path) / kJoinedHomePath, std::ios::binary);
  std::string what;
  std::getline(note, what);
  return what == kKeyCameAlong;
}

bool key_is_unproven(const Project& project) {
  return key_came_along(project) &&
         fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath);
}

std::optional<std::string> home_to_finish(holder::platform::Db& db) {
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto is_here = [](const Project& project) {
    return !fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath);
  };
  for (const auto& project : projects)
    if (being_taken_in(project) && is_here(project)) return project.project_id;
  for (const auto& project : projects)
    if (fs::exists(path_from_utf8(project.root_path) / kJoinedHomePath) && is_here(project))
      return project.project_id;
  return std::nullopt;
}

void take_in_later(const Project& home, const std::string& from) {
  if (!is_taking_in(home))
    holder::core::RealFs().write_file(path_from_utf8(home.root_path) / kTakingInPath, from);
}

bool is_taking_in(const Project& home) { return being_taken_in(home).has_value(); }

} // namespace holder::home
