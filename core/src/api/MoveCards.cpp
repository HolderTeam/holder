// Moving a card, with the cards below it, to another project (contract/interface/cards).
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CoreErrors.h"

#include "capi/Context.h"
#include "capi/StorageProviders.h"
#include "card/CardFrontMatter.h"
#include "card/CardReferenceResolver.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "card/CardTypes.h"
#include "card/LinkRepo.h"
#include "git/RepoLocks.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "platform/Db.h"
#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/AssetImportService.h"
#include "resource/AssetLookup.h"
#include "resource/LocationBindingStore.h"
#include "resource/LocationRepo.h"
#include "resource/LocationStore.h"
#include "resource/ResourceRepo.h"
#include "resource/ResourceStore.h"
#include "resource/StorageProvider.h"

#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <algorithm>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace holder::contract {
namespace {

using holder::card::BatchCardInput;
using holder::model::Project;
using holder::model::ResourceBundle;

constexpr std::string_view kResourceUri = "holder://resource/";

Project find_project(holder_context& context, const std::string& project_id) {
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("project not found: " + project_id);
  return *project;
}

// The cards that move, as their files have them now.
struct Leaving {
  std::vector<BatchCardInput> cards; // Parents first.
  std::set<std::string> resources;
  std::set<std::string> people;
};

void note_resources_in(const std::string& text, std::set<std::string>& resources) {
  for (auto at = text.find(kResourceUri); at != std::string::npos;
       at = text.find(kResourceUri, at + 1)) {
    const auto start = at + kResourceUri.size();
    const auto end = std::min(text.find_first_not_of("0123456789abcdef-", start), text.size());
    if (end > start) resources.insert(text.substr(start, end - start));
  }
}

BatchCardInput read_leaving(
    const Project& from,
    const holder::model::Card& card,
    const std::optional<std::string>& parent,
    Leaving& leaving
) {
  if (card.card_type == holder::card::kScriptCardType)
    throw Conflict("a script can't move to another project");
  if (card.card_type)
    throw Conflict("a conversation with the Assistant can't move to another project");
  const auto raw = holder::core::RealFs().read_file(
      std::filesystem::path(from.root_path) / card.rel_path
  );
  const auto text = from.privacy_mode == "encrypted_git" ? holder::privacy::decrypt_project_blob(
                                                               from.project_id,
                                                               from.project_key_id.value_or(""),
                                                               raw
                                                           )
                                                         : raw;
  auto file = holder::core::parse_card_for_change(text, card);

  BatchCardInput out;
  out.card_id = card.card_id;
  out.title = file.card.title.empty() ? card.title : file.card.title;
  out.written_by_ai = holder::core::written_by_ai(file);
  out.content = std::move(file.body);
  out.created_at = card.created_at;
  out.updated_at = card.updated_at;
  out.parent_card_id = parent;
  if (parent) out.sort_key = card.sort_key;
  out.tags = std::move(file.tags);
  out.other_fields = std::move(file.other_fields);
  for (auto& link : file.links) {
    if (link.to_type == "identity") leaving.people.insert(link.to_card_id);
    if (link.to_type == "resource") leaving.resources.insert(link.to_card_id);
    out.links.push_back(std::move(link));
  }
  for (auto& milestone : file.milestones) {
    for (const auto& person : milestone.people)
      leaving.people.insert(person.identity_id);
    milestone.people.clear();
    out.milestones.push_back(std::move(milestone));
  }
  note_resources_in(out.content, leaving.resources);
  return out;
}

Leaving read_leaving(holder_context& context, const Project& from, const std::string& card_id) {
  auto store = card_store(context);
  const auto top = live_card(store, from.project_id, card_id);
  std::map<std::string, std::vector<holder::model::Card>> below;
  for (auto& card : holder::card::CardRepo(context.db).list_all(from.project_id))
    if (card.parent_card_id) below[*card.parent_card_id].push_back(std::move(card));

  Leaving out;
  out.cards.push_back(read_leaving(from, top, std::nullopt, out));
  // Goes on through cards in the trash, like trashing a card with everything below it. A card
  // under one of those goes under the nearest card that moves.
  std::vector<std::pair<std::string, std::string>> pending{{card_id, card_id}};
  std::set<std::string> visited{card_id};
  for (std::size_t at = 0; at < pending.size(); ++at) {
    const auto [parent, moving_parent] = pending[at];
    for (const auto& card : below[parent]) {
      if (!visited.insert(card.card_id).second) continue;
      if (!card.deleted_at) out.cards.push_back(read_leaving(from, card, moving_parent, out));
      pending.emplace_back(card.card_id, card.deleted_at ? moving_parent : card.card_id);
    }
  }
  // Links to cards that stay behind now lead to another project.
  for (auto& card : out.cards) {
    std::erase_if(card.links, [&](const auto& link) {
      return link.kind == holder::model::kConflictCopyLinkKind &&
             !visited.contains(link.to_card_id);
    });
    for (auto& link : card.links) {
      if (link.to_type != "card") continue;
      const bool local = link.target_project_id.value_or(from.project_id) == from.project_id;
      if (!local) continue;
      const bool moves = std::ranges::any_of(out.cards, [&](const auto& other) {
        return other.card_id == link.to_card_id;
      });
      if (moves)
        link.target_project_id.reset();
      else
        link.target_project_id = from.project_id;
    }
  }
  return out;
}

// The attached files, stored again for the project the cards move to. Whatever was stored is
// removed again unless the move goes through.
class Attachments {
 public:
  Attachments(
      holder_context& context,
      const Project& from,
      const Project& to,
      std::optional<std::string> location_id
  )
      : context_(context),
        from_(from),
        to_(to),
        location_id_(std::move(location_id)) {}

  Attachments(const Attachments&) = delete;
  Attachments& operator=(const Attachments&) = delete;

  ~Attachments() {
    if (kept_) return;
    for (const auto& [provider, key] : stored_) {
      try {
        provider->remove(key);
      } catch (const std::exception& error) {
        spdlog::warn("Can't remove a file stored for a move that failed: {}", error.what());
      }
    }
  }

  bool has(const std::set<std::string>& resources) const {
    return std::ranges::all_of(resources, [&](const auto& id) {
      return seen_.contains(id);
    });
  }

  // Fetches and stores files, so not with a project locked.
  void copy(const std::set<std::string>& resources) {
    for (const auto& id : resources)
      if (seen_.insert(id).second) copy_one(id);
  }

  // With both projects locked.
  void save() {
    holder::resource::ResourceStore store(context_.db, nullptr, context_.git);
    for (const auto& [old_id, new_id] : ids_)
      if (!to_save_.contains(new_id) && !store.get(new_id))
        throw Conflict("a file in the other project was removed while the card was being moved");
    if (new_location_)
      holder::resource::LocationStore(context_.db, nullptr, context_.git).put(*new_location_);
    for (const auto& [id, bundle] : to_save_) {
      store.put(bundle);
      saved_.push_back(id);
    }
  }

  // Takes back what save() did.
  void undo() noexcept {
    for (const auto& id : saved_) {
      try {
        holder::resource::ResourceStore(context_.db, nullptr, context_.git).remove(id);
      } catch (const std::exception& error) {
        spdlog::warn("Can't take back a file's record after a failed move: {}", error.what());
        kept_ = true; // Its record still names the file.
      }
    }
    saved_.clear();
  }

  void keep() { kept_ = true; }
  const std::map<std::string, std::string>& ids() const { return ids_; }

 private:
  void copy_one(const std::string& resource_id) {
    const auto bundle = holder::resource::ResourceRepo(context_.db).get_bundle(resource_id);
    if (!bundle || bundle->resource.project_id != from_.project_id) return;
    // Text read from a file, and its translations, are made again where the file is.
    if (bundle->resource.type == "extraction" ||
        bundle->resource.type == holder::resource::translation_resource_type)
      return;
    if (bundle->assets.size() == 1) {
      const auto same =
          holder::resource::ResourceRepo(context_.db)
              .find_by_asset_hash(to_.project_id, bundle->assets.front().plaintext_sha256);
      // One that is only on this device can't stand in for one that other devices can fetch.
      if (same && (others_can_fetch({to_.project_id, same->assets.front()}) ||
                   !others_can_fetch({from_.project_id, bundle->assets.front()}))) {
        ids_[resource_id] = same->resource.resource_id;
        return;
      }
    }
    auto copy = *bundle;
    copy.resource.resource_id = holder::identity::uuid_v4();
    copy.resource.project_id = to_.project_id;
    copy.assets.clear();
    for (const auto& asset : bundle->assets)
      copy.assets.push_back(copy_file(asset, copy.resource.resource_id));
    ids_[resource_id] = copy.resource.resource_id;
    to_save_.emplace(copy.resource.resource_id, std::move(copy));
  }

  holder::model::Asset copy_file(
      const holder::model::Asset& asset,
      const std::string& new_resource_id
  ) {
    const holder::resource::SelectedAsset selected{from_.project_id, asset};
    const auto location = destination(selected);
    const bool is_new = new_location_ && location.location_id == new_location_->location_id;
    std::string problem = "it isn't stored anywhere";
    for (const auto& placement : asset.placements) {
      const auto source = selected.find_location(context_.db, placement);
      if (!source) continue;
      try {
        // The one it comes from first, so that a problem there is what the person is told.
        const auto from_provider = open(*source, nullptr);
        const auto provider = open(location, is_new ? &*source : nullptr);
        auto copied = holder::resource::AssetImportService(
                          context_.db,
                          context_.host_storage.open
                              ? context_.host_storage.staging_root
                              : context_.data_dir / "server" / "asset-staging",
                          holder::identity::uuid_v4,
                          nullptr,
                          context_.git
        )
                          .copy(
                              selected,
                              placement,
                              *from_provider,
                              to_,
                              location,
                              *provider,
                              new_resource_id,
                              now_epoch_seconds()
                          );
        stored_.emplace_back(provider, copied.placements.front().object_key);
        return copied;
      } catch (const std::exception& error) {
        problem = error.what();
      }
    }
    throw Conflict(
        "nothing was moved, because the attached file “" + asset.original_filename +
        "” can't be copied: " + problem
    );
  }

  std::shared_ptr<holder::resource::StorageProvider> open(
      const holder::model::Location& location,
      const holder::model::Location* same_place_as
  ) {
    if (context_.host_storage.open) return context_.host_storage.open(location, same_place_as);
    return holder::capi::storage_provider(context_, location.provider);
  }

  bool others_can_fetch(const holder::resource::SelectedAsset& selected) const {
    return std::ranges::any_of(selected.asset.placements, [&](const auto& placement) {
      const auto location = selected.find_location(context_.db, placement);
      return location && location->provider != "local_directory";
    });
  }

  // Where the other project keeps its files.
  holder::model::Location destination(const holder::resource::SelectedAsset& selected) {
    const holder::resource::LocationRepo locations(context_.db);
    if (location_id_) {
      const auto chosen = locations.get(*location_id_);
      if (!chosen || chosen->project_id != to_.project_id)
        throw NotFound("storage location not found in project: " + *location_id_);
      return *chosen;
    }
    // A file that is only on this device can stay so. One that other devices can fetch would
    // quietly be out of their reach there.
    const bool only_here = !others_can_fetch(selected);
    if (const auto known = locations_.find(only_here); known != locations_.end())
      return known->second;
    auto all = locations.list(to_.project_id);
    const bool has_some = !all.empty();
    if (!only_here)
      std::erase_if(all, [](const auto& location) {
        return location.provider == "local_directory";
      });
    if (all.size() > 1 && context_.secret_store) {
      const auto preferred =
          holder::resource::LocationBindingStore(*context_.secret_store).preferred(to_.project_id);
      const auto place = std::ranges::find_if(all, [&](const auto& location) {
        return location.location_id == preferred;
      });
      if (place != all.end()) return locations_.emplace(only_here, *place).first->second;
    }
    if (all.size() > 1)
      throw Conflict("the other project keeps files in several places, so say which one to use");
    if (all.size() == 1) return locations_.emplace(only_here, all.front()).first->second;
    if (has_some)
      throw Conflict(
          "the other project keeps files only on this device, where your other devices couldn't "
          "fetch this card's, so choose another place first"
      );
    if (!only_here)
      throw Conflict("the other project has nowhere to keep attached files, so choose that first");
    const auto now = now_epoch_seconds();
    new_location_ = holder::model::Location{
        holder::identity::uuid_v4(),
        to_.project_id,
        "This device",
        "local_directory",
        {},
        now,
        now
    };
    return locations_.emplace(only_here, *new_location_).first->second;
  }

  holder_context& context_;
  const Project& from_;
  const Project& to_;
  std::optional<std::string> location_id_;
  std::map<bool, holder::model::Location> locations_; // By whether the file is only here.
  std::optional<holder::model::Location> new_location_;
  std::set<std::string> seen_;
  std::map<std::string, std::string> ids_;
  std::map<std::string, ResourceBundle> to_save_;
  std::vector<std::string> saved_;
  std::vector<std::pair<std::shared_ptr<holder::resource::StorageProvider>, std::string>> stored_;
  bool kept_ = false;
};

void rename_resources(std::string& text, const std::map<std::string, std::string>& ids) {
  for (const auto& [before, after] : ids) {
    const auto old_uri = std::string(kResourceUri) + before;
    const auto new_uri = std::string(kResourceUri) + after;
    for (auto at = text.find(old_uri); at != std::string::npos;
         at = text.find(old_uri, at + new_uri.size()))
      text.replace(at, old_uri.size(), new_uri);
  }
}

std::string lowercase(std::string text) {
  for (auto& c : text)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return text;
}

// Calls use(at, size, reference) for what is between the brackets of each [[link]] in the text.
template <class Use> void each_text_link(const std::string& text, const Use& use) {
  for (auto at = text.find("[["); at != std::string::npos; at = text.find("[[", at)) {
    at += 2;
    const auto end = text.find_first_of("]\n", at);
    if (end == std::string::npos) return;
    if (end == at || text.compare(end, 2, "]]") != 0) continue;
    const auto first = text.find_first_not_of(" \t", at);
    if (first >= end) continue;
    const auto last = text.find_last_not_of(" \t", end - 1);
    use(at, end - at, text.substr(first, last + 1 - first));
  }
}

// [[Links]] in cards' text, by title or ID. Unlike others, they can only lead to their own project.
class TextLinks {
 public:
  TextLinks(holder_context& context, const Project& from, const Project& to, const Leaving& leaving)
      : context_(context),
        cards_(context.db),
        from_(from),
        to_(to) {
    for (const auto& card : leaving.cards) {
      moving_.insert(card.card_id);
      titles_.insert(lowercase(card.title));
    }
  }

  // Those by ID to a card that moves as well get its new ID. Returns how many lead to a card that
  // stays, or have a title that would find another card in the other project.
  int follow(std::string& text, const std::map<std::string, std::string>& ids) {
    int lost = 0;
    std::vector<std::tuple<std::size_t, std::size_t, std::string>> changes;
    each_text_link(text, [&](std::size_t at, std::size_t size, const std::string& reference) {
      const auto& found = resolve(reference);
      if (std::ranges::any_of(found.candidates, stays()) || (found.card && stays()(*found.card)))
        ++lost;
      else if (found.card && (found.match_kind == holder::card::CardReferenceMatchKind::FullId ||
                              found.match_kind == holder::card::CardReferenceMatchKind::IdPrefix))
        changes.emplace_back(at, size, ids.at(found.card->card_id));
      else if (found.card && title_is_taken(reference, *found.match_kind))
        ++lost;
    });
    for (const auto& [at, size, id] : std::views::reverse(changes))
      text.replace(at, size, id);
    return lost;
  }

  // How many in the cards that stay lead to one that moves.
  int count_in_cards_that_stay() {
    sqlite3_stmt* raw = nullptr;
    if (sqlite3_prepare_v2(
            context_.db.handle(),
            "SELECT c.card_id, f.body FROM cards_fts f JOIN cards c ON c.card_id = f.card_id "
            "WHERE f.project_id = ? AND c.deleted_at IS NULL AND instr(f.body, '[[') > 0;",
            -1,
            &raw,
            nullptr
        ) != SQLITE_OK)
      throw Error("can't look for links to the card");
    const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> rows(raw, sqlite3_finalize);
    sqlite3_bind_text(raw, 1, from_.project_id.c_str(), -1, SQLITE_TRANSIENT);
    const auto column = [&](int index) {
      const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(raw, index));
      return std::string(text ? text : "");
    };
    int lost = 0;
    while (sqlite3_step(raw) == SQLITE_ROW) {
      if (moving_.contains(column(0))) continue;
      each_text_link(column(1), [&](std::size_t, std::size_t, const std::string& reference) {
        if (!may_lead_to_one_that_moves(reference)) return;
        const auto& found = resolve(reference);
        if (found.card && !stays()(*found.card)) ++lost;
      });
    }
    return lost;
  }

 private:
  std::function<bool(const holder::model::Card&)> stays() const {
    return [this](const auto& card) {
      return !moving_.contains(card.card_id);
    };
  }

  bool title_is_taken(
      const std::string& reference,
      holder::card::CardReferenceMatchKind match_kind
  ) {
    using enum holder::card::CardReferenceMatchKind;
    const auto there = holder::card::CardReferenceResolver(cards_)
                           .resolve(to_.project_id, reference, holder::model::CardScope::Live);
    // An exact title comes before one that only differs in case.
    return there.status != holder::card::CardReferenceStatus::NotFound &&
           !(match_kind == ExactTitle && there.match_kind == TitleIgnoringCase);
  }

  // Saves looking up every link in a large project.
  bool may_lead_to_one_that_moves(const std::string& reference) const {
    const auto wanted = lowercase(reference);
    return titles_.contains(wanted) ||
           std::ranges::any_of(
               wanted,
               [](char c) {
                 return static_cast<unsigned char>(c) > 127; // Core compares these its own way.
               }
           ) ||
           std::ranges::any_of(moving_, [&](const auto& id) {
             return id.starts_with(wanted);
           });
  }

  const holder::card::CardReferenceResult& resolve(const std::string& reference) {
    const auto known = found_.find(reference);
    if (known != found_.end()) return known->second;
    return found_
        .emplace(
            reference,
            holder::card::CardReferenceResolver(cards_)
                .resolve(from_.project_id, reference, holder::model::CardScope::Live)
        )
        .first->second;
  }

  holder_context& context_;
  holder::card::CardRepo cards_;
  const Project& from_;
  const Project& to_;
  std::set<std::string> moving_;
  std::set<std::string> titles_;
  std::map<std::string, holder::card::CardReferenceResult> found_;
};

// Links from every other project follow the cards too. The cards have moved by now, so one that
// can't be changed is left with its link to the original.
void follow_from_elsewhere(holder_context& context, const holder::card::MovedCards& moved) {
  for (const auto& project : holder::project::ProjectRepo(context.db).list()) {
    if (project.project_id == moved.from_project_id) continue;
    try {
      card_store(context).follow_moved_cards(project.project_id, moved, now_epoch_seconds());
    } catch (const std::exception& error) {
      spdlog::warn(
          "Links in project {} can't follow moved cards: {}",
          project.project_id,
          error.what()
      );
    }
  }
}

// People credited on the attached files. Those credits stay behind as well.
void note_people_on_files(
    holder_context& context,
    const Project& from,
    const std::map<std::string, std::string>& files,
    std::set<std::string>& people
) {
  holder::identity::IdentityStore identities(context.db, context.git);
  for (const auto& [id, _] : files) {
    if (!holder::resource::ResourceRepo(context.db).get_bundle(id)) continue; // Removed just now.
    for (const auto& claim : identities.attributions(
             from.project_id,
             {"resource", id},
             std::nullopt,
             "",
             std::numeric_limits<int>::max()
         ))
      if (const auto* person = std::get_if<holder::model::ClaimRelationship>(&claim.value))
        people.insert(person->target.object_id);
  }
}

CardsMoved move_to_project(
    holder_context& context,
    const std::string& project_id,
    const std::string& card_id,
    const CardMoveToProject& move
) {
  const auto from = find_project(context, project_id);
  const auto to = find_project(context, move.project_id);
  if (from.project_id == to.project_id) throw InvalidMove("the card is in that project already");
  require_read(context, from.project_id);
  require_read(context, to.project_id);

  Attachments attachments(context, from, to, move.location_id);
  auto leaving = [&] {
    const holder::git::TwoRepoLocks locked(from.root_path, to.root_path);
    return read_leaving(context, from, card_id);
  }();
  for (int tries = 0; tries < 3; ++tries) {
    attachments.copy(leaving.resources);
    holder::card::MovedCards moved{from.project_id, to.project_id, {}};
    CardsMoved out;
    {
      // Nothing can be saved to either from here until the originals are in the trash.
      const holder::git::TwoRepoLocks locked(from.root_path, to.root_path);
      const auto now_to = find_project(context, to.project_id);
      if (now_to.root_path != to.root_path || now_to.privacy_mode != to.privacy_mode ||
          now_to.project_key_id != to.project_key_id)
        throw Conflict("the other project changed while the card was being moved");
      leaving = read_leaving(context, from, card_id);
      if (!attachments.has(leaving.resources)) continue; // Something was just attached.
      std::map<std::string, std::string> new_ids;
      for (const auto& card : leaving.cards)
        new_ids[card.card_id] = holder::identity::generate_id(now_to.id_scheme);
      note_people_on_files(context, from, attachments.ids(), leaving.people);
      TextLinks text_links(context, from, to, leaving);
      auto text_links_lost = text_links.count_in_cards_that_stay();
      for (auto& card : leaving.cards) {
        rename_resources(card.content, attachments.ids());
        text_links_lost += text_links.follow(card.content, new_ids);
      }

      std::vector<holder::card::BatchCardPlacement> places;
      for (const auto& card : leaving.cards)
        places.push_back({card.card_id, card.parent_card_id, card.sort_key});
      auto store = card_store(context);
      try {
        attachments.save();
        moved.ids = store.create_batch(
            to.project_id,
            places,
            [&](std::size_t at) -> const BatchCardInput& {
              return leaving.cards[at];
            },
            holder::identity::uuid_v4,
            places.size() == 1
                ? "Add a card from another project"
                : "Add " + std::to_string(places.size()) + " cards from another project",
            attachments.ids(),
            {},
            new_ids
        );
      } catch (...) {
        attachments.undo();
        throw;
      }
      attachments.keep();
      // Stopped before this, the cards are in both projects.
      try {
        store.follow_moved_cards(from.project_id, moved, now_epoch_seconds());
      } catch (...) {
        store.trash(
            moved.ids.at(card_id),
            now_epoch_seconds(),
            holder::card::TrashChildren::TrashSubtree
        );
        throw;
      }
      for (const auto& card : leaving.cards)
        out.moved.push_back({card.card_id, moved.ids.at(card.card_id)});
      out.people_left_behind.assign(leaving.people.begin(), leaving.people.end());
      out.text_links_left_behind = text_links_lost;
    }
    follow_from_elsewhere(context, moved);
    out.card = get_card(context, to.project_id, moved.ids.at(card_id));
    return out;
  }
  throw Conflict("files kept being attached to the card, so it wasn't moved");
}

} // namespace

CardsMoved move_card_to_project(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const CardMoveToProject& destination
) {
  return with_contract_errors([&] {
    return move_to_project(context, project_id, card_id, destination);
  });
}

} // namespace holder::contract
