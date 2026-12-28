#include "home/UseHome.h"

#include "api/Contract.h"
#include "card/CardStore.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "model/ConflictError.h"
#include "platform/Tx.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"

#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;

std::string_view trimmed(std::string_view text) {
  const auto start = text.find_first_not_of(" \t\r\n");
  if (start == std::string_view::npos) return {};
  return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

bool has_rows(holder::platform::Db& db, const std::string& table, const std::string& project_id) {
  const auto sql = "SELECT 1 FROM " + table + " WHERE project_id = ? LIMIT 1;";
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(db.handle(), sql.c_str(), -1, &statement, nullptr) != SQLITE_OK)
    throw std::runtime_error("can't look in " + table + ": " + sqlite3_errmsg(db.handle()));
  sqlite3_bind_text(statement, 1, project_id.c_str(), -1, SQLITE_TRANSIENT);
  const int result = sqlite3_step(statement);
  sqlite3_finalize(statement);
  if (result != SQLITE_ROW && result != SQLITE_DONE)
    throw std::runtime_error("can't look in " + table + ": " + sqlite3_errmsg(db.handle()));
  return result == SQLITE_ROW;
}

// Whether a Home holds only what Holder put there. Goes by its files, so that anything this doesn't
// know about counts as the person's own.
bool unused(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const Project& home
) {
  if (home.git_remote_url && !home.git_remote_url->empty()) return false;
  const fs::path root = home.root_path;
  std::size_t card_files = 0;
  for (auto entry = fs::recursive_directory_iterator(root);
       entry != fs::recursive_directory_iterator();
       ++entry) {
    const auto path = entry->path().lexically_relative(root).generic_string();
    if (path == ".git") {
      entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_symlink()) return false;
    if (entry->is_directory()) continue;
    if (path.starts_with("cards/") || path.starts_with("trash/cards/")) {
      ++card_files;
    } else if (path != ".holder/README.md" && path != holder::project::kProjectBootstrapPath &&
               path != holder::project::kProjectManifestPath && path != kHomeMarkPath &&
               !path.starts_with(std::string(kHomeDir) + "/" + kProjectRecords + "/")) {
      return false;
    }
  }
  // What can be added to the welcome card without changing its text.
  for (const auto* table : {"card_links", "milestones", "card_tags", "ai_threads"})
    if (has_rows(db, table, home.project_id)) return false;
  holder::card::CardStore cards(db, fts, nullptr, &git);
  const auto all = holder::card::CardRepo(db).list_all(home.project_id);
  // The welcome card can be in the Trash: putting it away isn't using Home.
  return card_files == all.size() && std::ranges::all_of(all, [&](const auto& card) {
           const auto content = cards.get_content(card);
           return content && trimmed(*content) == trimmed(holder::contract::WELCOME_CARD);
         });
}

} // namespace

void use_home(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const std::function<void(const Project&)>& before_removal,
    long long now
) {
  const auto list_lock = hold_project_list();
  holder::project::ProjectRepo repo(db);
  const auto projects = repo.list();
  const auto chosen = std::ranges::find(projects, project_id, &Project::project_id);
  if (chosen == projects.end()) throw std::invalid_argument("that project isn't here");
  if (is_home(*chosen)) return;
  if (fs::exists(fs::path(chosen->root_path) / holder::project::kPendingRecoveryPath))
    throw holder::model::ConflictError("your Home hasn't been fetched yet");
  if (!is_marked_home(*chosen)) throw std::invalid_argument("that project isn't a Home");

  const auto own = std::ranges::find_if(projects, is_home);
  if (own == projects.end()) {
    make_home(git, *chosen);
    return;
  }
  // Held until it is gone: a card written meanwhile finds no project, instead of being lost.
  const auto operation = git.lock_operation(own->root_path);
  if (!unused(db, fts, git, *own))
    throw holder::model::ConflictError("this device's Home has been used, so it can't be replaced");
  make_home(git, *chosen);
  try {
    carry_over_project_list(db, git, *own, *chosen, now);
    if (before_removal) before_removal(*own);
    holder::platform::Tx transaction(db);
    repo.remove(own->project_id);
    holder::project::ProjectSyncRepo(db).remove(own->project_id);
    transaction.commit();
  } catch (...) {
    // Two Homes would leave the next start to choose.
    std::error_code ignored;
    fs::remove(fs::path(chosen->root_path) / kThisDevicesHomePath, ignored);
    throw;
  }
  std::error_code error;
  fs::remove_all(own->root_path, error);
  if (error) spdlog::warn("Can't delete the Home that was replaced: {}", error.message());
}

} // namespace holder::home
