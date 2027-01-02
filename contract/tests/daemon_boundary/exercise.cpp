// Independent stand-in runtime. Its only JSON behavior comes from generated code.
#include "api/generated/DaemonRoutes.h"
#include <cassert>

namespace holder::api {

using auth::chadjeopardy::SessionManager;

AiProviderSignInResponse start_provider_sign_in(
    SessionManager*, std::string provider, std::optional<std::string> account,
    std::optional<std::string> mode
) {
  assert(provider == "example" && account == "account+id" && mode == "consent");
  return {true, {"fixture-attempt", "pending", "https://example.test", std::nullopt}};
}

AiProviderSignInResponse get_provider_sign_in(
    SessionManager*, std::string, std::string
) {
  throw ProviderSignInNotFound("Unknown sign-in attempt.");
}

AiProviderSignInResponse cancel_provider_sign_in(
    SessionManager*, std::string, std::string
) {
  return {true, {"fixture-attempt", "cancelled", std::nullopt, std::nullopt}};
}

AiProviderAccountsResponse list_provider_accounts(SessionManager*, std::string) {
  return {true, {{"account+id", "test@example.test", true, true, false}}};
}

AiProviderPlanModelsResponse list_provider_plan_models(holder::platform::Db&, SessionManager*, std::string) {
  return {true, {{"model-1", "Plan model"}}};
}

AiProviderAccountsResponse select_provider_account(
    SessionManager*, std::string, std::string
) {
  throw ProviderSignInUnavailable("Provider unavailable.");
}

AiProviderDisconnectResponse disconnect_provider_account(
    SessionManager*, std::string, std::string
) {
  return {true, {{}, true}};
}

using home::DeviceInvitations;

HomeInvitation start_home_invitation(DeviceInvitations*) {
  throw HomeInvitationsUnavailable("add_device_unavailable", "Not turned on.");
}
HomeInvitation get_home_invitation(DeviceInvitations*, std::string) {
  throw HomeInvitationNotFound("not_found", "Not the latest attempt.");
}
HomeInvitation type_home_invitation_number(DeviceInvitations*, std::string, HomeInvitationNumber request) {
  assert(request.number == "012345");
  throw HomeInvitationConflict("not_waiting", "Not waiting.");
}
HomeInvitation cancel_home_invitation(DeviceInvitations*, std::string invitation_id) {
  const HomeToJoin home{"https://github.com/alice/home.git", "github.com", "alice", "laptop", "73de d337 47e5"};
  return {invitation_id, "cancelled", std::nullopt, home, "Pixel", false, 5, std::nullopt};
}

using scripts::Scripts;

ScriptPython get_script_python(Scripts*) { return {"3.14.11", 1000, "installing", 400, std::nullopt}; }
ScriptPython install_script_python(Scripts*) { throw scripts::PythonUnavailable("No Python."); }
ScriptPython cancel_script_python_install(Scripts*) { return {"3.14.11", 1000, "available", 0, std::nullopt}; }
ScriptPython remove_script_python(Scripts*) { throw scripts::PythonBusy("Being installed."); }

ScriptList list_scripts(holder::platform::Db&, Scripts*, std::string) {
  return {{{"card", "b10b", "Water", "", "none", std::nullopt}}};
}
ScriptDetails get_script(holder::platform::Db&, Scripts*, std::string, std::string) {
  throw scripts::ScriptNotFound("No script.");
}
ScriptDetails allow_script(holder::platform::Db&, Scripts*, std::string, std::string, ScriptPermission permission) {
  assert(permission.code == "print(1)");
  throw scripts::ScriptBusy("It changed.");
}
ScriptDetails forbid_script(holder::platform::Db&, Scripts*, std::string, std::string) {
  throw scripts::ScriptUnavailable("Locked.");
}
ScriptRun run_script(holder::platform::Db&, Scripts*, std::string, std::string) {
  throw scripts::ScriptNotAllowed("Not allowed.");
}
ScriptRunDetails get_script_run(Scripts*, std::string run_id) {
  return {{run_id, "card", 1, std::nullopt, "running"}, "print(1)", "1"};
}
ScriptRunDetails stop_script_run(Scripts*, std::string) { throw scripts::ScriptNotFound("No run."); }

using github::GitHubSharing;

GitHubAccountStatus get_github_account(GitHubSharing*) { return {GitHubAccount{2, "bob"}, false}; }
GitHubAccountStatus sign_out_of_github(GitHubSharing*) { return {std::nullopt, false}; }
GitHubSignIn start_github_sign_in(GitHubSharing*) {
  throw GitHubUnavailable("github_offline", "GitHub couldn't be reached.");
}
GitHubSignIn get_github_sign_in(GitHubSharing*, std::string) {
  throw GitHubNotFound("not_found", "Not the latest sign-in.");
}
GitHubSignIn cancel_github_sign_in(GitHubSharing*, std::string attempt_id) {
  return {attempt_id, "cancelled", std::nullopt, "https://github.com/login/device", 1, std::nullopt};
}
GitHubProjectSharing get_project_github_sharing(GitHubSharing*, holder::platform::Db&, std::string) {
  throw GitHubForbidden("github_forbidden", "Not allowed.");
}
GitHubContributors list_github_contributors(GitHubSharing*, holder::platform::Db&, std::string) {
  throw GitHubFailed("github_error", "Unexpected.");
}
GitHubInvitationResult invite_github_contributor(
    GitHubSharing*, holder::platform::Db&, std::string, GitHubInvitationRequest request
) {
  assert(request.login == "carol");
  return {"invited", 40};
}
GitHubCancellationResult cancel_github_invitation(
    GitHubSharing*, holder::platform::Db&, std::string, std::string, std::string
) {
  return {"cancelled"};
}
GitHubContributorRemoval remove_github_contributor(
    GitHubSharing*, holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*, std::string,
    std::string
) {
  throw GitHubConflict("github_sign_in_required", "Sign in.");
}
GitHubSetupResult set_up_github_repository(
    GitHubSharing*, holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*, std::string
) {
  return {"ready", "alice/holder-p", std::nullopt};
}
GitHubShareFile write_github_share_file(
    GitHubSharing*, holder::platform::Db&, holder::index::FtsIndexer*, std::string, GitHubShareFileRequest request
) {
  assert(request.pin == "1234" && request.invitation_id == 40);
  return {"file"};
}
GitHubJoinResult join_github_project(GitHubSharing*, holder::platform::Db&, std::string, GitHubJoinRequest request) {
  return {request.file ? "joined" : "not_invited"};
}

AiLocalModelConfigResponse get_local_model_config(holder::platform::Db&) {
  return {true, {"fast", std::nullopt, std::nullopt, 5000000000LL}};
}

AiLocalModelConfigResponse put_local_model_config(
    holder::platform::Db&, AiLocalModelConfigUpdateRequest request
) {
  assert(request.fast_model && *request.fast_model == "fast");
  assert(request.strong_model && !*request.strong_model);
  assert(!request.deep_model);
  return {true, {*request.fast_model, std::nullopt, std::nullopt, *request.updated_at}};
}

AiProjectAccessResponse get_ai_project_access(holder::platform::Db&) {
  return {true, {false, {}}};
}

AiProjectAccessResponse set_ai_project_access(holder::platform::Db&, TagAssignments*, AiProjectAccessUpdate request) {
  if (!request.project_id) return {true, {request.cloud_allowed.value(), {}}};
  return {true, {true, {{*request.project_id, request.cloud_allowed.value()}}}};
}

AiProviderSettingsResponse list_provider_settings(holder::platform::Db&) {
  return {true, {{{"example", false, 21}, {"other", true, 42}}}};
}

AiProviderSettingResponse set_provider_setting(holder::platform::Db&, AiProviderSettingUpdateRequest request) {
  assert(request.updated_at && !*request.updated_at);
  return {true, {std::move(request.provider), request.enabled, 42}};
}

AiProviderSettingDeleteResponse delete_provider_setting(holder::platform::Db&, std::string provider) {
  return {true, {std::move(provider)}};
}

AiProviderCredentialsListResponse list_provider_credentials(holder::platform::Db&) {
  return {true, {{{"example", true, "****", 11, 22}}}};
}

AiProviderCredentialUpsertResponse upsert_provider_credential(
    holder::platform::Db&, holder::privacy::SecretStore*, AiProviderCredentialUpsertRequest request
) {
  assert(request.api_key == "fixture-key");
  return {true, {std::move(request.provider), true, "****", 11, 22}};
}

AiProviderCredentialDeleteResponse delete_provider_credential(
    holder::platform::Db&, holder::privacy::SecretStore*, std::string
) {
  throw ProviderCredentialSecretFailure(
      holder::privacy::PrivacyErrorCode::KeyringUnavailable, "fixture unavailable"
  );
}

AiProviderCatalogResponse get_ai_provider_catalog(holder::platform::Db&) {
  AiProviderCatalogProvider provider{};
  provider.id = "example";
  provider.enabled = true;
  provider.models.push_back({"tiny", "/v1/chat", std::nullopt, std::nullopt, false, {1, 2, 3}});
  return {true, {std::nullopt, {std::move(provider)}}};
}

AiNudgeListResponse get_ai_nudges(
    holder::platform::Db&, std::string project_id,
    std::optional<std::string> card_id
) {
  assert(project_id == "project" && card_id == "card+id");
  AiNudge nudge{};
  nudge.nudge_id = "nudge";
  nudge.meta_json = {{"evidence", {{"count", 3}}}};
  nudge.suggestions.emplace(std::vector<std::string>{"First", "Second"});
  return {true, {{std::move(nudge)}}};
}

AiNudgeEvaluateResponse post_ai_nudges_evaluate(
    holder::platform::Db&, holder::ai::NudgeWording*, AiNudgeCandidate candidate
) {
  assert(candidate.card_id && !*candidate.card_id);
  assert(!candidate.basis_commit);
  assert(candidate.facts["nested"]["count"] == 3);
  return {true, {std::move(candidate.kind), true, false, "no_nudge", std::nullopt}};
}

AiNudgeDismissResponse post_ai_nudges_nudge_id_dismiss(
    holder::platform::Db&, std::string nudge_id
) {
  if (nudge_id == "missing") throw AiNudgeNotFound{};
  return {true, {std::move(nudge_id), true}};
}

api_runtime::host_value get_ai_runner_pull_job_id_events(
    holder::llm::RunnerRegistry*, holder::api::support::EventService*,
    std::optional<std::string> runner_id, std::optional<std::string> last_event_id,
    std::string job_id
) {
  assert(job_id == "job id" && runner_id == "runner+id");
  if (last_event_id == "finished") return {204, {}};
  return {200, std::string("pull events")};
}

RunnerPullStatusResponse get_pull_status(
    holder::llm::RunnerRegistry*, std::optional<std::string> runner_id, std::string job_id
) {
  if (job_id == "missing") throw PullJobNotFound{};
  assert(job_id == "job id" && runner_id == "runner+id");
  RunnerPullJob job{};
  job.job_id = std::move(job_id);
  job.runner_id.emplace(std::move(runner_id));
  job.error.emplace(std::nullopt);
  job.progress = {1, 8, 12.5, "downloading"};
  return {true, std::move(job)};
}

RunnerPullStartResponse post_ai_runner_pull(holder::llm::RunnerRegistry*, PostAiRunnerPullRequest request) {
  assert(request.runner_id && !*request.runner_id);
  return {true, {"fixture-job", std::nullopt, std::nullopt, std::move(request.model), "queued"}};
}

AiRunnerResponse get_ai_runner(holder::llm::RunnerRegistry*, std::string runner_id) {
  if (runner_id == "missing") throw AiRunnerNotFound{};
  AiRunner runner{};
  runner.runner_id = std::move(runner_id);
  LocalModel model{};
  model.name = "tiny";
  model.size.emplace(42);
  runner.runtime.models.push_back(std::move(model));
  return {true, std::move(runner)};
}

AiRunnerListResponse get_ai_runners(holder::llm::RunnerRegistry* registry) {
  return {true, {{get_ai_runner(registry, "local").data}}};
}

AiRunnerResponse post_ai_runners(
    holder::platform::Db&, holder::llm::RunnerRegistry* registry,
    const std::function<std::string()>& uuid, AiRunnerCreateRequest request
) {
  assert(request.kind == "ollama" && request.enabled == std::optional<bool>(false));
  return get_ai_runner(registry, uuid());
}

AiRunnerResponse patch_ai_runners_runner_id(
    holder::platform::Db&, holder::llm::RunnerRegistry* registry,
    std::string runner_id, AiRunnerUpdateRequest request
) {
  assert(!request.name && request.base_url && !*request.base_url);
  return get_ai_runner(registry, std::move(runner_id));
}

AiRunnerDeleteResponse delete_ai_runners_runner_id(
    holder::platform::Db&, holder::llm::RunnerRegistry*, std::string runner_id
) {
  return {true, {std::move(runner_id)}};
}

AiRunnerResponse post_ai_runners_runner_id_retry(holder::llm::RunnerRegistry*, std::string) {
  throw AiRunnerNotConfigured{};
}

AiStatusResponse get_ai_status(holder::platform::Db&, holder::llm::RunnerRegistry*) {
  return {true, {5000000000LL, 2, 0, {}, {{"example", true, "****", 11, 22}}, 1}};
}

RunnerCapabilitiesResponse get_ai_capabilities(
    holder::platform::Db&, holder::llm::RunnerRegistry*, std::optional<std::string> runner_id
) {
  assert(runner_id == "runner+id");
  RunnerCapabilitiesData data{};
  data.caste.emplace(std::nullopt);
  data.recommended_install.push_back({"tiny", std::nullopt, std::nullopt, std::nullopt, "mini", false});
  return {true, std::move(data)};
}

AiThreadListResponse get_ai_threads(holder::platform::Db&, std::string project_id) {
  assert(project_id == "project+id");
  AiThread thread{};
  thread.thread_id = "thread";
  thread.project_id = std::move(project_id);
  thread.card_id.emplace(std::nullopt);
  return {true, {std::move(thread)}};
}

AiThreadGetResponse get_ai_thread(holder::platform::Db&, std::string thread_id) {
  if (thread_id == "missing") throw AiThreadNotFound{};
  return {true, {std::move(thread_id), "project+id", std::string("card"), "Title", 1, 2}};
}

AiThreadCreateResponse post_ai_threads(
    holder::platform::Db&, const std::function<std::string()>& uuid, AiThreadCreateRequest request
) {
  if (request.thread_id == std::optional<std::string>("duplicate")) {
    throw holder::model::ConflictError("ai thread already exists");
  }
  assert(!request.thread_id && request.card_id && !*request.card_id);
  return {true, {uuid()}};
}

AiThreadPatchResponse patch_ai_threads_thread_id(
    holder::platform::Db&, std::string thread_id, AiThreadUpdateRequest request
) {
  assert(!request.title && request.card_id && !*request.card_id);
  assert(request.updated_at == 42);
  return {true, {std::move(thread_id)}};
}

AiThreadPatchResponse delete_ai_threads_thread_id(holder::platform::Db&, std::string thread_id) {
  if (thread_id == "missing") throw AiThreadNotFound{};
  return {true, {std::move(thread_id)}};
}

AiMessageListResponse get_ai_messages(
    holder::platform::Db&,
    holder::index::FtsIndexer*,
    std::string thread_id,
    std::optional<int> include_deleted
) {
  AiMessage message{};
  message.thread_id = std::move(thread_id);
  message.created_at = 5000000000LL;
  if (include_deleted == 1) message.deleted_at = 5000000001LL;
  return {true, {std::move(message)}};
}

AiMessageGetResponse get_ai_message(
    holder::platform::Db&,
    holder::index::FtsIndexer*,
    std::string message_id
) {
  if (message_id == "missing") throw AiMessageNotFound{};
  AiMessage message{};
  message.message_id = std::move(message_id);
  return {true, std::move(message)};
}

CardLinkListResponse get_ai_message_links(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id,
    std::optional<int> include_deleted
) {
  if (message_id == "missing") throw AiMessageNotFound{};
  CardLink link{};
  link.from_card_id = std::move(message_id);
  link.target_project_id.emplace("external");
  if (include_deleted == 1) link.label.emplace(std::nullopt);
  return {true, {std::move(link)}};
}

CardLinkListResponse get_ai_message_backlinks(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id,
    std::optional<int>
) {
  CardLink link{};
  link.to_card_id = std::move(message_id);
  link.source_project_id.emplace("source");
  return {true, {std::move(link)}};
}

CardLinkCreateResponse post_ai_messages_message_id_links(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id, CardLinkCreateRequest request
) {
  CardLink link{};
  link.from_card_id = std::move(message_id);
  link.to_card_id = std::move(request.to_card_id);
  link.label = std::move(request.label);
  return {true, std::move(link)};
}

AiMessageCreateResponse delete_ai_messages_message_id_links(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id, CardLinkDeleteRequest
) {
  return {true, {std::move(message_id)}};
}

AiMessageCreateResponse post_ai_messages(
    holder::platform::Db&, holder::index::FtsIndexer*, const std::function<std::string()>& uuid_v4,
    AiMessageCreateRequest request
) {
  if (request.message_id && *request.message_id == "existing")
    throw holder::model::ConflictError("ai message already exists");
  return {true, {request.message_id.value_or(std::nullopt).value_or(uuid_v4())}};
}

AiMessageUpdateResponse patch_ai_messages_message_id(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id, AiMessageUpdateRequest request
) {
  assert(request.provider && !*request.provider);
  assert(!request.model);
  assert(request.created_at && !*request.created_at);
  return {true, {std::move(message_id)}};
}

AiMessageUpdateResponse delete_ai_messages_message_id(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id
) {
  if (message_id == "missing") throw AiMessageNotFound{};
  return {true, {std::move(message_id)}};
}

AiMessageUpdateResponse post_ai_messages_message_id_restore(
    holder::platform::Db&, holder::index::FtsIndexer*, std::string message_id
) {
  if (message_id == "active") throw AiMessageWrongState("AI message is not deleted.");
  return {true, {std::move(message_id)}};
}

AiMessageCaptureResponse post_ai_messages_capture(
    holder::platform::Db&, holder::index::FtsIndexer*, const std::function<std::string()>& uuid_v4,
    AiMessageCaptureRequest request
) {
  if (request.project_id == "missing") throw AiCaptureNotFound("Project not found.");
  return {true, {uuid_v4(), "prompt", "response"}};
}

AiRunListResponse get_ai_runs(
    holder::platform::Db&, std::optional<std::string> project_id, std::optional<std::string> thread_id
) {
  if (!project_id && !thread_id) throw AiRunsMissingScope{};
  return {true, {{.run_id = thread_id.value_or(project_id.value_or(""))}}};
}

AiTagPermissions preview_ai_tags(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, AiTagSelection
) { return {true, {}}; }

AiTagPermissions get_ai_tags(holder::platform::Db&, TagAssignments*) { return {true, {}}; }

AiTagPermissions run_ai_tags(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, std::string, AiTagConfirmation
) { return {true, {}}; }

AiTagPermissions stop_ai_tags(holder::platform::Db&, TagAssignments*, std::string, AiTagStop) {
  return {true, {}};
}

AiLinkPermissions preview_ai_links(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, AiLinkSelection
) { return {true, {}}; }

AiLinkPermissions get_ai_links(holder::platform::Db&, TagAssignments*) { return {true, {}}; }

AiLinkPermissions run_ai_links(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, std::string, AiTagConfirmation
) { return {true, {}}; }

AiLinkPermissions stop_ai_links(holder::platform::Db&, TagAssignments*, std::string, AiTagStop) {
  return {true, {}};
}

AiSummaryPermissions preview_ai_summaries(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, AiSummarySelection
) { return {true, {}}; }

AiSummaryPermissions get_ai_summaries(holder::platform::Db&, TagAssignments*) { return {true, {}}; }

AiSummaryPermissions run_ai_summaries(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    holder::llm::RunnerRegistry*, holder::privacy::SecretStore*, holder::auth::chadjeopardy::SessionManager*,
    TagAssignments*, std::string, AiTagConfirmation
) { return {true, {}}; }

AiSummaryPermissions stop_ai_summaries(holder::platform::Db&, TagAssignments*, std::string, AiTagStop) {
  return {true, {}};
}

AiAssignmentPage get_ai_assignments(
    holder::platform::Db&, TagAssignments*, std::string project_id, std::optional<std::string> cursor
) {
  return {true, {}, project_id + cursor.value_or("")};
}

AiAssignmentUndoResponse undo_ai_assignment(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    TagAssignments*, std::string, AiAssignmentUndoRequest
) {
  return {true, {}};
}

AiCardDecisionResponse decide_ai_plan(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    std::string, AiPlanDecision
) {
  return {true, {}};
}

AiCardDecisionResponse decide_ai_connections(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    std::string, AiConnectionDecision
) {
  return {true, {}};
}

AiCardDecisionResponse decide_ai_edit(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    std::string, AiCardEditDecision
) {
  return {true, {}};
}

AiCardDecisionResponse decide_ai_cards(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::git::GitOps*,
    std::string, AiCardDecision
) {
  return {true, {}};
}

AiRunGetResponse get_ai_run(holder::platform::Db&, std::string run_id) {
  if (run_id == "missing") throw AiRunNotFound{};
  return {true, {.run_id = std::move(run_id)}};
}

api_runtime::host_value post_ai_runs(
    holder::api::support::RequestSocket*, holder::platform::Db&, holder::index::FtsIndexer*,
    holder::privacy::SecretStore*, holder::llm::RunnerRegistry*,
    const std::function<std::string()>& uuid_v4, holder::api::support::EventService*, SessionManager*,
    AiRunCreateRequest request
) {
  if (request.prompt == "busy") throw AiRunUnavailable("server_busy", "No stream available");
  assert(request.mode && !*request.mode);
  return {200, daemon_events::make_run_started({.run_id = uuid_v4()})};
}

api_runtime::host_value get_ai_runs_run_id_events(
    holder::platform::Db&, holder::api::support::EventService*,
    std::optional<std::string> cursor, std::string run_id
) {
  if (run_id == "missing") throw AiRunNotFound{};
  if (cursor == "finished") return {204, {}};
  return {200, daemon_events::make_done({.run_id = std::move(run_id)})};
}

std::string download_openapi_yaml() { return "openapi: 3.2.0"; }
nlohmann::json download_openapi_json() { return {{"openapi", "3.2.0"}}; }
std::string download_ai_catalog_yaml() { throw StaticFileNotFound("catalog not found"); }
nlohmann::json download_ai_catalog_json() { return nlohmann::json::object(); }
std::string download_git_providers_yaml() { return "providers: []"; }
nlohmann::json download_git_providers_json() { return {{"providers", nlohmann::json::array()}}; }
api_runtime::host_value get_docs() { return {200, std::string("index")}; }
api_runtime::host_value get_docs_file(std::string file) { return {200, std::move(file)}; }


api_runtime::host_value download_recovery_snapshot(
    holder::platform::Db&, holder::index::FtsIndexer*, holder::privacy::SecretStore*,
    holder::git::GitOps*, const std::function<std::string()>&, std::string project_id, bool stream
) {
  if (project_id == "large" && !stream) throw std::length_error("large snapshot");
  return {200, std::string(stream ? "file" : "buffer")};
}

api_runtime::host_value get_resources_resource_id_assets_asset_id_content(
    holder::platform::Db&, holder::privacy::SecretStore*, holder::git::GitOps*,
    const std::function<std::string()>&, std::string resource_id, std::string asset_id,
    std::optional<std::string> placement_id
) {
  assert(resource_id == "resource id");
  if (asset_id == "missing") throw AssetContentNotFound("asset not found");
  assert(asset_id == "asset" && placement_id == "placement+id");
  return {200, std::string("asset stream")};
}

GoogleDriveAuthorizeResponse post_locations_location_id_oauth_google_drive_authorize(
    holder::platform::Db&, const std::optional<std::string>& host, std::string location_id
) {
  assert(host == "localhost:1234");
  if (location_id == "missing") throw std::runtime_error("location not found");
  assert(location_id == "drive one");
  return {true, {"https://example.test/authorize"}};
}

api_runtime::host_value get_locations_location_id_oauth_google_drive_callback(
    holder::platform::Db&, holder::privacy::SecretStore*, holder::git::GitOps*,
    const std::optional<std::string>& host, std::string location_id,
    std::optional<std::string> code, std::optional<std::string> state,
    std::optional<std::string> error
) {
  assert(host == "localhost:1234");
  assert(location_id == "drive one" && state == "one+two" && !code && error == "access_denied");
  return {400, std::string("HTML page")};
}

ByeResponse say_goodbye() { return {true}; }

HealthResponse get_health(holder::platform::Db&, std::chrono::steady_clock::time_point started_at) {
  assert(started_at == std::chrono::steady_clock::time_point{});
  return {true, {true, 5000000000LL, "1", "2", 42, {"example", true}}};
}


api_runtime::host_value get_events(
    holder::platform::Db&,
    holder::api::support::EventService*,
    std::optional<std::string> project_id,
    std::optional<std::string> last_revision,
    std::optional<std::string> last_event_id
) {
  if (project_id == std::string(1, '\0')) throw EventCursorProjectNotFound{};
  assert(project_id == "demo");
  assert(last_revision == std::string(40, 'a'));
  assert(last_event_id == "resume");
  return {200, std::string("stream")};
}

EventCheckpointResponse get_events_cursor(
    holder::platform::Db&,
    holder::api::support::EventService*,
    std::optional<std::string> project_id
) {
  if (project_id == "missing") throw EventCursorProjectNotFound{};
  return {true, {"checkpoint", {{project_id.value_or("project"), std::nullopt}}, {}}};
}

AssetImportJob post_imports(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    holder::git::GitOps*,
    const std::function<std::string()>& uuid_v4,
    AssetImportRequest request
) {
  ++db.calls;
  assert(request.project_id == "project");
  assert(request.card_id == "card");
  assert(request.source_path == "source.txt");
  if (request.location_id == "missing")
    throw AssetImportLocationNotFound{};
  return {uuid_v4(), "queued", std::nullopt, std::nullopt, false, false, std::nullopt};
}

AssetImportJob get_import_job(std::string job_id) {
  if (job_id == "missing") throw AssetImportJobNotFound{};
  return {std::move(job_id), "queued", std::nullopt, std::nullopt, false, false, std::nullopt};
}

OcrPackCatalog list_ocr_packs() { return {}; }

OcrPack install_ocr_pack(std::string) { throw OcrPackNotFound("OCR pack not found"); }

TranslationPackCatalog list_translation_packs(TranslationPreviewJobs*) { return {}; }

TranslationPack install_translation_pack(TranslationPreviewJobs*, std::string) {
  throw TranslationPreviewUnavailable("Translation pack installation is unavailable");
}

TranslationGpuSettings get_translation_gpu_settings(TranslationPreviewJobs*) {
  return {false, true};
}

TranslationGpuSettings set_translation_gpu_enabled(
    holder::platform::Db&, TranslationPreviewJobs*, TranslationGpuPreference preference
) {
  return {preference.enabled, true};
}

PrimaryTranslationSettings get_primary_translation_language(TranslationPreviewJobs*) {
  return {"en", {"en", "fr"}, {{"project", "fr"}}};
}

PrimaryTranslationSettings set_primary_translation_language(
    holder::platform::Db&, TranslationPreviewJobs*, PrimaryTranslationLanguage request
) {
  return {std::move(request.language), {"en", "fr"}, {}};
}

PrimaryTranslationSettings set_project_translation_language(
    holder::platform::Db&, TranslationPreviewJobs*, std::string project_id, ProjectTranslationLanguage request
) {
  if (project_id != "project") throw TranslationPreviewNotFound("Project not found");
  PrimaryTranslationSettings settings{"en", {"en", "fr"}, {}};
  if (request.language) settings.project_languages.push_back({std::move(project_id), *request.language});
  return settings;
}

AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
    holder::platform::Db&, TranslationPreviewJobs*, std::string project_id, std::string extraction_id
) {
  assert(project_id == "project" && extraction_id == "example");
  return {"fr", {"en-fr"}, {}};
}

TranslationPreviewJob start_translation_preview(
    holder::platform::Db&, TranslationPreviewJobs*, std::string project_id,
    TranslationPreviewRequest request
) {
  assert(project_id == "project");
  assert(request.extraction_id == "example");
  assert(request.source_language == "fi");
  assert(request.target_language == "en");
  return {"preview-job", "queued", std::nullopt, std::nullopt};
}

TranslationPreviewJob get_translation_preview_job(
    TranslationPreviewJobs*, std::string project_id, std::string job_id
) {
  if (project_id != "project" || job_id != "preview-job")
    throw TranslationPreviewNotFound("Missing preview");
  return {std::move(job_id), "queued", std::nullopt, std::nullopt};
}

TranslationPreviewDiscard discard_translation_preview(
    TranslationPreviewJobs*, std::string project_id, std::string job_id
) {
  return {project_id == "project" && job_id == "preview-job"};
}

ExtractionPreview preview_pdf_extraction(
    holder::platform::Db&, holder::privacy::SecretStore*, holder::git::GitOps*,
    const std::function<std::string()>& uuid_v4, std::string project_id,
    std::string resource_id, std::string asset_id, std::optional<std::string> extraction_id,
    std::optional<std::string>
) {
  holder::contract::Extraction result;
  result.project_id = std::move(project_id);
  result.source.resource_id = std::move(resource_id);
  result.source.asset_id = std::move(asset_id);
  result.extraction_id = extraction_id.value_or("extraction");
  return {uuid_v4(), std::move(result), std::nullopt};
}

holder::contract::Extraction save_pdf_extraction_preview(
    holder::platform::Db&, holder::git::GitOps*, std::string project_id,
    std::string preview_id, ExtractionDecision
) {
  holder::contract::Extraction result;
  result.project_id = std::move(project_id);
  result.extraction_id = std::move(preview_id);
  return result;
}

ExtractionPreviewDiscard discard_pdf_extraction_preview(std::string, std::string) {
  return {true};
}

StorageLocationListResponse get_locations(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string project_id
) {
  ++db.calls;
  if (project_id == "empty") return {true, {}, std::nullopt};
  holder::contract::ProjectStorageLocation location{};
  location.location_id = "local";
  location.project_id = std::move(project_id);
  location.provider = holder::contract::ProjectStorageLocationProvider::LocalDirectory;
  location.bound = true;
  return {true, {std::move(location)}, std::string("local")};
}

LocationActionResponse put_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string id,
    LocationBindingRequest request
) {
  ++db.calls;
  if (id == "missing") throw LocationNotFound{};
  if (id == "unavailable") throw SecretStoreUnavailable{};
  if (id == "broken") throw std::runtime_error("runtime failure");
  LocationActionResponse result{
      true,
      {id, false, std::optional<std::string>(request.preview.value_or("Configured")), request.proof}
  };
  if (id == "null") result.data.binding_preview.emplace();
  if (id == "omitted") result.data.binding_preview.reset();
  return result;
}

LocationActionResponse put_locations_preferred(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    PreferredLocationRequest request
) {
  ++db.calls;
  if (request.project_id == "unavailable") throw SecretStoreUnavailable{};
  if (request.project_id != "p" || request.location_id != "local") throw LocationNotFound{};
  return {true, {std::move(request.location_id), std::nullopt, std::nullopt, std::nullopt}};
}

LocationActionResponse delete_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string location_id
) {
  ++db.calls;
  if (location_id == "unavailable") throw SecretStoreUnavailable{};
  if (location_id == "missing") throw LocationNotFound{};
  return {true, {std::move(location_id), std::nullopt, std::nullopt, std::nullopt}};
}

LocationTestResponse post_locations_location_id_test(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    const std::function<std::string()>& uuid_v4,
    std::string location_id
) {
  ++db.calls;
  if (location_id == "missing") throw LocationNotFound{};
  if (location_id == "keystore") throw SecretStoreUnavailable{};
  if (location_id == "unbound") throw support::StorageBindingRequired("no binding");
  if (location_id == "bad-provider") throw support::StorageBadRequest("configuration", "bad");
  if (location_id == "conflict") throw support::StorageConflict("conflict", "conflict");
  if (location_id == "integrity") throw support::StorageIntegrityFailed("integrity", "integrity");
  if (location_id == "gateway") throw support::StorageGatewayFailure("gateway", "gateway");
  if (location_id == "offline") throw support::StorageUnavailable("offline", "offline");
  if (location_id == "full") throw support::StorageCapacityExceeded("capacity", "full");
  assert(uuid_v4() == "probe-id");
  return {true, {location_id == "local"}};
}
} // namespace holder::api

int main() {
  struct Context {
    holder::platform::Db db;
    holder::privacy::SecretStore* secret_store = nullptr;
    holder::api::support::EventService* events = nullptr;
    holder::git::GitOps* git_ops = nullptr;
    holder::index::FtsIndexer* fts = nullptr;
    holder::llm::RunnerRegistry* registry = nullptr;
    std::function<std::string()> uuid_v4 = [] { return "probe-id"; };
    std::chrono::steady_clock::time_point started_at{};
    std::optional<std::string> host = "localhost:1234";
    holder::api::support::RequestSocket* socket = nullptr;
    holder::api::TranslationPreviewJobs* translation_jobs = nullptr;
    holder::auth::chadjeopardy::SessionManager* provider_sessions = nullptr;
    holder::github::GitHubSharing* github_sharing = nullptr;
    holder::home::DeviceInvitations* device_invitations = nullptr;
    holder::scripts::Scripts* scripts = nullptr;
    holder::ai::NudgeWording* nudge_wording = nullptr;
    holder::api::TagAssignments* tag_assignments = nullptr;
  } context;
  const auto github = [&](const char* method, const char* target, const char* body = "") {
    const auto answered = daemon_http::dispatch(method, target, body, context);
    assert(answered);
    return *answered;
  };
  assert(github("GET", "/github/account").body["data"]["account"]["login"] == "bob");
  assert(github("POST", "/github/sign-in").status == 503);
  assert(github("GET", "/github/sign-in/old").status == 404);
  assert(github("GET", "/projects/p/github").status == 403);
  assert(github("POST", "/home/invitations").status == 503);
  assert(github("GET", "/home/invitations/a").status == 404);
  assert(github("POST", "/home/invitations/a/number", R"({"number":"012345"})").status == 409);
  assert(github("DELETE", "/home/invitations/a").body["data"]["device_name"] == "Pixel");
  assert(github("GET", "/scripts/python").body["data"]["received_bytes"] == 400);
  assert(github("POST", "/scripts/python/install").status == 503);
  assert(github("POST", "/scripts/python/cancel").body["data"]["status"] == "available");
  assert(github("DELETE", "/scripts/python").status == 409);
  assert(github("GET", "/scripts/projects/p").body["data"]["scripts"][0]["revision"] == "b10b");
  assert(github("GET", "/scripts/projects/p").body["data"]["scripts"][0]["last_run"].is_null());
  assert(github("GET", "/scripts/projects/p/c").status == 404);
  assert(github("PUT", "/scripts/projects/p/c/permission", R"x({"code":"print(1)"})x").status == 409);
  assert(github("DELETE", "/scripts/projects/p/c/permission").status == 503);
  assert(github("POST", "/scripts/projects/p/c/runs").status == 403);
  assert(github("GET", "/scripts/runs/r").body["data"]["run"]["run_id"] == "r");
  assert(github("POST", "/scripts/runs/r/stop").status == 404);
  assert(github("GET", "/projects/p/github/contributors").status == 502);
  assert(github("POST", "/projects/p/github/repository").body["data"]["outcome"] == "ready");
  assert(github("POST", "/projects/p/github/share-file", R"({"pin":"1234","invitation_id":40})").body["data"]["file"] == "file");
  assert(github("POST", "/projects/p/github/join", R"({"file":"file"})").body["data"]["outcome"] == "joined");
  assert(github("POST", "/projects/p/github/join", R"({"file":null})").body["data"]["outcome"] == "not_invited");
  const auto removal = github("DELETE", "/projects/p/github/contributors/2");
  assert(removal.status == 409 && removal.body["error"]["code"] == "github_sign_in_required");
  assert(github("POST", "/projects/p/github/invitations", R"({"login":"carol"})").status == 200);
  const auto signin = daemon_http::dispatch(
      "POST", "/ai/providers/example/sign-in?account=account%2Bid&mode=consent", "", context
  );
  assert(signin && signin->status == 200 && signin->body["data"]["id"] == "fixture-attempt");
  const auto accounts = daemon_http::dispatch("GET", "/ai/providers/example/accounts", "", context);
  assert(accounts && accounts->status == 200 && accounts->body["data"][0]["active"] == true);
  const auto models = daemon_http::dispatch("GET", "/ai/providers/example/plan/models", "", context);
  assert(models && models->status == 200 && models->body["data"][0]["id"] == "model-1");
  const auto primary = daemon_http::dispatch("GET", "/translation/primary-language", "", context);
  assert(primary && primary->status == 200 && primary->body["language"] == "en");
  const auto set_primary = daemon_http::dispatch(
      "PUT", "/translation/primary-language", R"({"language":"fr"})", context
  );
  assert(set_primary && set_primary->status == 200 && set_primary->body["language"] == "fr");
  assert(primary->body["project_languages"][0]["project_id"] == "project");
  const auto own = daemon_http::dispatch(
      "PUT", "/projects/project/translation-language", R"({"language":"fr"})", context
  );
  assert(own && own->status == 200 && own->body["data"]["project_languages"][0]["language"] == "fr");
  const auto back = daemon_http::dispatch(
      "PUT", "/projects/project/translation-language", R"({"language":null})", context
  );
  assert(back && back->status == 200 && back->body["data"]["project_languages"].empty());
  const auto nowhere = daemon_http::dispatch(
      "PUT", "/projects/other/translation-language", R"({"language":"fr"})", context
  );
  assert(nowhere && nowhere->status == 404);
  const auto needs = daemon_http::dispatch(
      "GET", "/projects/project/extractions/example/translation-needs", "", context
  );
  assert(needs && needs->status == 200 && needs->body["data"]["missing_packs"][0] == "en-fr");
  const auto queued_preview = daemon_http::dispatch(
      "POST", "/projects/project/translation-previews",
      R"({"extraction_id":"example","source_language":"fi","target_language":"en"})", context
  );
  assert(queued_preview && queued_preview->status == 202);
  assert(queued_preview->body["data"]["status"] == "queued");
  const auto polled_preview = daemon_http::dispatch(
      "GET", "/projects/project/translation-previews/preview-job", "", context
  );
  assert(polled_preview && polled_preview->status == 200);
  assert(polled_preview->body == queued_preview->body);
  const auto missing_preview = daemon_http::dispatch(
      "GET", "/projects/other/translation-previews/preview-job", "", context
  );
  assert(missing_preview && missing_preview->status == 404);
  const auto discarded_preview = daemon_http::dispatch(
      "DELETE", "/projects/project/translation-previews/preview-job", "", context
  );
  assert(discarded_preview && discarded_preview->status == 200);
  assert(discarded_preview->body["data"]["discarded"] == true);
  const auto model_config = daemon_http::dispatch("GET", "/ai/local-models/config", "", context);
  assert(model_config && model_config->status == 200);
  assert(model_config->body["data"]["fast_model"] == "fast");
  assert(model_config->body["data"]["strong_model"].is_null());
  assert(model_config->body["data"]["updated_at"] == 5000000000LL);

  const auto config_write = daemon_http::dispatch(
      "PUT", "/ai/local-models/config",
      R"({"fast_model":"fast","strong_model":null,"updated_at":42,"future_field":true})", context
  );
  assert(config_write && config_write->status == 200);
  assert(config_write->body["data"]["updated_at"] == 42);
  const auto empty_config = daemon_http::dispatch("PUT", "/ai/local-models/config", "", context);
  assert(empty_config && empty_config->status == 400);
  const auto invalid_timestamp = daemon_http::dispatch(
      "PUT", "/ai/local-models/config", R"({"updated_at":-9223372036854775809})", context
  );
  assert(invalid_timestamp && invalid_timestamp->status == 400);

  const auto providers = daemon_http::dispatch("GET", "/ai/providers/settings", "", context);
  assert(providers && providers->status == 200);
  assert(providers->body["data"]["providers"].size() == 2);
  assert(providers->body["data"]["providers"][0]["enabled"] == false);
  const auto override = daemon_http::dispatch(
      "PUT", "/ai/providers/settings",
      R"({"provider":"example","enabled":true,"updated_at":null,"extra":true})", context
  );
  assert(override && override->status == 200);
  assert(override->body["data"]["updated_at"] == 42);
  const auto removed = daemon_http::dispatch("DELETE", "/ai/providers/settings/example", "", context);
  assert(removed && removed->status == 200);
  assert(removed->body["data"]["provider"] == "example");

  const auto saved_key = daemon_http::dispatch(
      "PUT", "/ai/providers/credentials", R"({"provider":"example","api_key":"fixture-key"})", context
  );
  assert(saved_key && saved_key->status == 200);
  assert(saved_key->body["data"]["api_key_preview"] == "****");
  assert(!saved_key->body["data"].contains("api_key"));
  const auto keys = daemon_http::dispatch("GET", "/ai/providers/credentials", "", context);
  assert(keys && keys->body["data"]["providers"].size() == 1);
  assert(!keys->body["data"]["providers"][0].contains("api_key"));
  const auto key_failure = daemon_http::dispatch(
      "DELETE", "/ai/providers/credentials/example", "", context
  );
  assert(key_failure && key_failure->status == 503);
  assert(key_failure->body["error"]["code"] == "privacy_keyring_unavailable");

  const auto catalog = daemon_http::dispatch("GET", "/ai/providers/catalog", "", context);
  assert(catalog && catalog->status == 200);
  const auto& provider = catalog->body["data"]["providers"][0];
  assert(provider["api"].empty() && provider["auth"].empty());
  assert(provider["cost_tier"].is_null());
  assert(provider["models"][0]["limits"]["tpm"] == 2);

  const auto nudges = daemon_http::dispatch(
      "GET", "/ai/nudges?project_id=project&card_id=card%2Bid", "", context
  );
  assert(nudges && nudges->status == 200);
  const auto& nudge = nudges->body["data"]["nudges"][0];
  assert(nudge["meta_json"]["evidence"]["count"] == 3);
  assert(nudge["suggestions"][1] == "Second");
  const auto evaluated = daemon_http::dispatch(
      "POST", "/ai/nudges/evaluate",
      R"({"kind":"example","project_id":"project","card_id":null,"created_at":42,"facts":{"nested":{"count":3}}})",
      context
  );
  assert(evaluated && evaluated->status == 200 && evaluated->body["data"]["nudge"].is_null());
  const auto invalid_facts = daemon_http::dispatch(
      "POST", "/ai/nudges/evaluate",
      R"({"kind":"example","project_id":"project","created_at":42,"facts":[]})", context
  );
  assert(invalid_facts && invalid_facts->status == 400);

  const auto dismissed = daemon_http::dispatch(
      "POST", "/ai/nudges/nudge%20id/dismiss", "", context
  );
  assert(dismissed && dismissed->status == 200);
  assert(dismissed->body["data"]["nudge_id"] == "nudge id");
  assert(dismissed->body["data"]["dismissed"] == true);
  const auto missing_nudge = daemon_http::dispatch(
      "POST", "/ai/nudges/missing/dismiss", "", context
  );
  assert(missing_nudge && missing_nudge->status == 404);
  assert(missing_nudge->body["error"]["code"] == "not_found");

  const auto pull = daemon_http::dispatch(
      "GET", "/ai/runner/pull/job%20id?runner_id=runner%2Bid", "", context
  );
  assert(pull && pull->status == 200);
  assert(pull->body["data"]["progress"]["percent"] == 12.5);
  assert(pull->body["data"]["runner_id"] == "runner+id");
  assert(pull->body["data"]["error"].is_null());
  const auto missing_pull = daemon_http::dispatch("GET", "/ai/runner/pull/missing", "", context);
  assert(missing_pull && missing_pull->status == 404);
  const auto started_pull = daemon_http::dispatch(
      "POST", "/ai/runner/pull", R"({"model":"tiny","runner_id":null})", context
  );
  assert(started_pull && started_pull->status == 200);
  assert(started_pull->body["data"]["job_id"] == "fixture-job");
  assert(!started_pull->body["data"].contains("runner_id"));

  const auto pull_events = daemon_http::dispatch(
      "GET", "/ai/runner/pull/job%20id/events?runner_id=runner%2Bid", "", context
  );
  assert(pull_events && pull_events->status == 200);
  assert(std::any_cast<std::string>(pull_events->hosted) == "pull events");
  const auto pull_finished = daemon_http::dispatch(
      "GET", "/ai/runner/pull/job%20id/events?runner_id=runner%2Bid", "", context,
      [](std::string_view name) -> std::optional<std::string> {
        assert(name == "Last-Event-ID");
        return "finished";
      }
  );
  assert(pull_finished && pull_finished->status == 204 && !pull_finished->hosted.has_value());
  holder::api::RunnerPullJob job_event{};
  assert(daemon_json::encode_event("progress", job_event).name == "progress");

  const auto runners = daemon_http::dispatch("GET", "/ai/runners", "", context);
  assert(runners && runners->status == 200);
  const auto& runner = runners->body["data"]["runners"][0];
  assert(runner["runner_id"] == "local");
  assert(runner["runtime"]["models"][0]["size"] == 42);
  assert(!runner["runtime"]["models"][0].contains("digest"));
  const auto detail = daemon_http::dispatch("GET", "/ai/runners/runner%20id", "", context);
  assert(detail && detail->status == 200 && detail->body["data"]["runner_id"] == "runner id");
  const auto missing_runner = daemon_http::dispatch("GET", "/ai/runners/missing", "", context);
  assert(missing_runner && missing_runner->status == 404);

  const auto runner_created = daemon_http::dispatch(
      "POST", "/ai/runners",
      R"({"name":"Runner","kind":"ollama","base_url":"http://localhost:1234","enabled":false})", context
  );
  assert(runner_created && runner_created->status == 201);
  const auto runner_updated = daemon_http::dispatch(
      "PATCH", "/ai/runners/runner%20id", R"({"base_url":null})", context
  );
  assert(runner_updated && runner_updated->status == 200);
  const auto runner_deleted = daemon_http::dispatch("DELETE", "/ai/runners/local", "", context);
  assert(runner_deleted && runner_deleted->body["data"]["runner_id"] == "local");
  const auto runner_retried = daemon_http::dispatch("POST", "/ai/runners/local/retry", "", context);
  assert(runner_retried && runner_retried->status == 404);

  const auto ai_status = daemon_http::dispatch("GET", "/ai/status", "", context);
  assert(ai_status && ai_status->status == 200);
  assert(ai_status->body["data"]["checked_at"] == 5000000000LL);
  assert(ai_status->body["data"]["cloud"][0]["api_key_preview"] == "****");
  const auto capabilities = daemon_http::dispatch(
      "GET", "/ai/capabilities?runner_id=runner%2Bid", "", context
  );
  assert(capabilities && capabilities->status == 200);
  const auto& capability_data = capabilities->body["data"];
  assert(capability_data.contains("caste") && capability_data["caste"].is_null());
  assert(capability_data["recommended_install"][0]["required_caste"] == "mini");

  const auto threads = daemon_http::dispatch("GET", "/ai/threads?project_id=project%2Bid", "", context);
  assert(threads && threads->status == 200 && threads->body["data"].is_array());
  const auto& first_thread = threads->body["data"][0];
  assert(first_thread["project_id"] == "project+id");
  assert(first_thread.contains("card_id") && first_thread["card_id"].is_null());
  const auto thread = daemon_http::dispatch("GET", "/ai/threads/thread", "", context);
  assert(thread && thread->status == 200 && thread->body["data"]["card_id"] == "card");
  const auto no_thread = daemon_http::dispatch("GET", "/ai/threads/missing", "", context);
  assert(no_thread && no_thread->status == 404);
  const auto missing_scope = daemon_http::dispatch("GET", "/ai/threads", "", context);
  assert(missing_scope && missing_scope->status == 400);

  const auto new_thread = daemon_http::dispatch(
      "POST", "/ai/threads", R"({"project_id":"project","title":"Title","card_id":null})", context
  );
  assert(new_thread && new_thread->status == 201);
  const auto conflict = daemon_http::dispatch(
      "POST", "/ai/threads", R"({"thread_id":"duplicate","project_id":"project","title":"Title"})", context
  );
  assert(conflict && conflict->status == 409);
  const auto updated_thread = daemon_http::dispatch(
      "PATCH", "/ai/threads/thread", R"({"card_id":null,"updated_at":42})", context
  );
  assert(updated_thread && updated_thread->status == 200);
  const auto missing_thread = daemon_http::dispatch("DELETE", "/ai/threads/missing", "", context);
  assert(missing_thread && missing_thread->status == 404);

  const auto list_messages = [&](const std::string& query) {
    const auto result = daemon_http::dispatch("GET", "/ai/messages" + query, "", context);
    assert(result);
    return *result;
  };
  const auto messages = list_messages("?thread_id=thread%2Bid");
  assert(messages.status == 200);
  const auto& first_message = messages.body["data"][0];
  assert(first_message["thread_id"] == "thread+id");
  assert(first_message["created_at"] == 5000000000LL);
  assert(first_message.contains("provider") && first_message["provider"].is_null());
  assert(first_message.contains("deleted_at") && first_message["deleted_at"].is_null());
  assert(list_messages("?thread_id=t&include_deleted=0").body["data"][0]["deleted_at"].is_null());
  assert(
      list_messages("?thread_id=t&include_deleted=1").body["data"][0]["deleted_at"] == 5000000001LL
  );
  const auto missing_thread_query = list_messages("");
  assert(missing_thread_query.status == 400);
  assert(missing_thread_query.body["error"]["message"] == "missing thread_id");
  assert(list_messages("?thread_id=t&include_deleted=2").status == 400);
  assert(list_messages("?thread_id=t&include_deleted=true").status == 400);
  const auto message = daemon_http::dispatch("GET", "/ai/messages/message", "", context);
  assert(message && message->status == 200 && message->body["data"]["message_id"] == "message");
  const auto missing_message = daemon_http::dispatch("GET", "/ai/messages/missing", "", context);
  assert(missing_message && missing_message->status == 404);

  const auto message_route = [&](const char* method, const char* path, const char* body = "") {
    const auto result = daemon_http::dispatch(method, path, body, context);
    assert(result);
    return *result;
  };
  const auto outgoing = message_route("GET", "/ai/messages/message/links?include_deleted=1");
  assert(outgoing.status == 200 && outgoing.body["data"][0]["target_project_id"] == "external");
  assert(outgoing.body["data"][0].contains("label") && outgoing.body["data"][0]["label"].is_null());
  const auto backlinks = message_route("GET", "/ai/messages/message/backlinks");
  assert(backlinks.status == 200 && backlinks.body["data"][0]["source_project_id"] == "source");
  assert(!backlinks.body["data"][0].contains("target_project_id"));
  assert(message_route("GET", "/ai/messages/missing/links").status == 404);
  assert(message_route("GET", "/ai/messages/message/backlinks?include_deleted=2").status == 400);
  const auto linked = message_route(
      "POST", "/ai/messages/message/links", R"({"to_card_id":"card","label":null,"future":true})"
  );
  assert(linked.status == 201 && linked.body["data"]["to_card_id"] == "card");
  assert(linked.body["data"].contains("label") && linked.body["data"]["label"].is_null());
  const auto removed_links = message_route("DELETE", "/ai/messages/message/links");
  assert(removed_links.status == 200 && removed_links.body["data"]["message_id"] == "message");
  assert(message_route("DELETE", "/ai/messages/message/links", "{}").status == 200);
  assert(message_route("DELETE", "/ai/messages/message/links", "null").status == 400);

  const auto message_created = message_route(
      "POST", "/ai/messages", R"({"message_id":null,"thread_id":"thread","role":"user","source":"manual","content":"hello","future":true})"
  );
  assert(message_created.status == 201 && message_created.body["data"]["message_id"] == "probe-id");
  const auto message_conflict = message_route(
      "POST", "/ai/messages", R"({"message_id":"existing","thread_id":"thread","role":"user","source":"manual","content":"hello"})"
  );
  assert(message_conflict.status == 409);
  const auto message_updated = message_route(
      "PATCH", "/ai/messages/message", R"({"provider":null,"created_at":null})"
  );
  assert(message_updated.status == 200 && message_updated.body["data"]["message_id"] == "message");
  assert(message_route("DELETE", "/ai/messages/message").status == 200);
  assert(message_route("DELETE", "/ai/messages/missing").status == 404);
  assert(message_route("POST", "/ai/messages/message/restore").status == 200);
  assert(message_route("POST", "/ai/messages/active/restore").status == 400);
  const auto captured = message_route(
      "POST", "/ai/messages/capture", R"({"project_id":"demo","prompt":"hello","response":"hi","context":{"notes":[1]}})"
  );
  assert(captured.status == 201 && captured.body["data"]["thread_id"] == "probe-id");
  assert(message_route(
      "POST", "/ai/messages/capture", R"({"project_id":"missing","prompt":"hello","response":"hi"})"
  ).status == 404);
  assert(message_route(
      "POST", "/ai/messages/capture", R"({"project_id":"demo","prompt":"hello","response":"hi","context":[]})"
  ).status == 400);

  assert(message_route("GET", "/ai/assignments").status == 400);
  assert(message_route("GET", "/ai/assignments?project_id=test&cursor=older").body["next_cursor"] == "testolder");
  assert(message_route("GET", "/ai/runs").status == 400);
  const auto runs = message_route("GET", "/ai/runs?project_id=demo&thread_id=thread");
  assert(runs.status == 200 && runs.body["data"][0]["run_id"] == "thread");
  assert(message_route("GET", "/ai/runs/probe-id").body["data"]["run_id"] == "probe-id");
  assert(message_route("GET", "/ai/runs/missing").status == 404);
  assert(message_route("POST", "/ai/runs", R"({"prompt":"hello","context":[]})").status == 400);
  const auto busy = message_route("POST", "/ai/runs", R"({"prompt":"busy"})");
  assert(busy.status == 503 && busy.body["error"]["code"] == "server_busy");
  const auto started_run = message_route("POST", "/ai/runs", R"({"prompt":"hello","mode":null})");
  const auto& run_started = std::any_cast<const api_runtime::event<nlohmann::json>&>(started_run.hosted);
  assert(started_run.status == 200 && run_started.name == "run_started");
  assert(run_started.data == nlohmann::json::object({{"run_id", "probe-id"}}));
  const auto replay = message_route("GET", "/ai/runs/probe-id/events");
  assert(replay.status == 200 && std::any_cast<api_runtime::event<nlohmann::json>>(replay.hosted).name == "done");
  const auto finished = daemon_http::dispatch(
      "GET", "/ai/runs/probe-id/events", "", context,
      [](std::string_view name) -> std::optional<std::string> {
        assert(name == "Last-Event-ID");
        return "finished";
      }
  );
  assert(finished && finished->status == 204 && !finished->hosted.has_value());

  const auto yaml = daemon_http::dispatch("GET", "/openapi.yaml", "", context);
  assert(yaml && yaml->status == 200 && yaml->text);
  assert(std::string_view(yaml->text->media_type) == "application/yaml");
  assert(yaml->text->value == "openapi: 3.2.0");
  const auto json = daemon_http::dispatch("GET", "/openapi.json", "", context);
  assert(json && json->body["openapi"] == "3.2.0");
  const auto doc = daemon_http::dispatch("GET", "/docs/file%20name", "", context);
  assert(doc && std::any_cast<std::string>(doc->hosted) == "file name");
  const auto missing_catalog = daemon_http::dispatch("GET", "/ai_catalog.yaml", "", context);
  assert(missing_catalog && missing_catalog->status == 404);
  const auto bad_doc = daemon_http::dispatch("GET", "/docs?unexpected=x", "", context);
  assert(bad_doc && bad_doc->status == 400);

  const auto snapshot = daemon_http::dispatch("GET", "/projects/demo/recovery-snapshot", "", context);
  assert(snapshot && std::any_cast<std::string>(snapshot->hosted) == "buffer");
  const auto snapshot_file = daemon_http::dispatch(
      "GET", "/projects/large/recovery-snapshot?stream=true", "", context
  );
  assert(snapshot_file && std::any_cast<std::string>(snapshot_file->hosted) == "file");
  const auto snapshot_error = daemon_http::dispatch("GET", "/projects/large/recovery-snapshot", "", context);
  assert(snapshot_error && snapshot_error->status == 413);
  assert(snapshot_error->body["error"]["code"] == "snapshot_too_large");

  const auto download = daemon_http::dispatch(
      "GET", "/resources/resource%20id/assets/asset/content?placement_id=placement%2Bid", "", context
  );
  assert(download && download->status == 200);
  assert(std::any_cast<std::string>(download->hosted) == "asset stream");
  const auto missing_asset = daemon_http::dispatch(
      "GET", "/resources/resource%20id/assets/missing/content", "", context
  );
  assert(missing_asset && missing_asset->status == 404);

  const auto oauth_start = daemon_http::dispatch(
      "POST", "/locations/drive%20one/oauth/google-drive/authorize", "", context
  );
  assert(oauth_start && oauth_start->status == 200);
  assert(oauth_start->body["data"]["authorization_url"] == "https://example.test/authorize");
  const auto oauth_missing = daemon_http::dispatch(
      "POST", "/locations/missing/oauth/google-drive/authorize", "", context
  );
  assert(oauth_missing && oauth_missing->status == 400);
  const auto oauth_callback = daemon_http::dispatch(
      "GET", "/locations/drive%20one/oauth/google-drive/callback?state=one%2Btwo&error=access_denied",
      "", context
  );
  assert(oauth_callback && oauth_callback->status == 400);
  assert(std::any_cast<std::string>(oauth_callback->hosted) == "HTML page");
  const auto ocr_preview = daemon_http::dispatch(
      "POST", "/projects/demo/extractions/preview?resource_id=source&asset_id=asset&ocr_language=deu",
      "", context
  );
  assert(ocr_preview && ocr_preview->status == 200);
  const auto bad_ocr_language = daemon_http::dispatch(
      "POST", "/projects/demo/extractions/preview?resource_id=source&asset_id=asset&ocr_language=0000",
      "", context
  );
  assert(bad_ocr_language && bad_ocr_language->status == 400);

  const auto ping = daemon_http::dispatch("GET", "/ping", "", context);
  assert(ping && ping->status == 200 && ping->text && ping->text->value == "pong");
  const auto bad_ping = daemon_http::dispatch("GET", "/ping?unexpected=1", "", context);
  assert(bad_ping && bad_ping->status == 400 && !bad_ping->text);
  const auto alive = daemon_http::dispatch("GET", "/alive", "", context);
  assert(alive && alive->status == 200 && alive->body["ok"] == true);
  const auto health = daemon_http::dispatch("GET", "/health", "", context);
  assert(health && health->status == 200 && health->body["data"]["uptime_ms"] == 5000000000LL);
  assert(health->body["data"]["privacy"]["project_mode_supported"] == true);
  const auto bye = daemon_http::dispatch("POST", "/bye", "", context);
  assert(bye && bye->status == 200 && bye->body["ok"] == true);
  const auto checkpoint = daemon_http::dispatch("GET", "/events/cursor?project_id=demo", "", context);
  assert(checkpoint && checkpoint->status == 200);
  assert(checkpoint->body["data"]["git_revisions"]["demo"].is_null());
  const auto stream = daemon_http::dispatch(
      "GET", "/events?project_id=demo&last_revision=" + std::string(40, 'a'), "", context,
      [](std::string_view name) -> std::optional<std::string> {
        assert(name == "Last-Event-ID");
        return "resume";
      }
  );
  assert(stream && stream->status == 200);
  assert(std::any_cast<std::string>(stream->hosted) == "stream");
  const auto bad_revision = daemon_http::dispatch("GET", "/events?last_revision=bad", "", context);
  assert(bad_revision && bad_revision->status == 400);
  const auto unknown_project = daemon_http::dispatch("GET", "/events?project_id=%00", "", context);
  assert(unknown_project && unknown_project->status == 404);
  const auto empty_project = daemon_http::dispatch("GET", "/events?project_id=", "", context);
  assert(empty_project && empty_project->status == 400);
  const auto ready = daemon_json::encode_event("ready", holder::api::EventCheckpoint{});
  assert(ready.name == "ready" && ready.data["git_revisions"].is_object());
  const auto import = [&](const std::string &body) {
    const auto result =
        daemon_http::dispatch("POST", "/imports", body, context);
    assert(result);
    return *result;
  };
  const auto started = import(
      R"({"project_id":"project","card_id":"card","location_id":"local","source_path":"source.txt"})");
  assert(started.status == 202 && started.body["ok"] == true);
  assert(started.body["data"]["job_id"] == "probe-id");
  assert(started.body["data"]["status"] == "queued");
  assert(
      import(
          R"({"project_id":"project","card_id":"card","location_id":"missing","source_path":"source.txt"})")
          .status == 404);
  assert(
      import(
          R"({"project_id":"project","card_id":"card","location_id":"local"})")
          .status == 400);
  assert(context.db.calls == 2);
  context.db.calls = 0;

  const auto call = [&](std::string id, std::string body) {
    const auto result =
        daemon_http::dispatch("PUT", "/locations/" + id + "/binding", body, context);
    assert(result);
    return *result;
  };
  const auto result = call("location", R"({"values":{},"proof":true})");
  assert(result.status == 200);
  assert(result.body.at("data").at("proof") == true);
  assert(result.body.at("data").at("bound") == false);
  assert(result.body.at("data").at("binding_preview") == "Configured");
  assert(call("location", R"({"values":{}})").body.at("data").at("proof") == true);
  assert(call("location", R"({"values":{},"proof":false})").body.at("data").at("proof") == false);
  assert(!call("location", R"({"values":{},"proof":null})").body.at("data").contains("proof"));
  assert(
      call("location", R"({"values":{},"preview":""})").body.at("data").at("binding_preview") == ""
  );
  assert(call("null", R"({"values":{}})").body.at("data").at("binding_preview").is_null());
  assert(!call("omitted", R"({"values":{}})").body.at("data").contains("binding_preview"));
  assert(call("missing", R"({"values":{}})").status == 404);
  const auto unavailable = call("unavailable", R"({"values":{}})");
  assert(unavailable.status == 503);
  assert(unavailable.body.at("error").at("code") == "secret_store_unavailable");
  const auto broken = call("broken", R"({"values":{}})");
  assert(broken.status == 500 && broken.body.at("error").at("code") == "internal_error");
  const auto previous_calls = context.db.calls;
  for (const auto* body :
       {R"({})",
        R"({"values":[]})",
        R"({"values":{"secret":42}})",
        R"({"values":{},"preview":null})",
        R"({"values":{},"unexpected":true})",
        R"({"values":{"secret":"bad\u0000text"}})"}) {
    const auto bad = call("location", body);
    assert(bad.status == 400 && bad.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == previous_calls);
  assert(!daemon_http::dispatch("PATCH", "/locations/location/binding", "{}", context));
  assert(!daemon_http::dispatch("PUT", "/unrelated", "{}", context));

  const auto list = [&](const char* target) {
    const auto result = daemon_http::dispatch("GET", target, "", context);
    assert(result);
    return *result;
  };
  const auto locations = list("/locations?project_id=a%2Bb");
  assert(locations.status == 200 && locations.body.at("ok") == true);
  assert(locations.body.at("preferred_location_id") == "local");
  const auto& location = locations.body.at("data").at(0);
  assert(location.at("project_id") == "a+b");
  assert(location.at("provider") == "local_directory" && location.at("bound") == true);
  const auto empty = list("/locations?project_id=empty");
  assert(empty.body.at("preferred_location_id").is_null());
  assert(empty.body.at("data") == nlohmann::json::array());

  const auto valid_calls = context.db.calls;
  const auto missing = list("/locations");
  assert(missing.status == 400);
  assert(missing.body.at("error").at("message") == "missing query parameter: project_id");
  for (const auto* path :
       {"/locations?project_id=",
        "/locations?project_id=p&project_id=q",
        "/locations?project_id=p&extra=q",
        "/locations?project_id=%ZZ"}) {
    const auto bad = list(path);
    assert(bad.status == 400 && bad.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == valid_calls);

  const auto prefer = [&](const char* body) {
    const auto result = daemon_http::dispatch("PUT", "/locations/preferred", body, context);
    assert(result);
    return *result;
  };
  const auto preferred = prefer(R"({"project_id":"p","location_id":"local"})");
  assert(preferred.status == 200 && preferred.body.at("ok") == true);
  assert(preferred.body.at("data") == nlohmann::json({{"location_id", "local"}}));
  const auto wrong_project = prefer(R"({"project_id":"other","location_id":"local"})");
  assert(wrong_project.status == 404 && wrong_project.body.at("error").at("code") == "not_found");
  const auto unavailable_preference = prefer(R"({"project_id":"unavailable","location_id":"local"})"
  );
  assert(unavailable_preference.status == 503);
  assert(unavailable_preference.body.at("error").at("code") == "secret_store_unavailable");

  const auto preference_calls = context.db.calls;
  for (const auto* body :
       {R"({})",
        R"({"project_id":"p","location_id":null})",
        R"({"project_id":"p","location_id":"local","extra":true})"}) {
    const auto invalid = prefer(body);
    assert(invalid.status == 400 && invalid.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == preference_calls);

  const auto unbind = [&](const char* path) {
    const auto result = daemon_http::dispatch("DELETE", path, "", context);
    assert(result);
    return *result;
  };
  const auto unbound = unbind("/locations/local%20files/binding");
  assert(unbound.status == 200 && unbound.body.at("ok") == true);
  assert(unbound.body.at("data") == nlohmann::json({{"location_id", "local files"}}));
  const auto unknown_location = unbind("/locations/missing/binding");
  assert(
      unknown_location.status == 404 && unknown_location.body.at("error").at("code") == "not_found"
  );
  const auto unavailable_binding = unbind("/locations/unavailable/binding");
  assert(unavailable_binding.status == 503);
  assert(unavailable_binding.body.at("error").at("code") == "secret_store_unavailable");
  const auto binding_calls = context.db.calls;
  assert(unbind("/locations/local/binding?extra=true").status == 400);
  assert(unbind("/locations/%ZZ/binding").status == 400);
  assert(unbind("/locations/%FF/binding").status == 400);
  assert(unbind("/locations/%00/binding").status == 400);
  assert(context.db.calls == binding_calls);

  const auto probe = [&](const char* path) {
    const auto result = daemon_http::dispatch("POST", path, "", context);
    assert(result);
    return *result;
  };
  const auto available = probe("/locations/local/test");
  assert(available.status == 200 && available.body.at("ok") == true);
  assert(available.body.at("data") == nlohmann::json({{"available", true}}));
  struct ProbeError {
    const char* id;
    int status;
    const char* code;
  };
  for (const auto& [id, status, code] : std::vector<ProbeError>{
           {"missing", 404, "not_found"},
           {"keystore", 503, "secret_store_unavailable"},
           {"unbound", 409, "storage_binding_required"},
           {"bad-provider", 400, "configuration"},
           {"conflict", 409, "conflict"},
           {"integrity", 422, "integrity"},
           {"gateway", 502, "gateway"},
           {"offline", 503, "offline"},
           {"full", 507, "capacity"},
       }) {
    const auto path = std::string("/locations/") + id + "/test";
    const auto failed = probe(path.c_str());
    assert(failed.status == status && failed.body.at("error").at("code") == code);
  }
  const auto probe_calls = context.db.calls;
  assert(probe("/locations/local/test?extra=true").status == 400);
  assert(context.db.calls == probe_calls);

  const auto poll = [&](const char* path) {
    const auto result = daemon_http::dispatch("GET", path, "", context);
    assert(result);
    return *result;
  };
  const auto queued = poll("/imports/pending%20job");
  assert(queued.status == 200 && queued.body.at("ok") == true);
  const auto& job = queued.body.at("data");
  assert(job.at("job_id") == "pending job" && job.at("status") == "queued");
  assert(job.at("resource_id").is_null() && job.at("asset_id").is_null());
  assert(job.at("error").is_null());
  assert(job.at("duplicate_reused") == false && job.at("link_created") == false);
  const auto missing_job = poll("/imports/missing");
  assert(missing_job.status == 404 && missing_job.body.at("error").at("code") == "not_found");
  assert(poll("/imports/%ZZ").status == 400);
  assert(poll("/imports/pending?unknown=true").status == 400);
  assert(contract_http::allowed_methods("/imports/pending") == std::set<std::string_view>{"GET"});
}
