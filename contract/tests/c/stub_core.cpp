// A stand-in for core: the Card operations over an in-memory map, enough to compile and run
// the generated C API end to end. Core's real implementation replaces this.
#include "Contract.h"

#include <algorithm>
#include <map>
#include <utility>
#include <string>
#include <vector>

struct holder_context {
  std::map<std::string, holder::contract::Card> cards;
  std::vector<holder::contract::Link> links;
  std::vector<holder::contract::Milestone> milestones;
  std::vector<holder::contract::Resource> resources;
  std::vector<holder::contract::ProjectStorageLocation> locations;
  std::vector<holder::contract::Project> projects;
  std::vector<std::pair<std::string, holder::contract::ProjectDevice>> devices;
  int next_id = 1;
};

struct holder_error {
  std::string message;
};

namespace holder::contract {

int detail::fail(holder_error** out_error, int code, const std::string& message) {
  if (out_error != nullptr) *out_error = new holder_error{message};
  return code;
}

// The card, live or in the trash, when it is in the project.
Card& card_in(holder_context& context, const std::string& project_id, const std::string& card_id) {
  auto it = context.cards.find(card_id);
  if (it == context.cards.end() || it->second.project_id != project_id) throw NotFound("card not found: " + card_id);
  return it->second;
}

Card& live_card(holder_context& context, const std::string& project_id, const std::string& card_id) {
  auto& card = card_in(context, project_id, card_id);
  if (card.deleted_at) throw NotFound("card not found: " + card_id);
  return card;
}

Card get_card(holder_context& context, std::string project_id, std::string card_id) {
  return live_card(context, project_id, card_id);
}

CardMetadata get_card_metadata(holder_context& context, std::string project_id, std::string card_id) {
  return live_card(context, project_id, card_id);
}

CardMetadata get_card_any_state(holder_context& context, std::string project_id, std::string card_id) {
  return card_in(context, project_id, card_id);
}

CardNeighbours get_card_neighbours(holder_context& context, std::string project_id, std::string card_id) {
  live_card(context, project_id, card_id);
  return {};
}

std::vector<CardBreadcrumb> get_card_breadcrumbs(holder_context& context, std::string project_id,
                                                 std::string card_id) {
  live_card(context, project_id, card_id);
  return {{CardBreadcrumbKind::Project, project_id, "Project"},
          {CardBreadcrumbKind::Card, card_id, "Thesis"}};
}

CardReferenceResolveData resolve_card_reference(holder_context& context,
                                                const CardReferenceResolveRequest& request) {
  (void)context;
  if (request.project_id != "p1") throw NotFound("project not found: " + request.project_id);
  if (request.reference == "c1")
    return {CardReferenceResolveDataStatus::Resolved, "full_id",
            CardReferenceCandidate{"c1", "Thesis", std::nullopt}, std::nullopt};
  if (request.reference == "ambiguous")
    return {CardReferenceResolveDataStatus::Ambiguous, "exact_title", std::nullopt,
            std::vector<CardReferenceCandidate>{{"c1", "Thesis", std::nullopt},
                                                {"c2", "Thesis", std::nullopt}}};
  return {CardReferenceResolveDataStatus::NotFound, std::nullopt, std::nullopt, std::nullopt};
}

CardReferenceCandidatePage list_card_reference_candidates(
    holder_context&, const CardReferenceCandidatesRequest&
) {
  return {{{"c3", "Thesis", std::nullopt}}, std::nullopt};
}

Page<CardListItem> list_cards(holder_context& context, std::string project_id, std::optional<ListCardsParent> parent,
                              std::optional<std::string> tag, ListCardsOrder order, std::int32_t limit,
                              std::optional<std::string> cursor, bool include_content, bool include_child_count,
                              std::optional<ListCardsCardType> card_type) {
  if (project_id != "p1") throw NotFound("project not found: " + project_id);
  std::vector<CardListItem> matching;
  for (const auto& [id, card] : context.cards) {
    if (card.deleted_at) continue;
    if (card_type && *card_type != ListCardsCardType::Any) continue;
    if (parent && std::holds_alternative<ListCardsParentRoots>(*parent) && card.parent_card_id) continue;
    if (parent && std::holds_alternative<std::string>(*parent) && card.parent_card_id != std::get<std::string>(*parent)) continue;
    if (tag && std::find(card.tags.begin(), card.tags.end(), *tag) == card.tags.end()) continue;
    CardListItem item{card, std::nullopt, std::nullopt, std::nullopt, std::nullopt};
    if (include_content) item.content = card.content;
    if (include_child_count) {
      item.child_count = static_cast<std::int32_t>(std::count_if(context.cards.begin(), context.cards.end(),
          [&](const auto& other) { return other.second.parent_card_id == card.card_id; }));
    }
    matching.push_back(item);
  }
  if (order == ListCardsOrder::UpdatedDesc) std::reverse(matching.begin(), matching.end());
  std::size_t start = cursor ? std::stoul(*cursor) : 0;
  Page<CardListItem> page;
  for (std::size_t i = start; i < matching.size() && page.items.size() < static_cast<std::size_t>(limit); ++i)
    page.items.push_back(matching[i]);
  if (start + page.items.size() < matching.size()) page.next_cursor = std::to_string(start + page.items.size());
  return page;
}

Card create_card(holder_context& context, std::string project_id, const NewCard& request) {
  if (project_id != "p1") throw NotFound("project not found: " + project_id);
  if (request.parent_card_id && !context.cards.contains(*request.parent_card_id))
    throw NotFound("parent not found: " + *request.parent_card_id);
  Card card;
  card.card_id = "c" + std::to_string(context.next_id++);
  card.project_id = project_id;
  card.title = request.title;
  card.rel_path = "cards/" + card.card_id + ".md";
  card.parent_card_id = request.parent_card_id;
  card.sort_key = request.sort_key.value_or(0.0);
  card.created_at = request.created_at.value_or(1793000000);
  card.updated_at = request.updated_at.value_or(card.created_at);
  card.content = request.content;
  card.revision = std::string(40, '0');
  if (card.content.find("#draft") != std::string::npos) {
    card.tags = {"draft"};
    auto at = static_cast<long long>(card.content.find("#draft"));
    card.tag_occurrences = {{"draft", at, at + 6}};
  }
  context.cards[card.card_id] = card;
  return card;
}

Card update_card(holder_context& context, std::string project_id, std::string card_id, const CardUpdate& update) {
  auto& card = live_card(context, project_id, card_id);
  if (update.title) card.title = *update.title;
  if (update.content) card.content = *update.content;
  if (update.parent_card_id) card.parent_card_id = *update.parent_card_id;
  if (update.sort_key) card.sort_key = *update.sort_key;
  if (update.updated_at) card.updated_at = *update.updated_at;
  return card;
}

KeptCardVersions keep_both_card_versions(
    holder_context& context, std::string project_id, std::string card_id, const CardVersionToKeep& version
) {
  auto& card = live_card(context, project_id, card_id);
  auto replaced = card;
  if (version.title) card.title = *version.title;
  card.content = version.content;
  return {card, std::move(replaced)};
}

Card trash_card(holder_context& context, std::string project_id, std::string card_id, TrashCardChildren children) {
  auto& card = live_card(context, project_id, card_id);
  card.deleted_at = children == TrashCardChildren::TrashSubtree ? 1793000200 : 1793000100;
  return card;
}

Card restore_card(holder_context& context, std::string project_id, std::string card_id) {
  auto& card = card_in(context, project_id, card_id);
  if (!card.deleted_at) throw Conflict("the card is not in the trash: " + card_id);
  card.deleted_at.reset();
  return card;
}

Card move_card(holder_context& context, std::string project_id, std::string card_id, const CardMove& move) {
  auto& card = live_card(context, project_id, card_id);
  if (move.intent == CardMoveIntent::Into) {
    if (!move.target_card_id) throw InvalidArgument("target_card_id is required for into");
    if (*move.target_card_id == card_id) throw InvalidMove("a card cannot go under itself");
    card.parent_card_id = *move.target_card_id;
  } else if (move.intent == CardMoveIntent::UpLevel) {
    if (!card.parent_card_id) throw InvalidMove("the card is already at the top level");
    card.parent_card_id = std::nullopt;
  } else if (move.parent_card_id) {
    card.parent_card_id = *move.parent_card_id;
  }
  return card;
}

CardsMoved move_card_to_project(
    holder_context& context, std::string project_id, std::string card_id, const CardMoveToProject& destination
) {
  auto card = live_card(context, project_id, card_id);
  if (destination.project_id == project_id) throw InvalidMove("the card is in that project already");
  card.project_id = destination.project_id;
  card.card_id = "moved-" + card_id;
  return {card, {{card_id, card.card_id}}, {"person"}};
}


Card add_card_tag(holder_context& context, std::string project_id, std::string card_id, std::string tag) {
  if (tag.front() == '#') throw InvalidArgument("not a tag: " + tag);
  auto& card = live_card(context, project_id, card_id);
  if (std::find(card.tags.begin(), card.tags.end(), tag) == card.tags.end()) {
    card.content += "\n#" + tag;
    card.tags.push_back(tag);
  }
  return card;
}

// The stand-in treats every tag as one in the card's prose.
Card remove_card_tag(holder_context& context, std::string project_id, std::string card_id, std::string tag) {
  auto& card = live_card(context, project_id, card_id);
  if (std::find(card.tags.begin(), card.tags.end(), tag) != card.tags.end())
    throw Conflict("the card carries #" + tag + " only in its prose");
  return card;
}

std::vector<TagCount> list_project_tags(holder_context& context, std::string project_id) {
  if (project_id != "p1") throw NotFound("project not found: " + project_id);
  std::map<std::string, std::int32_t> counts;
  for (const auto& [id, card] : context.cards)
    if (!card.deleted_at)
      for (const auto& tag : card.tags) ++counts[tag];
  std::vector<TagCount> out;
  for (const auto& [tag, count] : counts) out.push_back({tag, count});
  return out;
}
// Links, from the card to whatever it names: the stand-in neither checks targets nor lists backlinks.
// Two of the catalog's kinds stand in for it.
std::vector<LinkKindLabels> list_link_kinds(holder_context&) {
  return {{"ref", "References", "Referenced by"}, {"depends_on", "Depends on", "Required by"}};
}

std::vector<Link> list_card_links(holder_context& context, std::string project_id, std::string card_id,
                                  bool include_deleted) {
  (void)include_deleted;
  live_card(context, project_id, card_id);
  std::vector<Link> out;
  for (const auto& link : context.links)
    if (link.source_id == card_id) out.push_back(link);
  return out;
}

std::vector<Link> list_card_backlinks(holder_context& context, std::string project_id, std::string card_id,
                                      ListCardBacklinksScope scope, bool include_deleted) {
  (void)scope, (void)include_deleted;
  live_card(context, project_id, card_id);
  return {};
}

Link add_card_link(holder_context& context, std::string project_id, std::string card_id, const NewLink& request) {
  live_card(context, project_id, card_id);
  Link link{project_id, LinkSourceType::Card, card_id, request.target_project_id.value_or(project_id),
            static_cast<LinkTargetType>(request.target_type), request.target_id, request.kind, request.label,
            request.created_at.value_or(1793000300)};
  context.links.push_back(link);
  return link;
}

std::vector<Link> remove_card_link(holder_context& context, std::string project_id, std::string card_id,
                                   RemoveCardLinkTargetType target_type, std::string target_id, std::string kind,
                                   std::optional<std::string> target_project_id) {
  std::erase_if(context.links, [&](const Link& link) {
    return link.source_id == card_id && link.target_type == static_cast<LinkTargetType>(target_type) &&
           link.target_id == target_id && link.kind == kind &&
           link.target_project_id == target_project_id.value_or(project_id);
  });
  return list_card_links(context, project_id, card_id, false);
}
// Milestones, kept in the order they were made: the stand-in neither checks dates nor searches by them.
std::vector<Milestone> list_card_milestones(holder_context& context, std::string project_id, std::string card_id) {
  live_card(context, project_id, card_id);
  std::vector<Milestone> out;
  for (const auto& milestone : context.milestones)
    if (milestone.card_id == card_id) out.push_back(milestone);
  return out;
}

Milestone add_card_milestone(holder_context& context, std::string project_id, std::string card_id,
                             const NewMilestone& request) {
  live_card(context, project_id, card_id);
  Milestone milestone{"m" + std::to_string(context.next_id++), project_id, card_id, request.dates, request.kind,
                      request.description, 1793000400, 1793000400, request.people.value_or(std::vector<MilestonePerson>{}),
                      request.resolution.value_or(MilestoneResolution{MilestoneResolutionOutcome::Outstanding})};
  context.milestones.push_back(milestone);
  return milestone;
}

Milestone update_card_milestone(holder_context& context, std::string project_id, std::string card_id,
                                std::string milestone_id, const MilestoneUpdate& update) {
  live_card(context, project_id, card_id);
  for (auto& milestone : context.milestones) {
    if (milestone.milestone_id != milestone_id || milestone.card_id != card_id) continue;
    if (update.dates) milestone.dates = *update.dates;
    if (update.people) milestone.people = *update.people;
    if (update.resolution) milestone.resolution = *update.resolution;
    if (update.kind) milestone.kind = *update.kind;
    if (update.description) milestone.description = *update.description;
    return milestone;
  }
  throw NotFound("milestone not found: " + milestone_id);
}

std::vector<Milestone> remove_card_milestone(holder_context& context, std::string project_id, std::string card_id,
                                             std::string milestone_id) {
  live_card(context, project_id, card_id);
  std::erase_if(context.milestones, [&](const Milestone& milestone) {
    return milestone.milestone_id == milestone_id && milestone.card_id == card_id;
  });
  return list_card_milestones(context, project_id, card_id);
}

Page<Milestone> list_identity_milestones(
    holder_context&, std::string, std::string, ListIdentityMilestonesRole, std::optional<std::string>,
    ListIdentityMilestonesOutcome, std::optional<std::string>, std::optional<std::string>,
    std::optional<std::string>, std::optional<std::string>, std::optional<long long>,
    std::optional<long long>, std::int32_t, std::optional<std::string>) { return {}; }

std::vector<Milestone> list_milestones_by_day(holder_context& context, std::string project_id, std::string first_day,
                                              std::string last_day, std::optional<std::string> role) {
  (void)context, (void)project_id, (void)first_day, (void)last_day, (void)role;
  return {};
}

std::vector<Milestone> list_milestones_by_instant(holder_context& context, std::string project_id,
                                                  long long first_instant, long long last_instant,
                                                  std::optional<std::string> role) {
  (void)context, (void)project_id, (void)first_instant, (void)last_instant, (void)role;
  return {};
}

Calendar get_calendar(holder_context& context, std::string project_id, std::string first_day, std::string last_day,
                      std::optional<std::string> time_zone, bool include_cards) {
  (void)first_day, (void)last_day, (void)time_zone, (void)include_cards;
  Calendar out;
  for (const auto& milestone : context.milestones)
    if (milestone.project_id == project_id)
      out.milestones.push_back({milestone, live_card(context, project_id, milestone.card_id).title});
  return out;
}
// Resources, kept in the order they were made: the stand-in keeps no files and no attachments.
Resource& resource_in(holder_context& context, const std::string& project_id, const std::string& resource_id) {
  for (auto& resource : context.resources)
    if (resource.resource_id == resource_id && resource.project_id == project_id) return resource;
  throw NotFound("resource not found: " + resource_id);
}

std::vector<Resource> list_resources(holder_context& context, std::string project_id) {
  std::vector<Resource> out;
  for (const auto& resource : context.resources)
    if (resource.project_id == project_id) out.push_back(resource);
  return out;
}

std::vector<Extraction> list_asset_extractions(holder_context&, std::string, std::string) {
  return {};
}

OcrProvenance get_extraction_ocr(holder_context&, std::string, std::string) {
  return {"5", "eng", {{1}}};
}

Translation create_translation(holder_context&, std::string, const NewTranslation&) {
  return {};
}

Translation get_translation(holder_context&, std::string, std::string) {
  return {};
}

std::vector<TranslationReference> list_extraction_translations(
    holder_context&, std::string, std::string, std::string
) {
  return {};
}

std::vector<TranslationReference> list_asset_translations(
    holder_context&, std::string, const ExtractionSource&
) {
  return {};
}

Resource get_resource(holder_context& context, std::string project_id, std::string resource_id) {
  return resource_in(context, project_id, resource_id);
}

Resource create_resource(holder_context& context, std::string project_id, const NewResource& request) {
  Resource resource{request.resource_id.value_or("r" + std::to_string(context.next_id++)),
                    project_id,
                    request.type,
                    request.label,
                    request.metadata.value_or(std::map<std::string, std::vector<std::string>>{}),
                    {},
                    request.created_at.value_or(1793000500),
                    request.updated_at.value_or(request.created_at.value_or(1793000500))};
  context.resources.push_back(resource);
  return resource;
}

Resource update_resource(holder_context& context, std::string project_id, std::string resource_id,
                         const ResourceUpdate& update) {
  auto& resource = resource_in(context, project_id, resource_id);
  if (update.type) resource.type = *update.type;
  if (update.label) resource.label = *update.label;
  if (update.metadata)
    for (const auto& [name, values] : *update.metadata) {
      if (values.empty())
        resource.metadata.erase(name);
      else
        resource.metadata[name] = values;
    }
  return resource;
}

Resource delete_resource(holder_context& context, std::string project_id, std::string resource_id) {
  const auto resource = resource_in(context, project_id, resource_id);
  std::erase_if(context.resources, [&](const Resource& r) { return r.resource_id == resource_id; });
  return resource;
}

std::vector<Link> list_resource_backlinks(holder_context& context, std::string project_id, std::string resource_id,
                                          bool include_deleted) {
  (void)include_deleted;
  resource_in(context, project_id, resource_id);
  return {};
}

std::vector<Resource> list_card_resources(holder_context& context, std::string project_id, std::string card_id) {
  live_card(context, project_id, card_id);
  return {};
}

std::vector<Resource> attach_card_resource(holder_context& context, std::string project_id, std::string card_id,
                                           std::string resource_id) {
  live_card(context, project_id, card_id);
  return {resource_in(context, project_id, resource_id)};
}

std::vector<Resource> detach_card_resource(holder_context& context, std::string project_id, std::string card_id,
                                           std::string resource_id) {
  (void)resource_id;
  return list_card_resources(context, project_id, card_id);
}
// Projects, kept in the order they were made: the stand-in keeps no repositories.
Project& project_named(holder_context& context, const std::string& project_id) {
  for (auto& project : context.projects)
    if (project.project_id == project_id) return project;
  throw NotFound("project not found: " + project_id);
}

std::vector<ProjectListItem> list_projects(holder_context& context, std::optional<std::string> name,
                                           std::optional<long long> updated_after,
                                           std::optional<long long> updated_before,
                                           std::optional<ListProjectsOrder> order, std::int32_t limit,
                                           std::int32_t offset, bool include_card_counts) {
  (void)updated_after, (void)updated_before, (void)order, (void)include_card_counts;
  std::vector<ProjectListItem> out;
  for (const auto& project : context.projects)
    if (!name || project.name.find(*name) != std::string::npos) out.push_back({project, std::nullopt, std::nullopt});
  out.erase(out.begin(), out.begin() + std::min<std::size_t>(out.size(), offset));
  if (out.size() > static_cast<std::size_t>(limit)) out.resize(limit);
  return out;
}

std::vector<ProjectCardActivity> list_project_activity(holder_context& context) {
  std::vector<ProjectCardActivity> out;
  for (const auto& project : context.projects) out.push_back({project.project_id, 0, std::nullopt});
  return out;
}

std::vector<MissingProject> list_missing_projects(holder_context&, bool) { return {}; }

MissingProject remove_missing_project(holder_context& context, std::string project_id) {
  auto project = get_project(context, std::move(project_id));
  return {project.project_id, project.name, MissingProjectReason::RemovedHere, true, std::nullopt};
}

Project open_missing_project(holder_context& context, std::string project_id) {
  return get_project(context, std::move(project_id));
}

ProjectSettings get_project_settings(holder_context& context, std::string project_id) {
  get_project(context, std::move(project_id));
  return {};
}

ProjectSettings update_project_settings(
    holder_context& context,
    std::string project_id,
    const ProjectSettingsUpdate& update
) {
  get_project(context, std::move(project_id));
  return {update.card_titles_in_git_history.value_or(false)};
}

Project use_project_as_home(holder_context& context, std::string project_id) {
  return get_project(context, std::move(project_id));
}

HomeProject ensure_home_project(holder_context& context) {
  if (!context.projects.empty()) return {};
  NewProject home;
  home.name = std::string(HOME_PROJECT_NAME);
  return {create_project(context, home)};
}

std::vector<HomeDevice> list_home_devices(holder_context&) { return {}; }

std::vector<HomeDevice> remove_home_device(holder_context&, std::string) { return {}; }

std::vector<HomeDevice> restore_home_device(holder_context&, std::string) { return {}; }

void name_this_device(holder_context&, std::string, std::optional<std::string>) {}

HomeToJoin read_home_code(holder_context&, std::string code) {
  return HomeToJoin{code, code, "alice", "laptop", "73de d337 47e5"};
}

void ask_to_join_home(holder_context&, std::string, std::string) {}

HomeJoinProgress check_joining_home(holder_context&, bool) { return HomeJoinProgress{}; }

void stop_joining_home(holder_context&) {}

Project import_project(holder_context& context, std::string project_root) {
  NewProject project;
  project.name = "Imported";
  project.root_path = std::move(project_root);
  project.privacy_mode = NewProjectPrivacyMode::Plain;
  return create_project(context, project);
}

Project get_project(holder_context& context, std::string project_id) { return project_named(context, project_id); }

ProjectDevice record_project_device(holder_context& context, std::string project_id, const ProjectDevice& device) {
  (void)project_named(context, project_id);
  std::erase_if(context.devices, [&](const auto& entry) {
    return entry.first == project_id && entry.second.deploy_key_id == device.deploy_key_id;
  });
  context.devices.emplace_back(project_id, device);
  return device;
}

std::vector<ProjectDevice> list_project_devices(holder_context& context, std::string project_id) {
  (void)project_named(context, project_id);
  std::vector<ProjectDevice> out;
  for (const auto& [owner, device] : context.devices)
    if (owner == project_id) out.push_back(device);
  return out;
}

void remove_project_device(holder_context& context, std::string project_id, long long deploy_key_id) {
  const auto removed = std::erase_if(context.devices, [&](const auto& entry) {
    return entry.first == project_id && entry.second.deploy_key_id == deploy_key_id;
  });
  if (removed == 0) throw NotFound("no such device");
}

Project create_project(holder_context& context, const NewProject& request) {
  Project project{request.project_id.value_or("p" + std::to_string(context.next_id++)),
                  request.name,
                  request.root_path.value_or("/projects/" + request.name),
                  request.git_remote_url,
                  request.git_provider,
                  request.privacy_mode == NewProjectPrivacyMode::Plain ? ProjectPrivacyMode::Plain
                                                                       : ProjectPrivacyMode::EncryptedGit,
                  std::nullopt,
                  request.created_at.value_or(1793000600),
                  request.updated_at.value_or(request.created_at.value_or(1793000600)),
                  false,
                  true};
  context.projects.push_back(project);
  return project;
}

// The stand-in keeps no files: an import names the project's first resource, and retrieval writes nothing.
AssetImport import_asset_file(holder_context& context, const AssetImportRequest& request) {
  project_named(context, request.project_id);
  return {"r1", "a1", false, true};
}

AssetFile retrieve_asset_file(holder_context& context, std::string resource_id, std::string asset_id,
                              std::optional<std::string> placement_id, std::string destination_path) {
  (void)context, (void)resource_id, (void)asset_id, (void)placement_id;
  return {destination_path, "file", "application/octet-stream", 0};
}

// The runtime: the stand-in's contexts hold everything in memory, so there is nothing to rebuild.
Plan plan_actions(const PlanningRequest&) { return {PlanStatus::Unreachable, {}}; }
Tokenization tokenize(const TokenizeRequest&) {
  return {TokenizationScheme::Index, std::nullopt, std::nullopt, std::nullopt, std::nullopt, 1, "16.0.0", {}, std::nullopt};
}

Segmentation segment(const SegmentRequest&) { return {"stub", {}, {}}; }

MergedText merge_text(const MergeTextRequest& request) { return {request.mine}; }

Keyphrases extract_keyphrases(const KeyphraseRequest&) {
  return {std::nullopt, std::nullopt, std::nullopt, "stub", 1, 1, "16.0.0", {}};
}

TermStatistics get_term_statistics(holder_context& context, const TermStatisticsRequest& request) {
  (void)context;
  TermStatistics out;
  out.segmenter = "stub";
  out.version = 1;
  out.unicode_version = "16.0.0";
  out.complete = true;
  for (const auto& term : request.terms) out.terms.push_back({term, 0, 0});
  return out;
}

CardKeyphrases get_card_keyphrases(holder_context& context, const CardKeyphrasesRequest&) {
  (void)context;
  CardKeyphrases out;
  out.segmenter = "stub";
  out.version = 1;
  out.text_version = 1;
  out.unicode_version = "16.0.0";
  out.complete = true;
  return out;
}

CardConnections suggest_card_connections(holder_context& context, const CardConnectionsRequest&) {
  (void)context;
  CardConnections out;
  out.version = 1;
  out.complete = true;
  return out;
}

SimilarCards find_similar_cards(holder_context& context, const SimilarCardsRequest&) {
  (void)context;
  SimilarCards out;
  out.version = 1;
  out.complete = true;
  return out;
}

CoreVersion version() { return {"0.0.0-stub", 0, 0, 0}; }

void configure_git_home(std::string) {}
void configure_git_certificates(std::string) {}
void trust_git_server(std::string, std::int32_t, std::string) {}

holder_context* context_open(std::string data_dir, std::optional<std::string> schema_sql) {
  (void)data_dir, (void)schema_sql;
  return new holder_context();
}

void context_destroy(holder_context* context) noexcept { delete context; }

DatabaseRebuildReport database_rebuild(std::string data_dir, std::string schema_sql, bool dry_run) {
  (void)data_dir, (void)schema_sql;
  return {dry_run, "healthy", 0, 0, 0, 0, 0, 0, 0, 0, 0, std::nullopt};
}

// A recovery snapshot of the stand-in's projects holds no cards; restoring one makes the project only.
RecoverySnapshotPage read_recovery_snapshot(holder_context& context, std::string project_id,
                                            std::optional<std::string> cursor, std::int32_t limit) {
  (void)cursor, (void)limit;
  project_named(context, project_id);
  return {};
}

Project restore_recovery_snapshot(holder_context& context, const RecoverySnapshotRestore& request) {
  if (!request.snapshot.empty()) throw InvalidArgument("the stand-in restores only empty snapshots");
  NewProject project;
  project.name = request.project_name;
  project.privacy_mode = request.privacy_mode == RecoverySnapshotRestorePrivacyMode::Plain
                             ? NewProjectPrivacyMode::Plain
                             : NewProjectPrivacyMode::EncryptedGit;
  return create_project(context, project);
}

RestoredBackup restore_backup(holder_context& context, const BackupRestore& request) {
  NewProject project;
  project.name = request.project_name;
  project.privacy_mode = request.privacy_mode == BackupRestorePrivacyMode::Plain
                             ? NewProjectPrivacyMode::Plain
                             : NewProjectPrivacyMode::EncryptedGit;
  return {create_project(context, project), 0, 0};
}

Project restore_recovery_bundle(holder_context& context, const RecoverySnapshotRestore& request,
                                std::string asset_directory) {
  (void)asset_directory;
  return restore_recovery_snapshot(context, request);
}

Project restore_recovery_snapshot_file(
    holder_context& context, std::string snapshot_path, std::string project_name,
    std::optional<std::string> asset_directory
) {
  (void)snapshot_path, (void)asset_directory;
  NewProject project;
  project.name = std::move(project_name);
  project.privacy_mode = NewProjectPrivacyMode::Plain;
  return create_project(context, project);
}

Project update_project(holder_context& context, std::string project_id, const ProjectUpdate& update) {
  auto& project = project_named(context, project_id);
  if (update.name) project.name = *update.name;
  if (update.git_remote_url) project.git_remote_url = *update.git_remote_url;
  if (update.git_provider) project.git_provider = *update.git_provider;
  return project;
}

Project delete_project(holder_context& context, std::string project_id) {
  const auto project = project_named(context, project_id);
  std::erase_if(context.projects, [&](const Project& p) { return p.project_id == project_id; });
  return project;
}

ProjectEncryptionCheck check_project_encryption(holder_context& context, std::string project_id) {
  const auto& project = project_named(context, project_id);
  const auto mode = project.privacy_mode == ProjectPrivacyMode::Plain
                        ? ProjectEncryptionCheckPrivacyMode::Plain
                        : ProjectEncryptionCheckPrivacyMode::EncryptedGit;
  return {project_id, mode, {true, 0, 0, {}, "No unsafe files."}};
}

HierarchyRepair repair_project_hierarchy(holder_context& context, std::string project_id,
                                         const HierarchyRepairRequest& request) {
  (void)request;
  project_named(context, project_id);
  return {false, {}, 0, {}};
}

// The stand-in keeps no repositories, so there is never a lock to clear.
ClearedGitLocks clear_git_locks(holder_context& context, std::string project_id) {
  project_named(context, project_id);
  return {};
}

// Git sync: the stand-in has no remotes, so every project has none.
SyncState get_project_sync_state(holder_context& context, std::string project_id) {
  project_named(context, project_id);
  SyncState state{};
  state.project_id = project_id;
  return state;
}

ConflictComparison compare_conflict_copy(holder_context& context, std::string project_id, std::string) {
  project_named(context, project_id);
  throw NotFound("card is not a preserved conflict copy");
}

ConflictResolutionResult resolve_conflict_copy(
    holder_context& context, std::string project_id, std::string, const ConflictResolution&
) {
  project_named(context, project_id);
  throw NotFound("card is not a preserved conflict copy");
}

CardMetadata trash_conflict_copy(
    holder_context& context, std::string project_id, std::string, const TrashConflictCopyRequest&
) {
  project_named(context, project_id);
  throw NotFound("card is not a preserved conflict copy");
}

Card separate_conflict_copy(
    holder_context& context, std::string project_id, std::string, const SeparateConflictCopyRequest&
) {
  project_named(context, project_id);
  throw NotFound("card is not a preserved conflict copy");
}

SyncResult no_remote(holder_context& context, const std::string& project_id, bool pull, bool push) {
  project_named(context, project_id);
  return {project_id,
          SyncResultStatus::Failed,
          std::nullopt,
          {pull, pull ? PullPhaseStatus::RemoteUnset : PullPhaseStatus::NotAttempted, 0, 0, {}, std::nullopt},
          {push && !pull, push && !pull ? PushPhaseStatus::RemoteUnset : PushPhaseStatus::NotAttempted, 0, 0,
           std::nullopt, std::nullopt}};
}

SyncResult pull_project(holder_context& context, std::string project_id) {
  return no_remote(context, project_id, true, false);
}

SyncResult push_project(holder_context& context, std::string project_id, const PushOptions& options) {
  (void)options;
  return no_remote(context, project_id, false, true);
}

SyncResult sync_project(holder_context& context, std::string project_id, const PushOptions& options) {
  (void)options;
  return no_remote(context, project_id, true, true);
}

DueSyncResult sync_project_if_due(holder_context& context, std::string project_id,
                                  std::int32_t push_interval_seconds, std::int32_t pull_interval_seconds) {
  project_named(context, project_id);
  (void)push_interval_seconds;
  (void)pull_interval_seconds;
  return {project_id, std::nullopt,
          {false, PullPhaseStatus::NotAttempted, 0, 0, {}, std::nullopt},
          {false, PushPhaseStatus::NotAttempted, 0, 0, std::nullopt, std::nullopt}};
}

RemoteTestResult test_project_remote(holder_context& context, std::string project_id, const RemoteTest& remote) {
  project_named(context, project_id);
  return {project_id, RemoteTestResultStatus::RemoteUnset, remote.remote_url, false, std::nullopt, std::nullopt};
}

ProjectHistoryPage list_project_history(holder_context& context, std::string project_id, std::int32_t limit,
                                        std::optional<std::string> cursor, std::optional<ListProjectHistoryKind> kind) {
  project_named(context, project_id);
  (void)limit;
  (void)cursor;
  (void)kind;
  return {std::nullopt, {}, std::nullopt, false};
}

CardHistoryPage list_card_history(holder_context& context, std::string project_id, std::string card_id,
                                  std::int32_t limit, std::optional<std::string> cursor) {
  project_named(context, project_id);
  (void)card_id;
  (void)limit;
  (void)cursor;
  return {std::nullopt, {}, std::nullopt, false};
}

CardHistoryComparison compare_card_history(holder_context& context, std::string project_id,
                                           std::string card_id, std::string to_oid,
                                           std::optional<std::string> from_oid, CompareCardHistoryMode mode) {
  project_named(context, project_id);
  (void)card_id;
  (void)from_oid;
  (void)mode;
  CardHistoryVersion version{false, to_oid, "", ""};
  return {version, version, "", {}, {}, {}, false};
}

CardHistorySnapshot get_card_history_snapshot(holder_context& context, std::string project_id,
                                              std::string card_id, std::string oid) {
  project_named(context, project_id);
  return {card_id, {false, oid, "", ""}};
}

CardHistoryRestoreResult restore_card_history_snapshot(holder_context& context, std::string project_id,
                                                       std::string card_id, std::string oid) {
  project_named(context, project_id);
  return {card_id, oid, oid, "restored", 1, std::nullopt};
}

ResourceHistoryPage list_resource_history(holder_context& context, std::string project_id,
                                          std::string, std::int32_t, std::optional<std::string>) {
  project_named(context, project_id);
  return {std::nullopt, {}, std::nullopt, false};
}

ResourceHistorySnapshot get_resource_history_snapshot(holder_context& context, std::string project_id,
                                                      std::string resource_id, std::string oid) {
  project_named(context, project_id);
  return {resource_id, oid, std::nullopt};
}

ResourceHistoryRestoreResult restore_resource_history_snapshot(holder_context& context, std::string project_id,
                                                                std::string resource_id, std::string oid) {
  project_named(context, project_id);
  return {resource_id, oid, oid};
}

Identity create_identity(holder_context&, std::string) { return {}; }
IdentityBriefing get_identity_briefing(holder_context&, std::string, std::string, std::string,
                                        std::string, std::string, std::optional<std::string>,
                                        std::int32_t) { return {}; }
Identity get_identity(holder_context&, std::string, std::string) { return {}; }
Page<IdentitySearchHit> search_identities(holder_context&, std::string, std::string, std::int32_t,
                                          std::optional<std::string>) { return {}; }
std::vector<Link> list_identity_backlinks(holder_context&, std::string, std::string, bool) { return {}; }
Page<Identity> list_identities(holder_context&, std::string, std::optional<std::string>, std::int32_t,
                               std::optional<std::string>) { return {}; }
MyCommitAuthor get_my_commit_author(holder_context&, std::string, GetMyCommitAuthorPreview) { return {}; }
MyCommitAuthor set_my_commit_author(holder_context&, std::string, const MyCommitAuthorChoice&) { return {}; }
MyIdentity get_my_identity(holder_context&, std::string) { return {}; }
MyIdentity set_my_identity(holder_context&, std::string, const MyIdentityChoice&) { return {}; }
Identity set_preferred_name(holder_context&, std::string, std::string, const PreferredName&) { return {}; }
Claim add_claim(holder_context&, std::string, const NewClaim&) { return {}; }
Claim get_claim(holder_context&, std::string, std::string) { return {}; }
Claim withdraw_claim(holder_context&, std::string, std::string) { return {}; }
GitContributorPage list_git_contributors(holder_context&, std::string, std::int32_t, std::optional<std::string>) { return {}; }
Page<GitAuthorObservation> list_git_authors(holder_context&, std::string, std::int32_t, std::optional<std::string>) { return {}; }
GitAuthorReviewResult apply_git_author_review(holder_context&, std::string, const GitAuthorReview&) { return {}; }
Claim confirm_git_author(holder_context&, std::string, const GitAuthorConfirmation&) { return {}; }
Page<Claim> list_contributor_accounts(holder_context&, std::string, long long, std::int32_t, std::optional<std::string>) { return {}; }
Page<Claim> list_git_author_claims(holder_context&, std::string, std::optional<std::string>, std::int32_t, std::optional<std::string>) { return {}; }
GitAuthorResolution resolve_git_author(holder_context&, std::string, std::string, std::string, long long) { return {}; }
Claim propose_identity_match(holder_context&, std::string, std::string, const IdentityMatchProposal&) { return {}; }
Claim decide_identity_match(holder_context&, std::string, std::string, const IdentityMatchReview&) { return {}; }
IdentityGroup get_identity_group(holder_context&, std::string, std::string) { return {}; }
Claim add_resource_attribution(holder_context&, std::string, std::string, const NewResourceAttribution&) { return {}; }
Page<Claim> list_resource_attributions(holder_context&, std::string, std::string,
                                        std::optional<ListResourceAttributionsRole>, std::int32_t,
                                        std::optional<std::string>) { return {}; }
Page<Claim> list_identity_attributions(holder_context&, std::string, std::string,
                                        std::optional<ListIdentityAttributionsRole>, std::int32_t,
                                        std::optional<std::string>) { return {}; }
Page<Claim> list_claims(holder_context&, std::string, ListClaimsObjectType, std::string,
                        ListClaimsScope, std::int32_t, std::optional<std::string>) { return {}; }

std::vector<TrashItem> list_trash(holder_context& context, std::string project_id,
                                  std::optional<std::string> type) {
  project_named(context, project_id);
  (void)type;
  return {};
}

TrashEmptyResult empty_trash(holder_context& context, std::string project_id, EmptyTrashType type) {
  project_named(context, project_id);
  (void)type;
  return {project_id};
}

TrashDeleteResult delete_trash_item(holder_context& context, DeleteTrashItemType type, std::string id) {
  (void)context;
  return type == DeleteTrashItemType::Card ? TrashDeleteResult{id, std::nullopt}
                                           : TrashDeleteResult{std::nullopt, id};
}

TrashDeleteResult delete_project_trash_item(holder_context& context, std::string project_id,
                                             DeleteProjectTrashItemType type, std::string id) {
  project_named(context, project_id);
  return delete_trash_item(context, type == DeleteProjectTrashItemType::Card
                                       ? DeleteTrashItemType::Card : DeleteTrashItemType::AiMessage, id);
}

std::vector<SearchCard> search_cards(holder_context& context, std::string project_id, std::string q,
                                     std::int32_t limit, std::int32_t offset) {
  project_named(context, project_id);
  (void)q;
  (void)limit;
  (void)offset;
  return {{"card-one", "Found card", 2, 1, "[found]", -1.0, std::nullopt}};
}

ExtractionSaveResult save_automatic_extraction(holder_context& context, std::string project_id, const AutomaticExtraction&) {
  project_named(context, project_id);
  return {true};
}

DeferredPdfOcr get_deferred_pdf_ocr(holder_context&, std::string, const ExtractionSource&) {
  return {};
}

PinnedExtraction pin_extraction(holder_context&, std::string, std::string extraction_id) {
  return {{std::move(extraction_id), std::string(40, 'a')}, {}, std::nullopt};
}

AutomaticTranslationSource pending_automatic_translation(holder_context&, std::string, std::string, std::string) {
  return {};
}

AutomaticTranslationSave save_automatic_translation(holder_context&, std::string, const NewTranslation&) {
  return {};
}

std::vector<AttachmentSummary> list_card_attachments(holder_context&, std::string, std::string) {
  return {};
}

std::vector<SearchCard> search_attachment_cards(holder_context& context, std::string project_id,
                                                std::string q, std::int32_t limit, std::int32_t offset) {
  return search_cards(context, project_id, q, limit, offset);
}

std::vector<CardSummary> search_cards_by_exact_title(holder_context& context, std::string project_id,
                                                    std::string title, std::int32_t limit,
                                                    std::int32_t offset) {
  project_named(context, project_id);
  (void)limit;
  (void)offset;
  return {{"card-one", std::move(title), std::nullopt}};
}

std::vector<SearchMessage> search_ai_messages(holder_context& context, std::string project_id, std::string q,
                                               std::int32_t limit, std::int32_t offset) {
  project_named(context, project_id);
  (void)q;
  (void)limit;
  (void)offset;
  return {{"message-one", 3, "[found]", -1.0}};
}

std::vector<SearchResource> search_resources(holder_context& context, std::string project_id, std::string q,
                                             std::int32_t limit, std::int32_t offset) {
  project_named(context, project_id);
  (void)q;
  (void)limit;
  (void)offset;
  return {{"resource-one", "Found resource", "[found]", -1.0}};
}

std::vector<SearchPdfMatch> search_pdf_pages(holder_context& context, std::string project_id, std::string q,
                                             std::int32_t limit, std::int32_t offset) {
  project_named(context, project_id);
  (void)q;
  (void)limit;
  (void)offset;
  return {{"resource-one", "Found resource", "found", -1.0, {"asset-one", "Example.pdf", 1},
           "extraction-one", std::string(64, 'a'), std::nullopt, std::string(64, 'b'), {{0, 5}}, {{0, 5}}}};
}

ProjectRecoveryTokenExportResult export_project_recovery_token(
    holder_context& context, std::string project_id, const RecoveryTokenExportRequest& request) {
  project_named(context, project_id);
  return {project_id, "key-one", "token-for-" + request.pin};
}

ProjectRecoveryTokenImportResult import_project_recovery_token(
    holder_context& context, std::string project_id, const RecoveryTokenImportRequest& request) {
  project_named(context, project_id);
  (void)request;
  return {project_id};
}

RecoveryTokenGlobalImportResult import_recovery_token_global(
    holder_context& context, const RecoveryTokenImportRequest& request) {
  (void)context;
  return {{"project-one"}, request.recovery_token == "new", false, false, std::nullopt,
          RecoveryTokenGlobalImportResultPullStatus::NotAttempted, std::nullopt};
}

HolderMessageSummary read_holder_message(holder_context& context, const HolderMessageRead& request) {
  (void)context;
  if (request.message != "device") throw InvalidArgument("not a Holder Message");
  return {"message-one", HolderMessageSummaryType::DeviceRequest, 1, std::nullopt, std::nullopt,
          std::nullopt, DeviceRequest{"ssh-ed25519 AAAA", std::nullopt, std::nullopt}};
}

HolderMessageFile write_device_request_message(holder_context& context, const DeviceRequestMessageRequest& request) {
  (void)context;
  return {"message-one", request.request.public_key, "key-request.holder"};
}

DeviceRequestReading read_device_request_text(const DeviceRequestText& request) {
  if (request.text.empty()) return {DeviceRequestReadingStatus::NoKey, {}};
  return {DeviceRequestReadingStatus::Found, DeviceRequest{request.text, "Phone", {}}};
}

DeviceRequestIssueText write_device_request_issue(const DeviceRequest& request) {
  return {request.public_key, "Device access request", request.public_key, "holder:device-request"};
}

DeviceRequestVerdict check_device_request(const DeviceRequestCheck& check) {
  return {check.permission ? DeviceRequestVerdictDecision::Approve : DeviceRequestVerdictDecision::Unconfirmed};
}

PushPermission read_push_permission(std::string permission) { return {permission == "write"}; }

DeviceKeyDescription describe_device_key(const DeviceKeyDescriptionRequest& request) {
  return {request.repository, "SHA256:" + request.request.public_key};
}

std::vector<DeviceKeyOwner> read_device_key_owners(const RepositoryDeviceKeys& request) {
  std::vector<DeviceKeyOwner> owners;
  for (const auto& key : request.keys) owners.push_back({key.deploy_key_id, {}, {}, {}});
  return owners;
}

std::vector<DeviceKeyOwner> find_leftover_device_keys(const LeftoverDeviceKeySearch& request) {
  return read_device_key_owners({request.keys});
}

RebuildResult rebuild_project(holder_context& context, const RebuildRequest& request) {
  project_named(context, request.project_id);
  return {request.project_id, 1, 2, 3, 4};
}

GeneratedPassword generate_password() {
  return {"six words"};
}

ReindexResult reindex_search(holder_context& context) {
  (void)context;
  return {"Reindex complete."};
}

StorageLocationList list_storage_locations(holder_context& context, std::string project_id) {
  StorageLocationList out;
  for (const auto& location : context.locations)
    if (location.project_id == project_id) out.data.push_back(location);
  return out;
}

ProjectStorageLocation get_storage_location(holder_context& context, std::string location_id) {
  for (const auto& location : context.locations)
    if (location.location_id == location_id) return location;
  throw NotFound("location not found");
}

ProjectStorageLocation create_storage_location(holder_context& context, const NewStorageLocation& request) {
  const auto value = ProjectStorageLocation{request.location_id ? *request.location_id
                                                                : "l" + std::to_string(context.next_id++),
      request.project_id, request.name, static_cast<ProjectStorageLocationProvider>(request.provider),
      request.configuration.value_or(std::map<std::string, std::string>{}), false, std::nullopt,
      request.created_at.value_or(1793000500), request.updated_at.value_or(1793000500)};
  context.locations.push_back(value);
  return value;
}

ProjectStorageLocation update_storage_location(holder_context& context, std::string location_id,
                                        const StorageLocationUpdate& request) {
  for (auto& location : context.locations) {
    if (location.location_id != location_id) continue;
    if (request.name) location.name = *request.name;
    if (request.configuration) location.configuration = *request.configuration;
    location.updated_at = request.updated_at.value_or(1793000600);
    return location;
  }
  throw NotFound("location not found");
}

LocationDeleteResult delete_storage_location(holder_context& context, std::string location_id) {
  auto it = std::find_if(context.locations.begin(), context.locations.end(),
                         [&](const auto& location) { return location.location_id == location_id; });
  if (it == context.locations.end()) throw NotFound("location not found");
  context.locations.erase(it);
  return {std::move(location_id)};
}
}  // namespace holder::contract

extern "C" holder_context* stub_context_new(void) { return new holder_context; }
extern "C" void stub_context_free(holder_context* context) { delete context; }
const char* holder::contract::error_message(const holder_error* error) noexcept {
  return error ? error->message.c_str() : "";
}
void holder::contract::error_destroy(holder_error* error) noexcept { delete error; }
