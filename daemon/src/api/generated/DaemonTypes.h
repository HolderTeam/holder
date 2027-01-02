// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// Complete daemon boundary records and handler signatures.
#pragma once
#include "api/AiRuntimeTypes.h"
#include "api/Contract.h"
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace holder::ai {
class NudgeWording;
}
namespace holder::git {
class GitOps;
}
namespace holder::index {
class FtsIndexer;
}
namespace holder::llm {
class RunnerRegistry;
}
namespace holder::platform {
class Db;
}
namespace holder::privacy {
class SecretStore;
}
namespace holder::auth::chadjeopardy {
class SessionManager;
}
namespace holder::github {
struct GitHubSharing;
}
namespace holder::home {
class DeviceInvitations;
}
namespace holder::scripts {
class Scripts;
}

namespace holder::api::support {
class EventService;
struct RequestSocket;
} // namespace holder::api::support

namespace holder::api {
class TranslationPreviewJobs;
class TagAssignments;
struct HomeToJoin {
  std::string address{};
  std::string server{};
  std::optional<std::string> account{};
  std::optional<std::string> computer{};
  std::optional<std::string> home_code{};
};

struct HomeInvitation {
  std::string invitation_id{};
  std::string status{};
  std::optional<std::string> code{};
  std::optional<holder::api::HomeToJoin> home{};
  std::optional<std::string> device_name{};
  bool wrong_number{};
  std::optional<long long> expires_at{};
  std::optional<std::string> message{};
};

struct HomeInvitationNumber {
  std::string number{};
};

struct GitHubAccount {
  long long account_id{};
  std::string login{};
};

struct GitHubAccountStatus {
  std::optional<holder::api::GitHubAccount> account{};
  bool needs_sign_in{};
};

struct GitHubSignIn {
  std::string attempt_id{};
  std::string status{};
  std::optional<std::string> user_code{};
  std::string verification_url{};
  long long expires_at{};
  std::optional<std::string> message{};
};

struct GitHubProjectSharing {
  std::optional<std::string> repository{};
  std::optional<std::string> access{};
};

struct GitHubContributor {
  long long account_id{};
  std::string login{};
  bool owner{};
  std::optional<bool> can_push{};
};

struct GitHubInvitation {
  long long invitation_id{};
  std::string login{};
  bool expired{};
  std::optional<long long> account_id{};
};

struct GitHubContributors {
  std::string repository{};
  std::vector<holder::api::GitHubContributor> members{};
  std::vector<holder::api::GitHubInvitation> invitations{};
  std::vector<holder::contract::DeviceKeyOwner> devices{};
  std::vector<holder::contract::DeviceKeyOwner> devices_still_syncing{};
  std::vector<holder::api::GitHubAccount> still_listed{};
};

struct GitHubInvitationRequest {
  std::string login{};
};

struct GitHubInvitationResult {
  std::string outcome{};
  std::optional<long long> invitation_id{};
};

struct GitHubCancellationResult {
  std::string outcome{};
};

struct GitHubDeviceRemoval {
  long long deploy_key_id{};
  std::string outcome{};
};

struct GitHubContributorRemoval {
  std::string outcome{};
  bool account_gone{};
  std::vector<holder::api::GitHubDeviceRemoval> devices{};
  bool records_unread{};
  std::optional<std::string> problem{};
};

struct GitHubSetupResult {
  std::string outcome{};
  std::optional<std::string> repository{};
  std::optional<std::string> url{};
};

struct GitHubShareFileRequest {
  std::string pin{};
  std::optional<long long> invitation_id{};
};

struct GitHubShareFile {
  std::string file{};
};

struct GitHubJoinRequest {
  std::optional<std::string> file{};
};

struct GitHubJoinResult {
  std::string outcome{};
};

struct AiProviderSignIn {
  std::string id{};
  std::string status{};
  std::optional<std::string> authorization_url{};
  std::optional<std::string> message{};
};

struct AiProviderSignInResponse {
  bool ok{};
  holder::api::AiProviderSignIn data{};
};

struct AiProviderAccount {
  std::string id{};
  std::string email{};
  bool active{};
  bool allows_plan_use{};
  bool needs_sign_in{};
};

struct AiProviderAccountsResponse {
  bool ok{};
  std::vector<holder::api::AiProviderAccount> data{};
};

struct AiProviderPlanModel {
  std::string id{};
  std::string display_name{};
};

struct AiProviderPlanModelsResponse {
  bool ok{};
  std::vector<holder::api::AiProviderPlanModel> data{};
};

struct AiProviderDisconnect {
  std::vector<holder::api::AiProviderAccount> accounts{};
  bool revocation_confirmed{};
};

struct AiProviderDisconnectResponse {
  bool ok{};
  holder::api::AiProviderDisconnect data{};
};

struct AiLocalModelConfigData {
  std::optional<std::string> fast_model{};
  std::optional<std::string> strong_model{};
  std::optional<std::string> deep_model{};
  std::optional<long long> updated_at{};
};

struct AiLocalModelConfigResponse {
  bool ok{};
  holder::api::AiLocalModelConfigData data{};
};

struct AiLocalModelConfigUpdateRequest {
  std::optional<std::optional<std::string>> fast_model{};
  std::optional<std::optional<std::string>> strong_model{};
  std::optional<std::optional<std::string>> deep_model{};
  std::optional<std::optional<long long>> updated_at{};
};

struct AiProjectCloudAccess {
  std::string project_id{};
  bool cloud_allowed{};
};

struct AiCloudAccess {
  bool cloud_allowed{};
  std::vector<holder::api::AiProjectCloudAccess> projects{};
};

struct AiProjectAccessResponse {
  bool ok{};
  holder::api::AiCloudAccess data{};
};

struct AiProjectAccessUpdate {
  std::optional<std::string> project_id{};
  std::optional<bool> cloud_allowed{};
};

struct AiProviderSetting {
  std::string provider{};
  bool enabled{};
  long long updated_at{};
};

struct AiProviderSettingsData {
  std::vector<holder::api::AiProviderSetting> providers{};
};

struct AiProviderSettingsResponse {
  bool ok{};
  holder::api::AiProviderSettingsData data{};
};

struct AiProviderSettingUpdateRequest {
  std::string provider{};
  bool enabled{};
  std::optional<std::optional<long long>> updated_at{};
};

struct AiProviderSettingResponse {
  bool ok{};
  holder::api::AiProviderSetting data{};
};

struct AiProviderSettingDeleteData {
  std::string provider{};
};

struct AiProviderSettingDeleteResponse {
  bool ok{};
  holder::api::AiProviderSettingDeleteData data{};
};

struct AiProviderCredential {
  std::string provider{};
  bool configured{};
  std::string api_key_preview{};
  long long created_at{};
  long long updated_at{};
};

struct AiProviderCredentialsListData {
  std::vector<holder::api::AiProviderCredential> providers{};
};

struct AiProviderCredentialsListResponse {
  bool ok{};
  holder::api::AiProviderCredentialsListData data{};
};

struct AiProviderCredentialUpsertRequest {
  std::string provider{};
  std::string api_key{};
  std::optional<std::optional<long long>> updated_at{};
};

struct AiProviderCredentialUpsertResponse {
  bool ok{};
  holder::api::AiProviderCredential data{};
};

struct AiProviderCredentialDeleteResponseData {
  std::string provider{};
};

struct AiProviderCredentialDeleteResponse {
  bool ok{};
  holder::api::AiProviderCredentialDeleteResponseData data{};
};

struct AiProviderCatalogApi {
  std::optional<std::optional<std::string>> base_url{};
  std::optional<std::optional<std::string>> kind{};
};

struct AiProviderCatalogAuth {
  std::optional<std::optional<std::string>> type{};
  std::optional<std::optional<std::string>> key_param{};
  std::optional<std::optional<std::string>> header_name{};
  std::optional<std::optional<std::string>> bearer_prefix{};
};

struct AiProviderCatalogModelLimits {
  long long rpm{};
  long long tpm{};
  long long rpd{};
};

struct AiProviderCatalogModel {
  std::string id{};
  std::string endpoint{};
  std::optional<std::string> role{};
  std::optional<std::string> cost_tier{};
  bool default_for_low_budget{};
  holder::api::AiProviderCatalogModelLimits limits{};
};

struct AiProviderCatalogProvider {
  std::string id{};
  std::string display_name{};
  bool enabled{};
  bool configured{};
  std::optional<std::string> cost_tier{};
  std::optional<std::string> setup_url{};
  std::optional<std::string> docs_url{};
  std::optional<std::string> api_key_label{};
  std::optional<std::string> api_key_hint{};
  holder::api::AiProviderCatalogApi api{};
  holder::api::AiProviderCatalogAuth auth{};
  std::vector<holder::api::AiProviderCatalogModel> models{};
};

struct AiProviderCatalogResponseData {
  std::optional<std::string> default_provider{};
  std::vector<holder::api::AiProviderCatalogProvider> providers{};
};

struct AiProviderCatalogResponse {
  bool ok{};
  holder::api::AiProviderCatalogResponseData data{};
};

struct AiNudge {
  std::string nudge_id{};
  std::string kind{};
  std::string project_id{};
  std::optional<std::string> card_id{};
  std::string title{};
  std::string body{};
  nlohmann::json meta_json{};
  std::optional<std::string> basis_fingerprint{};
  std::optional<std::string> basis_commit{};
  long long created_at{};
  std::optional<std::optional<std::vector<std::string>>> suggestions{};
};

struct AiNudgeListData {
  std::vector<holder::api::AiNudge> nudges{};
};

struct AiNudgeListResponse {
  bool ok{};
  holder::api::AiNudgeListData data{};
};

struct AiNudgeCandidate {
  std::string kind{};
  std::string project_id{};
  std::optional<std::optional<std::string>> card_id{};
  long long created_at{};
  std::optional<std::optional<std::string>> basis_fingerprint{};
  std::optional<std::optional<std::string>> basis_commit{};
  nlohmann::json facts{};
};

struct AiNudgeEvaluateData {
  std::string kind{};
  bool accepted{};
  bool should_nudge{};
  std::string reason{};
  std::optional<holder::api::AiNudge> nudge{};
};

struct AiNudgeEvaluateResponse {
  bool ok{};
  holder::api::AiNudgeEvaluateData data{};
};

struct AiNudgeDismissData {
  std::string nudge_id{};
  bool dismissed{};
};

struct AiNudgeDismissResponse {
  bool ok{};
  holder::api::AiNudgeDismissData data{};
};

struct RunnerPullProgress {
  long long completed{};
  long long total{};
  double percent{};
  std::string stage{};
};

struct RunnerPullJob {
  std::string job_id{};
  std::optional<std::optional<std::string>> runner_id{};
  std::optional<std::optional<std::string>> model_ref{};
  std::string model{};
  std::string status{};
  bool active{};
  long long updated_at{};
  std::optional<std::optional<std::string>> error{};
  holder::api::RunnerPullProgress progress{};
};

struct RunnerPullStatusResponse {
  bool ok{};
  holder::api::RunnerPullJob data{};
};

struct PostAiRunnerPullRequest {
  std::string model{};
  std::optional<std::optional<std::string>> runner_id{};
};

struct RunnerPullStartResponseData {
  std::string job_id{};
  std::optional<std::optional<std::string>> runner_id{};
  std::optional<std::optional<std::string>> model_ref{};
  std::string model{};
  std::string status{};
};

struct RunnerPullStartResponse {
  bool ok{};
  holder::api::RunnerPullStartResponseData data{};
};

struct LocalModel {
  std::string name{};
  std::optional<std::optional<std::string>> runner_id{};
  std::optional<std::optional<std::string>> model_ref{};
  std::optional<std::optional<std::string>> digest{};
  std::optional<std::optional<long long>> size{};
  std::optional<std::optional<std::string>> modified_at{};
};

struct AiRunnerRuntime {
  bool configured{};
  bool available{};
  bool spawn_attempted{};
  long long last_checked{};
  std::optional<std::string> version{};
  std::optional<std::string> error{};
  std::vector<holder::api::LocalModel> models{};
  std::vector<holder::api::RunnerPullJob> pulls{};
};

struct AiRunner {
  std::string runner_id{};
  std::string name{};
  std::string kind{};
  std::optional<std::string> base_url{};
  std::string source{};
  bool enabled{};
  long long created_at{};
  long long updated_at{};
  holder::api::AiRunnerRuntime runtime{};
};

struct AiRunnerListResponseData {
  std::vector<holder::api::AiRunner> runners{};
};

struct AiRunnerListResponse {
  bool ok{};
  holder::api::AiRunnerListResponseData data{};
};

struct AiRunnerResponse {
  bool ok{};
  holder::api::AiRunner data{};
};

struct AiRunnerCreateRequest {
  std::string name{};
  std::string kind{};
  std::string base_url{};
  std::optional<std::optional<bool>> enabled{};
};

struct AiRunnerUpdateRequest {
  std::optional<std::optional<std::string>> name{};
  std::optional<std::optional<std::string>> base_url{};
  std::optional<std::optional<bool>> enabled{};
};

struct AiRunnerDeleteResponseData {
  std::string runner_id{};
};

struct AiRunnerDeleteResponse {
  bool ok{};
  holder::api::AiRunnerDeleteResponseData data{};
};

struct AiStatusData {
  long long checked_at{};
  long long active_runs{};
  long long active_pull_jobs{};
  std::vector<holder::api::AiRunner> runners{};
  std::vector<holder::api::AiProviderCredential> cloud{};
  long long cloud_configured_providers{};
};

struct AiStatusResponse {
  bool ok{};
  holder::api::AiStatusData data{};
};

struct CasteInfo {
  std::string name{};
  std::optional<std::string> reason{};
};

struct CasteRecommendedModel {
  std::string tag{};
  std::optional<std::string> provider{};
  std::optional<std::string> engine{};
  std::optional<std::string> category{};
  std::string required_caste{};
  bool installed{};
};

struct RunnerCapabilitiesData {
  holder::api::AiLocalModelConfigData local_model_config{};
  std::optional<std::optional<holder::api::CasteInfo>> caste{};
  std::vector<holder::api::AiRunner> runners{};
  std::vector<holder::api::CasteRecommendedModel> recommended_models{};
  std::vector<holder::api::CasteRecommendedModel> recommended_install{};
};

struct RunnerCapabilitiesResponse {
  bool ok{};
  holder::api::RunnerCapabilitiesData data{};
};

struct AiThread {
  std::string thread_id{};
  std::string project_id{};
  std::optional<std::optional<std::string>> card_id{};
  std::string title{};
  long long created_at{};
  long long updated_at{};
};

struct AiThreadListResponse {
  bool ok{};
  std::vector<holder::api::AiThread> data{};
};

struct AiThreadGetResponse {
  bool ok{};
  holder::api::AiThread data{};
};

struct AiThreadCreateRequest {
  std::optional<std::optional<std::string>> thread_id{};
  std::string project_id{};
  std::string title{};
  std::optional<std::optional<std::string>> card_id{};
  std::optional<std::optional<long long>> created_at{};
  std::optional<std::optional<long long>> updated_at{};
};

struct AiThreadCreateResponseData {
  std::string thread_id{};
};

struct AiThreadCreateResponse {
  bool ok{};
  holder::api::AiThreadCreateResponseData data{};
};

struct AiThreadUpdateRequest {
  std::optional<std::optional<std::string>> title{};
  std::optional<std::optional<std::string>> card_id{};
  long long updated_at{};
};

struct AiThreadPatchResponseData {
  std::string thread_id{};
};

struct AiThreadPatchResponse {
  bool ok{};
  holder::api::AiThreadPatchResponseData data{};
};

struct AiMessage {
  std::string message_id{};
  std::string thread_id{};
  std::string role{};
  std::string source{};
  std::optional<std::string> provider{};
  std::optional<std::string> model{};
  std::string content{};
  long long created_at{};
  std::optional<long long> deleted_at{};
  std::optional<std::string> prompt_hash{};
  std::optional<std::string> meta_json{};
};

struct AiMessageListResponse {
  bool ok{};
  std::vector<holder::api::AiMessage> data{};
};

struct AiMessageGetResponse {
  bool ok{};
  holder::api::AiMessage data{};
};

struct CardLink {
  std::string from_card_id{};
  std::string to_card_id{};
  std::optional<std::optional<std::string>> target_project_id{};
  std::optional<std::optional<std::string>> source_project_id{};
  std::string to_type{};
  std::string kind{};
  std::optional<std::optional<std::string>> label{};
  long long created_at{};
};

struct CardLinkListResponse {
  bool ok{};
  std::vector<holder::api::CardLink> data{};
};

struct AiMessageCreateRequest {
  std::optional<std::optional<std::string>> message_id{};
  std::string thread_id{};
  std::string role{};
  std::string source{};
  std::optional<std::optional<std::string>> provider{};
  std::optional<std::optional<std::string>> model{};
  std::string content{};
  std::optional<std::optional<long long>> created_at{};
  std::optional<std::optional<std::string>> prompt_hash{};
  std::optional<std::optional<std::string>> meta_json{};
};

struct AiMessageCreateResponseData {
  std::string message_id{};
};

struct AiMessageCreateResponse {
  bool ok{};
  holder::api::AiMessageCreateResponseData data{};
};

struct AiMessageUpdateRequest {
  std::optional<std::optional<std::string>> role{};
  std::optional<std::optional<std::string>> source{};
  std::optional<std::optional<std::string>> provider{};
  std::optional<std::optional<std::string>> model{};
  std::optional<std::optional<std::string>> content{};
  std::optional<std::optional<long long>> created_at{};
  std::optional<std::optional<std::string>> prompt_hash{};
  std::optional<std::optional<std::string>> meta_json{};
};

struct AiMessageUpdateResponseData {
  std::string message_id{};
};

struct AiMessageUpdateResponse {
  bool ok{};
  holder::api::AiMessageUpdateResponseData data{};
};

struct AiMessageCaptureRequest {
  std::string project_id{};
  std::optional<std::optional<std::string>> thread_id{};
  std::string prompt{};
  std::string response{};
  std::optional<std::optional<std::string>> source{};
  std::optional<std::optional<std::string>> provider{};
  std::optional<std::optional<std::string>> model{};
  std::optional<std::optional<std::string>> url{};
  std::optional<std::optional<nlohmann::json>> context{};
  std::optional<std::optional<long long>> created_at{};
};

struct AiMessageCaptureResponseData {
  std::string thread_id{};
  std::string user_message_id{};
  std::string assistant_message_id{};
};

struct AiMessageCaptureResponse {
  bool ok{};
  holder::api::AiMessageCaptureResponseData data{};
};

struct CardLinkCreateRequest {
  std::string to_card_id{};
  std::optional<std::optional<std::string>> target_project_id{};
  std::optional<std::optional<std::string>> to_type{};
  std::optional<std::optional<std::string>> kind{};
  std::optional<std::optional<std::string>> label{};
  std::optional<std::optional<long long>> created_at{};
};

struct CardLinkCreateResponse {
  bool ok{};
  holder::api::CardLink data{};
};

struct CardLinkDeleteRequest {
  std::optional<std::optional<std::string>> to_card_id{};
  std::optional<std::optional<std::string>> target_project_id{};
  std::optional<std::optional<std::string>> to_type{};
  std::optional<std::optional<std::string>> kind{};
};

struct AiTagSelection {
  std::string project_id{};
  std::vector<std::string> card_ids{};
  std::vector<std::string> tags{};
  std::string runner_id{};
  std::string model{};
};

struct AiTagPermission {
  std::string assignment_id{};
  std::string project_id{};
  std::string project_name{};
  std::vector<std::string> card_ids{};
  std::vector<std::string> tags{};
  std::string runner_id{};
  std::string model{};
  std::string account{};
  long long expires_at{};
  long long max_calls{};
  long long max_changes{};
  long long calls{};
  long long changed{};
  long long processed{};
  std::string status{};
  std::string confirmation{};
  std::vector<std::string> too_long_card_ids{};
};

struct AiTagPermissions {
  bool ok{};
  std::vector<holder::api::AiTagPermission> data{};
};

struct AiTagConfirmation {
  std::string confirmation{};
};

struct AiTagStop {
  bool revoke{};
};

struct AiLinkSelection {
  std::string project_id{};
  std::vector<std::string> card_ids{};
  std::string target_id{};
  std::string runner_id{};
  std::string model{};
};

struct AiLinkPermission {
  std::string assignment_id{};
  std::string project_id{};
  std::string project_name{};
  std::vector<std::string> card_ids{};
  std::vector<std::string> source_titles{};
  std::string target_id{};
  std::string target_title{};
  std::string runner_id{};
  std::string model{};
  std::string account{};
  long long expires_at{};
  long long max_calls{};
  long long max_changes{};
  long long calls{};
  long long changed{};
  long long processed{};
  std::string status{};
  std::string confirmation{};
  std::vector<std::string> too_long_card_ids{};
};

struct AiLinkPermissions {
  bool ok{};
  std::vector<holder::api::AiLinkPermission> data{};
};

struct AiSummarySelection {
  std::string project_id{};
  std::vector<std::string> card_ids{};
  std::string parent_id{};
  std::string runner_id{};
  std::string model{};
};

struct AiSummaryPermission {
  std::string assignment_id{};
  std::string project_id{};
  std::string project_name{};
  std::vector<std::string> card_ids{};
  std::vector<std::string> source_titles{};
  std::string parent_id{};
  std::string parent_title{};
  std::string runner_id{};
  std::string model{};
  std::string account{};
  long long expires_at{};
  long long max_calls{};
  long long max_changes{};
  long long calls{};
  long long changed{};
  long long processed{};
  std::string status{};
  std::string confirmation{};
  std::vector<std::string> too_long_card_ids{};
};

struct AiSummaryPermissions {
  bool ok{};
  std::vector<holder::api::AiSummaryPermission> data{};
};

struct AiAssignmentChange {
  std::string kind{};
  std::string card_id{};
  std::string target_id{};
  std::string status{};
  std::string commit_oid{};
  std::string undo_status{};
  std::string undo_oid{};
  std::optional<std::optional<std::string>> source_id{};
};

struct AiAssignment {
  std::string assignment_id{};
  std::string assistant{};
  std::string approved_by{};
  long long approved_at{};
  std::vector<holder::api::AiAssignmentChange> changes{};
  std::string delegation_status{};
};

struct AiAssignmentPage {
  bool ok{};
  std::vector<holder::api::AiAssignment> data{};
  std::string next_cursor{};
};

struct AiAssignmentUndoRequest {
  std::string project_id{};
  std::string action{};
  std::vector<std::string> saves{};
  std::vector<std::string> trash{};
  std::string preview{};
};

struct AiAssignmentUndoChange {
  std::string commit_oid{};
  std::string status{};
  std::string title{};
  std::string value{};
  std::optional<std::string> target_title{};
};

struct AiAssignmentUndo {
  std::string preview{};
  std::string head_oid{};
  std::vector<holder::api::AiAssignmentUndoChange> changes{};
};

struct AiAssignmentUndoResponse {
  bool ok{};
  holder::api::AiAssignmentUndo data{};
};

struct AiPlanChange {
  std::string kind{};
  std::string source{};
  std::string title{};
  std::string value{};
  std::string target_id{};
  std::string target_revision{};
  bool edited_by_user{false};
};

struct AiPlanDecision {
  std::string project_id{};
  std::string thread_id{};
  std::string action{};
  std::string card_id{};
  std::string source_revision{};
  std::string before{};
  std::vector<holder::api::AiPlanChange> changes{};
};

struct AiCardOutcome {
  std::string card_id{};
  std::string status{};
};

struct AiCardDecisionResponse {
  bool ok{};
  std::vector<holder::api::AiCardOutcome> data{};
};

struct AiConnectionAddition {
  std::string kind{};
  std::string value{};
  std::string target_revision{};
};

struct AiConnectionDecision {
  std::string project_id{};
  std::string thread_id{};
  std::string action{};
  std::string card_id{};
  std::string source_revision{};
  std::string base_revision{};
  std::vector<holder::api::AiConnectionAddition> additions{};
};

struct AiCardEditDecision {
  std::string project_id{};
  std::string thread_id{};
  std::string action{};
  std::string card_id{};
  std::string source_revision{};
  std::string base_revision{};
  std::string before{};
  std::string after{};
  bool edited_by_user{false};
};

struct AiCardDraft {
  std::string title{};
  std::string content{};
  bool edited_by_user{false};
};

struct AiCardDecision {
  std::string project_id{};
  std::string thread_id{};
  std::string action{};
  std::vector<holder::api::AiCardDraft> cards{};
};

struct AiRunItem {
  std::string run_id{};
  std::optional<std::optional<std::string>> project_id{};
  std::optional<std::optional<std::string>> thread_id{};
  std::optional<std::optional<std::string>> message_id{};
  std::string mode{};
  std::string prompt{};
  std::optional<std::optional<std::string>> context_json{};
  std::optional<std::optional<std::string>> router_model{};
  std::optional<std::optional<std::string>> router_runner_id{};
  std::optional<std::optional<std::string>> ranked_json{};
  std::optional<std::optional<std::string>> policy_trace_json{};
  std::optional<std::optional<nlohmann::json>> policy_trace{};
  std::optional<std::optional<std::string>> chosen_model{};
  std::optional<std::optional<std::string>> chosen_runner_id{};
  std::string status{};
  std::optional<std::optional<std::string>> error{};
  long long created_at{};
  long long updated_at{};
};

struct AiRunListResponse {
  bool ok{};
  std::vector<holder::api::AiRunItem> data{};
};

struct AiRunGetResponse {
  bool ok{};
  holder::api::AiRunItem data{};
};

struct AiRunCreateRequest {
  std::string prompt{};
  std::optional<std::optional<std::string>> mode{};
  std::optional<std::optional<std::string>> model{};
  std::optional<std::optional<std::string>> provider{};
  std::optional<std::optional<std::string>> cloud_auth{};
  std::optional<std::optional<std::string>> project_id{};
  std::optional<std::optional<std::string>> thread_id{};
  std::optional<std::optional<nlohmann::json>> context{};
  std::optional<std::optional<std::string>> runner_id{};
  std::optional<bool> draft_cards{};
  std::optional<std::string> edit_revision{};
  std::optional<std::string> connections_revision{};
  std::optional<std::string> plan_revision{};
  std::optional<bool> plan_lookups{};
};

struct AiRunEventData {
  std::string run_id{};
  std::optional<std::optional<std::string>> status{};
  std::optional<std::optional<long long>> created_at{};
  std::optional<std::optional<std::string>> delta{};
  std::optional<std::optional<std::string>> message{};
  std::optional<std::optional<std::string>> error{};
  std::optional<std::optional<std::string>> error_code{};
  std::optional<std::optional<bool>> question_saved{};
  std::optional<std::optional<std::string>> runner_id{};
  std::optional<std::optional<std::string>> model_ref{};
  std::optional<std::optional<std::string>> model{};
  std::optional<std::optional<std::string>> provider{};
  std::optional<std::optional<bool>> context_compacted{};
  std::optional<std::optional<long long>> cooldown_until{};
  std::optional<std::optional<std::string>> router_model{};
  std::optional<std::optional<std::vector<std::string>>> ranked{};
  std::optional<std::optional<bool>> partial{};
  std::optional<std::optional<std::string>> cut_short{};
};

struct AiStreamResyncData {
  std::string reason{};
};

struct AliveResponse {
  bool ok{};
};

struct HealthPrivacy {
  std::string backend{};
  bool project_mode_supported{};
};

struct HealthData {
  bool db_ok{};
  long long uptime_ms{};
  std::string api_version{};
  std::string server_version{};
  std::int32_t pid{};
  holder::api::HealthPrivacy privacy{};
};

struct HealthResponse {
  bool ok{};
  holder::api::HealthData data{};
};

struct ByeResponse {
  bool ok{};
};

struct GoogleDriveAuthorization {
  std::string authorization_url{};
};

struct GoogleDriveAuthorizeResponse {
  bool ok{};
  holder::api::GoogleDriveAuthorization data{};
};

struct LocationBindingRequest {
  std::map<std::string, std::string> values{};
  std::optional<std::string> preview{};
};

struct LocationAction {
  std::string location_id{};
  std::optional<bool> bound{};
  std::optional<std::optional<std::string>> binding_preview{};
};

struct LocationActionResponse {
  bool ok{};
  holder::api::LocationAction data{};
};

struct StorageLocationListResponse {
  bool ok{};
  std::vector<holder::contract::ProjectStorageLocation> data{};
  std::optional<std::string> preferred_location_id{};
};

struct PreferredLocationRequest {
  std::string project_id{};
  std::string location_id{};
};

struct LocationTest {
  bool available{};
};

struct LocationTestResponse {
  bool ok{};
  holder::api::LocationTest data{};
};

struct EventCheckpoint {
  std::string cursor{};
  std::map<std::string, std::optional<std::string>> git_revisions{};
  std::map<std::string, std::string> history_urls{};
};

struct EventCheckpointResponse {
  bool ok{};
  holder::api::EventCheckpoint data{};
};

struct ChangeEventData {
  std::string entity{};
  std::string entity_id{};
  std::optional<std::string> project_id{};
  bool deleted{};
  std::optional<std::string> git_revision{};
};

struct EventResyncData : EventCheckpoint {
  std::string reason{};
  std::optional<std::string> last_revision{};
};

struct AssetImportRequest {
  std::string project_id{};
  std::string card_id{};
  std::string location_id{};
  std::string source_path{};
};

struct AssetImportJob {
  std::string job_id{};
  std::string status{};
  std::optional<std::string> resource_id{};
  std::optional<std::string> asset_id{};
  bool duplicate_reused{};
  bool link_created{};
  std::optional<std::string> error{};
};

struct ScriptPython {
  std::string version{};
  long long download_bytes{};
  std::string status{};
  long long received_bytes{};
  std::optional<std::string> error{};
};

struct ScriptRun {
  std::string run_id{};
  std::string card_id{};
  long long started_at{};
  std::optional<long long> ended_at{};
  std::string status{};
};

struct ScriptSummary {
  std::string card_id{};
  std::string revision{};
  std::string title{};
  std::string description{};
  std::string permission{};
  std::optional<holder::api::ScriptRun> last_run{};
};

struct ScriptList {
  std::vector<holder::api::ScriptSummary> scripts{};
};

struct ScriptDetails {
  holder::api::ScriptSummary script{};
  std::optional<std::string> code{};
  std::optional<std::string> allowed_code{};
  std::optional<long long> allowed_at{};
  std::vector<holder::api::ScriptRun> runs{};
};

struct ScriptPermission {
  std::string code{};
};

struct ScriptRunDetails {
  holder::api::ScriptRun run{};
  std::string code{};
  std::string output{};
};

struct OcrPack {
  std::string pack_id{};
  std::string language{};
  std::string version{};
  std::string sha256{};
  std::int32_t download_bytes{};
  std::string status{};
};

struct OcrPackCatalog {
  std::vector<holder::api::OcrPack> packs{};
};

struct TranslationPack {
  std::string pack_id{};
  std::string source_language{};
  std::string source_name{};
  std::string target_language{};
  std::string version{};
  std::string sha256{};
  long long download_bytes{};
  std::string status{};
  long long received_bytes{};
  std::optional<std::string> error{};
};

struct TranslationPackCatalog {
  std::vector<holder::api::TranslationPack> packs{};
};

struct TranslationGpuSettings {
  bool enabled{};
  bool available{};
};

struct TranslationGpuPreference {
  bool enabled{};
};

struct ProjectTranslationTarget {
  std::string project_id{};
  std::string language{};
};

struct PrimaryTranslationSettings {
  std::string language{};
  std::vector<std::string> supported_languages{};
  std::vector<holder::api::ProjectTranslationTarget> project_languages{};
};

struct PrimaryTranslationLanguage {
  std::string language{};
  bool seed_if_unset{false};
};

struct ProjectTranslationLanguage {
  std::optional<std::string> language{};
};

struct AutomaticPdfTranslationNeeds {
  std::string target_language{};
  std::vector<std::string> missing_packs{};
  std::vector<std::string> unsupported_languages{};
};

struct TranslationPreviewRequest {
  std::string extraction_id{};
  std::string target_language{};
  std::optional<std::string> source_language{};
};

struct PlanningStep {
  std::string action_id{};
  std::int32_t cost{};
  std::string outcome{};
  std::string detail{};
};

struct PlanningTrace {
  std::string status{};
  std::vector<holder::api::PlanningStep> steps{};
};

struct TranslationPreviewJob {
  std::string job_id{};
  std::string status{};
  std::optional<holder::contract::NewTranslation> result{};
  std::optional<std::string> error{};
  std::optional<holder::api::PlanningTrace> planning_trace{};
};

struct TranslationPreviewDiscard {
  bool discarded{};
};

struct ExtractionPreview {
  std::string preview_id{};
  holder::contract::Extraction result{};
  std::optional<std::string> base_revision{};
  std::optional<holder::api::PlanningTrace> planning_trace{};
};

struct ExtractionDecision {
  std::string mode{};
};

struct ExtractionPreviewDiscard {
  bool discarded{};
};

holder::api::HomeInvitation start_home_invitation(
    holder::home::DeviceInvitations* device_invitations
);

holder::api::HomeInvitation get_home_invitation(
    holder::home::DeviceInvitations* device_invitations,
    std::string invitation_id
);

holder::api::HomeInvitation type_home_invitation_number(
    holder::home::DeviceInvitations* device_invitations,
    std::string invitation_id,
    holder::api::HomeInvitationNumber request
);

holder::api::HomeInvitation cancel_home_invitation(
    holder::home::DeviceInvitations* device_invitations,
    std::string invitation_id
);

holder::api::GitHubAccountStatus get_github_account(holder::github::GitHubSharing* github_sharing);

holder::api::GitHubAccountStatus sign_out_of_github(holder::github::GitHubSharing* github_sharing);

holder::api::GitHubSignIn start_github_sign_in(holder::github::GitHubSharing* github_sharing);

holder::api::GitHubSignIn get_github_sign_in(
    holder::github::GitHubSharing* github_sharing,
    std::string attempt_id
);

holder::api::GitHubSignIn cancel_github_sign_in(
    holder::github::GitHubSharing* github_sharing,
    std::string attempt_id
);

holder::api::GitHubProjectSharing get_project_github_sharing(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    std::string project_id
);

holder::api::GitHubContributors list_github_contributors(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    std::string project_id
);

holder::api::GitHubInvitationResult invite_github_contributor(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    std::string project_id,
    holder::api::GitHubInvitationRequest request
);

holder::api::GitHubCancellationResult cancel_github_invitation(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    std::string project_id,
    std::string invitation_id,
    std::string login
);

holder::api::GitHubContributorRemoval remove_github_contributor(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string project_id,
    std::string account_id
);

holder::api::GitHubSetupResult set_up_github_repository(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string project_id
);

holder::api::GitHubShareFile write_github_share_file(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string project_id,
    holder::api::GitHubShareFileRequest request
);

holder::api::GitHubJoinResult join_github_project(
    holder::github::GitHubSharing* github_sharing,
    holder::platform::Db& db,
    std::string project_id,
    holder::api::GitHubJoinRequest request
);

holder::api::AiProviderSignInResponse start_provider_sign_in(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider,
    std::optional<std::string> account,
    std::optional<std::string> mode
);

holder::api::AiProviderSignInResponse get_provider_sign_in(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider,
    std::string attempt
);

holder::api::AiProviderSignInResponse cancel_provider_sign_in(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider,
    std::string attempt
);

holder::api::AiProviderAccountsResponse list_provider_accounts(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider
);

holder::api::AiProviderPlanModelsResponse list_provider_plan_models(
    holder::platform::Db& db,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider
);

holder::api::AiProviderAccountsResponse select_provider_account(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider,
    std::string account
);

holder::api::AiProviderDisconnectResponse disconnect_provider_account(
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    std::string provider,
    std::string account
);

holder::api::AiLocalModelConfigResponse get_local_model_config(holder::platform::Db& db);

holder::api::AiLocalModelConfigResponse put_local_model_config(
    holder::platform::Db& db,
    holder::api::AiLocalModelConfigUpdateRequest request
);

holder::api::AiProjectAccessResponse get_ai_project_access(holder::platform::Db& db);

holder::api::AiProjectAccessResponse set_ai_project_access(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments,
    holder::api::AiProjectAccessUpdate request
);

holder::api::AiProviderSettingsResponse list_provider_settings(holder::platform::Db& db);

holder::api::AiProviderSettingResponse set_provider_setting(
    holder::platform::Db& db,
    holder::api::AiProviderSettingUpdateRequest request
);

holder::api::AiProviderSettingDeleteResponse delete_provider_setting(
    holder::platform::Db& db,
    std::string provider
);

holder::api::AiProviderCredentialsListResponse list_provider_credentials(holder::platform::Db& db);

holder::api::AiProviderCredentialUpsertResponse upsert_provider_credential(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::api::AiProviderCredentialUpsertRequest request
);

holder::api::AiProviderCredentialDeleteResponse delete_provider_credential(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    std::string provider
);

holder::api::AiProviderCatalogResponse get_ai_provider_catalog(holder::platform::Db& db);

holder::api::AiNudgeListResponse get_ai_nudges(
    holder::platform::Db& db,
    std::string project_id,
    std::optional<std::string> card_id
);

holder::api::AiNudgeEvaluateResponse post_ai_nudges_evaluate(
    holder::platform::Db& db,
    holder::ai::NudgeWording* nudge_wording,
    holder::api::AiNudgeCandidate candidate
);

holder::api::AiNudgeDismissResponse post_ai_nudges_nudge_id_dismiss(
    holder::platform::Db& db,
    std::string nudge_id
);

holder::api::RunnerPullStatusResponse get_pull_status(
    holder::llm::RunnerRegistry* registry,
    std::optional<std::string> runner_id,
    std::string job_id
);

holder::api::RunnerPullStartResponse post_ai_runner_pull(
    holder::llm::RunnerRegistry* registry,
    holder::api::PostAiRunnerPullRequest request
);

api_runtime::host_value get_ai_runner_pull_job_id_events(
    holder::llm::RunnerRegistry* registry,
    holder::api::support::EventService* events,
    std::optional<std::string> runner_id,
    std::optional<std::string> last_event_id,
    std::string job_id
);

holder::api::AiRunnerListResponse get_ai_runners(holder::llm::RunnerRegistry* registry);

holder::api::AiRunnerResponse get_ai_runner(
    holder::llm::RunnerRegistry* registry,
    std::string runner_id
);

holder::api::AiRunnerResponse post_ai_runners(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry,
    const std::function<std::string()>& uuid_v4,
    holder::api::AiRunnerCreateRequest request
);

holder::api::AiRunnerResponse patch_ai_runners_runner_id(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry,
    std::string runner_id,
    holder::api::AiRunnerUpdateRequest request
);

holder::api::AiRunnerDeleteResponse delete_ai_runners_runner_id(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry,
    std::string runner_id
);

holder::api::AiRunnerResponse post_ai_runners_runner_id_retry(
    holder::llm::RunnerRegistry* registry,
    std::string runner_id
);

holder::api::AiStatusResponse get_ai_status(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry
);

holder::api::RunnerCapabilitiesResponse get_ai_capabilities(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* registry,
    std::optional<std::string> runner_id
);

holder::api::AiThreadListResponse get_ai_threads(holder::platform::Db& db, std::string project_id);

holder::api::AiThreadGetResponse get_ai_thread(holder::platform::Db& db, std::string thread_id);

holder::api::AiThreadCreateResponse post_ai_threads(
    holder::platform::Db& db,
    const std::function<std::string()>& uuid_v4,
    holder::api::AiThreadCreateRequest request
);

holder::api::AiThreadPatchResponse patch_ai_threads_thread_id(
    holder::platform::Db& db,
    std::string thread_id,
    holder::api::AiThreadUpdateRequest request
);

holder::api::AiThreadPatchResponse delete_ai_threads_thread_id(
    holder::platform::Db& db,
    std::string thread_id
);

holder::api::AiMessageListResponse get_ai_messages(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string thread_id,
    std::optional<int> include_deleted
);

holder::api::AiMessageGetResponse get_ai_message(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id
);

holder::api::CardLinkListResponse get_ai_message_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id,
    std::optional<int> include_deleted
);

holder::api::CardLinkListResponse get_ai_message_backlinks(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id,
    std::optional<int> include_deleted
);

holder::api::AiMessageCreateResponse post_ai_messages(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::function<std::string()>& uuid_v4,
    holder::api::AiMessageCreateRequest request
);

holder::api::AiMessageUpdateResponse patch_ai_messages_message_id(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id,
    holder::api::AiMessageUpdateRequest request
);

holder::api::AiMessageUpdateResponse delete_ai_messages_message_id(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id
);

holder::api::AiMessageUpdateResponse post_ai_messages_message_id_restore(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id
);

holder::api::AiMessageCaptureResponse post_ai_messages_capture(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::function<std::string()>& uuid_v4,
    holder::api::AiMessageCaptureRequest request
);

holder::api::CardLinkCreateResponse post_ai_messages_message_id_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id,
    holder::api::CardLinkCreateRequest request
);

holder::api::AiMessageCreateResponse delete_ai_messages_message_id_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string message_id,
    holder::api::CardLinkDeleteRequest request
);

holder::api::AiTagPermissions preview_ai_tags(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    holder::api::AiTagSelection request
);

holder::api::AiTagPermissions get_ai_tags(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments
);

holder::api::AiTagPermissions run_ai_tags(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagConfirmation request
);

holder::api::AiTagPermissions stop_ai_tags(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagStop request
);

holder::api::AiLinkPermissions preview_ai_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    holder::api::AiLinkSelection request
);

holder::api::AiLinkPermissions get_ai_links(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments
);

holder::api::AiLinkPermissions run_ai_links(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagConfirmation request
);

holder::api::AiLinkPermissions stop_ai_links(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagStop request
);

holder::api::AiSummaryPermissions preview_ai_summaries(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    holder::api::AiSummarySelection request
);

holder::api::AiSummaryPermissions get_ai_summaries(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments
);

holder::api::AiSummaryPermissions run_ai_summaries(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::llm::RunnerRegistry* registry,
    holder::privacy::SecretStore* secret_store,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagConfirmation request
);

holder::api::AiSummaryPermissions stop_ai_summaries(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiTagStop request
);

holder::api::AiAssignmentPage get_ai_assignments(
    holder::platform::Db& db,
    holder::api::TagAssignments* tag_assignments,
    std::string project_id,
    std::optional<std::string> cursor
);

holder::api::AiAssignmentUndoResponse undo_ai_assignment(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    holder::api::TagAssignments* tag_assignments,
    std::string assignment_id,
    holder::api::AiAssignmentUndoRequest request
);

holder::api::AiCardDecisionResponse decide_ai_plan(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    holder::api::AiPlanDecision request
);

holder::api::AiCardDecisionResponse decide_ai_connections(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    holder::api::AiConnectionDecision request
);

holder::api::AiCardDecisionResponse decide_ai_edit(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    holder::api::AiCardEditDecision request
);

holder::api::AiCardDecisionResponse decide_ai_cards(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git_ops,
    std::string run_id,
    holder::api::AiCardDecision request
);

holder::api::AiRunListResponse get_ai_runs(
    holder::platform::Db& db,
    std::optional<std::string> project_id,
    std::optional<std::string> thread_id
);

holder::api::AiRunGetResponse get_ai_run(holder::platform::Db& db, std::string run_id);

api_runtime::host_value post_ai_runs(
    holder::api::support::RequestSocket* socket,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::llm::RunnerRegistry* registry,
    const std::function<std::string()>& uuid_v4,
    holder::api::support::EventService* events,
    holder::auth::chadjeopardy::SessionManager* provider_sessions,
    holder::api::AiRunCreateRequest request
);

api_runtime::host_value get_ai_runs_run_id_events(
    holder::platform::Db& db,
    holder::api::support::EventService* events,
    std::optional<std::string> last_event_id,
    std::string run_id
);

std::string download_openapi_yaml();

nlohmann::json download_openapi_json();

std::string download_ai_catalog_yaml();

nlohmann::json download_ai_catalog_json();

std::string download_git_providers_yaml();

nlohmann::json download_git_providers_json();

api_runtime::host_value get_docs();

api_runtime::host_value get_docs_file(std::string file);

holder::api::AliveResponse check_alive();

std::string get_ping();

holder::api::HealthResponse get_health(
    holder::platform::Db& db,
    std::chrono::steady_clock::time_point started_at
);

holder::api::ByeResponse say_goodbye();

holder::api::GoogleDriveAuthorizeResponse post_locations_location_id_oauth_google_drive_authorize(
    holder::platform::Db& db,
    const std::optional<std::string>& host,
    std::string location_id
);

api_runtime::host_value get_locations_location_id_oauth_google_drive_callback(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::optional<std::string>& host,
    std::string location_id,
    std::optional<std::string> code,
    std::optional<std::string> state,
    std::optional<std::string> error
);

api_runtime::host_value get_resources_resource_id_assets_asset_id_content(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> placement_id
);

api_runtime::host_value download_recovery_snapshot(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    std::string project_id,
    bool stream
);

holder::api::LocationActionResponse put_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    std::string location_id,
    holder::api::LocationBindingRequest request
);

holder::api::StorageLocationListResponse get_locations(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    std::string project_id
);

holder::api::LocationActionResponse put_locations_preferred(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::api::PreferredLocationRequest request
);

holder::api::LocationActionResponse delete_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    std::string location_id
);

holder::api::LocationTestResponse post_locations_location_id_test(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    const std::function<std::string()>& uuid_v4,
    std::string location_id
);

holder::api::EventCheckpointResponse get_events_cursor(
    holder::platform::Db& db,
    holder::api::support::EventService* events,
    std::optional<std::string> project_id
);

api_runtime::host_value get_events(
    holder::platform::Db& db,
    holder::api::support::EventService* events,
    std::optional<std::string> project_id,
    std::optional<std::string> last_revision,
    std::optional<std::string> last_event_id
);

holder::api::AssetImportJob post_imports(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    holder::api::AssetImportRequest request
);

holder::api::AssetImportJob get_import_job(std::string job_id);

holder::api::ScriptPython get_script_python(holder::scripts::Scripts* scripts);

holder::api::ScriptPython install_script_python(holder::scripts::Scripts* scripts);

holder::api::ScriptPython cancel_script_python_install(holder::scripts::Scripts* scripts);

holder::api::ScriptPython remove_script_python(holder::scripts::Scripts* scripts);

holder::api::ScriptList list_scripts(
    holder::platform::Db& db,
    holder::scripts::Scripts* scripts,
    std::string project_id
);

holder::api::ScriptDetails get_script(
    holder::platform::Db& db,
    holder::scripts::Scripts* scripts,
    std::string project_id,
    std::string card_id
);

holder::api::ScriptDetails allow_script(
    holder::platform::Db& db,
    holder::scripts::Scripts* scripts,
    std::string project_id,
    std::string card_id,
    holder::api::ScriptPermission permission
);

holder::api::ScriptDetails forbid_script(
    holder::platform::Db& db,
    holder::scripts::Scripts* scripts,
    std::string project_id,
    std::string card_id
);

holder::api::ScriptRun run_script(
    holder::platform::Db& db,
    holder::scripts::Scripts* scripts,
    std::string project_id,
    std::string card_id
);

holder::api::ScriptRunDetails get_script_run(holder::scripts::Scripts* scripts, std::string run_id);

holder::api::ScriptRunDetails stop_script_run(
    holder::scripts::Scripts* scripts,
    std::string run_id
);

holder::api::OcrPackCatalog list_ocr_packs();

holder::api::OcrPack install_ocr_pack(std::string pack_id);

holder::api::TranslationPackCatalog list_translation_packs(
    holder::api::TranslationPreviewJobs* translation_jobs
);

holder::api::TranslationPack install_translation_pack(
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string pack_id
);

holder::api::TranslationGpuSettings get_translation_gpu_settings(
    holder::api::TranslationPreviewJobs* translation_jobs
);

holder::api::TranslationGpuSettings set_translation_gpu_enabled(
    holder::platform::Db& db,
    holder::api::TranslationPreviewJobs* translation_jobs,
    holder::api::TranslationGpuPreference request
);

holder::api::PrimaryTranslationSettings get_primary_translation_language(
    holder::api::TranslationPreviewJobs* translation_jobs
);

holder::api::PrimaryTranslationSettings set_primary_translation_language(
    holder::platform::Db& db,
    holder::api::TranslationPreviewJobs* translation_jobs,
    holder::api::PrimaryTranslationLanguage request
);

holder::api::PrimaryTranslationSettings set_project_translation_language(
    holder::platform::Db& db,
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string project_id,
    holder::api::ProjectTranslationLanguage request
);

holder::api::AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
    holder::platform::Db& db,
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string project_id,
    std::string extraction_id
);

holder::api::TranslationPreviewJob start_translation_preview(
    holder::platform::Db& db,
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string project_id,
    holder::api::TranslationPreviewRequest request
);

holder::api::TranslationPreviewJob get_translation_preview_job(
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string project_id,
    std::string job_id
);

holder::api::TranslationPreviewDiscard discard_translation_preview(
    holder::api::TranslationPreviewJobs* translation_jobs,
    std::string project_id,
    std::string job_id
);

holder::api::ExtractionPreview preview_pdf_extraction(
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    const std::function<std::string()>& uuid_v4,
    std::string project_id,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> extraction_id,
    std::optional<std::string> ocr_language
);

holder::contract::Extraction save_pdf_extraction_preview(
    holder::platform::Db& db,
    holder::git::GitOps* git_ops,
    std::string project_id,
    std::string preview_id,
    holder::api::ExtractionDecision decision
);

holder::api::ExtractionPreviewDiscard discard_pdf_extraction_preview(
    std::string project_id,
    std::string preview_id
);

} // namespace holder::api
