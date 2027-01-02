"""Ai operations."""

from typing import Annotated, Literal

from fastapi import Body, Header, Path, Query

from authoring import Contract, Stream
from authoring.routes import ErrorResponse, ResourceOperation

from ..errors import DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from .models import (
    AiAssignmentPage,
    AiAssignmentUndoRequest,
    AiAssignmentUndoResponse,
    AiCardDecision,
    AiCardDecisionResponse,
    AiCardEditDecision,
    AiConnectionDecision,
    AiLinkPermissions,
    AiLinkSelection,
    AiLocalModelConfigResponse,
    AiLocalModelConfigUpdateRequest,
    AiMessageCaptureRequest,
    AiMessageCaptureResponse,
    AiMessageCreateRequest,
    AiMessageCreateResponse,
    AiMessageGetResponse,
    AiMessageListResponse,
    AiMessageUpdateRequest,
    AiMessageUpdateResponse,
    AiNudgeCandidate,
    AiNudgeDismissResponse,
    AiNudgeEvaluateResponse,
    AiNudgeListResponse,
    AiPlanDecision,
    AiProjectAccessResponse,
    AiProjectAccessUpdate,
    AiProviderAccountsResponse,
    AiProviderCatalogResponse,
    AiProviderCredentialDeleteResponse,
    AiProviderCredentialsListResponse,
    AiProviderCredentialUpsertRequest,
    AiProviderCredentialUpsertResponse,
    AiProviderDisconnectResponse,
    AiProviderPlanModelsResponse,
    AiProviderSettingDeleteResponse,
    AiProviderSettingResponse,
    AiProviderSettingsResponse,
    AiProviderSettingUpdateRequest,
    AiProviderSignInResponse,
    AiRunCreateRequest,
    AiRunEventData,
    AiRunGetResponse,
    AiRunListResponse,
    AiRunnerCreateRequest,
    AiRunnerDeleteResponse,
    AiRunnerListResponse,
    AiRunnerResponse,
    AiRunnerUpdateRequest,
    AiStatusResponse,
    AiStreamResyncData,
    AiSummaryPermissions,
    AiSummarySelection,
    AiTagConfirmation,
    AiTagPermissions,
    AiTagSelection,
    AiTagStop,
    AiThreadCreateRequest,
    AiThreadCreateResponse,
    AiThreadGetResponse,
    AiThreadListResponse,
    AiThreadPatchResponse,
    AiThreadUpdateRequest,
    CardLinkCreateRequest,
    CardLinkCreateResponse,
    CardLinkDeleteRequest,
    CardLinkListResponse,
    PostAiRunnerPullRequest,
    RunnerCapabilitiesResponse,
    RunnerPullJob,
    RunnerPullStartResponse,
    RunnerPullStatusResponse,
)


def register(contract: Contract) -> None:
    @contract.route('GET', '/ai/runner/pull/{job_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_pull_status(
        job_id: Annotated[str, Path()],
        runner_id: Annotated[str | None, Query()] = None,
    ) -> RunnerPullStatusResponse:
        """Fetch pull job status"""


    @contract.route('POST', '/ai/runner/pull', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Runner not configured'}, 503: {"model": ErrorResponse, "description": 'Runner unavailable (runner_unavailable)'}})
    def post_ai_runner_pull(
        request: Annotated[PostAiRunnerPullRequest, Body()],
    ) -> RunnerPullStartResponse:
        """Start pulling a local model

        Pulls on runner_id, or the auto-local runner when it is omitted or empty. Follow progress with GET /ai/runner/pull/{job_id} or its events stream."""


    @contract.route('GET', '/ai/providers/credentials', core=False, raw_media_type="application/json")
    def list_provider_credentials(
    ) -> AiProviderCredentialsListResponse:
        """List configured cloud provider credentials"""


    @contract.route('PUT', '/ai/providers/credentials', core=False, raw_media_type="application/json", responses={503: {"model": ErrorResponse, "description": 'Secret store unavailable, or it failed storing the key'}})
    def upsert_provider_credential(
        request: Annotated[AiProviderCredentialUpsertRequest, Body()],
    ) -> AiProviderCredentialUpsertResponse:
        """Create or update a cloud provider API key"""


    @contract.route('DELETE', '/ai/providers/credentials/{provider}', core=False, raw_media_type="application/json", responses={503: {"model": ErrorResponse, "description": 'Secret store unavailable, or it failed removing the key'}})
    def delete_provider_credential(
        provider: Annotated[str, Path()],
    ) -> AiProviderCredentialDeleteResponse:
        """Delete a configured cloud provider API key

        Removes the stored key and disables the provider. Deleting a provider with no key succeeds."""

    @contract.route("POST", "/ai/providers/{provider}/sign-in", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 409: {"model": ErrorResponse, "description": "A different sign-in is already pending"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def start_provider_sign_in(
        provider: Annotated[str, Path()],
        account: Annotated[str | None, Query()] = None,
        mode: Annotated[str | None, Query(description="Use consent to request plan consent for the saved account, or recover to set aside unreadable local sign-in data and start a new registration.")] = None,
    ) -> AiProviderSignInResponse:
        """Start or resume a provider sign-in using the system browser."""

    @contract.route("GET", "/ai/providers/{provider}/sign-in/{attempt}", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def get_provider_sign_in(
        provider: Annotated[str, Path()],
        attempt: Annotated[str, Path()],
    ) -> AiProviderSignInResponse:
        """Read progress and any updated authorization URL for a sign-in attempt."""

    @contract.route("DELETE", "/ai/providers/{provider}/sign-in/{attempt}", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def cancel_provider_sign_in(
        provider: Annotated[str, Path()],
        attempt: Annotated[str, Path()],
    ) -> AiProviderSignInResponse:
        """Cancel a pending provider sign-in."""

    @contract.route("GET", "/ai/providers/{provider}/accounts", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def list_provider_accounts(
        provider: Annotated[str, Path()],
    ) -> AiProviderAccountsResponse:
        """List the provider accounts connected to this daemon."""

    @contract.route("GET", "/ai/providers/{provider}/plan/models", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider does not support plan usage"}, 503: {"model": ErrorResponse, "description": "Provider plan model catalog unavailable"}})
    def list_provider_plan_models(provider: Annotated[str, Path()]) -> AiProviderPlanModelsResponse:
        """List visible models for the active provider plan account."""

    @contract.route("PUT", "/ai/providers/{provider}/accounts/{account}/active", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def select_provider_account(
        provider: Annotated[str, Path()],
        account: Annotated[str, Path()],
    ) -> AiProviderAccountsResponse:
        """Select the active connected account for this provider."""

    @contract.route("DELETE", "/ai/providers/{provider}/accounts/{account}", core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": "Provider, account or sign-in attempt not found"}, 503: {"model": ErrorResponse, "description": "Provider sign-in service unavailable"}})
    def disconnect_provider_account(
        provider: Annotated[str, Path()],
        account: Annotated[str, Path()],
    ) -> AiProviderDisconnectResponse:
        """Remove the connected account locally and report whether remote revocation was confirmed."""


    contract.device_setting(
        "/ai/local-models/config",
        read_name="get_local_model_config", read_response=AiLocalModelConfigResponse,
        read_doc="Get local model configuration",
        write_name="put_local_model_config", write_request=AiLocalModelConfigUpdateRequest,
        write_doc="Set or clear local model configuration",
    )


    @contract.route('GET', '/ai/messages', core=False, raw_media_type="application/json")
    def get_ai_messages(
        thread_id: Annotated[str, Query(min_length=1)],
        # None means the query parameter is absent; a sent value is always 0 or 1.
        include_deleted: Annotated[Literal[0, 1], Query(description='Set to 1 to include deleted messages.')] = None,  # noqa: RUF013
    ) -> AiMessageListResponse:
        """List AI messages by thread"""


    @contract.route('GET', '/ai/messages/{message_id}', core=False, raw_media_type="application/json",
                    errors=[NotFound], responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_message(
        message_id: Annotated[str, Path()],
    ) -> AiMessageGetResponse:
        """Fetch an AI message

        A message in the trash is not found."""


    @contract.route('GET', '/ai/messages/{message_id}/links', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_message_links(
        message_id: Annotated[str, Path()],
        include_deleted: Annotated[Literal[0, 1], Query(description='Include links to deleted local targets. External card links remain listed even when their targets are unavailable or trashed.')] = None,  # noqa: RUF013
    ) -> CardLinkListResponse:
        """List outgoing links for an AI message"""


    @contract.route('GET', '/ai/messages/{message_id}/backlinks', core=False, raw_media_type="application/json",
                    resource_operation=ResourceOperation("AiMessage", "message_id", "linkable", "backlinks"),
                    responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_message_backlinks(
        message_id: Annotated[str, Path()],
        include_deleted: Annotated[Literal[0, 1], Query(description='Include backlinks from deleted sources.')] = None,  # noqa: RUF013
    ) -> CardLinkListResponse:
        """List backlinks to an AI message"""


    @contract.route('POST', '/ai/messages', core=False, errors=[RepositoryLocked], raw_media_type="application/json", status=201, responses={409: {"model": ErrorResponse, "description": 'A message with this ID already exists or Git has locked the project (repository_locked)'}})
    def post_ai_messages(
        request: Annotated[AiMessageCreateRequest, Body()],
    ) -> AiMessageCreateResponse:
        """Create an AI message"""


    @contract.route('PATCH', '/ai/messages/{message_id}', core=False, errors=[RepositoryLocked], raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def patch_ai_messages_message_id(
        message_id: Annotated[str, Path()],
        request: Annotated[AiMessageUpdateRequest, Body()],
    ) -> AiMessageUpdateResponse:
        """Update an AI message"""


    @contract.route('DELETE', '/ai/messages/{message_id}', core=False, raw_media_type="application/json",
                    resource_operation=ResourceOperation("AiMessage", "message_id", "trashable", "trash"),
                    errors=[NotFound, RepositoryLocked], responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def delete_ai_messages_message_id(
        message_id: Annotated[str, Path()],
    ) -> AiMessageUpdateResponse:
        """Move an AI message to trash"""


    @contract.route('POST', '/ai/messages/{message_id}/restore', core=False, raw_media_type="application/json",
                    resource_operation=ResourceOperation("AiMessage", "message_id", "trashable", "restore"),
                    errors=[NotFound, RepositoryLocked], responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def post_ai_messages_message_id_restore(
        message_id: Annotated[str, Path()],
    ) -> AiMessageUpdateResponse:
        """Restore an AI message from trash"""


    @contract.route('POST', '/ai/messages/{message_id}/links', core=False, errors=[RepositoryLocked], raw_media_type="application/json", status=201, responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def post_ai_messages_message_id_links(
        message_id: Annotated[str, Path()],
        request: Annotated[CardLinkCreateRequest, Body()],
    ) -> CardLinkCreateResponse:
        """Create or update a link from an AI message"""


    @contract.route('DELETE', '/ai/messages/{message_id}/links', core=False, errors=[RepositoryLocked], raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def delete_ai_messages_message_id_links(
        message_id: Annotated[str, Path()],
        request: Annotated[CardLinkDeleteRequest, Body()] = None,
    ) -> AiMessageCreateResponse:
        """Delete links from an AI message

        Provide to_card_id (and optional to_type/kind) to delete matching links. A fully specified selector without target_project_id is rejected if more than one target project matches. Provide target_project_id together with to_card_id, to_type and kind to select one qualified target. If to_card_id is omitted, deletes all outgoing links."""


    @contract.route('POST', '/ai/messages/capture', core=False, errors=[RepositoryLocked], raw_media_type="application/json", status=201, responses={404: {"model": ErrorResponse, "description": 'Project or thread not found'}, 409: {"model": ErrorResponse, "description": 'A generated ID already exists or Git has locked the project (repository_locked)'}})
    def post_ai_messages_capture(
        request: Annotated[AiMessageCaptureRequest, Body()],
    ) -> AiMessageCaptureResponse:
        """Capture prompt/response pair with provenance

        Appends the prompt as a user message and the response as an assistant message carrying provider, model, url and context."""


    @contract.route('GET', '/ai/nudges', core=False, raw_media_type="application/json")
    def get_ai_nudges(
        project_id: Annotated[str, Query(min_length=1)],
        card_id: Annotated[str | None, Query(description="Only this card's nudges; empty means every card's.")] = None,
    ) -> AiNudgeListResponse:
        """List a project's current nudges

        Nudges whose evidence no longer holds are removed before listing, and dismissed nudges are left out."""


    @contract.route('POST', '/ai/nudges/{nudge_id}/dismiss', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Nudge not found'}})
    def post_ai_nudges_nudge_id_dismiss(
        nudge_id: Annotated[str, Path()],
    ) -> AiNudgeDismissResponse:
        """Dismiss a nudge"""


    @contract.route('POST', '/ai/nudges/evaluate', core=False, raw_media_type="application/json")
    def post_ai_nudges_evaluate(
        candidate: Annotated[AiNudgeCandidate, Body()],
    ) -> AiNudgeEvaluateResponse:
        """Evaluate a nudge candidate and record the nudge it warrants

        Answers whether the candidate is accepted and whether it warrants a nudge, with the reason. A candidate the daemon does not know is answered, not rejected. A new nudge has Holder's own wording; a local model, if there is one, may improve its body or suggestions a little later."""


    @contract.route('GET', '/ai/providers/catalog', core=False, raw_media_type="application/json")
    def get_ai_provider_catalog(
    ) -> AiProviderCatalogResponse:
        """Get provider-agnostic cloud catalog with configured flags"""


    @contract.route('GET', '/ai/runners', core=False, raw_media_type="application/json")
    def get_ai_runners(
    ) -> AiRunnerListResponse:
        """List configured local model runners"""


    @contract.route('GET', '/ai/runners/{runner_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_runner(
        runner_id: Annotated[str, Path()],
    ) -> AiRunnerResponse:
        """Get a local model runner"""


    @contract.route('POST', '/ai/runners', core=False, raw_media_type="application/json", status=201)
    def post_ai_runners(
        request: Annotated[AiRunnerCreateRequest, Body()],
    ) -> AiRunnerResponse:
        """Configure a local model runner"""


    @contract.route('PATCH', '/ai/runners/{runner_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Runner not found'}})
    def patch_ai_runners_runner_id(
        runner_id: Annotated[str, Path()],
        request: Annotated[AiRunnerUpdateRequest, Body()],
    ) -> AiRunnerResponse:
        """Update a local model runner"""


    @contract.route('DELETE', '/ai/runners/{runner_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Runner not found'}})
    def delete_ai_runners_runner_id(
        runner_id: Annotated[str, Path()],
    ) -> AiRunnerDeleteResponse:
        """Remove a configured local model runner"""


    @contract.route('POST', '/ai/runners/{runner_id}/retry', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Runner not found or not configured'}})
    def post_ai_runners_runner_id_retry(
        runner_id: Annotated[str, Path()],
    ) -> AiRunnerResponse:
        """Retry one local model runner"""


    @contract.route("POST", "/ai/runs/{run_id}/cards", core=False, raw_media_type="application/json")
    def decide_ai_cards(
        run_id: Annotated[str, Path()],
        request: Annotated[AiCardDecision, Body()],
    ) -> AiCardDecisionResponse:
        """Apply or undo a person's reviewed selection without contacting a provider.

        The completed draft run identifies one selection on this device. Retrying with identical
        drafts returns the original IDs. Changing the selection after approval is rejected.
        Undo targets only those IDs and skips cards that have changed. This operation is never
        available as an assistant lookup or external MCP tool."""


    @contract.route("GET", "/ai/assignments", core=False, raw_media_type="application/json")
    def get_ai_assignments(
        project_id: Annotated[str, Query(min_length=1)],
        cursor: Annotated[str | None, Query(description="A next_cursor from this project's previous page.")] = None,
    ) -> AiAssignmentPage:
        """List reviewed plans recorded on this device for one project.

        Read each available save with compare_card_history in change mode. A missing or
        inaccessible save must not be replaced by the latest version. No provider request
        is made. This operation is not offered to assistants or external MCP clients."""


    @contract.route("POST", "/ai/tag-assignments/preview", core=False, raw_media_type="application/json")
    def preview_ai_tags(request: Annotated[AiTagSelection, Body()]) -> AiTagPermissions:
        """Resolve one immutable selection without authorizing any calls or writes."""


    @contract.route("GET", "/ai/tag-assignments", core=False, raw_media_type="application/json")
    def get_ai_tags() -> AiTagPermissions:
        """Inspect this device's current permission and progress without starting work."""


    @contract.route("POST", "/ai/tag-assignments/{assignment_id}/run", core=False, raw_media_type="application/json")
    def run_ai_tags(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagConfirmation, Body()],
    ) -> AiTagPermissions:
        """Confirm one displayed assignment or resume after a repository lock.

        Runs on a model worker. Read progress or stop from another request.
        Never starts automatically, including after a restart."""


    @contract.route("POST", "/ai/tag-assignments/{assignment_id}/stop", core=False, raw_media_type="application/json")
    def stop_ai_tags(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagStop, Body()],
    ) -> AiTagPermissions:
        """Stop or revoke one assignment. Discard outstanding answers and keep completed saves."""


    @contract.route("POST", "/ai/link-assignments/preview", core=False, raw_media_type="application/json")
    def preview_ai_links(request: Annotated[AiLinkSelection, Body()]) -> AiLinkPermissions:
        """Bind selected sources and a single destination without authorizing calls or writes."""


    @contract.route("GET", "/ai/link-assignments", core=False, raw_media_type="application/json")
    def get_ai_links() -> AiLinkPermissions:
        """Inspect this device's current link permission and progress without starting work."""


    @contract.route("POST", "/ai/link-assignments/{assignment_id}/run", core=False, raw_media_type="application/json")
    def run_ai_links(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagConfirmation, Body()],
    ) -> AiLinkPermissions:
        """Confirm one displayed link assignment or resume after a repository lock.

        Runs on a model worker. Read progress or stop from another request.
        Never starts automatically, including after a restart."""


    @contract.route("POST", "/ai/link-assignments/{assignment_id}/stop", core=False, raw_media_type="application/json")
    def stop_ai_links(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagStop, Body()],
    ) -> AiLinkPermissions:
        """Stop or revoke one assignment. Discard outstanding answers and keep completed saves."""


    @contract.route("POST", "/ai/summary-assignments/preview", core=False, raw_media_type="application/json")
    def preview_ai_summaries(request: Annotated[AiSummarySelection, Body()]) -> AiSummaryPermissions:
        """Bind selected sources and one parent for new summaries without authorizing calls or writes."""


    @contract.route("GET", "/ai/summary-assignments", core=False, raw_media_type="application/json")
    def get_ai_summaries() -> AiSummaryPermissions:
        """Inspect this device's current summary permission and progress without starting work."""


    @contract.route("POST", "/ai/summary-assignments/{assignment_id}/run", core=False, raw_media_type="application/json")
    def run_ai_summaries(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagConfirmation, Body()],
    ) -> AiSummaryPermissions:
        """Confirm creating one summary per selected note or resume after a repository lock.

        Runs on a model worker. Read progress or stop from another request.
        Never starts automatically, including after a restart."""


    @contract.route("POST", "/ai/summary-assignments/{assignment_id}/stop", core=False, raw_media_type="application/json")
    def stop_ai_summaries(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiTagStop, Body()],
    ) -> AiSummaryPermissions:
        """Stop or revoke one assignment. Discard outstanding answers and keep completed saves."""


    @contract.route("POST", "/ai/assignments/{assignment_id}/undo", core=False, raw_media_type="application/json")
    def undo_ai_assignment(
        assignment_id: Annotated[str, Path()],
        request: Annotated[AiAssignmentUndoRequest, Body()],
    ) -> AiAssignmentUndoResponse:
        """Preview or undo confirmed saves from a local Assistant assignment.

        Confirm the same selection and explicitly identify any creations to move to Trash.
        Recheck dependencies and later edits before writing new Git saves. Refresh a stale
        preview before trying again. No model, conversation or external MCP access is used."""


    @contract.route("POST", "/ai/runs/{run_id}/plan", core=False, raw_media_type="application/json")
    def decide_ai_plan(
        run_id: Annotated[str, Path()],
        request: Annotated[AiPlanDecision, Body()],
    ) -> AiCardDecisionResponse:
        """Apply or undo a reviewed mixed plan locally. Never available as an assistant or MCP tool.

        Validate all dependencies and revisions before writing. Stale plans require fresh review.
        Return one result per selected change in order. Retry or undo with the same selection.
        Undo reverses confirmed changes only where saved revisions still match."""


    @contract.route("POST", "/ai/runs/{run_id}/connections", core=False, raw_media_type="application/json")
    def decide_ai_connections(
        run_id: Annotated[str, Path()],
        request: Annotated[AiConnectionDecision, Body()],
    ) -> AiCardDecisionResponse:
        """Apply or undo explicitly reviewed tags and outgoing links without calling a provider.

        Outcomes follow selection order. Existing and duplicate relationships are skipped. Only
        additions recorded for this run can be undone. Never exposed to assistants or MCP."""


    @contract.route("POST", "/ai/runs/{run_id}/edit", core=False, raw_media_type="application/json")
    def decide_ai_edit(
        run_id: Annotated[str, Path()],
        request: Annotated[AiCardEditDecision, Body()],
    ) -> AiCardDecisionResponse:
        """Apply or undo an explicitly reviewed replacement body without calling a provider.

        Returns one outcome. A stale comparison requires reloading the card and a new decision.
        Repeat the exact reviewed fields for undo. Never available as an assistant or MCP tool."""


    @contract.route('GET', '/ai/runs', core=False, raw_media_type="application/json")
    def get_ai_runs(
        project_id: Annotated[str | None, Query()] = None,
        thread_id: Annotated[str | None, Query()] = None,
    ) -> AiRunListResponse:
        """List AI runs by project or thread

        Needs project_id or thread_id; with both, thread_id is used."""


    @contract.route('GET', '/ai/runs/{run_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_run(
        run_id: Annotated[str, Path()],
    ) -> AiRunGetResponse:
        """Fetch an AI run"""


    @contract.route('GET', '/ai/capabilities', core=False, raw_media_type="application/json")
    def get_ai_capabilities(
        runner_id: Annotated[str | None, Query(description='The runner whose installed models decide recommended_install; defaults to auto-local.')] = None,
    ) -> RunnerCapabilitiesResponse:
        """Get local model runner capabilities"""


    @contract.route('GET', '/ai/status', core=False, raw_media_type="application/json")
    def get_ai_status(
    ) -> AiStatusResponse:
        """Get live AI runtime status"""


    @contract.route('GET', '/ai/threads', core=False, raw_media_type="application/json",
                    errors=[KeyringUnavailable, KeyMissing, DataCorrupted])
    def get_ai_threads(
        project_id: Annotated[str, Query(min_length=1)],
    ) -> AiThreadListResponse:
        """List AI threads by project"""


    @contract.route('GET', '/ai/threads/{thread_id}', core=False, raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def get_ai_thread(
        thread_id: Annotated[str, Path()],
    ) -> AiThreadGetResponse:
        """Fetch an AI thread"""


    @contract.route('POST', '/ai/threads', core=False, errors=[RepositoryLocked, KeyMissing, KeyringUnavailable, DataCorrupted], raw_media_type="application/json", status=201, responses={409: {"model": ErrorResponse, "description": 'A thread with this ID already exists, Git has locked the project (repository_locked), or its key is missing (key_missing)'}})
    def post_ai_threads(
        request: Annotated[AiThreadCreateRequest, Body()],
    ) -> AiThreadCreateResponse:
        """Create an AI thread"""


    @contract.route('PATCH', '/ai/threads/{thread_id}', core=False, errors=[RepositoryLocked], raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def patch_ai_threads_thread_id(
        thread_id: Annotated[str, Path()],
        request: Annotated[AiThreadUpdateRequest, Body()],
    ) -> AiThreadPatchResponse:
        """Update AI thread metadata"""


    @contract.route('DELETE', '/ai/threads/{thread_id}', core=False, errors=[RepositoryLocked], raw_media_type="application/json", responses={404: {"model": ErrorResponse, "description": 'Not found'}})
    def delete_ai_threads_thread_id(
        thread_id: Annotated[str, Path()],
    ) -> AiThreadPatchResponse:
        """Move an AI thread and its cards to the trash"""


    contract.device_setting(
        "/ai/project-access",
        read_name="get_ai_project_access", read_response=AiProjectAccessResponse,
        read_doc="Read where cloud AI may be used on this device",
        write_name="set_ai_project_access", write_request=AiProjectAccessUpdate,
        write_response=AiProjectAccessResponse, write_doc="Allow or prohibit cloud AI on this device, for every project or only for one",
    )

    contract.device_setting(
        "/ai/providers/settings",
        read_name="list_provider_settings", read_response=AiProviderSettingsResponse,
        read_doc="List cloud provider enabled settings",
        write_name="set_provider_setting", write_request=AiProviderSettingUpdateRequest,
        write_response=AiProviderSettingResponse, write_doc="Set whether a cloud provider is enabled",
    )


    @contract.route('DELETE', '/ai/providers/settings/{provider}', core=False, raw_media_type="application/json")
    def delete_provider_setting(
        provider: Annotated[str, Path()],
    ) -> AiProviderSettingDeleteResponse:
        """Remove a cloud provider enabled override"""


    @contract.route('POST', '/ai/runs', core=False, errors=[RepositoryLocked], sse_events={'run_started': AiRunEventData, 'progress': AiRunEventData, 'router': AiRunEventData, 'router_result': AiRunEventData, 'chunk': AiRunEventData, 'fallback': AiRunEventData, 'done': AiRunEventData, 'failed': AiRunEventData}, responses={503: {"model": ErrorResponse, "description": 'The chosen local runner or cloud provider is not available, or stream limit reached'}})
    def post_ai_runs(
        request: Annotated[AiRunCreateRequest, Body()],
    ) -> Stream[AiRunEventData]:
        """Create and execute an AI run with routing and streaming

        Creates one run and streams run_started (with run_id), provider-dependent progress/router/fallback/chunk events, then done or failed. Every frame has an opaque replay ID. Reconnect via GET /ai/runs/{run_id}/events rather than repeating this POST. Disconnecting does not cancel execution; terminal events follow persisted status.

        A Git lock before streaming returns HTTP 409 with code repository_locked. While retrying an
        answer save, a progress event can report error_code repository_locked. Keep reading for done
        or failed. On failed with that code, restore the prompt only if question_saved is explicitly
        false. The provider may already have received it. Never resubmit a failed run automatically."""


    @contract.route('GET', '/ai/runs/{run_id}/events', core=False, sse_events={'run_started': AiRunEventData, 'progress': AiRunEventData, 'router': AiRunEventData, 'router_result': AiRunEventData, 'chunk': AiRunEventData, 'fallback': AiRunEventData, 'done': AiRunEventData, 'failed': AiRunEventData, 'resync_required': AiStreamResyncData}, responses={204: {"description": 'The run has finished and Last-Event-ID is past its last event: stop reconnecting'}, 404: {"model": ErrorResponse, "description": 'Not found'}, 503: {"model": ErrorResponse, "description": 'Observer unavailable or stream limit reached'}})
    def get_ai_runs_run_id_events(
        run_id: Annotated[str, Path()],
        last_event_id: Annotated[str | None, Header(alias='Last-Event-ID', description='Opaque SSE event ID; unavailable history emits resync_required and closes.')] = None,
    ) -> Stream[AiRunEventData]:
        """Stream run events (SSE)

        Replays bounded retained run events with absolute event IDs; done or failed closes the stream. Missing in-memory history can recover persisted terminal status. An expired or foreign cursor emits resync_required; fetch the run before reconnecting. A reconnect after the stream's last event is answered with 204, the event-stream standard's signal to stop reconnecting."""


    @contract.route('GET', '/ai/runner/pull/{job_id}/events', core=False, sse_events={'progress': RunnerPullJob, 'completed': RunnerPullJob, 'failed': RunnerPullJob}, responses={204: {"description": 'The pull has finished: stop reconnecting'}, 404: {"model": ErrorResponse, "description": 'Runner not configured, or pull job not found'}, 503: {"model": ErrorResponse, "description": 'Observer unavailable or stream limit reached'}})
    def get_ai_runner_pull_job_id_events(
        job_id: Annotated[str, Path()],
        runner_id: Annotated[str | None, Query()] = None,
        last_event_id: Annotated[str | None, Header(alias='Last-Event-ID', description='Opaque SSE event ID, sent by a reconnecting client.')] = None,
    ) -> Stream[RunnerPullJob]:
        """Stream pull job progress (SSE)

        Streams the job's progress snapshot whenever it changes; completed or failed closes the stream. A reconnect receives the current snapshot, and once the pull has finished it is answered with 204, the event-stream standard's signal to stop reconnecting. Disconnecting does not cancel the pull."""
