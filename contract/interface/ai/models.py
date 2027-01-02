"""AI route request and response records migrated from the daemon RIG declarations."""

from typing import Annotated, Literal

from authoring import MISSING, Field, Float64, Int64, JsonValue, OpenRecord, Record


class RunnerPullProgress(OpenRecord):
    """RunnerPullProgress."""

    completed: Int64
    """The completed."""
    total: Int64
    """The total."""
    percent: Float64
    """The percent."""
    stage: str
    """The stage."""


class RunnerPullStartResponseData(OpenRecord):
    """RunnerPullStart responseData."""

    job_id: str
    """The job id."""
    runner_id: str | None | MISSING = MISSING
    """The runner id."""
    model_ref: str | None | MISSING = MISSING
    """The model ref."""
    model: str
    """The model."""
    status: str
    """The status."""


class PostAiRunnerPullRequest(OpenRecord):
    """PostAI RunnerPullRequest."""

    model: str
    """The model."""
    runner_id: str | None | MISSING = MISSING
    """The runner id."""


class AiProviderCredential(OpenRecord):
    """AI ProviderCredential."""

    provider: str
    """The provider."""
    configured: bool
    """The configured."""
    api_key_preview: str
    """The api key preview."""
    created_at: Int64
    """The created at."""
    updated_at: Int64
    """The updated at."""


class AiProviderCredentialUpsertRequest(OpenRecord):
    """AI ProviderCredentialUpsertRequest."""

    provider: str
    """The provider."""
    api_key: str
    """The api key."""
    updated_at: Int64 | None | MISSING = MISSING
    """The updated at."""


class AiProviderCredentialDeleteResponseData(OpenRecord):
    """AI ProviderCredentialDelete responseData."""

    provider: str
    """The provider."""


class CardLinkDeleteRequest(OpenRecord):
    """CardLinkDeleteRequest."""

    to_card_id: str | None | MISSING = MISSING
    """The to card id."""
    target_project_id: str | None | MISSING = MISSING
    """Selects the target project. Requires to_card_id, to_type and kind; use it to distinguish equal card IDs in different projects."""
    to_type: str | None | MISSING = MISSING
    """The to type."""
    kind: str | None | MISSING = MISSING
    """The kind."""


class AiLocalModelConfigData(OpenRecord):
    """AI LocalModelConfigData."""

    fast_model: str | None
    """The fast model."""
    strong_model: str | None
    """The strong model."""
    deep_model: str | None
    """The deep model."""
    updated_at: Int64 | None
    """The updated at."""


class LocalModel(OpenRecord):
    """LocalModel."""

    name: str
    """The name."""
    runner_id: str | None | MISSING = MISSING
    """The runner that has this model."""
    model_ref: str | None | MISSING = MISSING
    """The runner-qualified model reference to request it by."""
    digest: str | None | MISSING = MISSING
    """The digest."""
    size: Int64 | None | MISSING = MISSING
    """The size."""
    modified_at: str | None | MISSING = MISSING
    """The modified at."""


class AiRunEventData(OpenRecord):
    """Named run events share run_id. Fields vary by event and provider.."""

    run_id: str
    """The run id."""
    status: str | None | MISSING = MISSING
    """The status."""
    created_at: Int64 | None | MISSING = MISSING
    """The created at."""
    delta: str | None | MISSING = MISSING
    """The delta."""
    message: str | None | MISSING = MISSING
    """The message."""
    error: str | None | MISSING = MISSING
    """The error."""
    error_code: str | None | MISSING = MISSING
    """A machine-readable code, such as repository_locked while waiting to save or on failure."""
    question_saved: bool | None | MISSING = MISSING
    """On repository_locked, whether the question is in the conversation. Missing means unknown."""
    runner_id: str | None | MISSING = MISSING
    """The runner id."""
    model_ref: str | None | MISSING = MISSING
    """The model ref."""
    model: str | None | MISSING = MISSING
    """The model."""
    provider: str | None | MISSING = MISSING
    """The provider."""
    context_compacted: bool | None | MISSING = MISSING
    """On a cloud progress event: whether the thread was summarized to fit the model's context."""
    cooldown_until: Int64 | None | MISSING = MISSING
    """On a cloud fallback: when the failed model may be tried again, in epoch seconds."""
    router_model: str | None | MISSING = MISSING
    """On router_result: the model that ranked the candidates."""
    ranked: list[str] | None | MISSING = MISSING
    """On router_result: the candidate models, best first."""
    partial: bool | None | MISSING = MISSING
    """On a local fallback: whether the failed model had already streamed some output."""
    cut_short: str | None | MISSING = MISSING
    """On done, when the reply is not a whole answer: length, filtered or other if the service stopped before the reply was finished. declined if the reply is the model's complete explanation for not answering."""


class AiRunCreateRequest(OpenRecord):
    """AI RunCreateRequest."""

    prompt: str
    """The prompt."""
    mode: str | None | MISSING = MISSING
    """auto or model"""
    model: str | None | MISSING = MISSING
    """Optional explicit model id; interpreted for local or cloud selected provider."""
    provider: str | None | MISSING = MISSING
    """The cloud provider to use. Without it only a local runner is used: the daemon never chooses a cloud provider itself."""
    cloud_auth: Literal["api_key", "plan"] | None | MISSING = MISSING
    """Use an API key by default. Plan usage requires explicitly selecting a supported cloud provider."""
    project_id: str | None | MISSING = MISSING
    """With an explicit cloud provider, the assistant may search and read relevant cards in this project and send results to that provider. Blocking cloud AI for the project prevents the entire cloud run."""
    thread_id: str | None | MISSING = MISSING
    """The thread id."""
    context: dict[str, JsonValue] | None | MISSING = MISSING
    """The context."""
    runner_id: str | None | MISSING = MISSING
    """The local runner to use; defaults to the automatic local runner."""
    draft_cards: bool | MISSING = MISSING
    """Explicitly ask for editable card drafts using up to eight recent messages from this thread. A cloud run shares these messages with the chosen provider. This never creates a card."""
    edit_revision: str | MISSING = MISSING
    """Request a proposed replacement body for context.card_id at this revision. Shares the saved title and body (up to 8 KiB of body text) with the selected assistant. Cannot be combined with draft_cards. Never applies an edit."""
    connections_revision: str | MISSING = MISSING
    """Suggest tags and outgoing links for the saved context.card_id at this revision. Shares its title, body and tags and a bounded set of relevant tag names and card titles with the chosen assistant. Read-only and exclusive of draft_cards and edit_revision."""
    plan_revision: str | MISSING = MISSING
    """Request a mixed proposal for the saved context.card_id at this revision. Shares the same limited context as connections_revision unless plan_lookups is enabled. Exclusive of other proposal modes. The run never writes cards or starts an assignment."""
    plan_lookups: bool | MISSING = MISSING
    """With plan_revision, let the selected assistant investigate using the same bounded, read-only project lookups as a question. A cloud provider may receive relevant results. Omit to keep the original plan context."""


class AiPlanChange(Record):
    """One reviewed change. New cards use batch-local letters A through H."""

    kind: Literal["create", "edit", "tag", "link"]
    """Create a draft, replace the source body, add a tag or add a directed link."""
    source: str
    """The word source for the original card, or a letter declared by one selected creation."""
    title: str
    """The new card title for creation, empty otherwise."""
    value: str
    """The proposed body, tag name, or link destination (source, a letter or existing)."""
    target_id: str
    """Full ID for an existing destination outside the plan. Empty otherwise."""
    target_revision: str
    """Reviewed revision of that destination. Empty otherwise."""
    edited_by_user: bool = False
    """The reviewer changed the proposed title or body before saving."""


class AiPlanDecision(Record):
    """The exact ordered selection reviewed in Holder, frozen across retries."""

    project_id: str
    """Project containing every card and the run."""
    thread_id: str
    """Conversation containing the completed plan."""
    action: Literal["apply", "undo"]
    """Apply once or reverse the confirmed changes of the identical selection in reverse order."""
    card_id: str
    """Full ID of the saved source used in this run."""
    source_revision: str
    """Revision shown to the assistant."""
    before: str
    """Original saved body for a selected edit, empty otherwise."""
    changes: list[AiPlanChange]
    """One to sixteen changes. Creations first, then an optional edit, then tags and links."""


class AiConnectionAddition(Record):
    """One addition chosen in the local review. The model cannot approve it."""

    kind: Literal["tag", "link"]
    """An explicit tag or a directed reference to another live card in the same project."""
    value: str
    """The tag without #, or the full stable target card ID. No title resolution."""
    target_revision: str
    """The reviewed revision of the link target. Empty for tags."""


class AiConnectionDecision(Record):
    """Apply or undo a reviewed subset of the suggestions for one saved card."""

    project_id: str
    """The project that owns every card, the conversation and the run."""
    thread_id: str
    """The thread containing the completed reply."""
    action: Literal["apply", "undo"]
    """Apply once or undo only confirmed additions from this batch."""
    card_id: str
    """The stable ID of the source card."""
    source_revision: str
    """The revision used for the suggestion run."""
    base_revision: str
    """The latest explicitly reviewed source revision."""
    additions: list[AiConnectionAddition]
    """One to eight selected additions in review order. Repeat exactly on retry and undo."""


class AiCardEditDecision(Record):
    """A local review of a replacement body for the exact card shown to the assistant."""

    project_id: str
    """The current project, which must own the thread, run and card."""
    thread_id: str
    """The conversation containing the proposal."""
    action: Literal["apply", "undo"]
    """Apply the reviewed text or undo this run's edit if the saved revision is still current."""
    card_id: str
    """Stable ID of the live card. Titles are never resolved."""
    source_revision: str
    """The revision the assistant saw, even after refreshing a stale comparison."""
    base_revision: str
    """The revision used for the most recently reviewed comparison."""
    before: str
    """The complete original body at base_revision. Repeat on retry and undo."""
    after: str
    """The complete reviewed replacement body. Repeat on retry and undo."""
    edited_by_user: bool = False
    """The reviewer changed the suggested replacement before saving."""


class AiCardDraft(Record):
    """The exact title and body reviewed by the person creating a root card."""

    title: str
    """A nonblank single line of up to 512 UTF-8 bytes."""
    content: str
    """The reviewed Markdown body, up to 32 KiB."""
    edited_by_user: bool = False
    """The reviewer changed the proposed title or body before saving."""


class AiCardDecision(Record):
    """A local decision on a completed draft run. Only a person reviewing the drafts can submit it."""

    project_id: str
    """Current project, which must still own the run and thread."""
    thread_id: str
    """The conversation being reviewed."""
    action: Literal["create", "undo"]
    """Create the selected drafts or move unchanged cards from the same creation to Trash."""
    cards: list[AiCardDraft]
    """One to eight selected drafts in review order. Repeat this exact selection for retries and undo."""


class AiTagSelection(Record):
    """Select saved notes and existing project tags for a preview. No model call."""

    project_id: str
    """Project containing the selected notes."""
    card_ids: list[str]
    """One to sixteen different live plain cards, in processing order."""
    tags: list[str]
    """One to eight existing normalized tag names."""
    runner_id: str
    """The built-in local runner or an explicitly selected cloud account type and provider."""
    model: str
    """Exact model, or empty to resolve one during preview."""


class AiTagPermission(Record):
    """One temporary permission. The daemon fixes the selection and all limits before launch."""

    assignment_id: str
    """The local assignment, also used to inspect or undo confirmed saves."""
    project_id: str
    """Fixed project ID."""
    project_name: str
    """Project name at preview."""
    card_ids: list[str]
    """Selected saved notes, in order."""
    tags: list[str]
    """Permitted existing tags. At most one addition per note."""
    runner_id: str
    """Selected provider or local runner."""
    model: str
    """Exact model for this assignment."""
    account: str
    """Local profile or cloud account label. No credentials."""
    expires_at: Int64
    """Deadline in epoch seconds, including any pauses."""
    max_calls: Int64
    """Maximum model invocations."""
    max_changes: Int64
    """Maximum tag additions."""
    calls: Int64
    """Invocations reserved so far, including failures."""
    changed: Int64
    """Confirmed saves."""
    processed: Int64
    """Number of cards with a final outcome."""
    status: str
    """Preview, running, locked, or a terminal outcome. See History for individual cards."""
    confirmation: str
    """Single-use confirmation returned only for preview or a resumable lock."""
    too_long_card_ids: list[str]
    """Selected notes over 4,096 UTF-8 bytes for title and body together, in selection order.
    They are skipped without a model call and excluded from both limits."""


class AiTagPermissions(Record):
    """The current assignment on this device, or an empty list."""

    ok: bool
    """Whether the operation succeeded."""
    data: list[AiTagPermission]
    """At most one assignment. A preview grants no permission."""


class AiLinkSelection(Record):
    """Choose source notes and one fixed destination in this project. No model call."""

    project_id: str
    """Project containing the selected notes."""
    card_ids: list[str]
    """One to sixteen different live plain cards, in processing order."""
    target_id: str
    """Exact ID of a different live plain note in the same project."""
    runner_id: str
    """The built-in local runner or an explicitly selected cloud account type and provider."""
    model: str
    """Exact model, or empty to resolve one during preview."""


class AiLinkPermission(Record):
    """One temporary permission. The daemon fixes the selection and all limits before launch."""

    assignment_id: str
    """The local assignment, also used to inspect or undo confirmed saves."""
    project_id: str
    """Fixed project ID."""
    project_name: str
    """Project name at preview."""
    card_ids: list[str]
    """Selected saved notes, in order."""
    source_titles: list[str]
    """Saved titles for local review, in card_ids order."""
    target_id: str
    """Only permitted destination, fixed before confirmation."""
    target_title: str
    """Saved title of the destination. The model receives this title alone for the destination."""
    runner_id: str
    """Selected provider or local runner."""
    model: str
    """Exact model for this assignment."""
    account: str
    """Local profile or cloud account label. No credentials."""
    expires_at: Int64
    """Deadline in epoch seconds, including any pauses."""
    max_calls: Int64
    """Maximum model invocations."""
    max_changes: Int64
    """Maximum reference links, at most one per source."""
    calls: Int64
    """Invocations reserved so far, including failures."""
    changed: Int64
    """Confirmed saves."""
    processed: Int64
    """Number of cards with a final outcome."""
    status: str
    """Preview, running, locked, or a terminal outcome. See History for individual cards."""
    confirmation: str
    """Single-use confirmation returned only for preview or a resumable lock."""
    too_long_card_ids: list[str]
    """Selected notes over 4,096 UTF-8 bytes for title and body together, in selection order.
    They are skipped without a model call and excluded from both limits."""


class AiLinkPermissions(Record):
    """The current assignment on this device, or an empty list."""

    ok: bool
    """Whether the operation succeeded."""
    data: list[AiLinkPermission]
    """At most one assignment. A preview grants no permission."""


class AiSummarySelection(Record):
    """Choose source notes and one fixed parent in this project. No model call."""

    project_id: str
    """Project containing the selected notes."""
    card_ids: list[str]
    """One to eight different live plain cards, in processing order."""
    parent_id: str
    """Exact ID of a different live plain note in the same project."""
    runner_id: str
    """The built-in local runner or an explicitly selected cloud account type and provider."""
    model: str
    """Exact model, or empty to resolve one during preview."""


class AiSummaryPermission(Record):
    """One temporary permission. The daemon fixes the selection and all limits before launch."""

    assignment_id: str
    """The local assignment, also used to inspect or undo confirmed saves."""
    project_id: str
    """Fixed project ID."""
    project_name: str
    """Project name at preview."""
    card_ids: list[str]
    """Selected saved notes, in order."""
    source_titles: list[str]
    """Saved titles for local review, in card_ids order."""
    parent_id: str
    """Only permitted parent, fixed before confirmation."""
    parent_title: str
    """For local confirmation only. No parent data is sent to the model."""
    runner_id: str
    """Selected provider or local runner."""
    model: str
    """Exact model for this assignment."""
    account: str
    """Local profile or cloud account label. No credentials."""
    expires_at: Int64
    """Deadline in epoch seconds, including any pauses."""
    max_calls: Int64
    """Maximum model invocations."""
    max_changes: Int64
    """Maximum new summary cards, at most one per source."""
    calls: Int64
    """Invocations reserved so far, including failures."""
    changed: Int64
    """Confirmed saves."""
    processed: Int64
    """Number of cards with a final outcome."""
    status: str
    """Preview, running, locked, or a terminal outcome. See History for individual cards."""
    confirmation: str
    """Single-use confirmation returned only for preview or a resumable lock."""
    too_long_card_ids: list[str]
    """Selected notes over 4,096 UTF-8 bytes for title and body together, in selection order.
    They are skipped without a model call and excluded from both limits."""


class AiSummaryPermissions(Record):
    """The current assignment on this device, or an empty list."""

    ok: bool
    """Whether the operation succeeded."""
    data: list[AiSummaryPermission]
    """At most one assignment. A preview grants no permission."""


class AiTagConfirmation(Record):
    """Explicit confirmation after inspecting the preview or a pause."""

    confirmation: str
    """Echo the one-use confirmation. Replays cannot launch or resume again."""


class AiTagStop(Record):
    """End this permission permanently."""

    revoke: bool
    """Record revocation from Preferences or a stop from the Assistant."""


class AiAssignmentChange(Record):
    """One selected change in order, with exact Git saves when confirmed on this device."""

    kind: str
    """create, edit, tag or link."""
    card_id: str
    """The affected card ID, empty if unknown."""
    target_id: str
    """The destination of a link or the parent of a delegated summary, empty otherwise."""
    status: str
    """The apply outcome, including locked, not_attempted or uncertain for unfinished work."""
    commit_oid: str
    """Full Git commit ID. Empty means no confirmed save is available."""
    undo_status: str
    """The undo outcome, empty if undo has not started."""
    undo_oid: str
    """Full Git commit ID of a confirmed reversal, empty otherwise."""
    source_id: str | None | MISSING = MISSING
    """Source note of a delegated summary, even if no card was created."""


class AiAssignment(Record):
    """A locally approved plan, retained independently of the conversation and its retries."""

    assignment_id: str
    """Stable local assignment ID."""
    assistant: str
    """Assistant recorded by the daemon."""
    approved_by: str
    """Local profile that approved the work."""
    approved_at: Int64
    """Approval time in epoch seconds."""
    changes: list[AiAssignmentChange]
    """The selected operations. An empty list means the local receipt is unavailable."""
    delegation_status: str
    """Empty for reviewed changes. Otherwise the current or final state of delegated work."""


class AiAssignmentPage(Record):
    """A page of this device's Assistant assignments, newest first."""

    ok: bool
    """True on success."""
    data: list[AiAssignment]
    """Up to twenty approvals for the requested project."""
    next_cursor: str
    """Pass this value for older entries. Empty at the end."""


class AiAssignmentUndoRequest(Record):
    """Preview or confirm a selection from a local assignment. No card contents are accepted."""

    project_id: str
    """Project containing the assignment."""
    action: Literal["preview", "undo"]
    """Preview without writing, or confirm the preview."""
    saves: list[str]
    """Full original Git commit IDs to consider, at most sixteen. Never expanded automatically."""
    trash: list[str]
    """Creation saves explicitly chosen for Trash at confirmation. Empty during preview."""
    preview: str
    """Empty during preview. Echo the returned preview for the same selection to confirm."""


class AiAssignmentUndoChange(Record):
    """One requested save in the original plan order."""

    commit_oid: str
    """Original Git commit ID."""
    status: str
    """ready, trash, undone, not_selected, dependent, kept, changed, missing, unavailable,
    history_limit, outside_history, uncertain, locked, not_attempted or stale.
    history_limit means the bounded search stopped early. outside_history means the
    recorded save is readable but absent from the card's current history.
    Only ready and explicitly confirmed trash steps can write."""
    title: str
    """Current card title for local review, empty if unavailable."""
    value: str
    """Tag or link target ID for local review, empty otherwise."""
    target_title: str | MISSING = MISSING
    """Current title of the linked card in this project, if available. Only for display."""


class AiAssignmentUndo(Record):
    """Result for the selected saves. Show the original changes and any later work in History."""

    preview: str
    """Identifies the reviewed state and selection. Empty after confirmation."""
    head_oid: str
    """Project revision used for the preview, for comparing later changes."""
    changes: list[AiAssignmentUndoChange]
    """One outcome per selected save in the assignment's order."""


class AiAssignmentUndoResponse(Record):
    """Local preview or recorded undo outcomes."""

    ok: bool
    """Whether the request was processed. Check each individual outcome."""
    data: AiAssignmentUndo
    """Selection and review state."""


class AiCardOutcome(Record):
    """One result in the order of the approved selection."""

    card_id: str
    """The affected card ID, empty if the step was not attempted or creation could not be confirmed."""
    status: str
    """created, updated, stale (review the latest version), undone, changed, missing, uncertain, locked or not_created. Connections and plans may also report added, existing, duplicate, invalid, target_changed or not_attempted. Undo may report kept when later work depends on a created card, or undo_pending for changes it could not reach."""


class AiCardDecisionResponse(Record):
    """The result of applying or undoing a reviewed creation, edit, connection batch or mixed plan."""

    ok: bool
    """Whether the decision was processed. Check each individual outcome."""
    data: list[AiCardOutcome]
    """Outcomes in review order."""


class AiThread(OpenRecord):
    """AI Thread."""

    thread_id: str
    """The thread id."""
    project_id: str
    """The project id."""
    card_id: str | None | MISSING = MISSING
    """The card id."""
    title: str
    """The title."""
    created_at: Int64
    """The created at."""
    updated_at: Int64
    """The updated at."""


class AiLocalModelConfigUpdateRequest(OpenRecord):
    """Replaces the whole configuration: an omitted, null or empty model clears it.."""

    fast_model: str | None | MISSING = MISSING
    """The fast model."""
    strong_model: str | None | MISSING = MISSING
    """The strong model."""
    deep_model: str | None | MISSING = MISSING
    """The deep model."""
    updated_at: Int64 | None | MISSING = MISSING
    """Optional; server uses current time if omitted or null."""


class AiMessage(OpenRecord):
    """AI Message."""

    message_id: str
    """The message id."""
    thread_id: str
    """The thread id."""
    role: str
    """The role."""
    source: str
    """The source."""
    provider: str | None
    """The provider."""
    model: str | None
    """The model."""
    content: str
    """The content."""
    created_at: Int64
    """The created at."""
    deleted_at: Int64 | None
    """The deleted at."""
    prompt_hash: str | None
    """The prompt hash."""
    meta_json: str | None
    """A JSON object of further details. cut_short is there when a reply is not a whole answer: length, filtered or other if the service stopped before the reply was finished. declined if the reply is the model's complete explanation for not answering. failed is there when a prompt got no reply, and says why."""


class AiMessageCreateResponseData(OpenRecord):
    """AI MessageCreate responseData."""

    message_id: str
    """The message id."""


class AiMessageCreateRequest(OpenRecord):
    """AI MessageCreateRequest."""

    message_id: str | None | MISSING = MISSING
    """Optional; server generates if omitted."""
    thread_id: str
    """The thread id."""
    role: str
    """The role."""
    source: str
    """The source."""
    provider: str | None | MISSING = MISSING
    """The provider."""
    model: str | None | MISSING = MISSING
    """The model."""
    content: str
    """The content."""
    created_at: Int64 | None | MISSING = MISSING
    """Optional; server uses current time if omitted or 0."""
    prompt_hash: str | None | MISSING = MISSING
    """The prompt hash."""
    meta_json: str | None | MISSING = MISSING
    """The meta json."""


class AiMessageUpdateResponseData(OpenRecord):
    """AI MessageUpdate responseData."""

    message_id: str
    """The message id."""


class AiMessageUpdateRequest(OpenRecord):
    """AI MessageUpdateRequest."""

    role: str | None | MISSING = MISSING
    """Omit or send null to leave it unchanged."""
    source: str | None | MISSING = MISSING
    """Omit or send null to leave it unchanged."""
    provider: str | None | MISSING = MISSING
    """Omit to leave it unchanged; null clears it."""
    model: str | None | MISSING = MISSING
    """Omit to leave it unchanged; null clears it."""
    content: str | None | MISSING = MISSING
    """Omit or send null to leave it unchanged."""
    created_at: Int64 | None | MISSING = MISSING
    """Omit to leave it unchanged."""
    prompt_hash: str | None | MISSING = MISSING
    """Omit to leave it unchanged; null clears it."""
    meta_json: str | None | MISSING = MISSING
    """Omit to leave it unchanged; null clears it."""


class AiMessageCaptureResponseData(OpenRecord):
    """AI MessageCapture responseData."""

    thread_id: str
    """The thread id."""
    user_message_id: str
    """The user message id."""
    assistant_message_id: str
    """The assistant message id."""


class AiMessageCaptureRequest(OpenRecord):
    """AI MessageCaptureRequest."""

    project_id: str
    """The project id."""
    thread_id: str | None | MISSING = MISSING
    """An existing thread in the project; when omitted or null a new thread is created, titled from the prompt."""
    prompt: str
    """The prompt."""
    response: str
    """The response."""
    source: str | None | MISSING = MISSING
    """Optional; defaults to manual_paste."""
    provider: str | None | MISSING = MISSING
    """The provider."""
    model: str | None | MISSING = MISSING
    """The model."""
    url: str | None | MISSING = MISSING
    """The url."""
    context: dict[str, JsonValue] | None | MISSING = MISSING
    """The context."""
    created_at: Int64 | None | MISSING = MISSING
    """Optional; server uses current time if omitted or null."""


class AiNudge(OpenRecord):
    """AI Nudge."""

    nudge_id: str
    """The nudge id."""
    kind: str
    """The kind."""
    project_id: str
    """The project id."""
    card_id: str | None
    """The card id."""
    title: str
    """The title."""
    body: str
    """The body."""
    meta_json: dict[str, JsonValue]
    """The evidence and details the nudge was built from."""
    basis_fingerprint: str | None
    """The basis fingerprint."""
    basis_commit: str | None
    """The basis commit."""
    created_at: Int64
    """The created at."""
    suggestions: list[str] | None | MISSING = MISSING
    """Suggested titles, for a card.title_suggestion nudge."""


class AiNudgeDismissData(OpenRecord):
    """AI NudgeDismissData."""

    nudge_id: str
    """The nudge id."""
    dismissed: bool
    """The dismissed."""


class AiNudgeCandidate(OpenRecord):
    """AI NudgeCandidate."""

    kind: Annotated[str, Field(min_length=1)]
    """The candidate's kind, such as card.title_only; an unknown kind is not accepted."""
    project_id: Annotated[str, Field(min_length=1)]
    """The project id."""
    card_id: str | None | MISSING = MISSING
    """The card id."""
    created_at: Int64
    """The created at."""
    basis_fingerprint: str | None | MISSING = MISSING
    """The basis fingerprint."""
    basis_commit: str | None | MISSING = MISSING
    """The basis commit."""
    facts: dict[str, JsonValue]
    """The evidence for the candidate, which depends on its kind."""


class AiProviderCatalogModelLimits(OpenRecord):
    """AI ProviderCatalogModelLimits."""

    rpm: Int64
    """Requests per minute; 0 when unlimited or unknown."""
    tpm: Int64
    """Tokens per minute; 0 when unlimited or unknown."""
    rpd: Int64
    """Requests per day; 0 when unlimited or unknown."""


class AiProviderCatalogApi(OpenRecord):
    """AI ProviderCatalogApi."""

    base_url: str | None | MISSING = MISSING
    """The base url."""
    kind: str | None | MISSING = MISSING
    """The kind."""


class AiProviderCatalogAuth(OpenRecord):
    """AI ProviderCatalogAuth."""

    type: str | None | MISSING = MISSING
    """The type."""
    key_param: str | None | MISSING = MISSING
    """The key param."""
    header_name: str | None | MISSING = MISSING
    """The header name."""
    bearer_prefix: str | None | MISSING = MISSING
    """The bearer prefix."""


class AiRunnerCreateRequest(OpenRecord):
    """AI RunnerCreateRequest."""

    name: str
    """The name."""
    kind: Literal['ollama']
    """The kind."""
    base_url: str
    """http://host:port"""
    enabled: bool | None | MISSING = MISSING
    """Optional; defaults to true."""


class AiRunnerUpdateRequest(OpenRecord):
    """AI RunnerUpdateRequest."""

    name: str | None | MISSING = MISSING
    """The name."""
    base_url: str | None | MISSING = MISSING
    """http://host:port, or null to clear it."""
    enabled: bool | None | MISSING = MISSING
    """The enabled."""


class AiRunnerDeleteResponseData(OpenRecord):
    """AI RunnerDelete responseData."""

    runner_id: str
    """The runner id."""


class AiRunItem(OpenRecord):
    """AI RunItem."""

    run_id: str
    """The run id."""
    project_id: str | None | MISSING = MISSING
    """The project id."""
    thread_id: str | None | MISSING = MISSING
    """The thread id."""
    message_id: str | None | MISSING = MISSING
    """The message id."""
    mode: str
    """The mode."""
    prompt: str
    """The prompt."""
    context_json: str | None | MISSING = MISSING
    """The context json."""
    router_model: str | None | MISSING = MISSING
    """The router model."""
    router_runner_id: str | None | MISSING = MISSING
    """The runner named by router_model's reference, or null."""
    ranked_json: str | None | MISSING = MISSING
    """The ranked json."""
    policy_trace_json: str | None | MISSING = MISSING
    """The policy trace json."""
    policy_trace: dict[str, JsonValue] | None | MISSING = MISSING
    """The policy trace."""
    chosen_model: str | None | MISSING = MISSING
    """The chosen model."""
    chosen_runner_id: str | None | MISSING = MISSING
    """The runner named by chosen_model's reference, or null."""
    status: str
    """The status."""
    error: str | None | MISSING = MISSING
    """The error."""
    created_at: Int64
    """The created at."""
    updated_at: Int64
    """The updated at."""


class CasteInfo(OpenRecord):
    """CasteInfo."""

    name: Literal['mini', 'user', 'developer', 'workstation', 'rig']
    """The name."""
    reason: str | None
    """The reason."""


class CasteRecommendedModel(OpenRecord):
    """CasteRecommendedModel."""

    tag: str
    """The tag."""
    provider: str | None
    """The provider."""
    engine: str | None
    """The engine."""
    category: str | None
    """The category."""
    required_caste: Literal['mini', 'user', 'developer', 'workstation', 'rig']
    """The required caste."""
    installed: bool
    """The installed."""


class AiThreadCreateResponseData(OpenRecord):
    """AI ThreadCreate responseData."""

    thread_id: str
    """The thread id."""


class AiThreadCreateRequest(OpenRecord):
    """AI ThreadCreateRequest."""

    thread_id: str | None | MISSING = MISSING
    """Optional; server generates if omitted."""
    project_id: str
    """The project id."""
    title: str
    """The title."""
    card_id: str | None | MISSING = MISSING
    """The card id."""
    created_at: Int64 | None | MISSING = MISSING
    """Optional; server uses current time if omitted or 0."""
    updated_at: Int64 | None | MISSING = MISSING
    """Optional; server uses created_at if omitted or 0."""


class AiThreadPatchResponseData(OpenRecord):
    """AI ThreadPatch responseData."""

    thread_id: str
    """The thread id."""


class AiThreadUpdateRequest(OpenRecord):
    """AI ThreadUpdateRequest."""

    title: str | None | MISSING = MISSING
    """Omit or send null to leave it unchanged."""
    card_id: str | None | MISSING = MISSING
    """Omit to leave it unchanged; null detaches the thread from its card."""
    updated_at: Int64
    """The updated at."""


class AiProviderSetting(OpenRecord):
    """AI ProviderSetting."""

    provider: str
    """The provider."""
    enabled: bool
    """The enabled."""
    updated_at: Int64
    """The updated at."""


class AiProviderSettingUpdateRequest(OpenRecord):
    """AI ProviderSettingUpdateRequest."""

    provider: str
    """The provider whose API key this is for, or `chadjeopardy-plan` for a connected ChatGPT plan."""
    enabled: bool
    """The enabled."""
    updated_at: Int64 | None | MISSING = MISSING
    """The updated at."""


class AiProviderSettingDeleteData(OpenRecord):
    """AI ProviderSettingDeleteData."""

    provider: str
    """The provider."""


class AiStreamResyncData(OpenRecord):
    """AI StreamResyncData."""

    reason: Literal['history_unavailable']
    """The stream's retained history no longer covers Last-Event-ID, for example after a daemon restart: fetch the run, then reconnect without Last-Event-ID."""


class CardLink(OpenRecord):
    """CardLink."""

    from_card_id: str
    """The from card id."""
    to_card_id: str
    """The to card id."""
    target_project_id: str | None | MISSING = MISSING
    """Present for a card target in another project; omitted for a local target. The link grants no access to the target."""
    source_project_id: str | None | MISSING = MISSING
    """Present on a cross-project backlink; identifies the available project that owns the link."""
    to_type: str
    """Target type (card, ai_message, ai_thread, resource)."""
    kind: str
    """The kind."""
    label: str | None | MISSING = MISSING
    """The label."""
    created_at: Int64
    """The created at."""


class CardLinkCreateRequest(OpenRecord):
    """CardLinkCreateRequest."""

    to_card_id: str
    """The to card id."""
    target_project_id: str | None | MISSING = MISSING
    """Optional for card targets. A named external target project need not be loaded locally."""
    to_type: str | None | MISSING = MISSING
    """Optional; defaults to "card"."""
    kind: str | None | MISSING = MISSING
    """Optional; defaults to "ref"."""
    label: str | None | MISSING = MISSING
    """The label."""
    created_at: Int64 | None | MISSING = MISSING
    """Optional; server uses current time if omitted or 0."""


class RunnerPullJob(OpenRecord):
    """RunnerPullJob."""

    job_id: str
    """The job id."""
    runner_id: str | None | MISSING = MISSING
    """The runner id."""
    model_ref: str | None | MISSING = MISSING
    """The model ref."""
    model: str
    """The model."""
    status: str
    """The status."""
    active: bool
    """Whether the pull is still queued, downloading or verifying."""
    updated_at: Int64
    """The updated at."""
    error: str | None | MISSING = MISSING
    """The error."""
    progress: RunnerPullProgress
    """The progress."""


class RunnerPullStartResponse(OpenRecord):
    """RunnerPullStart response."""

    ok: bool
    """The ok."""
    data: RunnerPullStartResponseData
    """The data."""


class AiProviderCredentialsListData(OpenRecord):
    """AI ProviderCredentialsListData."""

    providers: list[AiProviderCredential]
    """The providers."""


class AiProviderCredentialUpsertResponse(OpenRecord):
    """AI ProviderCredentialUpsert response."""

    ok: bool
    """The ok."""
    data: AiProviderCredential
    """The data."""


class AiProviderCredentialDeleteResponse(OpenRecord):
    """AI ProviderCredentialDelete response."""

    ok: bool
    """The ok."""
    data: AiProviderCredentialDeleteResponseData
    """The data."""


class AiProviderSignIn(OpenRecord):
    """Progress of a provider sign-in without exposing OAuth credentials."""

    id: str
    """The opaque sign-in attempt identifier."""
    status: str
    """One of pending, connected, cancelled, expired, or failed."""
    authorization_url: str | None
    """The URL to open in the system browser while sign-in is pending."""
    message: str | None
    """An optional message describing the sign-in outcome."""


class AiProviderSignInResponse(OpenRecord):
    """Provider sign-in progress."""

    ok: bool
    """Whether the request succeeded."""
    data: AiProviderSignIn
    """The current state of the attempt."""


class AiProviderAccount(OpenRecord):
    """A provider account registered on this device."""

    id: str
    """The opaque account identifier within this provider."""
    email: str
    """The verified email address if provided."""
    active: bool
    """Whether the daemon selected this account for inference."""
    allows_plan_use: bool
    """Whether this account granted permission to use its plan."""
    needs_sign_in: bool
    """Whether a rejected or revoked credential requires the account to sign in again."""


class AiProviderAccountsResponse(OpenRecord):
    """Provider accounts registered on this device."""

    ok: bool
    """Whether the request succeeded."""
    data: list[AiProviderAccount]
    """The connected accounts."""


class AiProviderDisconnect(OpenRecord):
    """The local disconnect outcome."""

    accounts: list[AiProviderAccount]
    """The remaining connected accounts."""
    revocation_confirmed: bool
    """Whether remote revocation was confirmed or no renewable credential remained."""


class AiProviderDisconnectResponse(OpenRecord):
    """The result of disconnecting a provider account."""

    ok: bool
    """Whether the local account was disconnected."""
    data: AiProviderDisconnect
    """The disconnect result."""


class AiProviderPlanModel(OpenRecord):
    """A model available through the selected provider account's plan."""

    id: str
    """The model ID to use when starting a run."""
    display_name: str
    """The model name returned by the provider."""


class AiProviderPlanModelsResponse(OpenRecord):
    """The active account's visible model catalog, in provider order."""

    ok: bool
    """Whether the request succeeded."""
    data: list[AiProviderPlanModel]
    """The available models."""


class AiLocalModelConfigResponse(OpenRecord):
    """AI LocalModelConfig response."""

    ok: bool
    """The ok."""
    data: AiLocalModelConfigData
    """The data."""


class AiMessageListResponse(OpenRecord):
    """AI MessageList response."""

    ok: bool
    """The ok."""
    data: list[AiMessage]
    """The data."""


class AiMessageGetResponse(OpenRecord):
    """AI MessageGet response."""

    ok: bool
    """The ok."""
    data: AiMessage
    """The data."""


class AiMessageCreateResponse(OpenRecord):
    """AI MessageCreate response."""

    ok: bool
    """The ok."""
    data: AiMessageCreateResponseData
    """The data."""


class AiMessageUpdateResponse(OpenRecord):
    """AI MessageUpdate response."""

    ok: bool
    """The ok."""
    data: AiMessageUpdateResponseData
    """The data."""


class AiMessageCaptureResponse(OpenRecord):
    """AI MessageCapture response."""

    ok: bool
    """The ok."""
    data: AiMessageCaptureResponseData
    """The data."""


class AiNudgeListData(OpenRecord):
    """AI NudgeListData."""

    nudges: list[AiNudge]
    """The nudges."""


class AiNudgeDismissResponse(OpenRecord):
    """AI NudgeDismiss response."""

    ok: bool
    """The ok."""
    data: AiNudgeDismissData
    """The data."""


class AiNudgeEvaluateData(OpenRecord):
    """AI NudgeEvaluateData."""

    kind: str
    """The kind."""
    accepted: bool
    """The accepted."""
    should_nudge: bool
    """The should nudge."""
    reason: str
    """The reason."""
    nudge: AiNudge | None
    """The recorded nudge, or null when there is nothing to show."""


class AiProviderCatalogModel(OpenRecord):
    """AI ProviderCatalogModel."""

    id: str
    """The id."""
    endpoint: str
    """The endpoint."""
    role: str | None
    """The role."""
    cost_tier: str | None
    """The cost tier."""
    default_for_low_budget: bool
    """The default for low budget."""
    limits: AiProviderCatalogModelLimits
    """The limits."""


class AiRunnerDeleteResponse(OpenRecord):
    """AI RunnerDelete response."""

    ok: bool
    """The ok."""
    data: AiRunnerDeleteResponseData
    """The data."""


class AiRunListResponse(OpenRecord):
    """AI RunList response."""

    ok: bool
    """The ok."""
    data: list[AiRunItem]
    """The data."""


class AiRunGetResponse(OpenRecord):
    """AI RunGet response."""

    ok: bool
    """The ok."""
    data: AiRunItem
    """The data."""


class AiThreadListResponse(OpenRecord):
    """AI ThreadList response."""

    ok: bool
    """The ok."""
    data: list[AiThread]
    """The data."""


class AiThreadGetResponse(OpenRecord):
    """AI ThreadGet response."""

    ok: bool
    """The ok."""
    data: AiThread
    """The data."""


class AiThreadCreateResponse(OpenRecord):
    """AI ThreadCreate response."""

    ok: bool
    """The ok."""
    data: AiThreadCreateResponseData
    """The data."""


class AiThreadPatchResponse(OpenRecord):
    """AI ThreadPatch response."""

    ok: bool
    """The ok."""
    data: AiThreadPatchResponseData
    """The data."""


class AiProjectAccessUpdate(Record):
    """Allow or prohibit cloud AI on this device, for every project or only for one."""

    project_id: str | None
    """The project to change, or null for every project that has no choice of its own."""
    cloud_allowed: bool | None
    """False blocks all cloud assistant runs. Local access is unchanged. Null removes a project's own choice, so that it
    follows the device again, and is refused without a project."""


class AiProjectCloudAccess(Record):
    """A project's own choice about cloud AI on this device."""

    project_id: str
    """The project."""
    cloud_allowed: bool
    """Whether it allows explicit cloud runs, whatever the device's choice is."""


class AiCloudAccess(Record):
    """Where cloud AI may be used on this device."""

    cloud_allowed: bool
    """Whether projects without a choice of their own, and runs outside any project, allow explicit cloud runs."""
    projects: list[AiProjectCloudAccess]
    """The projects with a choice of their own."""


class AiProjectAccessResponse(Record):
    """Cloud AI restrictions on this device."""

    ok: bool
    """Whether the request succeeded."""
    data: AiCloudAccess
    """Where cloud AI may be used."""


class AiProviderSettingResponse(OpenRecord):
    """AI ProviderSetting response."""

    ok: bool
    """The ok."""
    data: AiProviderSetting
    """The data."""


class AiProviderSettingsData(OpenRecord):
    """AI ProviderSettingsData."""

    providers: list[AiProviderSetting]
    """The providers."""


class AiProviderSettingDeleteResponse(OpenRecord):
    """AI ProviderSettingDelete response."""

    ok: bool
    """The ok."""
    data: AiProviderSettingDeleteData
    """The data."""


class CardLinkListResponse(OpenRecord):
    """CardLinkList response."""

    ok: bool
    """The ok."""
    data: list[CardLink]
    """The data."""


class CardLinkCreateResponse(OpenRecord):
    """CardLinkCreate response."""

    ok: bool
    """The ok."""
    data: CardLink
    """The data."""


class RunnerPullStatusResponse(OpenRecord):
    """RunnerPullStatus response."""

    ok: bool
    """The ok."""
    data: RunnerPullJob
    """The data."""


class AiProviderCredentialsListResponse(OpenRecord):
    """AI ProviderCredentialsList response."""

    ok: bool
    """The ok."""
    data: AiProviderCredentialsListData
    """The data."""


class AiRunnerRuntime(OpenRecord):
    """AI RunnerRuntime."""

    configured: bool
    """The configured."""
    available: bool
    """The available."""
    spawn_attempted: bool
    """The spawn attempted."""
    last_checked: Int64
    """The last checked."""
    version: str | None
    """The version."""
    error: str | None
    """The error."""
    models: list[LocalModel]
    """The models."""
    pulls: list[RunnerPullJob]
    """The pulls."""


class AiNudgeListResponse(OpenRecord):
    """AI NudgeList response."""

    ok: bool
    """The ok."""
    data: AiNudgeListData
    """The data."""


class AiNudgeEvaluateResponse(OpenRecord):
    """AI NudgeEvaluate response."""

    ok: bool
    """The ok."""
    data: AiNudgeEvaluateData
    """The data."""


class AiProviderCatalogProvider(OpenRecord):
    """AI ProviderCatalogProvider."""

    id: str
    """The id."""
    display_name: str
    """The display name."""
    enabled: bool
    """This device's setting, or the catalog default without one."""
    configured: bool
    """Whether this device has an API key for the provider."""
    cost_tier: str | None
    """The cost tier."""
    setup_url: str | None
    """The setup url."""
    docs_url: str | None
    """The docs url."""
    api_key_label: str | None
    """The api key label."""
    api_key_hint: str | None
    """The api key hint."""
    api: AiProviderCatalogApi
    """The api."""
    auth: AiProviderCatalogAuth
    """The auth."""
    models: list[AiProviderCatalogModel]
    """The models."""


class AiProviderSettingsResponse(OpenRecord):
    """AI ProviderSettings response."""

    ok: bool
    """The ok."""
    data: AiProviderSettingsData
    """The data."""


class AiRunner(OpenRecord):
    """AI Runner."""

    runner_id: str
    """The runner id."""
    name: str
    """The name."""
    kind: str
    """The kind."""
    base_url: str | None
    """The base url."""
    source: str
    """The source."""
    enabled: bool
    """The enabled."""
    created_at: Int64
    """The created at."""
    updated_at: Int64
    """The updated at."""
    runtime: AiRunnerRuntime
    """The runtime."""


class AiProviderCatalogResponseData(OpenRecord):
    """AI ProviderCatalog responseData."""

    default_provider: str | None
    """The default provider."""
    providers: list[AiProviderCatalogProvider]
    """The providers."""


class AiRunnerListResponseData(OpenRecord):
    """AI RunnerList responseData."""

    runners: list[AiRunner]
    """The runners."""


class AiRunnerResponse(OpenRecord):
    """AI Runner response."""

    ok: bool
    """The ok."""
    data: AiRunner
    """The data."""


class AiProviderCatalogResponse(OpenRecord):
    """AI ProviderCatalog response."""

    ok: bool
    """The ok."""
    data: AiProviderCatalogResponseData
    """The data."""


class RunnerCapabilitiesData(OpenRecord):
    """RunnerCapabilitiesData."""

    local_model_config: AiLocalModelConfigData
    """The local model config."""
    caste: CasteInfo | None | MISSING = MISSING
    """This machine's hardware caste, or null when it cannot be detected."""
    runners: list[AiRunner]
    """The runners."""
    recommended_models: list[CasteRecommendedModel]
    """Catalog models this machine's caste can run, best first."""
    recommended_install: list[CasteRecommendedModel]
    """The recommended models that the selected runner has not installed."""


class AiStatusData(OpenRecord):
    """AI StatusData."""

    checked_at: Int64
    """The checked at."""
    active_runs: Int64
    """Runs still in progress across every project."""
    active_pull_jobs: Int64
    """Active pulls across every runner."""
    runners: list[AiRunner]
    """The runners."""
    cloud: list[AiProviderCredential]
    """The cloud."""
    cloud_configured_providers: Int64
    """The cloud configured providers."""


class AiRunnerListResponse(OpenRecord):
    """AI RunnerList response."""

    ok: bool
    """The ok."""
    data: AiRunnerListResponseData
    """The data."""


class RunnerCapabilitiesResponse(OpenRecord):
    """RunnerCapabilities response."""

    ok: bool
    """The ok."""
    data: RunnerCapabilitiesData
    """The data."""


class AiStatusResponse(OpenRecord):
    """AI Status response."""

    ok: bool
    """The ok."""
    data: AiStatusData
    """The data."""
