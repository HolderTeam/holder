#include "home/MergeHome.h"

#include "ai/AiMessageFile.h"
#include "ai/AiMessageFrontMatter.h"
#include "ai/AiMessagePaths.h"
#include "ai/AiMessageRepo.h"
#include "ai/AiThreadManifest.h"
#include "ai/AiThreadRepo.h"
#include "card/CardFrontMatter.h"
#include "card/CardPaths.h"
#include "card/CardRepo.h"
#include "card/LinkRepo.h"
#include "card/MilestoneRepo.h"
#include "card/TagExtractor.h"
#include "card/TagRepo.h"
#include "git/GitRepo.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/ProjectList.h"
#include "home/RestoredCards.h"
#include "identity/IdentityManifest.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/DefaultProject.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "project/RestoredBackups.h"
#include "resource/ExtractionStore.h"
#include "resource/LocationRepo.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceRepo.h"
#include "resource/TranslationStore.h"

#include <openssl/sha.h>
#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;
using holder::model::ResourceBundle;
using Files = std::map<std::string, std::string>; // Text by path.

// In a Home that is getting the changes of one it took in before. It never leaves the device.
constexpr const char* kCopyingPath = ".git/holder-copying-into-home.json";

bool below(std::string_view path, std::string_view folder) { return path.starts_with(folder); }

// Made for every project, or handled with the list of projects.
bool belongs_to_the_project(const std::string& path) {
  return path == ".holder/README.md" || path == holder::project::kProjectBootstrapPath ||
         path == holder::project::kProjectManifestPath || path == kHomeMarkPath ||
         std::ranges::any_of(
             // The other devices of one Home don't have the other's key, so theirs stay behind.
             std::array{
                 kProjectRecords,
                 kKeyRecords,
                 kMovedRecords,
                 kTakenInRecords,
                 kDeviceRecords
             },
             [&](const char* kind) {
               return below(path, std::string(kHomeDir) + "/" + kind + "/");
             }
         );
}

// What the daemon works out for itself, and does again when it's needed. No other device relies on
// it either (sync/ProjectFileMerge.cpp).
bool is_working_note(const std::string& path) {
  return below(path, "ai_thread_state/") || below(path, "ai_nudge_dismissals/");
}

bool can_be_moved(const std::string& path) {
  for (const auto* folder :
       {"cards/",
        "trash/cards/",
        "resources/",
        "locations/",
        "ai_messages/",
        "trash/ai_messages/",
        "ai_threads/",
        "identities/",
        "claims/"})
    if (below(path, folder)) return true;
  return false;
}

bool is_message(const std::string& path) {
  return below(path, "ai_messages/") || below(path, "trash/ai_messages/");
}

std::string opened(const Project& project, const std::string& path, const std::string& raw) {
  if (project.privacy_mode != "encrypted_git") return raw;
  // An older version of Holder saved messages unencrypted.
  if (is_message(path)) return holder::ai::decode_ai_message_file(project, raw);
  return holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, raw);
}

std::string locked(const Project& project, const std::string& text) {
  if (project.privacy_mode != "encrypted_git") return text;
  return holder::privacy::encrypt_project_blob(project.project_id, *project.project_key_id, text);
}

Files files_of(const Project& home) {
  const fs::path root = path_from_utf8(home.root_path);
  Files out;
  for (auto entry = fs::recursive_directory_iterator(root);
       entry != fs::recursive_directory_iterator();
       ++entry) {
    const auto path = path_to_generic_utf8(entry->path().lexically_relative(root));
    if (path == ".git") {
      entry.disable_recursion_pending();
      continue;
    }
    if (!entry->is_symlink() &&
        (entry->is_directory() || belongs_to_the_project(path) || is_working_note(path) ||
         holder::privacy::never_committed(path_to_utf8(entry->path().filename()))))
      continue;
    if (entry->is_symlink() || !can_be_moved(path))
      throw holder::model::ConflictError(
          "there is a file here that Holder doesn't know, so it can't be moved: " + path
      );
    out.emplace(path, opened(home, path, holder::core::RealFs().read_file(entry->path())));
  }
  return out;
}

// None when the repository doesn't have that commit.
std::optional<Files> files_at(const Project& home, const std::string& commit) {
  Files out;
  if (!holder::git::GitRepo::visit_files_at(
          path_from_utf8(home.root_path),
          commit,
          [&](const std::string& path, std::string_view bytes) {
            if (can_be_moved(path)) out.emplace(path, opened(home, path, std::string(bytes)));
          }
      ))
    return std::nullopt;
  return out;
}

void replace_all(std::string& text, const std::string& from, const std::string& to) {
  for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
    text.replace(at, from.size(), to);
}

// A link to a card in either Home is a link within the one that is left.
template <class Links> void make_links_local(Links& links, const Project& from, const Project& to) {
  for (auto& link : links)
    if (link.target_project_id == from.project_id || link.target_project_id == to.project_id)
      link.target_project_id.reset();
}

std::string moved_card(
    const std::string& path,
    const std::string& text,
    const Project& from,
    const Project& to
) {
  holder::model::Card card;
  card.card_id = path_to_utf8(path_from_utf8(path).stem());
  card.project_id = from.project_id;
  auto file = holder::core::parse_card_for_change(text, card);
  // Markdown added with Git has nothing to say which project it is in.
  if (!file.has_front_matter) return text;
  file.card.project_id = to.project_id;
  make_links_local(file.links, from, to);
  return holder::core::render_card_file(file);
}

std::string moved_message(const std::string& text, const Project& from, const Project& to) {
  auto file = holder::core::parse_ai_message_file(text);
  if (!file.has_front_matter) return text;
  make_links_local(file.links, from, to);
  return holder::core::render_ai_message_front_matter(file.message, to.project_id, file.links) +
         file.body;
}

std::string moved_thread(const std::string& text, const Project& to) {
  auto body = nlohmann::json::parse(text);
  body["project_id"] = to.project_id;
  return body.dump(2) + '\n';
}

std::string moved_person(const std::string& path, const std::string& text, const Project& to) {
  if (below(path, "claims/")) {
    auto claim = holder::identity::parse_claim(text);
    claim.project_id = to.project_id;
    return holder::identity::render_claim(claim);
  }
  auto person = holder::identity::parse_identity(text);
  person.project_id = to.project_id;
  return holder::identity::render_identity(person);
}

using Renames = std::map<std::string, std::string>; // New IDs by the old ones.

// The ID that a card or anything else gets in [home] when it can't keep its own. Always the same
// one, so that a merge that was stopped can go on.
std::string id_in(const Project& home, const std::string& id) {
  const auto key = nlohmann::json::array({"home copy", home.project_id, id}).dump();
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(key.data()), key.size(), digest);
  digest[6] = (digest[6] & 0x0f) | 0x40;
  digest[8] = (digest[8] & 0x3f) | 0x80;
  constexpr std::string_view hex = "0123456789abcdef";
  std::string out;
  for (std::size_t at = 0; at < 16; ++at) {
    if (at == 4 || at == 6 || at == 8 || at == 10) out.push_back('-');
    out.push_back(hex[digest[at] >> 4]);
    out.push_back(hex[digest[at] & 0xf]);
  }
  return out;
}

// [text] with each whole ID that has a new one replaced.
std::string renamed(const std::string& text, const Renames& renames) {
  constexpr std::string_view in_ids = "0123456789abcdef-";
  std::string out;
  std::size_t at = 0;
  while (at < text.size()) {
    const auto start = text.find_first_of(in_ids, at);
    if (start == std::string::npos) break;
    const auto end = std::min(text.find_first_not_of(in_ids, start), text.size());
    out.append(text, at, start - at);
    const auto word = text.substr(start, end - start);
    const auto found = renames.find(word);
    out += found == renames.end() ? word : found->second;
    at = end;
  }
  return out.append(text, at);
}

// What each ID made from [from]'s own becomes, for the resources in [bundles]. [assets] has those
// that get new IDs themselves.
std::vector<std::pair<std::string, std::string>> new_ids(
    const std::vector<ResourceBundle>& bundles,
    const Project& from,
    const Project& to,
    const Renames& assets = {}
) {
  std::vector<std::pair<std::string, std::string>> out;
  std::map<std::string, std::string> changed;
  const auto add = [&](const std::string& before, const std::string& after) {
    if (changed.emplace(before, after).second) out.emplace_back(before, after);
  };
  const auto now_called = [&](const std::string& id) {
    const auto found = changed.find(id);
    return found == changed.end() ? id : found->second;
  };
  for (const auto& bundle : bundles)
    for (const auto& asset : bundle.assets) {
      const auto here = holder::resource::extraction_ids_after_move(
          asset.asset_id,
          from.project_id,
          to.project_id
      );
      const auto found = assets.find(asset.asset_id);
      const auto there = holder::resource::extraction_ids_after_move(
          found == assets.end() ? asset.asset_id : found->second,
          from.project_id,
          to.project_id
      );
      for (std::size_t at = 0; at < here.size(); ++at)
        add(here[at].first, there[at].second);
    }
  // A note that an automatic translation was deleted doesn't say for which language.
  std::set<std::string> languages{"en"};
  for (const auto& bundle : bundles)
    if (const auto target = holder::resource::translation_language(bundle.resource))
      languages.insert(*target);
  for (const auto& bundle : bundles)
    if (bundle.resource.type == "extraction")
      for (const auto& language : languages)
        for (const auto& [before, after] : holder::resource::translation_ids_after_move(
                 from.project_id,
                 bundle.resource.resource_id,
                 to.project_id,
                 now_called(bundle.resource.resource_id),
                 language
             ))
          add(before, after);
  for (const auto& bundle : bundles)
    if (const auto deleted = holder::resource::suppressed_extraction_id(bundle.resource))
      add(bundle.resource.resource_id,
          holder::resource::extraction_deletion_id(to.project_id, now_called(*deleted)));
  return out;
}

struct Writer {
  holder::git::GitOps& git;
  const Project& to;
  bool replaces; // Whether a file that is there already is brought up to date.
  std::string message;
  std::vector<std::string> written; // Since the last commit.
  std::vector<std::string> added;
  std::vector<std::filesystem::path> gone;
  std::unique_ptr<holder::git::GitRepo> repo_ = nullptr; // Opened when it's needed.

  void put(const std::string& path, const std::string& text) {
    holder::core::require_no_link_below(path_from_utf8(to.root_path), path_from_utf8(path));
    const fs::path file = path_from_utf8(to.root_path) / path_from_utf8(path);
    const bool there = fs::exists(file);
    if (there && !replaces && repo().path_is_clean(path_from_utf8(path))) return;
    // Encrypting it again would change every file, though nothing in them had.
    const bool same = there && opened(to, path, holder::core::RealFs().read_file(file)) == text;
    // Stopped after writing it, Holder may not have saved it in Git.
    if (same && repo().path_is_clean(path_from_utf8(path))) return;
    if (!same) git.write_file(path_from_utf8(path), locked(to, text));
    written.push_back(path);
    if (!there) added.push_back(path);
  }

  void remove(const std::string& path) {
    const bool there = fs::exists(path_from_utf8(to.root_path) / path_from_utf8(path));
    const auto head = repo().head_oid();
    if (!there && (!head || !repo().blob_oid_at(*head, path_from_utf8(path)))) return;
    holder::core::require_no_link_below(path_from_utf8(to.root_path), path_from_utf8(path));
    fs::remove(path_from_utf8(to.root_path) / path_from_utf8(path));
    gone.push_back(path_from_utf8(path));
  }

  holder::git::GitRepo& repo() {
    if (!repo_) {
      repo_ = std::make_unique<holder::git::GitRepo>();
      repo_->open_existing(path_from_utf8(to.root_path));
    }
    return *repo_;
  }

  void commit() {
    if (written.empty() && gone.empty()) return;
    if (!gone.empty()) git.remove_paths(gone);
    git.stage_paths({written.begin(), written.end()});
    if (to.privacy_mode == "encrypted_git")
      holder::privacy::assert_encryption_index_paths_safe(to.root_path, written);
    git.commit(message);
    written.clear();
    gone.clear();
  }
};

bool is_on_server(holder::git::GitRepo& repo, const std::string& commit) {
  try {
    return repo.fetched_remote_oid_hex("origin") == commit;
  } catch (const std::runtime_error&) {
    return false; // Nothing was ever fetched.
  }
}

// The path of a card or message on the other side of the Trash.
std::string other_side(const std::string& path) {
  constexpr std::string_view trash = "trash/";
  return below(path, trash) ? path.substr(trash.size()) : std::string(trash) + path;
}

// The values in the only column of [sql], which asks about one ID.
std::vector<std::string> texts(holder::platform::Db& db, const char* sql, const std::string& id) {
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(db.handle(), sql, -1, &statement, nullptr) != SQLITE_OK)
    throw std::runtime_error(sqlite3_errmsg(db.handle()));
  sqlite3_bind_text(statement, 1, id.c_str(), -1, SQLITE_TRANSIENT);
  std::vector<std::string> out;
  int result = sqlite3_step(statement);
  for (; result == SQLITE_ROW; result = sqlite3_step(statement)) {
    const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(statement, 0));
    out.emplace_back(
        text ? text : "",
        static_cast<std::size_t>(sqlite3_column_bytes(statement, 0))
    );
  }
  sqlite3_finalize(statement);
  if (result != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db.handle()));
  return out;
}

// What the files of a Home say, as far as the database has it, for one whose key is gone.
Files files_in_database(holder::platform::Db& db, const Project& home) {
  const auto& id = home.project_id;
  Files out;
  const auto threads = holder::ai::AiThreadRepo(db).list(id);
  const auto cards = holder::card::CardRepo(db).list_all(id);
  const holder::card::LinkRepo links(db);
  std::set<std::string> kept;
  std::size_t lost = 0;
  std::size_t without_text = 0;
  for (const auto& card : cards) {
    // Search has the only readable copy of a card's text, and doesn't have what is in the Trash.
    // An AI card's prompt is above its text there.
    const auto text = texts(
        db,
        "SELECT body FROM cards_fts WHERE card_id = ?1 AND rowid = "
        "(SELECT search_row FROM card_text_revisions WHERE card_id = ?1);",
        card.card_id
    );
    if (card.deleted_at || text.empty()) {
      ++lost;
      continue;
    }
    holder::core::ParsedCardFile file;
    file.card = card;
    file.body = text.front();
    // Empty, or search was rebuilt while it couldn't be read.
    if (file.body.empty()) ++without_text;
    file.links = links.list_outgoing(id, card.card_id);
    file.milestones = holder::card::MilestoneRepo(db).list_for_card(id, card.card_id);
    // Those written in the text are found there again.
    const auto written = holder::core::extract_tags(file.body);
    for (auto& tag : holder::card::TagRepo(db).list_tags_for_card(id, card.card_id))
      if (std::ranges::find(written, tag) == written.end()) file.tags.push_back(std::move(tag));
    // A welcome card as Holder made it: the Home that takes over has its own.
    if (card.title == holder::project::welcome_card_title() &&
        file.body == holder::contract::WELCOME_CARD && file.links.empty() &&
        file.milestones.empty() && file.tags.empty() &&
        std::ranges::find(threads, card.card_id, &holder::model::AiThread::card_id) ==
            threads.end() &&
        std::ranges::none_of(cards, [&](const auto& other) {
          return other.parent_card_id == card.card_id;
        }))
      continue;
    kept.insert(card.card_id);
    out.emplace(card.rel_path, holder::core::render_card_file(file));
  }
  if (lost > 0 || without_text > 0)
    spdlog::warn(
        "Home's key is gone: {} of its cards stay behind, and {} move without any text",
        lost,
        without_text
    );

  const auto keep_message = [&](const holder::model::AiMessage& message) {
    out.emplace(
        message.deleted_at ? holder::core::ai_message_trash_rel_path(message.message_id)
                           : holder::core::ai_message_rel_path(message.message_id),
        holder::core::render_ai_message_front_matter(
            message,
            id,
            links.list_outgoing(id, message.message_id)
        ) + message.content
    );
  };
  const holder::ai::AiMessageRepo messages(db, nullptr);
  auto unlocked = home;
  unlocked.privacy_mode = "plain";
  for (auto thread : threads) {
    if (thread.card_id && !kept.contains(*thread.card_id)) thread.card_id.reset();
    out.emplace(
        holder::ai::ai_thread_manifest_rel_path(thread.thread_id),
        holder::ai::render_ai_thread_manifest(unlocked, thread)
    );
    // Those in the Trash too.
    std::ranges::for_each(messages.list_by_thread(thread.thread_id), keep_message);
  }

  for (const auto& record :
       texts(db, "SELECT record_json FROM identities WHERE project_id = ?;", id)) {
    const auto person = holder::identity::parse_identity(record);
    out.emplace(holder::identity::identity_rel_path(person.identity_id), record);
  }
  for (const auto& record : texts(db, "SELECT record_json FROM claims WHERE project_id = ?;", id)) {
    const auto claim = holder::identity::parse_claim(record);
    out.emplace(holder::identity::claim_rel_path(claim.claim_id), record);
  }

  for (const auto& location : holder::resource::LocationRepo(db).list(id))
    out.emplace(
        holder::resource::location_rel_path(location.location_id),
        holder::resource::render_location_manifest(location)
    );
  const holder::resource::ResourceRepo resources(db);
  for (const auto& resource : resources.list(id))
    if (const auto bundle = resources.get_bundle(resource.resource_id))
      out.emplace(
          holder::resource::resource_rel_path(resource.resource_id),
          holder::resource::render_resource_manifest(*bundle)
      );
  return out;
}

// Gives everything in a Home that is still used elsewhere new IDs, as it will be in [to]. The same
// ID in two Homes would keep any device from having both.
Files with_new_ids(const Files& files, const Project& from, const Project& to) {
  Renames renames;
  std::vector<ResourceBundle> bundles;
  const auto rename = [&](const std::string& id) {
    renames.emplace(id, id_in(to, id));
  };
  for (const auto& [path, text] : files) {
    // People are told apart by project.
    if (below(path, "identities/") || below(path, "claims/")) continue;
    rename(path_to_utf8(path_from_utf8(path).stem()));
    if (below(path, "cards/")) {
      for (const auto& milestone : holder::core::parse_card_file(text).milestones)
        rename(milestone.milestone_id);
    } else if (below(path, "resources/")) {
      bundles.push_back(holder::resource::parse_resource_manifest(text));
      for (const auto& asset : bundles.back().assets) {
        rename(asset.asset_id);
        for (const auto& placement : asset.placements)
          rename(placement.placement_id);
      }
    }
  }
  for (const auto& [before, after] : new_ids(bundles, from, from, renames))
    if (renames.contains(before)) renames[before] = after;

  Files out;
  for (const auto& [path, text] : files) {
    auto moved = renamed(text, renames);
    if (below(path, "resources/")) {
      // Where the file is hasn't changed.
      const auto before = holder::resource::parse_resource_manifest(text);
      auto after = holder::resource::parse_resource_manifest(moved);
      for (std::size_t at = 0; at < before.assets.size(); ++at)
        for (std::size_t place = 0; place < before.assets[at].placements.size(); ++place)
          after.assets[at].placements[place].object_key =
              before.assets[at].placements[place].object_key;
      moved = holder::resource::render_resource_manifest(after);
    }
    const fs::path file = path_from_utf8(path);
    const auto found = renames.find(path_to_utf8(file.stem()));
    if (found == renames.end()) {
      out.emplace(path, std::move(moved));
      continue;
    }
    const auto& id = found->second;
    out.emplace(
        path_to_generic_utf8(
            file.parent_path().parent_path().parent_path() / id.substr(0, 2) / id.substr(2, 2) /
            path_from_utf8(id + path_to_utf8(file.extension()))
        ),
        std::move(moved)
    );
  }
  return out;
}

// Whether other devices may still have this Home.
bool may_be_elsewhere(holder::platform::Db& db, const Project& home) {
  if (home.git_remote_url && !home.git_remote_url->empty()) return true;
  if (holder::git::GitRepo::saved_remote_url(path_from_utf8(home.root_path), "origin")) return true;
  const auto sync = holder::project::ProjectSyncRepo(db).get(home.project_id);
  return sync && (sync->last_pull_at || sync->last_push_at);
}

std::vector<ResourceBundle> bundles_in(const Files& files) {
  std::vector<ResourceBundle> out;
  for (const auto& [path, text] : files)
    if (below(path, "resources/")) out.push_back(holder::resource::parse_resource_manifest(text));
  return out;
}

using NewIds = std::vector<std::pair<std::string, std::string>>;

// What changed in a Home since it was taken in.
struct Changes {
  std::set<std::string> changed;
  std::set<std::string> gone;
  NewIds ids;
};

std::string path_in_other(std::string path, const NewIds& ids) {
  for (const auto& [before, after] : ids)
    replace_all(path, before, after);
  return path;
}

// [has_key] is false for files from the database: a file that is in [to] already may say more.
std::vector<std::string> copy_files_into(
    holder::git::GitOps& git,
    const Project& from,
    const Project& to,
    Files files,
    bool has_key,
    long long now,
    const Changes* only = nullptr,
    const NewIds* known_ids = nullptr
) {
  auto bundles = bundles_in(files);
  const auto ids = only ? only->ids : known_ids ? *known_ids : new_ids(bundles, from, to);
  if (only)
    std::erase_if(bundles, [&](const auto& bundle) {
      return !only->changed.contains(holder::resource::resource_rel_path(bundle.resource.resource_id
      ));
    });

  // Read before anything is written, so that a file that can't be moved stops all of them.
  Files copies;
  std::vector<ResourceBundle> translations;
  for (auto& [path, text] : files) {
    if (below(path, "resources/") || (only && !only->changed.contains(path))) continue;
    std::string moved;
    if (below(path, "cards/") || below(path, "trash/cards/")) {
      moved = moved_card(path, text, from, to);
    } else if (is_message(path)) {
      moved = moved_message(text, from, to);
    } else if (below(path, "ai_threads/")) {
      moved = moved_thread(text, to);
    } else if (below(path, "identities/") || below(path, "claims/")) {
      moved = moved_person(path, text, to);
    } else {
      auto location = holder::resource::parse_location_manifest(text);
      location.project_id = to.project_id;
      moved = holder::resource::render_location_manifest(location);
    }
    for (const auto& [before, after] : ids)
      replace_all(moved, before, after);
    copies.emplace(path, std::move(moved));
  }
  bool needs_key = false;
  holder::git::GitRepo old;
  old.open_existing(path_from_utf8(from.root_path));
  const auto old_head = old.head_oid();
  const auto current = [&](const std::string& revision, const std::string& extraction) {
    const auto path = holder::resource::resource_rel_path(extraction);
    try {
      // Not there under this ID if it was given a new one: then nobody can tell.
      const auto now_there = old_head ? old.blob_oid_at(*old_head, path) : std::nullopt;
      return now_there && old.blob_oid_at(revision, path) == now_there;
    } catch (const std::runtime_error&) {
      return false; // Already out of date: its source has gone from the history.
    }
  };
  for (auto& bundle : bundles) {
    needs_key = needs_key || std::ranges::any_of(bundle.assets, [](const auto& asset) {
                  return std::ranges::any_of(asset.placements, [](const auto& placement) {
                    return placement.encoding != "plain";
                  });
                });
    bundle.resource.project_id = to.project_id;
    const auto source = holder::resource::translation_source(bundle.resource);
    const bool up_to_date = source && current(source->revision_oid, source->resource_id);
    auto text = holder::resource::render_resource_manifest(bundle);
    for (const auto& [before, after] : ids)
      replace_all(text, before, after);
    if (up_to_date) {
      translations.push_back(holder::resource::parse_resource_manifest(text));
    } else {
      copies.emplace(
          holder::resource::resource_rel_path(
              holder::resource::parse_resource_manifest_metadata(text).resource_id
          ),
          std::move(text)
      );
    }
  }

  git.open_for_writing(path_from_utf8(to.root_path));
  const bool same_project = from.project_id == to.project_id;
  Writer
      writer{git, to, has_key, same_project ? "Add cards from a backup" : "Merge Home", {}, {}, {}};
  try {
    for (const auto& [path, text] : copies) {
      if (!has_key && fs::exists(path_from_utf8(to.root_path) / path_from_utf8(other_side(path))))
        continue;
      writer.put(path, text);
      // Put in the Trash, or taken out of it, since this was last tried.
      if (const auto other = other_side(path); !copies.contains(other)) writer.remove(other);
    }
    if (only)
      for (const auto& path : only->gone) {
        const auto there = path_in_other(path, ids);
        if (!copies.contains(there)) writer.remove(there);
      }
    // What is there already stays as it is.
    const auto put_record = [&](const char* kind, const std::string& id, nlohmann::json record) {
      if (only) {
        if (auto there = get_home_record(to, kind, id)) record = std::move(*there);
      }
      writer.put(std::string(kHomeDir) + "/" + kind + "/" + id + ".json", record.dump());
    };
    if (needs_key) {
      nlohmann::json record{
          {"version", 1},
          {"project_id", from.project_id},
          {"project_key_id", *from.project_key_id},
          {"updated_at", now}
      };
      // Without it, this still says which key opens those files, should it turn up.
      if (has_key)
        record["key"] = holder::privacy::export_project_key(from.project_id, *from.project_key_id);
      // One project can have been restored on several devices, each with its own key.
      put_record(
          kKeyRecords,
          same_project ? *from.project_key_id : from.project_id,
          std::move(record)
      );
    }
    // This Home may have taken in others before.
    if (from.privacy_mode == "encrypted_git")
      for (auto& record : list_home_records(from, kKeyRecords).records)
        put_record(kKeyRecords, record.id, std::move(record.body));
    writer.commit();
    // A translation names the version of the text it was made from. That is now the one just saved.
    if (!translations.empty()) {
      holder::git::GitRepo here;
      here.open_existing(path_from_utf8(to.root_path));
      const auto head = here.head_oid();
      for (auto& translation : translations) {
        if (head) holder::resource::set_translation_revision(translation.resource, *head);
        writer.put(
            holder::resource::resource_rel_path(translation.resource.resource_id),
            holder::resource::render_resource_manifest(translation)
        );
      }
      writer.commit();
    }
    // Last, so that it's only there once everything else is. Other devices start from it.
    if (has_key && !only && from.git_remote_url && !from.git_remote_url->empty() && old_head) {
      put_record(
          kTakenInRecords,
          from.project_id,
          {{"version", 1},
           {"project_id", from.project_id},
           {"commit", *old_head},
           {"updated_at", now}}
      );
      writer.commit();
    }
  } catch (...) {
    try {
      remove_copies(git, to, writer.added);
    } catch (const std::exception& error) {
      spdlog::warn("Can't take out what was copied into Home: {}", error.what());
    }
    throw;
  }
  return writer.added;
}

// What was noted when copying began, if it was stopped.
std::optional<nlohmann::json> copying_note(const Project& to) {
  const auto note = path_from_utf8(to.root_path) / kCopyingPath;
  if (!fs::exists(note)) return std::nullopt;
  return nlohmann::json::parse(holder::core::RealFs().read_file(note));
}

// Takes [to] back to [then], if what is to be copied [clashes] with something that changed since.
// It is left as if this device had been away since then, and the next pull settles that.
void start_from(
    holder::git::GitRepo& there,
    const Project& to,
    const std::string& then,
    const std::function<bool()>& clashes
) {
  const auto head = there.head_oid();
  if (!head) throw std::runtime_error("the Home that is kept has no history");
  auto copying = copying_note(to);
  if (!copying) {
    const bool go_back = then != *head && clashes();
    if (go_back && !is_on_server(there, *head))
      throw holder::model::ConflictError(
          "the Home that is kept has to sync before this device's can become part of it"
      );
    if (const auto unsaved = there.uncommitted_files(); go_back && !unsaved.empty())
      throw holder::model::ConflictError(
          "the Home that is kept has a file that Holder didn't save, so move it somewhere else: " +
          unsaved.front()
      );
    // [head] is where it has to go back from, or empty if it needn't.
    copying = nlohmann::json{{"then", then}, {"head", go_back ? *head : ""}};
    holder::core::RealFs().write_file(path_from_utf8(to.root_path) / kCopyingPath, copying->dump());
  }
  if (copying->at("head") == *head) there.go_to_commit(copying->at("then").get<std::string>());
}

// The versions that files had, readable and as they are in [to], newest first.
using Versions = std::map<std::string, std::vector<std::string>>;

std::string as_in(
    const std::string& path,
    const std::string& text,
    const Project& from,
    const Project& to
) {
  if (below(path, "cards/") || below(path, "trash/cards/")) return moved_card(path, text, from, to);
  auto body = nlohmann::json::parse(text);
  if (body.contains("project_id")) body["project_id"] = to.project_id;
  return body.dump();
}

Versions versions_of(
    const Project& home,
    const std::set<std::string>& paths,
    const Project& to,
    const std::string& remote
) {
  Versions out;
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(home.root_path));
  repo.visit_versions(paths, remote, [&](const std::string& path, std::string_view bytes) {
    try {
      out[path].push_back(as_in(path, opened(home, path, std::string(bytes)), home, to));
    } catch (const std::exception& error) {
      spdlog::warn("Can't read an old version of {}: {}", path, error.what());
    }
  });
  return out;
}

bool is_card(const std::string& path) {
  return below(path, "cards/") || below(path, "trash/cards/");
}

holder::core::ParsedCardFile card_in_file(
    const std::string& path,
    const std::string& text,
    const Project& home
) {
  holder::model::Card card;
  card.card_id = path_to_utf8(path_from_utf8(path).stem());
  card.project_id = home.project_id;
  return holder::core::parse_card_for_change(text, card);
}

// What a restored file says, in an older version of the same file.
std::string over(
    const std::string& path,
    const std::string& now,
    const std::string& then,
    const Project& to,
    const IsThere& is_there
) {
  if (is_card(path)) {
    const auto before = card_in_file(path, then, to);
    const auto restored = card_in_file(path, now, to);
    return says_the_same(restored, before, is_there)
               ? then
               : holder::core::render_card_file(laid_over(restored, before, is_there));
  }
  // A newer Holder may have put more in it.
  const auto before = nlohmann::json::parse(then);
  auto out = before;
  for (const auto& [key, value] : nlohmann::json::parse(now).items())
    out[key] = value;
  return out == before ? then : out.dump();
}

// For a [from] with cards from a backup of [to], or of a Home that is part of it: makes [files],
// its own, say only what is new in [from]. Everything else is in [to], or was there and has
// changed. Returns where [to] has to start from, if it's known: what the backup's cards were made
// from.
std::optional<std::string> leave_out_what_was_there(
    Files& files,
    const Project& from,
    const Project& to,
    const std::vector<holder::project::RestoredBackup>& backups
) {
  std::set<std::string> paths;
  for (const auto& [path, text] : files)
    if (is_card(path) || below(path, "resources/") || below(path, "locations/") ||
        below(path, "identities/") || below(path, "claims/")) {
      paths.insert(path);
      if (is_card(path)) paths.insert(other_side(path));
    }
  const auto there = versions_of(to, paths, to, "origin");
  const auto ever = [&](const std::string& path) -> const std::vector<std::string>& {
    static const std::vector<std::string> none;
    const auto found = there.find(path);
    return found == there.end() ? none : found->second;
  };
  std::erase_if(paths, [&](const auto& path) {
    return ever(path).empty() && (!is_card(path) || ever(other_side(path)).empty());
  });
  const auto here = versions_of(from, paths, to, "");
  const IsThere is_there = [&](const std::string& type, const std::string& id) {
    if (type == "card") {
      const auto path = holder::core::card_rel_path(id);
      return files.contains(path) || files.contains(other_side(path));
    }
    if (type == "resource") return files.contains(holder::resource::resource_rel_path(id));
    if (type == "identity") return files.contains(holder::identity::identity_rel_path(id));
    return false;
  };

  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(to.root_path));
  std::optional<std::string> then;
  if (const auto copying = copying_note(to)) {
    then = copying->at("then").get<std::string>();
  } else {
    std::vector<std::string> known;
    for (const auto& backup : backups) {
      if (backup.project_id != to.project_id) continue;
      if (backup.commit && repo.head_contains_commit(*backup.commit))
        known.push_back(*backup.commit);
      else if (backup.synced_commit)
        known.push_back(*backup.synced_commit);
    }
    then = repo.where_all_began(known);
  }

  Renames renames;
  Files out;
  for (auto& [path, text] : files) {
    if (!paths.contains(path)) {
      out.emplace(path, std::move(text));
      continue;
    }
    const auto now = as_in(path, text, from, to);
    const auto same = [&](const std::string& version) {
      try {
        return over(path, now, version, to, is_there) == version;
      } catch (const std::exception&) {
        return false; // A version that couldn't be read then either.
      }
    };
    // Its first version here is the one that was restored. Changed since, it may say again what an
    // old version did, and that is news too.
    const auto restored = here.find(path);
    const bool changed = restored == here.end() || !same(restored->second.back());
    const auto& versions = ever(path);
    if (!changed && std::ranges::any_of(versions, same)) continue;
    if (!then) {
      // There is nothing to compare it with, so the card comes as another one.
      if (is_card(path)) {
        const auto id = path_to_utf8(path_from_utf8(path).stem());
        renames.emplace(id, id_in(to, id));
        for (const auto& milestone : card_in_file(path, text, from).milestones)
          renames.emplace(milestone.milestone_id, id_in(to, milestone.milestone_id));
        out.emplace(path, std::move(text));
      }
      continue;
    }
    std::optional<std::string> before;
    for (const auto& side : {path, is_card(path) ? other_side(path) : path})
      if (const auto raw = before ? std::nullopt : repo.read_blob_at(*then, path_from_utf8(side)))
        before = as_in(side, opened(to, side, *raw), to, to);
    out.emplace(path, before ? over(path, now, *before, to, is_there) : now);
  }
  if (!renames.empty()) {
    Files with_ids;
    for (const auto& [path, text] : out) {
      const auto found = renames.find(path_to_utf8(path_from_utf8(path).stem()));
      const auto live = found == renames.end() ? path : holder::core::card_rel_path(found->second);
      with_ids.emplace(
          found != renames.end() && below(path, "trash/") ? other_side(live) : live,
          renamed(text, renames)
      );
    }
    out = std::move(with_ids);
  }
  files = std::move(out);
  return then;
}

} // namespace

std::vector<std::string> copy_home_into(
    holder::git::GitOps& git,
    const Project& from,
    const Project& to,
    const std::vector<std::string>& left_out,
    long long now
) {
  if (from.privacy_mode != to.privacy_mode ||
      (from.privacy_mode == "encrypted_git" && (!from.project_key_id || !to.project_key_id)))
    throw std::invalid_argument("both have to be encrypted, or neither");
  auto files = files_of(from);
  for (const auto& path : left_out)
    files.erase(path);
  const auto backups = holder::project::restored_backups(from);
  if (backups.empty()) return copy_files_into(git, from, to, std::move(files), true, now);

  const auto ids = new_ids(bundles_in(files), from, to);
  if (const auto then = leave_out_what_was_there(files, from, to, backups)) {
    holder::git::GitRepo there;
    there.open_existing(path_from_utf8(to.root_path));
    const auto head = there.head_oid();
    const auto changed = [&](const std::string& path) {
      return there.blob_oid_at(*then, path_from_utf8(path)) !=
             there.blob_oid_at(*head, path_from_utf8(path));
    };
    start_from(there, to, *then, [&] {
      return std::ranges::any_of(files, [&](const auto& file) {
        return changed(file.first) || (is_card(file.first) && changed(other_side(file.first)));
      });
    });
  }
  auto added = copy_files_into(git, from, to, std::move(files), true, now, nullptr, &ids);
  // Should one of them be restored here again.
  for (const auto& backup : backups)
    holder::project::note_restored_backup(to, backup);
  return added;
}

bool is_copying(const Project& to) {
  return fs::exists(path_from_utf8(to.root_path) / kCopyingPath);
}

void forget_copying(const Project& to) { fs::remove(path_from_utf8(to.root_path) / kCopyingPath); }

std::optional<std::string> commit_taken_in(const Project& from, const Project& to) {
  const auto record = get_home_record(to, kTakenInRecords, from.project_id);
  if (!record) return std::nullopt;
  // One that isn't in Git yet is from a merge here that was stopped, which has to be done again.
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(to.root_path));
  if (!repo.path_is_clean(
          std::string(kHomeDir) + "/" + kTakenInRecords + "/" + from.project_id + ".json"
      ))
    return std::nullopt;
  return record->at("commit").get<std::string>();
}

void check_can_be_moved(const Project& home) { (void)files_of(home); }

void check_is_saved(const Project& home) {
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(home.root_path));
  const auto files = repo.uncommitted_files();
  if (const auto file = std::ranges::find_if(files, can_be_moved); file != files.end())
    throw holder::model::ConflictError("there is a change here that isn't saved in Git: " + *file);
}

void check_is_sent(const Project& home) {
  check_is_saved(home);
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(home.root_path));
  const auto head = repo.head_oid();
  if (!head || !is_on_server(repo, *head)) throw NotSentYet();
}

std::vector<std::string> copy_changes_into(
    holder::git::GitOps& git,
    const Project& from,
    const Project& to,
    const std::string& taken_in,
    long long now
) {
  if (!from.project_key_id || !to.project_key_id)
    throw std::invalid_argument("both Homes have to be encrypted");
  auto files = files_of(from);
  const auto before = files_at(from, taken_in);
  if (!before)
    throw holder::model::ConflictError(
        "this device's Home has to sync once more before it can become part of another"
    );
  Changes changes;
  for (const auto& [path, text] : files)
    if (const auto then = before->find(path); then == before->end() || then->second != text)
      changes.changed.insert(path);
  for (const auto& [path, text] : *before)
    if (!files.contains(path)) changes.gone.insert(path);
  if (changes.changed.empty() && changes.gone.empty()) return {};
  auto bundles = bundles_in(files);
  std::ranges::move(bundles_in(*before), std::back_inserter(bundles));
  changes.ids = new_ids(bundles, from, to);

  // Where [to] was when it had just taken [from] in: the record came last.
  holder::git::GitRepo there;
  there.open_existing(path_from_utf8(to.root_path));
  const auto record = std::string(kHomeDir) + "/" + kTakenInRecords + "/" + from.project_id +
                      ".json";
  const auto then = there.current_blob_revision(record);
  const auto head = there.head_oid();
  if (!then || !head) throw std::runtime_error("Home doesn't say when it took the other in");
  const auto text_then = [&](const std::string& path) -> std::optional<std::string> {
    const auto raw = there.read_blob_at(*then, path_from_utf8(path));
    return raw ? std::make_optional(opened(to, path, *raw)) : std::nullopt;
  };
  const auto text_now = [&](const std::string& path) -> std::optional<std::string> {
    const auto file = path_from_utf8(to.root_path) / path_from_utf8(path);
    if (!fs::exists(file)) return std::nullopt;
    return opened(to, path, holder::core::RealFs().read_file(file));
  };
  const auto changed_there = [&](const std::string& path) {
    const auto name = path_in_other(path, changes.ids);
    return text_then(name) != text_now(name) ||
           text_then(other_side(name)) != text_now(other_side(name));
  };
  start_from(there, to, *then, [&] {
    return std::ranges::any_of(changes.changed, changed_there) ||
           std::ranges::any_of(changes.gone, changed_there);
  });
  return copy_files_into(git, from, to, std::move(files), true, now, &changes);
}

std::vector<std::string> save_readable_into(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& from,
    const Project& to,
    long long now
) {
  auto files = files_in_database(db, from);
  if (may_be_elsewhere(db, from)) files = with_new_ids(files, from, to);
  return copy_files_into(git, from, to, std::move(files), false, now);
}

void remove_copies(
    holder::git::GitOps& git,
    const Project& to,
    const std::vector<std::string>& paths
) {
  if (paths.empty()) return;
  git.open_for_writing(path_from_utf8(to.root_path));
  std::vector<fs::path> gone;
  for (const auto& path : paths) {
    fs::remove(path_from_utf8(to.root_path) / path_from_utf8(path));
    gone.push_back(path_from_utf8(path));
  }
  git.remove_paths(gone);
  git.commit("Undo merging Home");
}

void point_links_at(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& from,
    const Project& to
) {
  std::vector<std::string> cards;
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(
          db.handle(),
          "SELECT DISTINCT from_card_id FROM card_links WHERE target_project_id = ?;",
          -1,
          &statement,
          nullptr
      ) != SQLITE_OK)
    throw std::runtime_error(sqlite3_errmsg(db.handle()));
  sqlite3_bind_text(statement, 1, from.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(statement) == SQLITE_ROW)
    cards.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(statement, 0)));
  sqlite3_finalize(statement);

  for (const auto& id : cards) {
    try {
      const auto card = holder::card::CardRepo(db).get(id);
      if (!card) continue;
      const auto project = holder::project::ProjectRepo(db).get(card->project_id);
      if (!project) continue;
      const auto operation = git.lock_operation(path_from_utf8(project->root_path));
      const auto path = (card->deleted_at ? "trash/" : "") + card->rel_path;
      const bool encrypted = project->privacy_mode == "encrypted_git";
      auto text = holder::core::RealFs().read_file(path_from_utf8(project->root_path) / path);
      if (encrypted) text = opened(*project, path, text);
      auto file = holder::core::parse_card_for_change(text, *card);
      for (auto& link : file.links) {
        if (link.target_project_id != from) continue;
        link.target_project_id = to.project_id;
        const auto there = [&](const std::string& target) {
          const auto found = holder::card::CardRepo(db).get(target);
          return found && found->project_id == to.project_id;
        };
        if (const auto id_there = id_in(to, link.to_card_id);
            !there(link.to_card_id) && there(id_there))
          link.to_card_id = id_there;
      }
      text = holder::core::render_card_file(file);
      holder::core::require_no_link_below(path_from_utf8(project->root_path), path);
      git.open_for_writing(path_from_utf8(project->root_path));
      git.write_file(path, encrypted ? locked(*project, text) : text);
      git.stage_path(path);
      if (encrypted)
        holder::privacy::assert_encryption_index_paths_safe(project->root_path, {path});
      git.commit("Update links to Home");
      holder::platform::Tx transaction(db);
      holder::card::LinkRepo links(db);
      links.delete_links_from(card->project_id, id);
      links.upsert_links(card->project_id, id, file.links);
      transaction.commit();
    } catch (const std::exception& error) {
      spdlog::warn("Can't point card {}'s link at the Home that is left: {}", id, error.what());
    }
  }
}

namespace {

// Home is only one person's. Everybody in a shared project can write in it, so what that remembers
// is only believed about its own old keys.
bool can_remember_key(const Project& project, const nlohmann::json& record) {
  return is_home(project) || (record.at("project_id") == project.project_id &&
                              record.at("project_key_id") != project.project_key_id.value_or(""));
}

} // namespace

void settle_home_keys(const Project& home) {
  if (home.privacy_mode != "encrypted_git") return;
  try {
    for (const auto& record : list_home_records(home, kKeyRecords).records) {
      if (!record.body.contains("key")) continue; // It was gone when that Home was replaced.
      try {
        if (!can_remember_key(home, record.body))
          throw std::runtime_error("only Home can have another project's key");
        const auto key_id = record.body.at("project_key_id").get<std::string>();
        const auto project_id = record.body.at("project_id").get<std::string>();
        const auto key = record.body.at("key").get<std::string>();
        try {
          if (holder::privacy::export_project_key(project_id, key_id) != key)
            throw std::runtime_error("this device has a different one, which is never replaced");
        } catch (const holder::privacy::PrivacyError& error) {
          if (error.code() != holder::privacy::PrivacyErrorCode::KeyMaterialMissing) throw;
          holder::privacy::import_project_key(project_id, key_id, key);
        }
      } catch (const std::exception& error) {
        spdlog::warn(
            "Can't use key {} that project {} has: {}",
            record.id,
            home.project_id,
            error.what()
        );
      }
    }
  } catch (const std::exception& error) {
    spdlog::warn("Can't read the keys project {} has: {}", home.project_id, error.what());
  }
}

bool home_remembers_key(const Project& home, const Project& old) {
  if (home.privacy_mode != "encrypted_git" || !old.project_key_id) return false;
  return std::ranges::any_of(list_home_records(home, kKeyRecords).records, [&](const auto& record) {
    return record.body.value("project_id", nlohmann::json()) == old.project_id &&
           record.body.value("project_key_id", nlohmann::json()) == *old.project_key_id &&
           can_remember_key(home, record.body);
  });
}

} // namespace holder::home
