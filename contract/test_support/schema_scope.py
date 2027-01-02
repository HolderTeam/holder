"""HTTP schema suite scope and documented exceptions."""

SCHEMA_EXCLUSIONS = {
    "stream_changes": "A successful change feed stays open. The native replay test exercises the stream over HTTP.",
    "start_github_sign_in": "It asks the real GitHub for a sign-in code. The native test answers in its place.",
    "install_script_python": "It downloads a whole Python. The native test answers in its place.",
}

SERVICE_UNAVAILABLE_OPERATIONS = {
    "list_provider_plan_models",
    "post_ai_runner_pull",
    "post_ai_runs",
    "get_ai_runs_run_id_events",
    "get_ai_runner_pull_job_id_events",
    "start_translation_preview",
    "install_translation_pack",
    "install_ocr_pack",
}


def schema_routes(bindings):
    return [binding for binding in bindings if binding["operation"] not in SCHEMA_EXCLUSIONS]


def positive_acceptance_limits(operation, path, query, params, body):
    """Reasons a schema-valid request may still fail against a disposable daemon."""
    if path.startswith("/ai/"):
        yield "Requires configured providers/runners or seeded project, thread, message or run state."
    if "/github" in path:
        yield "Requires a GitHub sign-in, and a project whose remote is on GitHub."
    if "cursor" in query:
        yield "A cursor must have been issued by the daemon for the query."
    if "tag" in query or "tag" in params:
        yield "Tags must follow the contract's textual tag grammar."
    if "include_content" in query and "limit" in query:
        yield "Listings with content are limited to 1000 cards."
    if {"first_day", "last_day"} & query or "dates" in body:
        yield "Calendar day/instant formats and the milestone date-or-instant rule apply."
    if operation == "list_identity_milestones" and "counterpart_id" in query:
        yield "A counterpart requires a specific milestone role."
    if operation == "use_project_as_home":
        yield "The project must be a Home."
    if operation == "propose_identity_match" and "other_id" in body:
        yield "The two Identity IDs must be different."
    if operation == "apply_git_author_review":
        yield "Each action needs its own fields: a link takes one person or one new name, and no earlier claim."
    if operation == "get_identity_briefing":
        yield "RFC 3339 bounds must be ordered by both instant and day, and the viewer must be another person."
    if {"oid", "to_oid", "from_oid"} & query:
        yield "Revisions must resolve in the project's Git history."
    if "resource_id" in params or {"resource_id", "metadata"} & body:
        yield "Resource IDs and metadata names must follow the declared domain rules."
    if operation == "create_translation" and "source" in body:
        yield "The source must use a valid resource ID and full lowercase Git commit ID, and pages must match the pinned extraction."
    if operation == "start_translation_preview" and "extraction_id" in body:
        yield "The project must have a saved extraction with translatable text and both languages must contain text."
    if operation in {"install_translation_pack", "install_ocr_pack"}:
        yield "The ID must be in the daemon's configured model catalog."
    if operation in {"set_primary_translation_language", "set_project_translation_language"} and "language" in body:
        yield "The language must be among the supported targets returned by the daemon."
    if "recovery_token" in body:
        yield "A recovery token must have a valid format and recovery prerequisites."
    if operation == "read_holder_message":
        yield "The message must be a Holder Message of a known version and type, with a valid payload."
    if operation == "write_device_request_message":
        yield "The public key must be a complete OpenSSH key and the repository owner/repo."
    if path.startswith("/search/") and "q" in query:
        yield "The query must be valid SQLite FTS5 syntax."
    if operation == "type_home_invitation_number" and "number" in body:
        yield "The number must be six digits."
    if operation == "start_asset_import":
        yield "The source must be an existing readable regular file on the daemon's host."
    if operation in {"compare_conflict_copy", "resolve_conflict_copy", "trash_conflict_copy",
                     "separate_conflict_copy"}:
        yield "Requires a live original and copy with a recorded conflict association."
    if operation in {"authorize_google_drive_location", "finish_google_drive_location"}:
        yield "Requires Google Drive provider configuration and daemon-issued OAuth state."
