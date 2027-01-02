#include "card/CardStore.h"
#include "card/CardPlacementError.h"

#include "card/CardFrontMatter.h"
#include "card/CardHierarchy.h"
#include "card/CardMutation.h"
#include "card/CardPaths.h"
#include "card/CardTypes.h"
#include "card/ConflictCopy.h"
#include "card/LinkRepo.h"
#include "card/TagExtractor.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "history/CardHistory.h"
#include "identity/Uuid.h"
#include "model/CardFileError.h"
#include "model/ConflictError.h"
#include "model/TrashPurgeError.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectSettings.h"
#include "project/Rebuilder.h"
#include "text/MergeLines.h"

#include <spdlog/spdlog.h>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace holder::card {
namespace {

holder::core::Fs& resolve_fs(holder::core::Fs* fs) {
  static holder::core::RealFs real_fs;
  return fs ? *fs : real_fs;
}

// What the commit message for a change to [card] calls it.
std::string called(
    const holder::model::Project& project,
    const holder::model::Card& card,
    const std::string& title
) {
  return holder::project::name_in_git_history(project, title, card.card_id);
}

std::string called(const holder::model::Project& project, const holder::model::Card& card) {
  return called(project, card, card.title);
}

// A conflicted copy says so even where it goes by its ID. That tells an interrupted pull its own
// commits from another program's: see settles_a_pull in git/InterruptedPull.cpp.
std::string message_for_adding(
    const holder::model::Project& project,
    const holder::model::Card& card
) {
  const auto name = called(project, card);
  const bool copy = card.title.ends_with(kConflictCopySuffix) &&
                    !name.ends_with(kConflictCopySuffix);
  return "Add card " + name + (copy ? kConflictCopySuffix : "");
}

const std::string& require_project_key_id(const holder::model::Project& project) {
  if (!project.project_key_id.has_value() || project.project_key_id->empty()) {
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::KeyMaterialMissing,
        "encrypted project missing project_key_id"
    );
  }
  return *project.project_key_id;
}

std::string render_card_bytes(
    const holder::model::Project& project,
    const holder::core::ParsedCardFile& file
) {
  const auto plain = holder::core::render_card_file(file);
  if (project.privacy_mode == "encrypted_git") {
    const auto& project_key_id = require_project_key_id(project);
    return holder::privacy::encrypt_project_blob(project.project_id, project_key_id, plain);
  }
  return plain;
}

// The order create_batch writes items in, each parent before its children, and each item's
// parent within the batch: none for a root, for a parent outside the batch, or to break a loop.
std::pair<std::vector<std::size_t>, std::vector<std::optional<std::string>>> batch_order(
    const std::vector<BatchCardPlacement>& items
) {
  std::map<std::string, std::size_t> index;
  for (std::size_t i = 0; i < items.size(); ++i)
    index.emplace(items[i].card_id, i);
  std::vector<std::optional<std::string>> parents(items.size());
  for (std::size_t i = 0; i < items.size(); ++i) {
    const auto& parent = items[i].parent_card_id;
    if (parent && index.contains(*parent)) parents[i] = *parent;
  }
  enum class Mark { None, Visiting, Done };
  std::vector<Mark> marks(items.size(), Mark::None);
  std::vector<std::size_t> order;
  order.reserve(items.size());
  for (std::size_t start = 0; start < items.size(); ++start) {
    // Climb to the first ancestor not yet written, then write back down the path.
    std::vector<std::size_t> path;
    auto at = start;
    while (marks[at] == Mark::None) {
      marks[at] = Mark::Visiting;
      path.push_back(at);
      if (!parents[at]) break;
      at = index.at(*parents[at]);
      if (marks[at] == Mark::Visiting) {
        parents[path.back()].reset(); // The loop closes here: make this card a root.
        break;
      }
    }
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
      marks[*it] = Mark::Done;
      order.push_back(*it);
    }
  }
  return {std::move(order), std::move(parents)};
}

std::string decode_card_blob(const holder::model::Project& project, const std::string& blob) {
  if (project.privacy_mode != "encrypted_git") {
    return blob;
  }
  const auto& project_key_id = require_project_key_id(project);
  return holder::privacy::decrypt_project_blob(project.project_id, project_key_id, blob);
}

void assert_project_staged_blobs_safe(
    const holder::model::Project& project,
    const std::vector<std::string>& relative_paths
) {
  if (project.privacy_mode != "encrypted_git") {
    return;
  }
  holder::privacy::assert_encryption_index_paths_safe(project.root_path, relative_paths);
}

std::optional<CardText> read_card_text_under(
    holder::core::Fs& fs,
    const std::filesystem::path& root,
    const holder::model::Project& project,
    const holder::model::Card& card,
    bool for_change = false
) {
  // A card in the trash keeps its file in the trash directory.
  const std::string live_path = holder::core::card_rel_path(card.card_id);
  const std::string trash_path = holder::core::card_trash_rel_path(card.card_id);
  if (card.rel_path != live_path && card.rel_path != trash_path) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  const auto full_path = root / (card.deleted_at ? trash_path : live_path);
  if (!fs.exists(full_path)) {
    return std::nullopt;
  }

  const auto raw = fs.read_file(full_path);
  const auto plain = decode_card_blob(project, raw);
  auto parsed = for_change ? holder::core::parse_card_for_change(plain, card)
                           : holder::core::parse_card_file(plain, card.card_id);
  const bool credited = holder::core::written_by_ai(parsed);
  return CardText{
      std::move(parsed.body),
      std::move(parsed.tags),
      parsed.has_front_matter ? std::move(parsed.card.title) : std::string(),
      holder::git::GitRepo::blob_id(raw),
      std::move(parsed.card.card_type),
      std::move(parsed.prompted),
      std::move(parsed.milestones),
      credited
  };
}

std::optional<CardText> read_card_text_locked(
    holder::core::Fs& fs,
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const holder::model::Card& card
) {
  return read_card_text_under(fs, git.repo_dir(), project, card);
}

} // namespace

std::optional<CardText> read_card_text(
    const holder::model::Project& project,
    const holder::model::Card& card,
    holder::core::Fs* fs
) {
  return read_card_text_under(resolve_fs(fs), path_from_utf8(project.root_path), project, card);
}

CardStore::CardStore(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::core::Fs* fs,
    holder::git::GitOps* git
)
    : db_(db),
      fs_(&resolve_fs(fs)),
      owned_git_(git ? nullptr : std::make_unique<holder::git::RealGitOps>()),
      git_(git ? git : owned_git_.get()),
      card_repo_(db),
      link_repo_(db),
      milestone_repo_(db),
      tag_repo_(db),
      project_repo_(db),
      fts_(fts) {}

holder::model::Project CardStore::require_project(const std::string& project_id) const {
  const auto project_opt = project_repo_.get(project_id);
  if (!project_opt.has_value()) {
    throw std::runtime_error("project not found: " + project_id);
  }
  auto operation = git_->lock_operation(path_from_utf8(project_opt->root_path));
  if (CardMutation::pending(path_from_utf8(project_opt->root_path))) {
    holder::store::Rebuilder(db_, fts_, fs_).rebuild_project(*project_opt);
  }
  return project_opt.value();
}

void CardStore::create(
    holder::model::Card card,
    const std::string& content,
    const std::optional<double>& explicit_sort_key,
    const std::vector<holder::model::CardLink>& links,
    const std::vector<holder::model::Milestone>& milestones,
    const std::vector<std::string>& tags,
    const std::vector<holder::core::OtherCardField>& other_fields,
    const std::optional<holder::contract::CardPrompt>& prompted
) {
  const auto project = require_project(card.project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  validate_card_parent(card_repo_, card);
  const std::string expected = holder::core::card_rel_path(card.card_id);
  if (card.rel_path.empty()) {
    card.rel_path = expected;
  } else if (card.rel_path != expected) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  if (card_repo_.get(card.card_id).has_value()) {
    throw holder::model::ConflictError("card_id already exists");
  }

  const auto full_path = git_->repo_dir() / card.rel_path;
  if (fs_->exists(full_path)) {
    throw holder::model::ConflictError("card file already exists");
  }

  for (const auto& link : links) {
    if (link.project_id != card.project_id || link.from_card_id != card.card_id)
      throw std::invalid_argument("card link source does not match new card");
  }
  for (const auto& milestone : milestones) {
    if (milestone.project_id != card.project_id || milestone.card_id != card.card_id)
      throw std::invalid_argument("milestone owner does not match new card");
  }

  std::vector<holder::model::Card> placements;
  if (explicit_sort_key) {
    card.sort_key = *explicit_sort_key;
  } else {
    placements = append_card_placement(card_repo_, card);
  }

  holder::core::ParsedCardFile file{card, links, milestones, tags, content, other_fields, prompted};
  const auto message = project.privacy_mode != "encrypted_git" && holder::core::written_by_ai(file)
                           ? holder::history::kAiCreate
                           : message_for_adding(project, card);
  if (!placements.empty()) {
    std::vector<CardChange> changes;
    changes.push_back({std::nullopt, std::move(file)});
    for (const auto& placed : placements) {
      auto change = placement_change(project, placed);
      change.placement_only = true;
      changes.push_back(std::move(change));
    }
    apply_card_changes(project, std::move(changes), message);
    return;
  }

  git_->write_file(card.rel_path, render_card_bytes(project, file));

  git_->stage_path(card.rel_path);
  assert_project_staged_blobs_safe(project, {card.rel_path});

  try {
    holder::platform::Tx tx(db_);
    card_repo_.create(card);
    if (fts_) {
      fts_->upsert_card(card.card_id, card.project_id, card.title, content, tags, prompted);
    }
    tag_repo_.set_tags_for_card(
        card.project_id,
        card.card_id,
        holder::core::card_tags(card.card_type, tags, content),
        card.created_at
    );
    if (!links.empty()) link_repo_.upsert_links(card.project_id, card.card_id, links);
    if (!milestones.empty())
      milestone_repo_.replace_for_card(card.project_id, card.card_id, milestones);
    tx.commit();
  } catch (...) {
    fs_->remove(git_->repo_dir() / card.rel_path);
    throw;
  }

  git_->commit(message);
}

void CardStore::create_batch(
    const std::string& project_id,
    const std::vector<BatchCardInput>& items,
    const std::function<std::string()>& uuid_v4,
    const std::string& commit_message,
    const std::map<std::string, std::string>& resource_id_remap
) {
  std::vector<BatchCardPlacement> placements;
  placements.reserve(items.size());
  for (const auto& item : items)
    placements.push_back({item.card_id, item.parent_card_id, item.sort_key});
  create_batch(
      project_id,
      placements,
      [&](std::size_t index) -> const BatchCardInput& {
        return items[index];
      },
      uuid_v4,
      commit_message,
      resource_id_remap
  );
}

std::map<std::string, std::string> CardStore::create_batch(
    const std::string& project_id,
    const std::vector<BatchCardPlacement>& placements,
    const std::function<const BatchCardInput&(std::size_t)>& read,
    const std::function<std::string()>& uuid_v4,
    const std::string& commit_message,
    const std::map<std::string, std::string>& resource_id_remap,
    const std::map<std::string, std::string>& identity_id_remap,
    const std::map<std::string, std::string>& card_ids,
    const std::map<std::string, std::string>& parents_here
) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);

  // card_id is a global primary key, not scoped per project -- restored cards always get a
  // fresh id (see BatchCardInput's doc comment), so link targets need remapping from the
  // snapshot's original card_id to the id it was actually written under here.
  std::map<std::string, std::string> id_remap;
  for (const auto& item : placements) {
    const auto chosen = card_ids.find(item.card_id);
    id_remap[item.card_id] = chosen != card_ids.end()
                                 ? chosen->second
                                 : holder::identity::generate_id(project.id_scheme);
  }
  const auto [order, parents] = batch_order(placements);
  // An explicit sort key cannot move other siblings. Such a batch (including recovery
  // snapshots) can write each card immediately without retaining all links or bodies.
  const bool write_immediately =
      std::all_of(placements.begin(), placements.end(), [](const auto& item) {
        return item.sort_key.has_value();
      });
  std::vector<std::string> staged_paths;
  staged_paths.reserve(placements.size());

  const auto render = [&](const auto& card,
                          const auto& links,
                          const auto& milestones,
                          const BatchCardInput& item) {
    holder::core::ParsedCardFile
        file{card, links, milestones, item.tags, item.content, item.other_fields, item.prompted};
    // A move may have rewritten links in the body. Bind the credit to the new text.
    holder::core::set_ai_credit(
        file,
        item.written_by_ai ? holder::core::AiCredit::Written : holder::core::AiCredit::None
    );
    return render_card_bytes(project, file);
  };
  struct PreparedCard {
    holder::model::Card card;
    std::vector<holder::model::CardLink> links;
    std::vector<holder::model::Milestone> milestones;
  };
  std::vector<PreparedCard> prepared;
  if (!write_immediately) prepared.reserve(placements.size());
  std::map<std::string, std::size_t> prepared_by_id;
  std::map<std::string, holder::model::Card> existing_placements;
  bool respaced = false;

  // One transaction for every card's rows, not one auto-committed statement group per card --
  // at snapshot-restore scale (tens of thousands of cards) each individual commit's fsync-ish
  // cost adds up the same way stage_path's per-call index rewrite did (see the comment on
  // git_->stage_paths below). Rolled back automatically if anything throws before commit().
  holder::platform::Tx tx(db_);

  for (const auto index : order) {
    const auto& item = read(index);
    holder::model::Card card;
    card.card_id = id_remap.at(item.card_id);
    card.project_id = project_id;
    card.title = item.title;
    card.card_type = item.card_type;
    card.rel_path = holder::core::card_rel_path(card.card_id);
    if (parents[index]) {
      card.parent_card_id = id_remap.at(*parents[index]);
    } else if (const auto& parent = placements[index].parent_card_id;
               parent && parents_here.contains(*parent)) {
      card.parent_card_id = parents_here.at(*parent);
    }
    card.created_at = item.created_at;
    card.updated_at = item.updated_at;
    if (placements[index].sort_key) {
      card.sort_key = *placements[index].sort_key;
    } else {
      for (const auto& placed : append_card_placement(card_repo_, card)) {
        respaced = true;
        card_repo_.move(placed.card_id, placed.parent_card_id, placed.sort_key, placed.updated_at);
        const auto prior = prepared_by_id.find(placed.card_id);
        if (prior != prepared_by_id.end()) {
          prepared[prior->second].card.sort_key = placed.sort_key;
        } else {
          existing_placements.insert_or_assign(placed.card_id, placed);
        }
      }
    }

    std::vector<holder::model::CardLink> links;
    for (const auto& link : item.links) {
      // An explicit target project identifies a card outside this restored project. Keep
      // that identity even when its card ID also appears among this batch's local cards.
      if (link.to_type == "card" && link.target_project_id.has_value()) {
        holder::model::CardLink resolved = link;
        resolved.project_id = project_id;
        // A card that moves here may have linked to one that is here already.
        if (resolved.target_project_id == project_id) resolved.target_project_id.reset();
        resolved.from_card_id = card.card_id;
        if (resolved.created_at <= 0) resolved.created_at = card.updated_at;
        links.push_back(std::move(resolved));
        continue;
      }
      if (link.to_type != "card" && link.to_type != "resource" && link.to_type != "identity")
        continue;
      const auto& targets = link.to_type == "resource"   ? resource_id_remap
                            : link.to_type == "identity" ? identity_id_remap
                                                         : id_remap;
      const auto remapped = targets.find(link.to_card_id);
      if (remapped == targets.end())
        continue; // A target absent from this snapshot cannot be written as a dangling link.
      holder::model::CardLink resolved = link;
      resolved.to_card_id = remapped->second;
      resolved.project_id = project_id;
      resolved.from_card_id = card.card_id;
      if (resolved.created_at <= 0) {
        resolved.created_at = card.updated_at;
      }
      links.push_back(std::move(resolved));
    }

    std::vector<holder::model::Milestone> milestones;
    for (const auto& milestone : item.milestones) {
      holder::model::Milestone resolved = milestone;
      resolved.milestone_id = uuid_v4();
      for (auto& person : resolved.people)
        person.identity_id = identity_id_remap.at(person.identity_id);
      resolved.project_id = project_id;
      resolved.card_id = card.card_id;
      if (resolved.created_at <= 0) {
        resolved.created_at = card.updated_at;
      }
      if (resolved.updated_at <= 0) {
        resolved.updated_at = card.updated_at;
      }
      milestones.push_back(std::move(resolved));
    }

    card_repo_.create(card);
    if (fts_) {
      fts_->upsert_card(
          card.card_id,
          card.project_id,
          card.title,
          item.content,
          item.tags,
          item.prompted
      );
    }
    tag_repo_.set_tags_for_card(
        project_id,
        card.card_id,
        holder::core::card_tags(card.card_type, item.tags, item.content),
        card.updated_at
    );
    if (!links.empty()) {
      link_repo_.upsert_links(project_id, card.card_id, links);
    }
    if (!milestones.empty()) {
      milestone_repo_.replace_for_card(project_id, card.card_id, milestones);
    }
    if (write_immediately) {
      git_->write_file(card.rel_path, render(card, links, milestones, item));
      staged_paths.push_back(card.rel_path);
    } else {
      prepared_by_id.emplace(card.card_id, prepared.size());
      prepared.push_back({std::move(card), std::move(links), std::move(milestones)});
    }
  }

  if (respaced) {
    // The repaired keys must reach Git and SQLite together with the imported cards.
    // Prepare the final bytes before writing so a sibling repaired twice is written once.
    std::vector<std::pair<std::string, std::string>> writes;
    std::vector<std::string> paths;
    paths.reserve(prepared.size() + existing_placements.size());
    writes.reserve(paths.capacity());
    for (const auto& [id, placed] : existing_placements) {
      const auto record = placement_change(project, placed).target;
      paths.push_back(placed.rel_path);
      writes.emplace_back(placed.rel_path, render_card_bytes(project, record));
    }
    for (std::size_t i = 0; i < prepared.size(); ++i) {
      const auto& [card, links, milestones] = prepared[i];
      const auto& item = read(order[i]);
      paths.push_back(card.rel_path);
      writes.emplace_back(card.rel_path, render(card, links, milestones, item));
    }
    commit_project_mutation(*fs_, *git_, project, tx, paths, {}, writes, commit_message);
    return id_remap;
  }

  for (std::size_t i = 0; i < prepared.size(); ++i) {
    const auto& [card, links, milestones] = prepared[i];
    const auto& item = read(order[i]);
    git_->write_file(card.rel_path, render(card, links, milestones, item));
    staged_paths.push_back(card.rel_path);
  }
  tx.commit();

  if (!staged_paths.empty()) {
    // One index open/write for every path (see GitOps::stage_paths), not one per card --
    // stage_path's own per-call git_index_write is O(n) over the growing index, which made
    // this O(n^2) over the whole batch at snapshot-restore scale before this existed.
    std::vector<std::filesystem::path> paths(staged_paths.begin(), staged_paths.end());
    git_->stage_paths(paths);
  }

  assert_project_staged_blobs_safe(project, staged_paths);

  if (!placements.empty()) {
    git_->commit(commit_message);
  }
  return id_remap;
}

void CardStore::update_content(
    const std::string& card_id,
    const std::string& content,
    const std::optional<std::string>& title,
    long long updated_at
) {
  const auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value()) {
    throw std::runtime_error("card not found: " + card_id);
  }

  if (!save_text(card_opt->project_id, card_id, {title, content, std::nullopt, updated_at}))
    throw std::runtime_error("live card not found: " + card_id);
}

bool CardStore::save_text(
    const std::string& project_id,
    const std::string& card_id,
    const CardTextChange& change
) {
  using holder::model::ConflictError;
  const auto owner = project_repo_.get(project_id);
  if (!owner) return false;
  auto operation = git_->lock_operation(path_from_utf8(owner->root_path));
  // Recover any pending card mutation before reading the current card.
  const auto project = require_project(project_id);
  const auto card = card_repo_.find_by_id(project_id, card_id, holder::model::CardScope::Live);
  if (!card) return false;
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto path = git_->repo_dir() / card->rel_path;
  if (!fs_->exists(path)) return false;
  const auto raw = fs_->read_file(path);
  auto target = holder::core::parse_card_for_change(decode_card_blob(project, raw), *card);
  const auto current_title = target.has_front_matter && !target.card.title.empty()
                                 ? target.card.title
                                 : card->title;
  auto title = change.title.value_or(current_title);
  auto body = change.content.value_or(target.body);

  if (change.base_revision && *change.base_revision != holder::git::GitRepo::blob_id(raw)) {
    const auto base_raw = git_->read_blob(*change.base_revision);
    std::optional<holder::core::ParsedCardFile> base;
    try {
      if (base_raw) base = holder::core::parse_card_file(decode_card_blob(project, *base_raw));
    } catch (const holder::privacy::PrivacyError& error) {
      using Code = holder::privacy::PrivacyErrorCode;
      // Another project's blob, or no card at all; a missing key is reported as it is.
      if (error.code() == Code::KeyringUnavailable || error.code() == Code::KeyMaterialMissing)
        throw;
    }
    if (!base || !base->has_front_matter || base->card.card_id != card_id ||
        base->card.project_id != project_id)
      throw ConflictError("this project has no such revision of the card: " + card_id);
    // As sync merges: a side that made no change takes the other's.
    if (change.title && *change.title != current_title && current_title != base->card.title) {
      if (*change.title != base->card.title)
        throw ConflictError("the card's title was also changed elsewhere: " + card_id);
      title = current_title;
    }
    if (change.content && *change.content != target.body) {
      auto merged = holder::text::merge_lines(base->body, *change.content, target.body);
      if (!merged)
        throw ConflictError("the same part of the card was also changed elsewhere: " + card_id);
      body = std::move(*merged);
    }
  }
  const bool same_run = !change.prompted ||
                        holder::core::same_prompt(change.prompted, target.prompted);
  if (title == card->title && title == current_title && body == target.body && same_run)
    return true;

  // Git has it already, unless the file was edited outside Holder: a client that read that edit
  // can still name it as its base after this save.
  git_->keep_blob(raw);
  target.card = *card;
  target.card.title = title;
  target.card.updated_at = change.updated_at;
  target.body = std::move(body);
  if (change.prompted) target.prompted = change.prompted;
  holder::core::set_ai_credit(target, change.credit);
  apply_card_changes(
      project,
      *card,
      std::move(target),
      {},
      change.credit != holder::core::AiCredit::None && project.privacy_mode != "encrypted_git"
          ? holder::history::kAiEdit
          : "Update card " + called(project, *card, title)
  );
  return true;
}

CardStore::KeptBoth CardStore::keep_both(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& replaced_revision,
    const std::optional<std::string>& title,
    const std::string& content,
    long long now
) {
  const auto owner = project_repo_.get(project_id);
  if (!owner) return {};
  auto operation = git_->lock_operation(path_from_utf8(owner->root_path));
  // Recover any pending card mutation before reading the current card.
  const auto project = require_project(project_id);
  const auto card = card_repo_.find_by_id(project_id, card_id, holder::model::CardScope::Live);
  if (!card) return {};
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto path = git_->repo_dir() / card->rel_path;
  if (!fs_->exists(path)) return {};
  const auto raw = fs_->read_file(path);
  if (replaced_revision != holder::git::GitRepo::blob_id(raw))
    throw holder::model::ConflictError("the card has changed since that revision: " + card_id);
  auto target = holder::core::parse_card_for_change(decode_card_blob(project, raw), *card);
  const auto current_title = target.has_front_matter && !target.card.title.empty()
                                 ? target.card.title
                                 : card->title;
  const auto new_title = title.value_or(current_title);
  if (new_title == current_title && content == target.body) return {true, std::nullopt};

  auto replaced = target;
  replaced.card = *card;
  replaced.card.title = current_title;
  // The file can name cards deleted for good.
  std::erase_if(replaced.links, [&](const auto& link) {
    return needs_its_target(link) && !card_repo_.get(link.to_card_id);
  });
  auto copy = make_conflict_copy(
      replaced,
      project_id,
      holder::identity::generate_id(project.id_scheme),
      now
  );
  copy.card.rel_path = holder::core::card_rel_path(copy.card.card_id);
  try {
    copy.card.parent_card_id = reachable_card_parent(card_repo_, *card);
  } catch (const CardPlacementError&) {
    // The card's ancestors loop. Keep the copy at the top level, where it can be found.
    copy.card.parent_card_id.reset();
  }

  target.card = *card;
  target.card.title = new_title;
  target.card.updated_at = now;
  target.body = content;
  holder::core::set_ai_credit(target, holder::core::AiCredit::None);
  std::vector<CardChange> others;
  for (const auto& placed : append_card_placement(card_repo_, copy.card)) {
    if (placed.card_id == card_id) {
      target.card.sort_key = placed.sort_key;
      continue;
    }
    others.push_back(placement_change(project, placed));
    others.back().placement_only = true;
  }

  // As in save_text: an edit made outside Holder may not be in Git yet.
  git_->keep_blob(raw);
  const auto copy_id = copy.card.card_id;
  std::vector<CardChange> changes;
  changes.push_back({*card, std::move(target)});
  changes.push_back({std::nullopt, std::move(copy)});
  std::ranges::move(others, std::back_inserter(changes));
  apply_card_changes(
      project,
      std::move(changes),
      "Keep both versions of " + called(project, *card, new_title)
  );
  return {true, copy_id};
}

void CardStore::save_conflict_resolution(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& title,
    const std::string& content,
    long long updated_at
) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  const auto card = card_repo_.get(card_id);
  if (!card || card->project_id != project_id || card->deleted_at)
    throw std::runtime_error("live card not found: " + card_id);
  const auto relative_path = holder::core::card_rel_path(card_id);
  if (card->rel_path != relative_path)
    throw std::runtime_error("card rel_path does not match card_id");

  git_->open_for_writing(path_from_utf8(project.root_path));
  const auto raw = fs_->read_file(git_->repo_dir() / relative_path);
  auto target = holder::core::parse_card_for_change(decode_card_blob(project, raw), *card);
  if (card->title == title && target.body == content) return;

  target.card = *card;
  target.card.title = title;
  target.card.updated_at = updated_at;
  target.body = content;
  holder::core::set_ai_credit(target, holder::core::AiCredit::None);
  target.links = link_repo_.list_outgoing(project_id, card_id);
  apply_card_changes(
      project,
      *card,
      std::move(target),
      {},
      "Resolve conflict for " + called(project, *card, title)
  );
}

void CardStore::separate_conflict_copy(
    const std::string& project_id,
    const std::string& copy_id,
    const std::string& title,
    long long updated_at
) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  const auto card = card_repo_.get(copy_id);
  if (!card || card->project_id != project_id || card->deleted_at)
    throw std::runtime_error("live card not found: " + copy_id);
  const auto relative_path = holder::core::card_rel_path(copy_id);
  if (card->rel_path != relative_path)
    throw std::runtime_error("card rel_path does not match card_id");

  git_->open_for_writing(path_from_utf8(project.root_path));
  const auto raw = fs_->read_file(git_->repo_dir() / relative_path);
  auto target = holder::core::parse_card_for_change(decode_card_blob(project, raw), *card);

  target.card = *card;
  target.card.title = title;
  target.card.updated_at = updated_at;
  if (title != card->title) holder::core::set_ai_credit(target, holder::core::AiCredit::None);
  target.links = link_repo_.list_outgoing(project_id, copy_id);
  std::erase_if(target.links, [](const auto& link) {
    return link.kind == holder::model::kConflictCopyLinkKind;
  });
  apply_card_changes(
      project,
      *card,
      std::move(target),
      {},
      "Keep " + called(project, *card, title) + " as its own card"
  );
}

void CardStore::move(
    const std::string& card_id,
    bool has_parent_card_id,
    const std::optional<std::string>& parent_card_id,
    const std::optional<double>& sort_key,
    long long updated_at
) {
  auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value()) {
    throw std::runtime_error("card not found: " + card_id);
  }

  const auto project = require_project(card_opt->project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  card_opt = card_repo_.get(card_id);
  if (!card_opt) throw std::runtime_error("card not found: " + card_id);
  auto card = *card_opt;
  if (card.deleted_at) throw std::runtime_error("card already deleted");
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  const std::string expected = holder::core::card_rel_path(card.card_id);
  if (card.rel_path != expected) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  const std::optional<std::string> next_parent = has_parent_card_id ? parent_card_id
                                                                    : card.parent_card_id;
  auto destination = card;
  destination.parent_card_id = next_parent;
  destination.updated_at = updated_at;
  validate_card_parent(card_repo_, destination);
  double next_sort = card.sort_key;
  std::vector<holder::model::Card> placements;
  if (sort_key.has_value()) {
    next_sort = sort_key.value();
  } else if (has_parent_card_id && next_parent != card.parent_card_id) {
    placements = append_card_placement(card_repo_, destination);
    next_sort = destination.sort_key;
  }

  const bool changed = (next_parent != card.parent_card_id) || (next_sort != card.sort_key);
  if (!changed) {
    return;
  }

  const auto full_path = git_->repo_dir() / card.rel_path;
  if (!fs_->exists(full_path)) {
    throw std::runtime_error("card content missing");
  }

  const auto raw = fs_->read_file(full_path);
  const auto plain = decode_card_blob(project, raw);
  auto parsed = holder::core::parse_card_for_change(plain, card);
  parsed.links = link_repo_.list_outgoing(card.project_id, card.card_id);

  if (!placements.empty()) {
    parsed.card = destination;
    std::vector<CardChange> changes{{card, std::move(parsed), true}};
    for (const auto& placed : placements) {
      auto change = placement_change(project, placed);
      change.placement_only = true;
      changes.push_back(std::move(change));
    }
    apply_card_changes(project, std::move(changes), "Move card " + called(project, card));
    return;
  }

  card.parent_card_id = next_parent;
  card.sort_key = next_sort;
  card.updated_at = updated_at;
  parsed.card = card;
  const auto updated_raw = render_card_bytes(project, parsed);

  if (updated_raw == raw) {
    return;
  }

  git_->write_file(card.rel_path, updated_raw);
  git_->stage_path(card.rel_path);
  assert_project_staged_blobs_safe(project, {card.rel_path});
  card_repo_.move(card_id, next_parent, next_sort, updated_at);
  if (fts_) {
    fts_->upsert_card(
        card.card_id,
        card.project_id,
        card.title,
        parsed.body,
        parsed.tags,
        parsed.prompted
    );
  }
  git_->commit("Move card " + called(project, card));
}

CardMoveResult CardStore::move_to(
    const std::string& project_id,
    const std::string& card_id,
    const CardPlacementRequest& request,
    long long updated_at
) {
  auto card = card_repo_.get(card_id);
  if (!card || card->deleted_at) throw CardPlacementError(CardPlacementErrorCode::CardNotFound);
  if (card->project_id != project_id)
    throw CardPlacementError(CardPlacementErrorCode::CrossProjectMoveForbidden);
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  const auto placement =
      CardPlacementResolver(card_repo_).resolve(project_id, card_id, request, updated_at);
  card = card_repo_.get(card_id);
  if (!card)
    throw CardPlacementError(CardPlacementErrorCode::CardNotFound
    ); // LCOV_EXCL_LINE - resolve checked.
  const bool moved = placement.parent_card_id != card->parent_card_id ||
                     placement.sort_key != card->sort_key;
  if (!moved && placement.sibling_changes.empty()) return {*card, placement.moved_into_title};

  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  auto destination = *card;
  destination.parent_card_id = placement.parent_card_id;
  validate_card_parent(card_repo_, destination);
  const auto source = git_->repo_dir() / card->rel_path;
  if (!fs_->exists(source)) throw std::runtime_error("card content missing");
  auto parsed =
      holder::core::parse_card_for_change(decode_card_blob(project, fs_->read_file(source)), *card);
  parsed.card = *card;
  parsed.card.parent_card_id = placement.parent_card_id;
  parsed.card.sort_key = placement.sort_key;
  parsed.card.updated_at = updated_at;
  parsed.links = link_repo_.list_outgoing(card->project_id, card_id);
  apply_card_changes(
      project,
      *card,
      std::move(parsed),
      placement.sibling_changes,
      "Move card " + called(project, *card)
  );
  return {*card_repo_.get(card_id), placement.moved_into_title};
}

void CardStore::follow_moved_cards(
    const std::string& project_id,
    const MovedCards& moved,
    long long updated_at
) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  const bool came_from_here = project_id == moved.from_project_id;
  std::set<std::string> linking;
  for (const auto& [old_id, new_id] : moved.ids) {
    const auto links = came_from_here ? link_repo_.list_backlinks_typed(project_id, old_id, "card")
                                      : link_repo_.list_external_backlinks_typed(
                                            moved.from_project_id,
                                            old_id,
                                            "card",
                                            {project_id}
                                        );
    for (const auto& link : links)
      if (link.kind != holder::model::kConflictCopyLinkKind) linking.insert(link.from_card_id);
  }
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);

  std::vector<CardChange> changes;
  if (came_from_here) {
    for (const auto& [old_id, new_id] : moved.ids) {
      const auto card = card_repo_.get(old_id);
      if (!card || card->project_id != project_id || card->deleted_at)
        throw holder::model::ConflictError("the card changed while it was being moved");
      auto change = placement_change(project, *card);
      change.target.card.deleted_at = updated_at;
      change.target.card.updated_at = updated_at;
      changes.push_back(std::move(change));
      linking.erase(old_id); // Its original stays as it was, in case it is restored.
    }
  }
  for (const auto& card_id : linking) {
    const auto card = card_repo_.get(card_id);
    if (!card || card->deleted_at) continue;
    auto change = placement_change(project, *card);
    for (auto& link : change.target.links) {
      if (link.to_type != "card" || link.kind == holder::model::kConflictCopyLinkKind ||
          link.target_project_id.value_or(project_id) != moved.from_project_id)
        continue;
      const auto found = moved.ids.find(link.to_card_id);
      if (found == moved.ids.end()) continue;
      link.to_card_id = found->second;
      if (project_id == moved.to_project_id)
        link.target_project_id.reset();
      else
        link.target_project_id = moved.to_project_id;
    }
    change.target.card.updated_at = updated_at;
    changes.push_back(std::move(change));
  }
  if (changes.empty()) return;
  apply_card_changes(
      project,
      std::move(changes),
      !came_from_here ? "Update links to moved cards"
      : moved.ids.size() == 1
          ? "Move a card to another project"
          : "Move " + std::to_string(moved.ids.size()) + " cards to another project"
  );
}

void CardStore::update_links(const std::string& card_id, long long updated_at) {
  const auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value()) {
    throw std::runtime_error("card not found: " + card_id);
  }

  auto card = card_opt.value();
  const auto project = require_project(card.project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  const std::string expected = holder::core::card_rel_path(card.card_id);
  if (card.rel_path != expected) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  const auto full_path = git_->repo_dir() / card.rel_path;
  if (!fs_->exists(full_path)) {
    throw std::runtime_error("card content missing");
  }

  const auto raw = fs_->read_file(full_path);
  const auto plain = decode_card_blob(project, raw);
  auto parsed = holder::core::parse_card_for_change(plain, card);
  parsed.links = link_repo_.list_outgoing(card.project_id, card.card_id);

  card.updated_at = updated_at;
  parsed.card = card;
  const auto updated_raw = render_card_bytes(project, parsed);

  if (updated_raw == raw) {
    return;
  }

  git_->write_file(card.rel_path, updated_raw);
  git_->stage_path(card.rel_path);
  assert_project_staged_blobs_safe(project, {card.rel_path});
  card_repo_.touch_updated(card_id, updated_at);
  git_->commit("Update links for " + called(project, card));
}

void CardStore::update_milestones(const std::string& card_id, long long updated_at) {
  const auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value()) {
    throw std::runtime_error("card not found: " + card_id);
  }

  auto card = card_opt.value();
  const auto project = require_project(card.project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  const std::string expected = holder::core::card_rel_path(card.card_id);
  if (card.rel_path != expected) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  const auto full_path = git_->repo_dir() / card.rel_path;
  if (!fs_->exists(full_path)) {
    throw std::runtime_error("card content missing");
  }

  const auto raw = fs_->read_file(full_path);
  const auto plain = decode_card_blob(project, raw);
  auto parsed = holder::core::parse_card_for_change(plain, card);
  // Preserve file-only fields by ID even if the projection removed or reordered a milestone.
  std::map<std::string, std::string> extra;
  for (auto& saved : parsed.milestones)
    if (!saved.other_fields_yaml.empty())
      extra.emplace(saved.milestone_id, std::move(saved.other_fields_yaml));
  parsed.milestones = milestone_repo_.list_for_card(card.project_id, card.card_id);
  for (auto& indexed : parsed.milestones)
    if (auto it = extra.find(indexed.milestone_id); it != extra.end())
      indexed.other_fields_yaml = std::move(it->second);

  card.updated_at = updated_at;
  parsed.card = card;
  const auto updated_raw = render_card_bytes(project, parsed);

  if (updated_raw == raw) {
    return;
  }

  git_->write_file(card.rel_path, updated_raw);
  git_->stage_path(card.rel_path);
  assert_project_staged_blobs_safe(project, {card.rel_path});
  card_repo_.touch_updated(card_id, updated_at);
  git_->commit("Update milestones for " + called(project, card));
}

bool CardStore::change_milestones(
    const std::string& project_id,
    const std::string& card_id,
    long long updated_at,
    const std::string& message,
    const std::function<bool(std::vector<holder::model::Milestone>&)>& change,
    bool missing_card_is_noop
) {
  auto card = card_repo_.get(card_id);
  if (!card || card->project_id != project_id || card->deleted_at) {
    if (missing_card_is_noop) return false;
    throw std::runtime_error("live card not found: " + card_id);
  }
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  card = card_repo_.get(card_id);
  if (!card || card->project_id != project_id || card->deleted_at) {
    if (missing_card_is_noop) return false;
    throw std::runtime_error("live card not found: " + card_id);
  }
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url) git_->set_remote("origin", *project.git_remote_url);

  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto path = git_->repo_dir() / card->rel_path;
  if (!fs_->exists(path)) throw std::runtime_error("card content missing");
  auto target =
      holder::core::parse_card_for_change(decode_card_blob(project, fs_->read_file(path)), *card);
  target.card = *card;
  // Even an absent remove must surface a broken projection rather than claim success.
  milestone_repo_.list_for_card(project_id, card_id);
  if (!change(target.milestones)) return false;
  target.card.updated_at = updated_at;
  apply_card_changes(project, *card, std::move(target), {}, message + called(project, *card));
  return true;
}

holder::model::Milestone CardStore::add_milestone(
    holder::model::Milestone milestone,
    long long updated_at
) {
  if (milestone.project_id.empty() || milestone.card_id.empty())
    throw std::invalid_argument("milestone project_id/card_id must not be empty");
  for (const auto& value : milestone.dates)
    holder::model::validate_milestone_date(value);
  if (milestone.milestone_id.empty()) milestone.milestone_id = holder::identity::uuid_v4();
  if (milestone.created_at == 0) milestone.created_at = updated_at;
  milestone.updated_at = updated_at;
  change_milestones(
      milestone.project_id,
      milestone.card_id,
      updated_at,
      "Add milestone for ",
      [&](auto& milestones) {
        if (std::any_of(milestones.begin(), milestones.end(), [&](const auto& existing) {
              return existing.milestone_id == milestone.milestone_id;
            }))
          throw std::invalid_argument("milestone ID already exists");
        milestones.push_back(milestone);
        return true;
      }
  );
  return milestone;
}

bool CardStore::remove_milestone(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& milestone_id,
    long long updated_at
) {
  return change_milestones(
      project_id,
      card_id,
      updated_at,
      "Remove milestone from ",
      [&](auto& milestones) {
        const auto before = milestones.size();
        std::erase_if(milestones, [&](const auto& value) {
          return value.milestone_id == milestone_id;
        });
        return milestones.size() != before;
      }
  );
}

std::optional<holder::model::Milestone> CardStore::update_milestone(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& milestone_id,
    const MilestoneUpdate& update,
    long long updated_at
) {
  const auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value() || card_opt->project_id != project_id ||
      card_opt->deleted_at.has_value()) {
    return std::nullopt;
  }

  std::optional<holder::model::Milestone> result;
  change_milestones(
      project_id,
      card_id,
      updated_at,
      "Update milestone for ",
      [&](auto& milestones) {
        const auto position =
            std::find_if(milestones.begin(), milestones.end(), [&](const auto& value) {
              return value.milestone_id == milestone_id;
            });
        if (position == milestones.end()) return false;
        auto updated = *position;
        if (update.dates) updated.dates = *update.dates;
        if (update.start_at || update.has_end_at || update.all_day) {
          if (update.dates)
            throw std::invalid_argument("dates cannot be mixed with legacy milestone fields");
          const auto find_role = [&](const std::string& role) {
            auto first =
                std::find_if(updated.dates.begin(), updated.dates.end(), [&](const auto& value) {
                  return value.role == role;
                });
            if (first != updated.dates.end() &&
                std::find_if(std::next(first), updated.dates.end(), [&](const auto& value) {
                  return value.role == role;
                }) != updated.dates.end())
              throw std::invalid_argument("legacy milestone update requires a unique " + role);
            return first;
          };
          const auto start = find_role("start");
          const auto old_start = start != updated.dates.end()
                                     ? holder::model::milestone_legacy_epoch(*start)
                                     : std::nullopt;
          if (!update.start_at && !old_start)
            throw std::invalid_argument("legacy milestone update requires a single start value");
          const auto at = update.start_at ? *update.start_at : *old_start;
          const bool all_day = update.all_day.value_or(
              start != updated.dates.end() && start->date.has_value()
          );
          const auto new_start = holder::model::milestone_date_from_legacy("start", at, all_day);
          if (start == updated.dates.end())
            updated.dates.push_back(new_start);
          else
            *start = new_start;
          const auto end = find_role("end");
          std::optional<long long> end_at;
          if (end != updated.dates.end()) end_at = holder::model::milestone_legacy_epoch(*end);
          // LCOV_EXCL_START - parsed milestone dates already require exactly one valid date or
          // datetime.
          if (end != updated.dates.end() && !end_at && !update.has_end_at)
            throw std::invalid_argument("legacy milestone update requires a single end value");
          // LCOV_EXCL_STOP
          if (update.has_end_at) end_at = update.end_at;
          const auto normalized_start = holder::model::milestone_legacy_epoch(new_start).value();
          if (end_at) {
            const long long end_epoch = *end_at;
            long long normalized_end = end_epoch;
            if (all_day)
              normalized_end = holder::model::milestone_day_utc_epoch(
                  holder::model::milestone_utc_date(end_epoch)
              );
            if (normalized_end < normalized_start)
              throw std::invalid_argument("milestone end_at must not be before start_at");
            const auto new_end =
                holder::model::milestone_date_from_legacy("end", end_epoch, all_day);
            if (end == updated.dates.end())
              updated.dates.push_back(new_end);
            else
              *end = new_end;
          } else if (end != updated.dates.end()) {
            updated.dates.erase(end);
          }
        }
        if (update.has_kind) updated.kind = update.kind;
        if (update.has_description) updated.description = update.description;
        if (update.people) updated.people = *update.people;
        if (update.outcome) updated.outcome = *update.outcome;
        for (const auto& value : updated.dates)
          holder::model::validate_milestone_date(value);
        const bool changed = updated.dates != position->dates || updated.kind != position->kind ||
                             updated.description != position->description ||
                             updated.people != position->people ||
                             updated.outcome != position->outcome;
        if (changed) {
          updated.updated_at = updated_at;
          *position = updated;
        }
        result = updated;
        return changed;
      },
      true
  );
  return result;
}

CardStore::CardChange CardStore::placement_change(
    const holder::model::Project& project,
    const holder::model::Card& placed
) {
  if (placed.rel_path != holder::core::card_rel_path(placed.card_id)) {
    throw std::runtime_error("card rel_path does not match card_id");
  }
  const auto path = git_->repo_dir() / placed.rel_path;
  if (!fs_->exists(path)) throw std::runtime_error("card content missing");
  auto parsed =
      holder::core::parse_card_for_change(decode_card_blob(project, fs_->read_file(path)), placed);
  parsed.card = placed;
  parsed.links = link_repo_.list_outgoing(placed.project_id, placed.card_id);
  return {placed, std::move(parsed)};
}

void CardStore::apply_card_changes(
    const holder::model::Project& project,
    const holder::model::Card& current,
    holder::core::ParsedCardFile target,
    const std::vector<holder::model::Card>& placements,
    const std::string& message
) {
  std::vector<CardChange> changes;
  changes.push_back({current, std::move(target)});
  for (const auto& card : placements)
    changes.push_back(placement_change(project, card));
  apply_card_changes(project, std::move(changes), message);
}

void CardStore::apply_card_changes(
    const holder::model::Project& project,
    std::vector<CardChange> changes,
    const std::string& message
) {
  // An existing card's links come from its file, which can name cards deleted for good.
  std::set<std::string> saved;
  for (const auto& change : changes)
    saved.insert(change.target.card.card_id);
  for (auto& change : changes) {
    if (!change.current) continue;
    std::erase_if(change.target.links, [&](const auto& link) {
      return needs_its_target(link) && !saved.contains(link.to_card_id) &&
             !card_repo_.get(link.to_card_id);
    });
  }

  std::vector<std::pair<std::string, std::string>> renames;
  std::set<std::string> path_set;
  for (auto& change : changes) {
    const auto& card_id = change.target.card.card_id;
    const auto live_path = holder::core::card_rel_path(card_id);
    const auto trash_path = holder::core::card_trash_rel_path(card_id);
    if (!change.current) {
      path_set.insert(live_path);
      continue;
    }
    const auto& current = *change.current;
    if (current.rel_path != live_path && !(current.deleted_at && current.rel_path == trash_path))
      throw std::runtime_error("card rel_path does not match card_id"
      ); // LCOV_EXCL_LINE - all private callers validate immutable source snapshots before applying
         // changes.
    const auto source_path = current.deleted_at ? trash_path : live_path;
    const auto target_path = change.target.card.deleted_at ? trash_path : live_path;
    if (!fs_->exists(git_->repo_dir() / source_path))
      throw std::runtime_error("card content missing");
    if (source_path != target_path) {
      if (fs_->exists(git_->repo_dir() / target_path))
        throw holder::model::ConflictError("destination card file already exists");
      renames.emplace_back(source_path, target_path);
    }
    change.target.card.rel_path = live_path;
    path_set.insert(live_path);
    path_set.insert(trash_path);
  }
  const std::vector<std::string> paths(path_set.begin(), path_set.end());

  // Decode and encrypt every affected card before the first file or database write.
  std::vector<std::pair<std::string, std::string>> writes;
  for (const auto& change : changes) {
    auto durable = change.target;
    if (durable.card.deleted_at)
      durable.card.rel_path = holder::core::card_trash_rel_path(durable.card.card_id);
    writes.emplace_back(durable.card.rel_path, render_card_bytes(project, durable));
  }
  holder::platform::Tx tx(db_);
  for (const auto& change : changes) {
    const auto& record = change.target;
    const auto& card = record.card;
    if (change.placement_only) {
      card_repo_.move(card.card_id, card.parent_card_id, card.sort_key, card.updated_at);
      if (fts_ && change.current->parent_card_id != card.parent_card_id)
        fts_->upsert_card(
            card.card_id,
            card.project_id,
            card.title,
            record.body,
            record.tags,
            record.prompted
        );
      continue;
    }
    if (change.current) {
      card_repo_.restore_snapshot(card);
      link_repo_.delete_links_from(card.project_id, card.card_id);
    } else {
      card_repo_.create(card);
    }
    if (!record.links.empty()) link_repo_.upsert_links(card.project_id, card.card_id, record.links);
    if (card.deleted_at) {
      if (fts_) fts_->delete_card(card.card_id);
      tag_repo_.delete_tags_for_card(card.project_id, card.card_id);
      milestone_repo_.delete_for_card(card.project_id, card.card_id);
    } else {
      if (fts_)
        fts_->upsert_card(
            card.card_id,
            card.project_id,
            card.title,
            record.body,
            record.tags,
            record.prompted
        );
      tag_repo_.set_tags_for_card(
          card.project_id,
          card.card_id,
          holder::core::card_tags(card.card_type, record.tags, record.body),
          change.current ? card.updated_at : card.created_at
      );
      milestone_repo_.replace_for_card(card.project_id, card.card_id, record.milestones);
    }
  }
  commit_project_mutation(*fs_, *git_, project, tx, paths, renames, writes, message);
}

void CardStore::trash(const std::string& card_id, long long deleted_at, TrashChildren children) {
  auto card = card_repo_.get(card_id);
  if (!card) throw std::runtime_error("card not found: " + card_id);
  const auto project = require_project(card->project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  card = card_repo_.get(card_id);
  if (!card) throw std::runtime_error("card not found: " + card_id);
  if (card->deleted_at) throw std::runtime_error("card already deleted");
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto trashed = [&](const holder::model::Card& live) {
    auto change = placement_change(project, live);
    change.target.card.deleted_at = deleted_at;
    change.target.card.updated_at = deleted_at;
    return change;
  };
  if (children == TrashChildren::Promote && card->card_type != kThreadCardType) {
    auto change = trashed(*card);
    const auto placements = promoted_card_children(card_repo_, *card, deleted_at);
    apply_card_changes(
        project,
        *card,
        std::move(change.target),
        placements,
        "Delete card " + called(project, *card)
    );
    return;
  }

  // Walk the whole subtree, through already-trashed cards, collecting live descendants.
  std::map<std::string, std::vector<holder::model::Card>> by_parent;
  for (auto& c : card_repo_.list_all(project.project_id))
    if (c.parent_card_id) by_parent[*c.parent_card_id].push_back(std::move(c));
  std::vector<CardChange> changes{trashed(*card)};
  std::set<std::string> visited{card_id};
  std::vector<std::string> pending{card_id};
  while (!pending.empty()) {
    const auto parent = pending.back();
    pending.pop_back();
    for (const auto& child : by_parent[parent]) {
      if (!visited.insert(child.card_id).second) continue;
      pending.push_back(child.card_id);
      if (!child.deleted_at) changes.push_back(trashed(child));
    }
  }
  const auto descendants = changes.size() - 1;
  apply_card_changes(
      project,
      std::move(changes),
      descendants == 0
          ? "Delete card " + called(project, *card)
          : "Delete card " + called(project, *card) + " and " + std::to_string(descendants) +
                (descendants == 1 ? " descendant" : " descendants")
  );
}

HierarchyRepairPlan CardStore::plan_hierarchy_repair(const std::string& project_id) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  return holder::card::plan_hierarchy_repair(card_repo_, project_id, 0);
}

HierarchyRepairPlan CardStore::repair_hierarchy(
    const std::string& project_id,
    long long updated_at
) {
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  auto plan = holder::card::plan_hierarchy_repair(card_repo_, project_id, updated_at);
  if (plan.placements.empty()) return plan;
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);

  // Plan again around each damaged card found, as its file can't be given a new place.
  std::set<std::string> damaged;
  std::vector<CardChange> changes;
  for (bool complete = false; !complete;) {
    complete = true;
    changes.clear();
    std::optional<holder::model::CardFileError> problem;
    for (const auto& card : plan.placements) {
      try {
        changes.push_back(placement_change(project, card));
      } catch (const holder::model::CardFileError& error) {
        // Planned around already, so there is no other place to try.
        if (!damaged.insert(card.card_id).second) throw;
        spdlog::warn("Hierarchy repair works around a damaged card: {}", error.what());
        if (!problem) problem = error;
        complete = false;
      }
    }
    if (complete) break;
    plan = holder::card::plan_hierarchy_repair(card_repo_, project_id, updated_at, damaged);
    if (plan.moved_card_ids.empty()) throw *problem;
  }
  const auto moved = plan.moved_card_ids.size();
  apply_card_changes(
      project,
      std::move(changes),
      "Repair card hierarchy: " + std::to_string(moved) +
          (moved == 1 ? " hidden card made reachable" : " hidden cards made reachable")
  );
  return plan;
}

void CardStore::restore(const std::string& card_id, long long updated_at) {
  auto card = card_repo_.get(card_id);
  if (!card) throw std::runtime_error("card not found: " + card_id);
  const auto project = require_project(card->project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  card = card_repo_.get(card_id);
  if (!card) throw std::runtime_error("card not found: " + card_id);
  if (!card->deleted_at) throw std::runtime_error("card is not deleted");
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id) &&
      card->rel_path != holder::core::card_trash_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto restored = [&](const holder::model::Card& trashed) -> CardChange {
    const auto source = git_->repo_dir() / holder::core::card_trash_rel_path(trashed.card_id);
    if (!fs_->exists(source)) throw std::runtime_error("card content missing");
    auto parsed = holder::core::parse_card_for_change(
        decode_card_blob(project, fs_->read_file(source)),
        trashed
    );
    parsed.card = trashed;
    parsed.card.deleted_at.reset();
    parsed.card.updated_at = updated_at;
    parsed.links = link_repo_.list_outgoing(trashed.project_id, trashed.card_id);
    return {trashed, std::move(parsed)};
  };
  // Nothing shows a reply without its conversation, so that comes back too.
  if (card->card_type == kAiCardType && card->parent_card_id) {
    auto parent = card_repo_.get(*card->parent_card_id);
    if (parent && parent->deleted_at && parent->card_type == kThreadCardType &&
        parent->project_id == card->project_id)
      card = std::move(parent);
  }
  std::vector<CardChange> changes{restored(*card)};
  for (const auto& placed :
       restored_card_placement(card_repo_, changes.front().target.card, updated_at))
    changes.push_back(placement_change(project, placed));
  if (card->card_type == kThreadCardType) {
    for (const auto& child : card_repo_.list_children(card->project_id, card->card_id))
      if (child.deleted_at && (child.deleted_at == card->deleted_at || child.card_id == card_id))
        changes.push_back(restored(child));
  }
  apply_card_changes(project, std::move(changes), "Restore card " + called(project, *card));
}

void CardStore::restore_version(
    const std::string& card_id,
    const std::string& historical_oid,
    long long updated_at
) {
  if (historical_oid.empty()) throw std::invalid_argument("historical_oid is required");
  auto current_opt = card_repo_.get(card_id);
  if (!current_opt.has_value()) {
    throw std::runtime_error("card not found: " + card_id);
  }
  const auto project = require_project(current_opt->project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  current_opt = card_repo_.get(card_id);
  if (!current_opt) throw std::runtime_error("card not found: " + card_id);
  const auto& current = *current_opt;
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);
  const std::string expected = holder::core::card_rel_path(card_id);
  if (current.rel_path != expected &&
      !(current.deleted_at && current.rel_path == holder::core::card_trash_rel_path(card_id))) {
    throw std::runtime_error("card rel_path does not match card_id");
  }

  holder::git::GitRepo history_repo;
  history_repo.open_existing(path_from_utf8(project.root_path));
  auto raw = history_repo.read_blob_at(historical_oid, expected);
  const bool historical_is_trash = !raw.has_value();
  if (!raw.has_value()) {
    raw = history_repo.read_blob_at(historical_oid, holder::core::card_trash_rel_path(card_id));
  }
  if (!raw.has_value()) throw std::runtime_error("historical card content is missing");

  const auto plain = decode_card_blob(project, *raw);
  if (plain.find('\0') != std::string::npos) {
    throw std::runtime_error("historical card content is binary");
  }
  auto parsed = holder::core::parse_card_file(plain);
  if (!parsed.has_front_matter || parsed.card.card_id != card_id ||
      parsed.card.project_id != current.project_id) {
    throw std::runtime_error("historical card content is malformed");
  }

  auto restored = parsed.card;
  restored.card_id = current.card_id;
  restored.project_id = current.project_id;
  restored.rel_path = expected;
  restored.created_at = current.created_at;
  restored.updated_at = updated_at;
  restored.deleted_at = historical_is_trash ? std::optional<long long>{updated_at}
                                            : std::optional<long long>{};
  for (auto& link : parsed.links) {
    link.project_id = restored.project_id;
    link.from_card_id = restored.card_id;
  }
  for (auto& milestone : parsed.milestones) {
    milestone.project_id = restored.project_id;
    milestone.card_id = restored.card_id;
    milestone.updated_at = updated_at;
  }

  auto placements = restored.deleted_at ? promoted_card_children(card_repo_, current, updated_at)
                                        : restored_card_placement(card_repo_, restored, updated_at);
  parsed.card = restored;
  apply_card_changes(
      project,
      current,
      std::move(parsed),
      placements,
      "Restore card " + called(project, restored)
  );
}

void CardStore::hard_delete(
    const std::string& card_id,
    const std::optional<std::string>& expected_project_id
) {
  using holder::model::TrashPurgeError;
  const auto card_opt = card_repo_.get(card_id);
  if (!card_opt.has_value()) {
    throw TrashPurgeError(TrashPurgeError::Kind::NotFound, "card not found: " + card_id);
  }
  if (expected_project_id && card_opt->project_id != *expected_project_id) {
    throw TrashPurgeError(TrashPurgeError::Kind::NotFound, "card not found in project: " + card_id);
  }
  const auto project = require_project(card_opt->project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  const auto current = card_repo_.get(card_id);
  if (!current.has_value() || current->project_id != project.project_id ||
      (expected_project_id && current->project_id != *expected_project_id)) {
    throw TrashPurgeError(TrashPurgeError::Kind::NotFound, "card not found in project: " + card_id);
  }
  if (!current->deleted_at.has_value()) {
    throw TrashPurgeError(TrashPurgeError::Kind::NotTrashed, "card is not deleted");
  }
  purge(project, {*current});
}

void CardStore::empty_trash(const std::string& project_id) {
  const auto trashed = [&] {
    auto cards = card_repo_.list_all(project_id);
    std::erase_if(cards, [](const auto& card) {
      return !card.deleted_at;
    });
    return cards;
  };
  if (trashed().empty()) return;
  const auto project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  // Read again under the lock: a card may have been restored meanwhile.
  const auto cards = trashed();
  if (!cards.empty()) purge(project, cards);
}

void CardStore::purge(
    const holder::model::Project& project,
    std::vector<holder::model::Card> cards
) {
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url.has_value()) git_->set_remote("origin", *project.git_remote_url);

  std::set<std::string> ids;
  for (const auto& card : cards)
    ids.insert(card.card_id);
  const auto asked_for = cards.size();
  for (std::size_t i = 0; i < asked_for; ++i) {
    if (cards[i].card_type != kThreadCardType) continue;
    for (auto& reply : card_repo_.list_children(project.project_id, cards[i].card_id))
      if (reply.deleted_at && reply.card_type == kAiCardType && ids.insert(reply.card_id).second)
        cards.push_back(std::move(reply));
  }

  // Other cards' files stay as they are, even if they name a purged card: see needs_its_target.
  std::vector<std::string> deletions;
  for (const auto& card : cards) {
    const auto path = holder::core::card_trash_rel_path(card.card_id);
    holder::core::require_no_link_below(git_->repo_dir(), path);
    if (fs_->exists(git_->repo_dir() / path)) deletions.push_back(path);
    if (card.card_type != kThreadCardType || card.card_id.size() < 4) continue;
    const auto state = holder::core::thread_state_rel_path(card.card_id);
    holder::core::require_no_link_below(git_->repo_dir(), state);
    if (fs_->exists(git_->repo_dir() / state)) deletions.push_back(state);
  }

  auto message = "Permanently delete card " + called(project, cards.front());
  if (asked_for > 1) message += " and " + std::to_string(asked_for - 1) + " more";

  holder::platform::Tx tx(db_);
  for (const auto& card : cards) {
    link_repo_.delete_links_from(project.project_id, card.card_id);
    link_repo_.delete_links_to_typed(project.project_id, card.card_id, "card");
    tag_repo_.delete_tags_for_card(project.project_id, card.card_id);
    milestone_repo_.delete_for_card(project.project_id, card.card_id);
    for (const auto& child : card_repo_.list_children(project.project_id, card.card_id))
      card_repo_.move(child.card_id, std::nullopt, child.sort_key, child.updated_at);
    card_repo_.remove(card.card_id);
  }
  commit_project_mutation(*fs_, *git_, project, tx, deletions, {}, {}, message, deletions);
}

std::optional<holder::model::Card> CardStore::get(const std::string& card_id) const {
  return card_repo_.get(card_id);
}

std::optional<CardText> CardStore::get_text(const holder::model::Card& card) {
  const auto project = require_project(card.project_id);
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_or_init(path_from_utf8(project.root_path));
  return read_card_text_under(*fs_, git_->repo_dir(), project, card, true);
}

std::optional<std::string> CardStore::get_content(const holder::model::Card& card) {
  auto text = get_text(card);
  if (!text) return std::nullopt;
  return std::move(text->content);
}

CompleteCardPage CardStore::list_complete_page(
    const std::string& project_id,
    const std::optional<std::string>& after_card_id,
    int limit
) {
  if (limit <= 0) {
    throw std::invalid_argument("limit must be positive");
  }

  const auto project = require_project(project_id);
  // Match every existing CardStore operation's lock order: resolve the project first, then
  // acquire the per-repository guard before repository, filesystem, or card-row work.
  auto operation = git_->lock_operation(path_from_utf8(project.root_path));
  git_->open_or_init(path_from_utf8(project.root_path));

  auto metadata = card_repo_.list_page_by_card_id(project_id, after_card_id, limit + 1);
  CompleteCardPage page;
  if (metadata.size() > static_cast<std::size_t>(limit)) {
    metadata.resize(static_cast<std::size_t>(limit));
    page.next_cursor = metadata.back().card_id;
  }

  page.cards.reserve(metadata.size());
  for (auto& card : metadata) {
    auto text = read_card_text_locked(*fs_, *git_, project, card);
    if (!text.has_value()) {
      throw std::runtime_error("card content missing: " + card.card_id);
    }
    page.cards.push_back({std::move(card), std::move(*text)});
  }
  return page;
}

CollectionCardPage CardStore::list_collection_page(
    const std::string& project_id,
    const CardPageQuery& query,
    int limit,
    bool include_content
) {
  CollectionCardPage page;
  page.next_cursor = visit_collection_page(
      project_id,
      query,
      limit,
      include_content,
      [&](holder::model::Card&& card, CardText&& text) {
        page.cards.push_back({std::move(card), std::move(text)});
      }
  );
  return page;
}

std::optional<CardPageCursor> CardStore::visit_collection_page(
    const std::string& project_id,
    const CardPageQuery& query,
    int limit,
    bool include_content,
    const std::function<void(holder::model::Card&&, CardText&&)>& visit
) {
  if (limit <= 0 || limit > 1000) throw std::invalid_argument("limit must be between 1 and 1000");
  std::optional<holder::model::Project> project;
  // Metadata selection needs neither repository access nor card bodies.
  auto read = [&]() {
    auto metadata = card_repo_.list_collection_page(project_id, query, limit + 1);
    std::optional<CardPageCursor> next_cursor;
    if (metadata.size() > static_cast<std::size_t>(limit)) {
      metadata.resize(static_cast<std::size_t>(limit));
      const auto& last = metadata.back();
      next_cursor = page_cursor_after(last);
    }
    for (auto& card : metadata) {
      CardText text;
      if (include_content) {
        auto found = read_card_text_locked(*fs_, *git_, *project, card);
        if (!found) throw std::runtime_error("card content missing: " + card.card_id);
        text = std::move(*found);
      }
      visit(std::move(card), std::move(text));
    }
    return next_cursor;
  };
  if (!include_content) return read();
  project = require_project(project_id);
  auto operation = git_->lock_operation(path_from_utf8(project->root_path));
  git_->open_or_init(path_from_utf8(project->root_path));
  return read();
}

TagResult CardStore::add_tag(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& tag,
    long long updated_at
) {
  return change_tag(project_id, card_id, tag, true, updated_at);
}

TagResult CardStore::remove_tag(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& tag,
    long long updated_at
) {
  return change_tag(project_id, card_id, tag, false, updated_at);
}

TagResult CardStore::change_tag(
    const std::string& project_id,
    const std::string& card_id,
    const std::string& tag,
    bool add,
    long long updated_at
) {
  if (!holder::core::is_valid_tag(tag)) return TagResult::InvalidTag;
  const auto owner = project_repo_.get(project_id);
  if (!owner) return TagResult::CardNotFound;

  auto operation = git_->lock_operation(path_from_utf8(owner->root_path));
  // Recover any pending card mutation before checking the current card row.
  const auto project = require_project(project_id);
  const auto card = card_repo_.find_by_id(project_id, card_id, holder::model::CardScope::Live);
  if (!card) return TagResult::CardNotFound;
  git_->open_for_writing(path_from_utf8(project.root_path));
  if (project.git_remote_url) git_->set_remote("origin", *project.git_remote_url);
  if (card->rel_path != holder::core::card_rel_path(card_id))
    throw std::runtime_error("card rel_path does not match card_id");
  const auto path = git_->repo_dir() / card->rel_path;
  if (!fs_->exists(path)) return TagResult::ContentMissing;
  auto target =
      holder::core::parse_card_for_change(decode_card_blob(project, fs_->read_file(path)), *card);

  const auto normalized = holder::core::normalize_tag(tag);
  const auto written = holder::core::card_tags(card->card_type, {}, target.body);
  const bool in_text = std::ranges::find(written, normalized) != written.end();
  const auto listed = std::ranges::find(target.tags, normalized);
  if (add) {
    if (in_text || listed != target.tags.end()) return TagResult::Unchanged;
    target.tags.push_back(normalized);
  } else {
    if (in_text) return TagResult::WrittenInText;
    if (listed == target.tags.end()) return TagResult::Unchanged;
    target.tags.erase(listed);
  }
  target.card = *card;
  target.card.updated_at = updated_at;
  apply_card_changes(
      project,
      *card,
      std::move(target),
      {},
      "Update card " + called(project, *card)
  );
  return TagResult::Changed;
}

} // namespace holder::card
