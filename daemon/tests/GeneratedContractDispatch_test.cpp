// Transport conformance tests. This binary deliberately links a stand-in core,
// not the real core: it checks every declared operation error at the HTTP boundary.
// These definitions mirror Contract.h; changed operation signatures fail to compile/link.
#include "api/generated/ContractRoutes.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <functional>
#include <map>
#include <string>
#include <string_view>

struct holder_context {
  std::function<void(std::string_view)> invoke;
};

namespace {
// Core runs a context-free operation without the caller's context, so its stand-in reports
// through the context of the request being dispatched.
holder_context* dispatching = nullptr;
} // namespace

// These stand-ins take their parameters exactly as Contract.h declares them, by value included,
// or they would not be the functions the routes call.
// NOLINTBEGIN(performance-unnecessary-value-param)
namespace holder::contract {
ProjectStorageLocation get_storage_location(holder_context& context, std::string) {
  context.invoke("get_storage_location");
  return {};
}
ProjectStorageLocation create_storage_location(holder_context& context, const NewStorageLocation&) {
  context.invoke("create_storage_location");
  return {};
}
ProjectStorageLocation
update_storage_location(holder_context& context, std::string, const StorageLocationUpdate&) {
  context.invoke("update_storage_location");
  return {};
}
LocationDeleteResult delete_storage_location(holder_context& context, std::string) {
  context.invoke("delete_storage_location");
  return {};
}
Card get_card(holder_context& context, std::string, std::string) {
  context.invoke("get_card");
  return {};
}
CardMetadata get_card_metadata(holder_context& context, std::string, std::string) {
  context.invoke("get_card_metadata");
  return {};
}
CardNeighbours get_card_neighbours(holder_context& context, std::string, std::string) {
  context.invoke("get_card_neighbours");
  return {};
}
std::vector<CardBreadcrumb> get_card_breadcrumbs(
    holder_context& context,
    std::string,
    std::string
) {
  context.invoke("get_card_breadcrumbs");
  return {};
}
CardReferenceResolveData
resolve_card_reference(holder_context& context, const CardReferenceResolveRequest&) {
  context.invoke("resolve_card_reference");
  return {};
}
CardReferenceCandidatePage
list_card_reference_candidates(holder_context& context, const CardReferenceCandidatesRequest&) {
  context.invoke("list_card_reference_candidates");
  return {};
}
Page<CardListItem>
list_cards(holder_context& context, std::string, std::optional<ListCardsParent>, std::optional<std::string>, ListCardsOrder, std::int32_t, std::optional<std::string>, bool, bool, std::optional<ListCardsCardType>) {
  context.invoke("list_cards");
  return {};
}
Card create_card(holder_context& context, std::string, const NewCard&) {
  context.invoke("create_card");
  return {};
}
Card update_card(holder_context& context, std::string, std::string, const CardUpdate&) {
  context.invoke("update_card");
  return {};
}
KeptCardVersions
keep_both_card_versions(holder_context& context, std::string, std::string, const CardVersionToKeep&) {
  context.invoke("keep_both_card_versions");
  return {};
}
Card trash_card(holder_context& context, std::string, std::string, TrashCardChildren) {
  context.invoke("trash_card");
  return {};
}
Card restore_card(holder_context& context, std::string, std::string) {
  context.invoke("restore_card");
  return {};
}
Card move_card(holder_context& context, std::string, std::string, const CardMove&) {
  context.invoke("move_card");
  return {};
}
CardsMoved
move_card_to_project(holder_context& context, std::string, std::string, const CardMoveToProject&) {
  context.invoke("move_card_to_project");
  return {};
}
Card add_card_tag(holder_context& context, std::string, std::string, std::string) {
  context.invoke("add_card_tag");
  return {};
}
Card remove_card_tag(holder_context& context, std::string, std::string, std::string) {
  context.invoke("remove_card_tag");
  return {};
}
std::vector<TagCount> list_project_tags(holder_context& context, std::string) {
  context.invoke("list_project_tags");
  return {};
}
std::vector<LinkKindLabels> list_link_kinds(holder_context& context) {
  context.invoke("list_link_kinds");
  return {};
}
std::vector<Link> list_card_links(holder_context& context, std::string, std::string, bool) {
  context.invoke("list_card_links");
  return {};
}
std::vector<Link> list_card_backlinks(
    holder_context& context,
    std::string,
    std::string,
    ListCardBacklinksScope,
    bool
) {
  context.invoke("list_card_backlinks");
  return {};
}
Link add_card_link(holder_context& context, std::string, std::string, const NewLink&) {
  context.invoke("add_card_link");
  return {};
}
std::vector<Link>
remove_card_link(holder_context& context, std::string, std::string, RemoveCardLinkTargetType, std::string, std::string, std::optional<std::string>) {
  context.invoke("remove_card_link");
  return {};
}
std::vector<Milestone> list_card_milestones(holder_context& context, std::string, std::string) {
  context.invoke("list_card_milestones");
  return {};
}
Milestone
add_card_milestone(holder_context& context, std::string, std::string, const NewMilestone&) {
  context.invoke("add_card_milestone");
  return {};
}
Milestone
update_card_milestone(holder_context& context, std::string, std::string, std::string, const MilestoneUpdate&) {
  context.invoke("update_card_milestone");
  return {};
}
std::vector<Milestone> remove_card_milestone(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("remove_card_milestone");
  return {};
}
Page<Milestone> list_identity_milestones(holder_context& context, std::string, std::string, ListIdentityMilestonesRole role, std::optional<std::string> counterpart_id, ListIdentityMilestonesOutcome outcome, std::optional<std::string>, std::optional<std::string> date_role, std::optional<std::string>, std::optional<std::string>, std::optional<long long>, std::optional<long long> last_instant, std::int32_t, std::optional<std::string>) {
  CHECK(role == ListIdentityMilestonesRole::Responsible);
  CHECK(counterpart_id == "j");
  CHECK(outcome == ListIdentityMilestonesOutcome::Outstanding);
  CHECK(date_role == "due");
  CHECK(last_instant == 0);
  context.invoke("list_identity_milestones");
  return {};
}
std::vector<Milestone> list_milestones_by_day(
    holder_context& context,
    std::string,
    std::string,
    std::string,
    std::optional<std::string> role
) {
  REQUIRE(role);
  CHECK(*role == "due");
  context.invoke("list_milestones_by_day");
  return {};
}
std::vector<Milestone> list_milestones_by_instant(
    holder_context& context,
    std::string,
    long long,
    long long,
    std::optional<std::string> role
) {
  REQUIRE(role);
  CHECK(*role == "due");
  context.invoke("list_milestones_by_instant");
  return {};
}
Calendar get_calendar(
    holder_context& context,
    std::string,
    std::string,
    std::string,
    std::optional<std::string>,
    bool
) {
  context.invoke("get_calendar");
  return {};
}
std::vector<Resource> list_resources(holder_context& context, std::string) {
  context.invoke("list_resources");
  return {};
}
std::vector<Extraction> list_asset_extractions(holder_context& context, std::string, std::string) {
  context.invoke("list_asset_extractions");
  return {};
}
std::vector<AttachmentSummary> list_card_attachments(
    holder_context& context,
    std::string,
    std::string
) {
  context.invoke("list_card_attachments");
  return {};
}
OcrProvenance get_extraction_ocr(holder_context& context, std::string, std::string) {
  context.invoke("get_extraction_ocr");
  return {"5", "eng", {{1}}};
}
Translation create_translation(holder_context& context, std::string, const NewTranslation&) {
  context.invoke("create_translation");
  return {};
}
Translation get_translation(holder_context& context, std::string, std::string) {
  context.invoke("get_translation");
  return {};
}
std::vector<TranslationReference> list_extraction_translations(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("list_extraction_translations");
  return {};
}
Resource get_resource(holder_context& context, std::string, std::string) {
  context.invoke("get_resource");
  return {};
}
Resource create_resource(holder_context& context, std::string, const NewResource&) {
  context.invoke("create_resource");
  return {};
}
Resource update_resource(holder_context& context, std::string, std::string, const ResourceUpdate&) {
  context.invoke("update_resource");
  return {};
}
Resource delete_resource(holder_context& context, std::string, std::string) {
  context.invoke("delete_resource");
  return {};
}
std::vector<Link> list_resource_backlinks(holder_context& context, std::string, std::string, bool) {
  context.invoke("list_resource_backlinks");
  return {};
}
std::vector<Resource> list_card_resources(holder_context& context, std::string, std::string) {
  context.invoke("list_card_resources");
  return {};
}
std::vector<Resource> attach_card_resource(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("attach_card_resource");
  return {};
}
std::vector<Resource> detach_card_resource(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("detach_card_resource");
  return {};
}
std::vector<ProjectListItem> list_projects(
    holder_context& context,
    std::optional<std::string>,
    std::optional<long long>,
    std::optional<long long>,
    std::optional<ListProjectsOrder>,
    std::int32_t,
    std::int32_t,
    bool
) {
  context.invoke("list_projects");
  return {};
}
std::vector<ProjectCardActivity> list_project_activity(holder_context& context) {
  context.invoke("list_project_activity");
  return {};
}
std::vector<HomeDevice> list_home_devices(holder_context& context) {
  context.invoke("list_home_devices");
  return {};
}
std::vector<HomeDevice> remove_home_device(holder_context& context, std::string) {
  context.invoke("remove_home_device");
  return {};
}
std::vector<HomeDevice> restore_home_device(holder_context& context, std::string) {
  context.invoke("restore_home_device");
  return {};
}
std::vector<MissingProject> list_missing_projects(holder_context& context, bool) {
  context.invoke("list_missing_projects");
  return {};
}
Project open_missing_project(holder_context& context, std::string) {
  context.invoke("open_missing_project");
  return {};
}
MissingProject remove_missing_project(holder_context& context, std::string) {
  context.invoke("remove_missing_project");
  return {};
}
Project use_project_as_home(holder_context& context, std::string) {
  context.invoke("use_project_as_home");
  return {};
}
Project get_project(holder_context& context, std::string) {
  context.invoke("get_project");
  return {};
}
Project create_project(holder_context& context, const NewProject&) {
  context.invoke("create_project");
  return {};
}
Project update_project(holder_context& context, std::string, const ProjectUpdate&) {
  context.invoke("update_project");
  return {};
}
ProjectSettings get_project_settings(holder_context& context, std::string) {
  context.invoke("get_project_settings");
  return {};
}
ProjectSettings
update_project_settings(holder_context& context, std::string, const ProjectSettingsUpdate&) {
  context.invoke("update_project_settings");
  return {};
}
Project delete_project(holder_context& context, std::string) {
  context.invoke("delete_project");
  return {};
}
ProjectEncryptionCheck check_project_encryption(holder_context& context, std::string) {
  context.invoke("check_project_encryption");
  return {};
}
HierarchyRepair
repair_project_hierarchy(holder_context& context, std::string, const HierarchyRepairRequest&) {
  context.invoke("repair_project_hierarchy");
  return {};
}
RebuildResult rebuild_project(holder_context& context, const RebuildRequest&) {
  context.invoke("rebuild_project");
  return {};
}
GeneratedPassword generate_password() {
  dispatching->invoke("generate_password");
  return {"six words"};
}
ReindexResult reindex_search(holder_context& context) {
  context.invoke("reindex_search");
  return {};
}
ProjectRecoveryTokenExportResult
export_project_recovery_token(holder_context& context, std::string, const RecoveryTokenExportRequest&) {
  context.invoke("export_project_recovery_token");
  return {};
}
ProjectRecoveryTokenImportResult
import_project_recovery_token(holder_context& context, std::string, const RecoveryTokenImportRequest&) {
  context.invoke("import_project_recovery_token");
  return {};
}
RecoveryTokenGlobalImportResult
import_recovery_token_global(holder_context& context, const RecoveryTokenImportRequest&) {
  context.invoke("import_recovery_token_global");
  return {};
}
HolderMessageSummary read_holder_message(holder_context& context, const HolderMessageRead&) {
  context.invoke("read_holder_message");
  return {};
}
HolderMessageFile
write_device_request_message(holder_context& context, const DeviceRequestMessageRequest&) {
  context.invoke("write_device_request_message");
  return {};
}
SyncState get_project_sync_state(holder_context& context, std::string) {
  context.invoke("get_project_sync_state");
  return {};
}
ConflictComparison compare_conflict_copy(holder_context& context, std::string, std::string) {
  context.invoke("compare_conflict_copy");
  return {};
}
ConflictResolutionResult
resolve_conflict_copy(holder_context& context, std::string, std::string, const ConflictResolution&) {
  context.invoke("resolve_conflict_copy");
  return {};
}
CardMetadata
trash_conflict_copy(holder_context& context, std::string, std::string, const TrashConflictCopyRequest&) {
  context.invoke("trash_conflict_copy");
  return {};
}
Card separate_conflict_copy(holder_context& context, std::string, std::string, const SeparateConflictCopyRequest&) {
  context.invoke("separate_conflict_copy");
  return {};
}
SyncResult pull_project(holder_context& context, std::string) {
  context.invoke("pull_project");
  return {};
}
SyncResult push_project(holder_context& context, std::string, const PushOptions&) {
  context.invoke("push_project");
  return {};
}
SyncResult sync_project(holder_context& context, std::string, const PushOptions&) {
  context.invoke("sync_project");
  return {};
}
DueSyncResult sync_project_if_due(
    holder_context& context,
    std::string,
    std::int32_t,
    std::int32_t
) {
  context.invoke("sync_project_if_due");
  return {};
}
ClearedGitLocks clear_git_locks(holder_context& context, std::string) {
  context.invoke("clear_git_locks");
  return {};
}
RemoteTestResult test_project_remote(holder_context& context, std::string, const RemoteTest&) {
  context.invoke("test_project_remote");
  return {};
}
ProjectHistoryPage
list_project_history(holder_context& context, std::string, std::int32_t, std::optional<std::string>, std::optional<ListProjectHistoryKind>) {
  context.invoke("list_project_history");
  return {};
}
CardHistoryPage
list_card_history(holder_context& context, std::string, std::string, std::int32_t, std::optional<std::string>) {
  context.invoke("list_card_history");
  return {};
}
CardHistoryComparison compare_card_history(
    holder_context& context,
    std::string,
    std::string,
    std::string,
    std::optional<std::string>,
    CompareCardHistoryMode
) {
  context.invoke("compare_card_history");
  return {};
}
CardHistorySnapshot get_card_history_snapshot(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("get_card_history_snapshot");
  return {};
}
CardHistoryRestoreResult restore_card_history_snapshot(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("restore_card_history_snapshot");
  return {};
}
ResourceHistoryPage
list_resource_history(holder_context& context, std::string, std::string, std::int32_t, std::optional<std::string>) {
  context.invoke("list_resource_history");
  return {};
}
ResourceHistorySnapshot get_resource_history_snapshot(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("get_resource_history_snapshot");
  return {};
}
ResourceHistoryRestoreResult restore_resource_history_snapshot(
    holder_context& context,
    std::string,
    std::string,
    std::string
) {
  context.invoke("restore_resource_history_snapshot");
  return {};
}
std::vector<TrashItem>
list_trash(holder_context& context, std::string, std::optional<std::string>) {
  context.invoke("list_trash");
  return {};
}
TrashEmptyResult empty_trash(holder_context& context, std::string, EmptyTrashType) {
  context.invoke("empty_trash");
  return {};
}
TrashDeleteResult delete_trash_item(holder_context& context, DeleteTrashItemType, std::string) {
  context.invoke("delete_trash_item");
  return {};
}
TrashDeleteResult delete_project_trash_item(
    holder_context& context,
    std::string,
    DeleteProjectTrashItemType,
    std::string
) {
  context.invoke("delete_project_trash_item");
  return {};
}
std::vector<SearchCard> search_cards(
    holder_context& context,
    std::string,
    std::string,
    std::int32_t,
    std::int32_t
) {
  context.invoke("search_cards");
  return {};
}
TermStatistics get_term_statistics(holder_context& context, const TermStatisticsRequest&) {
  context.invoke("get_term_statistics");
  return {};
}
CardKeyphrases get_card_keyphrases(holder_context& context, const CardKeyphrasesRequest&) {
  context.invoke("get_card_keyphrases");
  return {};
}
SimilarCards find_similar_cards(holder_context& context, const SimilarCardsRequest&) {
  context.invoke("find_similar_cards");
  return {};
}
CardConnections suggest_card_connections(holder_context& context, const CardConnectionsRequest&) {
  context.invoke("suggest_card_connections");
  return {};
}
std::vector<SearchMessage> search_ai_messages(
    holder_context& context,
    std::string,
    std::string,
    std::int32_t,
    std::int32_t
) {
  context.invoke("search_ai_messages");
  return {};
}
std::vector<SearchResource> search_resources(
    holder_context& context,
    std::string,
    std::string,
    std::int32_t,
    std::int32_t
) {
  context.invoke("search_resources");
  return {};
}
std::vector<SearchPdfMatch> search_pdf_pages(
    holder_context& context,
    std::string,
    std::string,
    std::int32_t,
    std::int32_t
) {
  context.invoke("search_pdf_pages");
  return {};
}
Tokenization tokenize(const TokenizeRequest&) {
  dispatching->invoke("tokenize");
  return {};
}
Segmentation segment(const SegmentRequest&) {
  dispatching->invoke("segment");
  return {};
}
MergedText merge_text(const MergeTextRequest&) {
  dispatching->invoke("merge_text");
  return {};
}
Keyphrases extract_keyphrases(const KeyphraseRequest&) {
  dispatching->invoke("extract_keyphrases");
  return {};
}
MyCommitAuthor get_my_commit_author(
    holder_context& context,
    std::string,
    GetMyCommitAuthorPreview preview
) {
  REQUIRE(preview == GetMyCommitAuthorPreview::Pseudonym);
  context.invoke("get_my_commit_author");
  return {};
}
MyCommitAuthor set_my_commit_author(
    holder_context& context,
    std::string,
    const MyCommitAuthorChoice& choice
) {
  REQUIRE(choice.mode == MyCommitAuthorChoiceMode::Custom);
  REQUIRE(choice.name == "Bob");
  REQUIRE(choice.email == "bob@example.org");
  REQUIRE_FALSE(choice.expected_revision);
  context.invoke("set_my_commit_author");
  return {};
}
MyIdentity get_my_identity(holder_context& context, std::string) {
  context.invoke("get_my_identity");
  return {};
}
MyIdentity set_my_identity(holder_context& context, std::string, const MyIdentityChoice&) {
  context.invoke("set_my_identity");
  return {};
}
Identity create_identity(holder_context& context, std::string) {
  context.invoke("create_identity");
  return {};
}
IdentityBriefing get_identity_briefing(
    holder_context& context,
    std::string,
    std::string,
    std::string since,
    std::string as_of,
    std::string until,
    std::optional<std::string> viewer_id,
    std::int32_t limit
) {
  CHECK(since == "2026-05-01T00:00:00Z");
  CHECK(as_of == "2026-06-01T00:00:00Z");
  CHECK(until == "2026-07-01T00:00:00Z");
  CHECK(viewer_id == "j");
  CHECK(limit == 2);
  context.invoke("get_identity_briefing");
  return {};
}
Identity get_identity(holder_context& context, std::string, std::string) {
  context.invoke("get_identity");
  return {};
}
std::vector<Link> list_identity_backlinks(holder_context& context, std::string, std::string, bool) {
  context.invoke("list_identity_backlinks");
  return {};
}
Page<Identity>
list_identities(holder_context& context, std::string, std::optional<std::string>, std::int32_t, std::optional<std::string>) {
  context.invoke("list_identities");
  return {};
}
Page<IdentitySearchHit>
search_identities(holder_context& context, std::string, std::string, std::int32_t, std::optional<std::string>) {
  context.invoke("search_identities");
  return {};
}
Identity
set_preferred_name(holder_context& context, std::string, std::string, const PreferredName&) {
  context.invoke("set_preferred_name");
  return {};
}
Claim add_claim(holder_context& context, std::string, const NewClaim&) {
  context.invoke("add_claim");
  return {};
}
Claim get_claim(holder_context& context, std::string, std::string) {
  context.invoke("get_claim");
  return {};
}
GitContributorPage list_git_contributors(
    holder_context& context,
    std::string,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  REQUIRE(limit == 3);
  REQUIRE(cursor == "next");
  context.invoke("list_git_contributors");
  return {};
}
Page<GitAuthorObservation>
list_git_authors(holder_context& context, std::string, std::int32_t limit, std::optional<std::string>) {
  REQUIRE(limit == 2);
  context.invoke("list_git_authors");
  return {};
}
GitAuthorReviewResult apply_git_author_review(
    holder_context& context,
    std::string,
    const GitAuthorReview& review
) {
  REQUIRE(review.action == GitAuthorReviewAction::Correct);
  REQUIRE(review.expected_head_oid == "head");
  REQUIRE(review.authors.at(0).expected_claim_ids.at(0) == "old");
  REQUIRE(review.identity_id == "i");
  REQUIRE(review.previous_claim_id == "old");
  context.invoke("apply_git_author_review");
  return {};
}
Claim confirm_git_author(holder_context& context, std::string, const GitAuthorConfirmation& match) {
  REQUIRE(match.identity_id == "i");
  REQUIRE(match.name == "Bob");
  REQUIRE(match.email == "bob@example.org");
  context.invoke("confirm_git_author");
  return {};
}
Page<Claim>
list_contributor_accounts(holder_context& context, std::string, long long as_of, std::int32_t, std::optional<std::string>) {
  REQUIRE(as_of == 42);
  context.invoke("list_contributor_accounts");
  return {};
}
Page<Claim>
list_git_author_claims(holder_context& context, std::string, std::optional<std::string> person, std::int32_t, std::optional<std::string>) {
  REQUIRE(person == "i");
  context.invoke("list_git_author_claims");
  return {};
}
GitAuthorResolution resolve_git_author(
    holder_context& context,
    std::string,
    std::string name,
    std::string email,
    long long when
) {
  REQUIRE(name == "Bob");
  REQUIRE(email == "bob@example.org");
  REQUIRE(when == 42);
  context.invoke("resolve_git_author");
  return {};
}
Claim propose_identity_match(
    holder_context& context,
    std::string,
    std::string,
    const IdentityMatchProposal& proposal
) {
  REQUIRE(proposal.other_id == "other");
  context.invoke("propose_identity_match");
  return {};
}
Claim decide_identity_match(
    holder_context& context,
    std::string,
    std::string,
    const IdentityMatchReview& review
) {
  REQUIRE(review.decision == IdentityMatchReviewDecision::Decline);
  context.invoke("decide_identity_match");
  return {};
}
IdentityGroup get_identity_group(holder_context& context, std::string, std::string) {
  context.invoke("get_identity_group");
  return {};
}
Claim add_resource_attribution(
    holder_context& context,
    std::string,
    std::string,
    const NewResourceAttribution& attribution
) {
  REQUIRE(attribution.role == NewResourceAttributionRole::Creator);
  REQUIRE(attribution.credit);
  REQUIRE(attribution.credit->text == "A. Smith");
  context.invoke("add_resource_attribution");
  return {};
}
Page<Claim>
list_resource_attributions(holder_context& context, std::string, std::string, std::optional<ListResourceAttributionsRole> role, std::int32_t, std::optional<std::string>) {
  REQUIRE(role == ListResourceAttributionsRole::Sender);
  context.invoke("list_resource_attributions");
  return {};
}
Page<Claim>
list_identity_attributions(holder_context& context, std::string, std::string, std::optional<ListIdentityAttributionsRole> role, std::int32_t, std::optional<std::string>) {
  REQUIRE(role == ListIdentityAttributionsRole::DepictedPerson);
  context.invoke("list_identity_attributions");
  return {};
}
Claim withdraw_claim(holder_context& context, std::string, std::string) {
  context.invoke("withdraw_claim");
  return {};
}
Page<Claim>
list_claims(holder_context& context, std::string, ListClaimsObjectType, std::string, ListClaimsScope, std::int32_t, std::optional<std::string>) {
  context.invoke("list_claims");
  return {};
}

} // namespace holder::contract
// NOLINTEND(performance-unnecessary-value-param)

namespace {
struct ErrorCase {
  const char* code;
  int status;
  std::function<void()> raise;
};
struct RouteCase {
  const char* operation;
  const char* method;
  const char* path;
  const char* body;
  std::vector<ErrorCase> errors;
};
} // namespace

TEST_CASE(
    "Generated core dispatch maps declared failures for every operation",
    "[generated][dispatch]"
) {
  const std::vector<ErrorCase> identity_read{
      {"not_found",
       404,
       [] {
         throw holder::contract::NotFound("operation rejected");
       }},
      {"keyring_unavailable",
       503,
       [] {
         throw holder::contract::KeyringUnavailable("operation rejected");
       }},
      {"key_missing",
       409,
       [] {
         throw holder::contract::KeyMissing("operation rejected");
       }},
      {"data_corrupted",
       500,
       [] {
         throw holder::contract::DataCorrupted("operation rejected");
       }},
      {"repository_locked",
       409,
       [] {
         throw holder::contract::RepositoryLocked("operation rejected");
       }},
  };
  auto author_read = identity_read;
  author_read.push_back({"history_unavailable", 503, [] {
                           throw holder::contract::HistoryUnavailable("operation rejected");
                         }});
  auto identity_write = identity_read;
  identity_write.push_back({"conflict", 409, [] {
                              throw holder::contract::Conflict("operation rejected");
                            }});
  auto author_write = author_read;
  author_write.push_back(identity_write.back());
  const std::vector<RouteCase> routes{
      {"get_my_commit_author",
       "GET",
       "/projects/a/my-commit-author?preview=pseudonym",
       "",
       author_read},
      {"set_my_commit_author",
       "PUT",
       "/projects/a/my-commit-author",
       R"({"expected_revision":null,"mode":"custom","name":"Bob","email":"bob@example.org"})",
       author_write},
      {"get_my_identity", "GET", "/projects/a/my-identity", "", identity_read},
      {"set_my_identity",
       "PUT",
       "/projects/a/my-identity",
       R"({"expected_identity_id":null,"identity_id":"i"})",
       identity_write},
      {"create_identity", "POST", "/projects/a/identities", "", identity_write},
      {"get_identity", "GET", "/projects/a/identities/i", "", identity_read},
      {"get_identity_briefing",
       "GET",
       "/projects/a/identities/i/briefing?since=2026-05-01T00:00:00Z&as_of=2026-06-01T00:00:00Z"
       "&until=2026-07-01T00:00:00Z&viewer_id=j&limit=2",
       "",
       identity_read},
      {"list_identity_milestones",
       "GET",
       "/projects/a/identities/i/milestones?role=responsible&counterpart_id=j&outcome=outstanding"
       "&date_role=due&last_instant=0",
       "",
       identity_read},
      {"list_identity_backlinks",
       "GET",
       "/projects/a/identities/i/backlinks?include_deleted=true",
       "",
       identity_read},
      {"list_identities", "GET", "/projects/a/identities?limit=1&name=Alice", "", identity_read},
      {"search_identities",
       "GET",
       "/search/identities?project_id=a&q=Alice&limit=1",
       "",
       identity_read},
      {"set_preferred_name",
       "PUT",
       "/projects/a/identities/i/preferred-name",
       R"({"expected_claim_id":null,"claim_id":"c"})",
       identity_write},
      {"add_claim",
       "POST",
       "/projects/a/claims",
       R"({"subject":{"object_type":"identity","object_id":"i"},"property":"known_as","value":{"kind":"text","text":"Alice"}})",
       identity_write},
      {"get_claim", "GET", "/projects/a/claims/c", "", identity_read},
      {"list_claims",
       "GET",
       "/projects/a/claims?object_type=identity&object_id=i",
       "",
       identity_read},
      {"list_git_contributors",
       "GET",
       "/projects/a/git-contributors?limit=3&cursor=next",
       "",
       author_read},
      {"list_git_authors", "GET", "/projects/a/git-authors?limit=2", "", author_read},
      {"confirm_git_author",
       "POST",
       "/projects/a/git-authors/claims",
       R"({"identity_id":"i","name":"Bob","email":"bob@example.org"})",
       identity_write},
      {"apply_git_author_review",
       "POST",
       "/projects/a/git-authors/review",
       R"({"action":"correct","expected_head_oid":"head","authors":[{"name":"Bob","email":"bob@example.org","expected_claim_ids":["old"]}],"identity_id":"i","previous_claim_id":"old"})",
       author_write},
      {"list_contributor_accounts",
       "GET",
       "/projects/a/contributor-accounts?as_of=42",
       "",
       identity_read},
      {"list_git_author_claims",
       "GET",
       "/projects/a/git-authors/claims?identity_id=i",
       "",
       identity_read},
      {"resolve_git_author",
       "GET",
       "/projects/a/git-authors/resolve?name=Bob&email=bob@example.org&authored_at=42",
       "",
       identity_read},
      {"propose_identity_match",
       "POST",
       "/projects/a/identities/i/matches",
       R"({"other_id":"other"})",
       identity_write},
      {"decide_identity_match",
       "POST",
       "/projects/a/claims/c/decision",
       R"({"decision":"decline"})",
       identity_write},
      {"get_identity_group", "GET", "/projects/a/identities/i/group", "", identity_read},
      {"add_resource_attribution",
       "POST",
       "/projects/a/resources/paper/attributions",
       R"({"identity_id":"i","role":"creator","credit":{"field":"author","index":0,"text":"A. Smith"}})",
       identity_write},
      {"list_resource_attributions",
       "GET",
       "/projects/a/resources/letter/attributions?role=sender",
       "",
       identity_read},
      {"list_identity_attributions",
       "GET",
       "/projects/a/identities/i/attributions?role=depicted_person",
       "",
       identity_read},
      {"withdraw_claim", "POST", "/projects/a/claims/c/withdraw", "", identity_write},
      {"get_storage_location",
       "GET",
       "/locations/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"create_storage_location",
       "POST",
       "/locations",
       "{\"project_id\":\"a\",\"name\":\"a\",\"provider\":\"local_directory\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"update_storage_location",
       "PATCH",
       "/locations/a",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"delete_storage_location",
       "DELETE",
       "/locations/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"get_card",
       "GET",
       "/projects/a/cards/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"get_card_metadata",
       "GET",
       "/projects/a/cards/a/metadata",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"get_card_breadcrumbs",
       "GET",
       "/projects/a/cards/a/breadcrumbs",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"hierarchy_invalid",
            409,
            [] {
              throw holder::contract::HierarchyInvalid("operation rejected");
            }},
       }},
      {"get_card_neighbours",
       "GET",
       "/projects/a/cards/a/neighbours",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"get_term_statistics",
       "POST",
       "/search/term-statistics",
       "{\"project_id\":\"a\",\"language\":\"en\",\"terms\":[\"a\"]}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"get_card_keyphrases",
       "POST",
       "/search/card-keyphrases",
       "{\"project_id\":\"a\",\"card_id\":\"b\",\"language\":\"en\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"find_similar_cards",
       "POST",
       "/search/similar-cards",
       "{\"project_id\":\"a\",\"card_id\":\"b\",\"language\":\"en\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"suggest_card_connections",
       "POST",
       "/search/card-connections",
       "{\"project_id\":\"a\",\"card_id\":\"b\",\"language\":\"en\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"resolve_card_reference",
       "POST",
       "/card-references/resolve",
       "{\"project_id\":\"a\",\"reference\":\"a\",\"scope\":\"live\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_card_reference_candidates",
       "POST",
       "/card-references/candidates",
       "{\"project_id\":\"a\",\"reference\":\"a\",\"match_kind\":\"exact_title\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_cards",
       "GET",
       "/projects/a/cards",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"create_card",
       "POST",
       "/projects/a/cards",
       "{\"title\":\"a\",\"content\":\"a\",\"parent_card_id\":null}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"update_card",
       "PATCH",
       "/projects/a/cards/a",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"invalid_move",
            422,
            [] {
              throw holder::contract::InvalidMove("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"keep_both_card_versions",
       "POST",
       "/projects/a/cards/a/keep-both",
       R"({"replaced_revision":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","content":"b"})",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"trash_card",
       "DELETE",
       "/projects/a/cards/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"restore_card",
       "POST",
       "/projects/a/cards/a/restore",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"move_card",
       "POST",
       "/projects/a/cards/a/move",
       "{\"intent\":\"into\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"invalid_move",
            422,
            [] {
              throw holder::contract::InvalidMove("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"move_card_to_project",
       "POST",
       "/projects/a/cards/a/move-to-project",
       "{\"project_id\":\"b\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"invalid_move",
            422,
            [] {
              throw holder::contract::InvalidMove("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"add_card_tag",
       "PUT",
       "/projects/a/cards/a/tags/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"remove_card_tag",
       "DELETE",
       "/projects/a/cards/a/tags/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_project_tags",
       "GET",
       "/projects/a/tags",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_link_kinds", "GET", "/link-kinds", "", {}},
      {"list_card_links",
       "GET",
       "/projects/a/cards/a/links",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_card_backlinks",
       "GET",
       "/projects/a/cards/a/backlinks",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"add_card_link",
       "POST",
       "/projects/a/cards/a/links",
       "{\"target_type\":\"card\",\"target_id\":\"a\",\"kind\":\"a\",\"label\":null}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"remove_card_link",
       "DELETE",
       "/projects/a/cards/a/links?target_type=card&target_id=a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_card_milestones",
       "GET",
       "/projects/a/cards/a/milestones",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"add_card_milestone",
       "POST",
       "/projects/a/cards/a/milestones",
       "{\"dates\":[],\"kind\":null,\"description\":null}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"update_card_milestone",
       "PATCH",
       "/projects/a/cards/a/milestones/a",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"remove_card_milestone",
       "DELETE",
       "/projects/a/cards/a/milestones/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_milestones_by_day",
       "GET",
       "/projects/a/milestones/days?first_day=2026-01-01&last_day=2026-01-02&role=due",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_milestones_by_instant",
       "GET",
       "/projects/a/milestones/instants?first_instant=1&last_instant=1&role=due",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"get_calendar",
       "GET",
       "/projects/a/calendar?first_day=2026-01-01&last_day=2026-01-02",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_resources",
       "GET",
       "/projects/a/resources",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_asset_extractions",
       "GET",
       "/projects/a/extractions?asset_id=example",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_card_attachments",
       "GET",
       "/projects/a/cards/a/attachments",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"get_extraction_ocr",
       "GET",
       "/projects/a/extractions/aaaa/ocr",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"get_resource",
       "GET",
       "/projects/a/resources/aaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"create_resource",
       "POST",
       "/projects/a/resources",
       "{\"type\":\"a\",\"label\":\"a\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"update_resource",
       "PATCH",
       "/projects/a/resources/aaaa",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"delete_resource",
       "DELETE",
       "/projects/a/resources/aaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_resource_backlinks",
       "GET",
       "/projects/a/resources/aaaa/backlinks?include_deleted=true",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_card_resources",
       "GET",
       "/projects/a/cards/a/resources",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"attach_card_resource",
       "PUT",
       "/projects/a/cards/a/resources/aaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"detach_card_resource",
       "DELETE",
       "/projects/a/cards/a/resources/aaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_projects", "GET", "/projects", "", {}},
      {"get_project",
       "GET",
       "/projects/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"create_project",
       "POST",
       "/projects",
       "{\"name\":\"a\",\"git_remote_url\":null,\"git_provider\":null,\"privacy_mode\":\"encrypted_git\"}",
       {
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"update_project",
       "PATCH",
       "/projects/a",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"get_project_settings",
       "GET",
       "/projects/a/settings",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"update_project_settings",
       "PATCH",
       "/projects/a/settings",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"delete_project",
       "DELETE",
       "/projects/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"check_project_encryption",
       "GET",
       "/projects/a/encryption-check",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"repair_project_hierarchy",
       "POST",
       "/projects/a/repair-hierarchy",
       "{\"apply\":false}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"rebuild_project",
       "POST",
       "/rebuild",
       "{\"project_id\":\"a\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"rebuild_failed",
            400,
            [] {
              throw holder::contract::RebuildFailed("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"reindex_search", "POST", "/reindex", "", {}},
      {"generate_password", "POST", "/passwords/generate", "", {}},
      {"export_project_recovery_token",
       "POST",
       "/projects/a/recovery-token/export",
       "{\"pin\":\"a\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"import_project_recovery_token",
       "POST",
       "/projects/a/recovery-token/import",
       "{\"pin\":\"1234\",\"recovery_token\":\"token\"}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"recovery_token_invalid",
            400,
            [] {
              throw holder::contract::RecoveryTokenInvalid("operation rejected");
            }},
           {"recovery_token_from_another_version",
            400,
            [] {
              throw holder::contract::RecoveryTokenFromAnotherVersion("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"import_recovery_token_global",
       "POST",
       "/recovery-token/import",
       "{\"pin\":\"1234\",\"recovery_token\":\"token\"}",
       {
           {"recovery_token_invalid",
            400,
            [] {
              throw holder::contract::RecoveryTokenInvalid("operation rejected");
            }},
           {"recovery_token_from_another_version",
            400,
            [] {
              throw holder::contract::RecoveryTokenFromAnotherVersion("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"get_project_sync_state",
       "GET",
       "/projects/a/git/sync-status",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"compare_conflict_copy",
       "GET",
       "/projects/a/git/conflict-copies/b/comparison",
       "",
       {
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"resolve_conflict_copy",
       "POST",
       "/projects/a/git/conflict-copies/b/resolution",
       R"({"review_token":"a","title":"chosen","content":"result"})",
       {
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"trash_conflict_copy",
       "POST",
       "/projects/a/git/conflict-copies/b/trash",
       R"({"cleanup_token":"a"})",
       {
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"separate_conflict_copy",
       "POST",
       "/projects/a/git/conflict-copies/b/separation",
       R"({"review_token":"a","title":"a"})",
       {
           {"conflict",
            409,
            [] {
              throw holder::contract::Conflict("operation rejected");
            }},
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"pull_project",
       "POST",
       "/projects/a/git/pull",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"push_project",
       "POST",
       "/projects/a/git/push",
       "{\"set_upstream\":false}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"sync_project",
       "POST",
       "/projects/a/git/sync",
       "{\"set_upstream\":false}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"sync_project_if_due",
       "POST",
       "/projects/a/git/sync-if-due",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
       }},
      {"clear_git_locks",
       "POST",
       "/projects/a/git/clear-locks",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"test_project_remote",
       "POST",
       "/projects/a/git/test-remote",
       "{}",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
       }},
      {"list_project_history",
       "GET",
       "/projects/a/history",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"list_card_history",
       "GET",
       "/projects/a/history/cards/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"compare_card_history",
       "GET",
       "/projects/a/history/cards/a/compare?to_oid=aaaaaaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"revision_ambiguous",
            409,
            [] {
              throw holder::contract::RevisionAmbiguous("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"get_card_history_snapshot",
       "GET",
       "/projects/a/history/cards/a/snapshot?oid=aaaaaaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"revision_ambiguous",
            409,
            [] {
              throw holder::contract::RevisionAmbiguous("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"restore_card_history_snapshot",
       "POST",
       "/projects/a/history/cards/a/restore?oid=aaaaaaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"revision_ambiguous",
            409,
            [] {
              throw holder::contract::RevisionAmbiguous("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_resource_history",
       "GET",
       "/projects/a/history/resources/guide",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"get_resource_history_snapshot",
       "GET",
       "/projects/a/history/resources/guide/snapshot?oid=aaaaaaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"revision_ambiguous",
            409,
            [] {
              throw holder::contract::RevisionAmbiguous("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_response_too_large",
            413,
            [] {
              throw holder::contract::HistoryResponseTooLarge("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
       }},
      {"restore_resource_history_snapshot",
       "POST",
       "/projects/a/history/resources/guide/restore?oid=aaaaaaaa",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"revision_ambiguous",
            409,
            [] {
              throw holder::contract::RevisionAmbiguous("operation rejected");
            }},
           {"history_key_unavailable",
            409,
            [] {
              throw holder::contract::HistoryKeyUnavailable("operation rejected");
            }},
           {"history_unavailable",
            503,
            [] {
              throw holder::contract::HistoryUnavailable("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"list_trash", "GET", "/trash?project_id=a", "", {}},
      {"empty_trash",
       "DELETE",
       "/trash?project_id=a",
       "",
       {
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"delete_trash_item",
       "DELETE",
       "/trash/card/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"not_trashed",
            409,
            [] {
              throw holder::contract::NotTrashed("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"delete_project_trash_item",
       "DELETE",
       "/projects/a/trash/card/a",
       "",
       {
           {"not_found",
            404,
            [] {
              throw holder::contract::NotFound("operation rejected");
            }},
           {"not_trashed",
            409,
            [] {
              throw holder::contract::NotTrashed("operation rejected");
            }},
           {"keyring_unavailable",
            503,
            [] {
              throw holder::contract::KeyringUnavailable("operation rejected");
            }},
           {"key_missing",
            409,
            [] {
              throw holder::contract::KeyMissing("operation rejected");
            }},
           {"data_corrupted",
            500,
            [] {
              throw holder::contract::DataCorrupted("operation rejected");
            }},
           {"repository_locked",
            409,
            [] {
              throw holder::contract::RepositoryLocked("operation rejected");
            }},
       }},
      {"search_cards", "GET", "/search/cards?project_id=a&q=a", "", {}},
      {"search_ai_messages", "GET", "/search/ai?project_id=a&q=a", "", {}},
      {"search_resources", "GET", "/search/resources?project_id=a&q=a", "", {}},
      {"search_pdf_pages", "GET", "/search/pdf-pages?project_id=a&q=a", "", {}},
      {"tokenize",
       "POST",
       "/text/tokenize",
       "{\"text\":\"a\",\"language\":null,\"scheme\":\"index\"}",
       {}},
      {"segment", "POST", "/text/segment", "{\"text\":\"a\",\"language\":null}", {}},
      {"merge_text", "POST", "/text/merge", "{\"base\":\"a\",\"mine\":\"b\",\"theirs\":\"a\"}", {}},
      {"extract_keyphrases",
       "POST",
       "/text/keyphrases",
       "{\"text\":\"a\",\"language\":null,\"format\":\"plain\"}",
       {}},
  };
  for (const auto& route : routes) {
    CAPTURE(route.operation);
    auto errors = route.errors;
    errors.push_back({"invalid_argument", 400, [] {
                        throw holder::contract::InvalidArgument("operation rejected");
                      }});
    errors.push_back({"internal_error", 500, [] {
                        throw std::runtime_error("operation rejected");
                      }});
    for (const auto& error : errors) {
      CAPTURE(error.code);
      bool called = false;
      holder_context context{[&](std::string_view operation) {
        CHECK(operation == route.operation);
        called = true;
        error.raise();
      }};
      dispatching = &context;
      const auto response = contract_http::dispatch(route.method, route.path, route.body, context);
      INFO((response ? response->body.dump() : "unmatched route"));
      REQUIRE(called);
      REQUIRE(response);
      CHECK(response->operation == route.operation);
      CHECK(response->status == error.status);
      CHECK(
          response->body ==
          nlohmann::json{
              {"ok", false},
              {"error", {{"code", error.code}, {"message", "operation rejected"}}}
          }
      );
    }
    bool called = false;
    holder_context context{[&](std::string_view) {
      called = true;
    }};
    dispatching = &context;
    // Core answering is a success, whatever the route declares.
    const auto answered = contract_http::dispatch(route.method, route.path, route.body, context);
    REQUIRE(answered);
    CHECK(called);
    CHECK(answered->operation == route.operation);
    CHECK(answered->status >= 200);
    CHECK(answered->status < 300);
    CHECK(answered->body["ok"] == true);
    called = false;
    const auto invalid_path = std::string(route.path) +
                              (std::string_view(route.path).find('?') == std::string_view::npos
                                   ? "?"
                                   : "&") +
                              "unexpected=1";
    const auto invalid = contract_http::dispatch(route.method, invalid_path, route.body, context);
    REQUIRE(invalid);
    CHECK(invalid->status == 400);
    CHECK(invalid->operation == route.operation);
    CHECK_FALSE(called);
    // A body is checked against its declared fields too: one the contract does not declare is a
    // 400.
    if (std::string_view(route.body).starts_with('{')) {
      auto body = nlohmann::json::parse(route.body);
      body["unexpected"] = 1;
      const auto unknown = contract_http::dispatch(route.method, route.path, body.dump(), context);
      REQUIRE(unknown);
      CHECK(unknown->status == 400);
      CHECK(
          unknown->body["error"]["message"].get<std::string>().find("has no field unexpected") !=
          std::string::npos
      );
      CHECK_FALSE(called);
    }
  }
}

TEST_CASE(
    "Generated codecs carry the optional fields routes rarely send",
    "[generated][dispatch]"
) {
  // A location's replacement configuration is decoded entry by entry.
  const auto update = contract_json::decode<holder::contract::StorageLocationUpdate>(
      nlohmann::json{{"configuration", {{"bucket", "notes"}, {"region", "eu"}}}}
  );
  REQUIRE(update.configuration.has_value());
  CHECK(
      *update.configuration ==
      std::map<std::string, std::string>{{"bucket", "notes"}, {"region", "eu"}}
  );

  // A link to a card in another project names that project.
  holder::contract::NewLink link;
  link.target_type = holder::contract::NewLinkTargetType::Card;
  link.target_id = "card-2";
  link.target_project_id = "project-2";
  CHECK(contract_json::encode(link)["target_project_id"] == "project-2");

  // Decoding a response type rejects a field the contract does not declare, as requests do.
  CHECK_THROWS_WITH(
      contract_json::decode<holder::contract::CardMetadata>(nlohmann::json{{"unexpected", 1}}),
      "CardMetadata has no field unexpected"
  );

  // A new location's configuration is decoded entry by entry too.
  const auto location = contract_json::decode<holder::contract::NewStorageLocation>(nlohmann::json{
      {"project_id", "project-1"},
      {"name", "Notes"},
      {"provider", "local_directory"},
      {"configuration", {{"path", "/srv/notes"}}}
  });
  CHECK(location.configuration == std::map<std::string, std::string>{{"path", "/srv/notes"}});

  // An update leaves out a name it does not change; it cannot clear one.
  CHECK_THROWS_WITH(
      contract_json::decode<holder::contract::StorageLocationUpdate>(
          nlohmann::json{{"name", nullptr}}
      ),
      "name must not be null"
  );

  // Every declared order reaches core.
  for (const auto* order : {"card_id_asc", "updated_desc"}) {
    CAPTURE(order);
    bool called = false;
    holder_context context{[&](std::string_view operation) {
      CHECK(operation == "list_cards");
      called = true;
    }};
    const auto response = contract_http::dispatch(
        "GET",
        std::string("/projects/a/cards?order=") + order,
        "",
        context
    );
    REQUIRE(response);
    CHECK(response->status == 200);
    CHECK(called);
  }
}
