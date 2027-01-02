"""Reviewed behavior dispositions. Each operation must appear exactly once."""

from pathlib import Path

TEXTS = Path(__file__).resolve().parents[1] / "data" / "texts"

# State-machine tests assert both result shape and an independent behavioral model.
STATE_MACHINE = [
    "get_card",
    "get_card_metadata",
    "list_cards",
    "create_card",
    "update_card",
    "trash_card",
    "restore_card",
    "move_card",
    "add_card_tag",
    "remove_card_tag",
    "list_project_tags",
    "list_card_links",
    "list_card_backlinks",
    "add_card_link",
    "remove_card_link",
    "list_card_milestones",
    "add_card_milestone",
    "update_card_milestone",
    "remove_card_milestone",
    "list_milestones_by_day",
    "list_milestones_by_instant",
    "get_calendar",
    "list_resources",
    "get_resource",
    "create_resource",
    "update_resource",
    "delete_resource",
    "list_resource_backlinks",
    "list_card_resources",
    "attach_card_resource",
    "detach_card_resource",
    "list_projects",
    "get_project",
    "create_project",
    "update_project",
    "delete_project",
    "get_project_sync_state",
    "pull_project",
    "push_project",
    "sync_project",
    "test_project_remote",
]

STORAGE_NATIVE = [
    "list_storage_locations",
    "get_storage_location",
    "create_storage_location",
    "update_storage_location",
    "delete_storage_location",
]

# Transport, test file, scenario. These links describe native coverage independently
# of the Python conformance run and do not imply that a native test ran in that job.
NATIVE = {
    "list_project_history": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Refresh the author of a saved commit after a preferred name or claim changes on another device",
    ),
    "list_card_history": (
        "C", "core/tests/CApiHistory_test.cpp",
        "Preserve the recorded author and unknown attribution on the entry and exact save",
    ),
    **{
        name: ("C", "core/tests/ProjectList_test.cpp",
               "Remember the owner's chosen person on another device through encrypted Home")
        for name in ("get_my_identity", "set_my_identity")
    },
    **{
        name: ("C", "core/tests/IdentitySync_test.cpp",
               "Keep future credit private to each checkout while sharing evidence of past saves")
        for name in ("get_my_commit_author", "set_my_commit_author")
    },
    **{
        name: ("C", "core/tests/IdentityStore_test.cpp",
               "Keep the selected name and withdrawn claim through encrypted project rebuilds")
        for name in ("create_identity", "get_identity", "list_identities", "set_preferred_name",
                     "add_claim", "get_claim", "list_claims", "withdraw_claim")
    },
    "search_identities": (
        "C", "core/tests/IdentityStore_test.cpp",
        "Find the preferred name after encrypted rebuild and drop it on withdrawal",
    ),
    **{
        name: ("C", "core/tests/IdentitySync_test.cpp",
               "Keep the corrected match and exact Resource credit through plain and encrypted sync and rebuild")
        for name in ("add_resource_attribution", "list_identity_attributions", "list_resource_attributions")
    },
    **{
        name: ("C", "core/tests/IdentitySync_test.cpp",
               "Resolve then withdraw explicit Git authorship through plain and encrypted sync and rebuild")
        for name in ("list_git_authors", "list_git_contributors", "confirm_git_author", "resolve_git_author", "list_git_author_claims")
    },
    **{
        name: ("C", "core/tests/IdentitySync_test.cpp",
               "Keep contradictory match decisions on two devices through plain and encrypted sync and rebuild")
        for name in ("propose_identity_match", "decide_identity_match", "get_identity_group")
    },
    "list_contributor_accounts": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Withdraw an account association independently of Git authorship across plain and encrypted sync and rebuild",
    ),
    "apply_git_author_review": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Credit multiple author pairs and retain both sides of a correction across sync and rebuild",
    ),
    "get_identity_briefing": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Find an open promise in the recipient's briefing after plain and encrypted sync and rebuild",
    ),
    "list_identity_milestones": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Query both people's roles and the explicit outcome after plain and encrypted sync and rebuild",
    ),
    "list_identity_backlinks": (
        "C", "core/tests/IdentitySync_test.cpp",
        "Keep card roles through a sync, a name change and a rebuild in plain and encrypted projects",
    ),
    "plan_actions": (
        "C", "core/tests/Planning_test.cpp",
        "Use a typed domain fact and reject an invalid discriminated payload without a context",
    ),
    "tokenize": (
        "C", "core/tests/Tokenize_test.cpp",
        "Match the search index's terms with UTF-8 spans, and reject an empty language or unknown scheme; stopwords in core/tests/Stopwords_test.cpp",
    ),
    "get_term_statistics": (
        "C", "core/tests/TermStatistics_test.cpp",
        "Match a full recount through edits, trash, deletion, reindex and rebuild; count in chunks within a budget; keep totals in step when interrupted",
    ),
    "get_card_keyphrases": (
        "C", "core/tests/TermStatistics_test.cpp",
        "Weigh the title as a top heading, favour words rare in the project, and refuse missing or trashed cards",
    ),
    "suggest_card_connections": (
        "C", "core/tests/CardConnections_test.cpp",
        "Suggest mentioned tags and titles, and similar cards' tags, leaving out what the card has and giving way to saves",
    ),
    "find_similar_cards": (
        "C", "core/tests/SimilarCards_test.cpp",
        "Find cards sharing telling words, in a large project and in Chinese, giving way to saves",
    ),
    "merge_text": (
        "C", "core/tests/CardMerge_test.cpp",
        "Keep edits to different lines, and refuse edits to the same or neighbouring ones",
    ),
    "keep_both_card_versions": (
        "C", "core/tests/CardLifecycle_test.cpp",
        "Copy the replaced version beside the card, save neither when a step fails, and survive a rebuild",
    ),
    "extract_keyphrases": (
        "C", "core/tests/Keyphrases_test.cpp",
        "Weigh Markdown's headings, emphasis and links, leave out code and autolinks, and point spans into the source",
    ),
    "segment": (
        "C", "core/tests/Segment_test.cpp",
        "Core's own words and sentences, a registered segmenter's checked spans, and invalid UTF-8",
    ),
    "register_text_segmenter": (
        "C", "core/tests/Segment_test.cpp",
        "A C host's segmenter answers holder_segment, and is destroyed when replaced",
    ),
    "register_git_sign_in": (
        "C", "core/tests/GitHubAccount_test.cpp",
        "A C host's sign-in names commits, reaches GitHub first, and is destroyed when replaced",
    ),
    "register_user_work": (
        "C", "core/tests/TermStatistics_test.cpp",
        "A C host's waiting work stops term counting after one card, and a failing check never stops it",
    ),
    "get_card_neighbours": (
        "C", "core/tests/ContractCardNeighbours_test.cpp",
        "Edit-order and sibling neighbours, ties, live cards only, and not-found cards",
    ),
    "list_card_reference_candidates": (
        "C", "core/tests/ContractCardReference_test.cpp",
        "Live candidate pagination with exact-title precedence, case folding, and ID prefixes",
    ),
    "save_automatic_extraction": (
        "C", "core/tests/ContractSearch_test.cpp",
        "Reject stale attachment bytes and preserve the first automatic extraction",
    ),
    "get_deferred_pdf_ocr": (
        "C", "core/tests/ContractSearch_test.cpp",
        "Read and complete the deferred OCR pages of an automatic PDF extraction",
    ),
    "search_attachment_cards": (
        "C", "core/tests/ContractSearch_test.cpp",
        "Find live cards by linked image or PDF text with one result per card",
    ),
    "search_cards_by_exact_title": (
        "C", "apps/mobile/android/app/src/androidTest/java/team/holder/android/CardListBoardMoveTest.kt",
        "Exact emoji and punctuation titles through JNI, with pagination across duplicate titles",
    ),
    "read_holder_message": (
        "C", "core/tests/ContractMessages_test.cpp",
        "A device request goes out as a message and is read back as one",
    ),
    "write_device_request_message": (
        "C", "core/tests/ContractMessages_test.cpp",
        "A device request goes out as a message and is read back as one",
    ),
    "read_device_request_text": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "A device request reads back as written, quoted, wrapped or repeated",
    ),
    "write_device_request_issue": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "A device request reads back as written, quoted, wrapped or repeated",
    ),
    "check_device_request": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "A device is added only when everything about its request is confirmed",
    ),
    "read_push_permission": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "Only admin and write permissions can push",
    ),
    "describe_device_key": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "A deploy key's title says whose device it is",
    ),
    "read_device_key_owners": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "A deploy key's title says whose device it is",
    ),
    "find_leftover_device_keys": (
        "C", "core/tests/ContractDeviceRequests_test.cpp",
        "Leftover keys are those of accounts that are no longer members",
    ),
    "list_project_activity": (
        "C", "core/tests/ContractProjects_test.cpp",
        "Project activity says how many cards each project has and when one last changed",
    ),
    "list_missing_projects": (
        "C", "core/tests/ContractMissingProjects_test.cpp",
        "A project taken off this device can be brought back with its cards",
    ),
    "remove_missing_project": (
        "C", "core/tests/ContractMissingProjects_test.cpp",
        "A project the person is finished with can be removed from their list",
    ),
    "open_missing_project": (
        "C", "core/tests/ContractMissingProjects_test.cpp",
        "A project taken off this device can be brought back with its cards",
    ),
    "get_project_settings": (
        "C", "core/tests/ContractProjectSettings_test.cpp",
        "Git's history of an encrypted project names nothing unless its people chose that",
    ),
    "update_project_settings": (
        "C", "core/tests/ContractProjectSettings_test.cpp",
        "Git's history of an encrypted project names nothing unless its people chose that",
    ),
    "move_card_to_project": (
        "C", "core/tests/ContractMoveCards_test.cpp",
        "A card moves to another project with everything below it",
    ),
    "use_project_as_home": (
        "C", "core/tests/ContractUseHome_test.cpp",
        "The Home a person already has takes the place of an unused one",
    ),
    **{
        name: ("C", "core/tests/ShareHome_test.cpp", "Every device lists itself in Home, and can be taken off the list")
        for name in ("list_home_devices", "remove_home_device", "restore_home_device", "name_this_device")
    },
    "read_home_code": (
        "C", "core/tests/ShareHome_test.cpp", "An app hears early that it can't join Home",
    ),
    "ask_to_join_home": (
        "C", "core/tests/ShareHome_test.cpp",
        "An app joins Home, and is stopped before its cards are here",
    ),
    "check_joining_home": (
        "C", "core/tests/ShareHome_test.cpp",
        "An app joins Home, and is stopped before its cards are here",
    ),
    "stop_joining_home": (
        "C", "core/tests/ShareHome_test.cpp", "An app hears early that it can't join Home",
    ),
    "list_asset_extractions": (
        "C", "daemon/tests/PdfExtraction_test.cpp", "Read saved pages through Core from a second Git checkout",
    ),
    "pin_extraction": (
        "C", "core/tests/ContractAssets_test.cpp",
        "Pin the current extraction pages, translate them and save against the pinned commit",
    ),
    "pending_automatic_translation": (
        "C", "core/tests/ContractAssets_test.cpp",
        "Pin text that needs an automatic translation, once per text and language",
    ),
    "save_automatic_translation": (
        "C", "core/tests/ContractAssets_test.cpp",
        "Save an automatic translation once, and drop saves of superseded text",
    ),
    "list_card_attachments": (
        "C", "core/tests/ContractAssets_test.cpp",
        "Summarise a card's attachments with their title, page count and translations",
    ),
    "list_asset_translations": (
        "C", "core/tests/ContractAssets_test.cpp",
        "Match pinned asset identity across languages and legacy records, including large and deleted extractions",
    ),
    "get_extraction_ocr": (
        "C", "daemon/tests/PdfExtraction_test.cpp", "Read OCR language, engine version and source pages through Core",
    ),
    **{
        name: ("C", "daemon/tests/PdfExtraction_test.cpp", "Save and read translations across Git checkouts")
        for name in ("create_translation", "get_translation", "list_extraction_translations")
    },
    **{
        name: ("HTTP", "daemon/tests/TranslationPreview_test.cpp",
               "Queue and read a pinned translation preview through a live daemon")
        for name in ("start_translation_preview", "get_translation_preview_job")
    },
    "discard_translation_preview": (
        "HTTP", "daemon/tests/TranslationPreview_test.cpp", "Discard a translation preview job in its project",
    ),
    "clear_git_locks": (
        "C",
        "core/tests/GitLocks_test.cpp",
        "Clear old leftover locks, leave one that may be in use, and remove them all on request",
    ),
    "compare_conflict_copy": (
        "C",
        "core/tests/PullConflictResolution_test.cpp",
        "Compare renamed versions by their recorded pair and refuse trashed originals",
    ),
    "resolve_conflict_copy": (
        "C",
        "core/tests/PullConflictResolution_test.cpp",
        "Reject a stale review and preserve the original identity and copy on save",
    ),
    "trash_conflict_copy": (
        "C",
        "core/tests/PullConflictResolution_test.cpp",
        "Review copy-only metadata, reject stale cleanup and restore the trashed copy",
    ),
    "separate_conflict_copy": (
        "C",
        "core/tests/PullConflictResolution_test.cpp",
        "Reject a stale review, then keep the copy as its own card under a new title",
    ),
    **{
        name: (
            "C",
            "core/tests/ContractProjectDevices_test.cpp",
            "Record, replace, list, encrypt and remove device records, committed in the project",
        )
        for name in ("record_project_device", "list_project_devices", "remove_project_device")
    },
    **{
        name: ("HTTP", "daemon/tests/HttpGitHub_test.cpp", scenario)
        for scenario, names in {
            "Signing in to GitHub over HTTP follows the code the person enters": (
                "get_github_account", "sign_out_of_github", "start_github_sign_in", "get_github_sign_in",
                "cancel_github_sign_in",
            ),
            "People are invited and removed with their devices": (
                "list_github_contributors", "invite_github_contributor", "cancel_github_invitation",
                "remove_github_contributor",
            ),
            "A project gets a repository of its own on GitHub": ("set_up_github_repository",),
            "Someone joins a project they were invited to": (
                "write_github_share_file", "join_github_project",
            ),
            "A project says how it can be shared over GitHub": ("get_project_github_sharing",),
        }.items()
        for name in names
    },
    **{
        name: (
            "HTTP",
            "daemon/tests/HttpHomeInvitations_test.cpp",
            "A device is added to Home over HTTP by the number it shows",
        )
        for name in (
            "start_home_invitation", "get_home_invitation", "type_home_invitation_number", "cancel_home_invitation",
        )
    },
    **{
        name: (
            "HTTP",
            "daemon/tests/PythonInstall_test.cpp",
            "The Python for scripts is installed, read and removed over HTTP",
        )
        for name in (
            "get_script_python", "install_script_python", "cancel_script_python_install", "remove_script_python",
        )
    },
    **{
        name: (
            "HTTP",
            "daemon/tests/PythonInstall_test.cpp",
            "A script is allowed, run, stopped and read over HTTP",
        )
        for name in (
            "list_scripts", "get_script", "allow_script", "forbid_script", "run_script", "get_script_run",
            "stop_script_run",
        )
    },
    "register_ssh_signer": (
        "C",
        "core/tests/CApiLegacyHostResource_test.cpp",
        "SSH signer validation, replacement and callback ownership",
    ),
    **{
        name: ("C", "core/tests/CApiLocations_test.cpp", "Portable declaration CRUD and provider validation")
        for name in STORAGE_NATIVE
    },
    **{
        name: (
            "HTTP",
            "daemon/tests/AiResourceRoutes_test.cpp",
            "Location binding, preference and declaration lifecycle",
        )
        for name in ("get_locations", "delete_location_binding", "test_location", "put_preferred_location")
    },
    "get_event_cursor": ("HTTP", "daemon/tests/HttpEvents_test.cpp", "Checkpoint and restart recovery"),
    "stream_changes": ("HTTP", "daemon/tests/HttpEvents_test.cpp", "Replay, authorization and restart/resync"),
    **{f"{action}_ai_{kind}": (
        "HTTP", "daemon/tests/AiTagAssignments_test.cpp",
        "Exercise one temporary grant, progress, cancellation and bounded saves",
    ) for kind in ("tags", "links", "summaries") for action in ("preview", "get", "run", "stop")},
    "undo_ai_assignment": (
        "HTTP", "daemon/tests/HttpAiRunEvents_test.cpp",
        "Recheck selected saves, dependencies and retries when undoing a reviewed assignment from history",
    ),
    "get_ai_assignments": (
        "HTTP", "daemon/tests/HttpAiRunEvents_test.cpp",
        "Retain exact saves and partial outcomes across retries and page only the selected project's approvals",
    ),
    "post_ai_runs": ("HTTP", "daemon/tests/HttpAiRunEvents_test.cpp", "Failures before and after streaming begins"),
    "get_ai_runs_run_id_events": (
        "HTTP",
        "daemon/tests/HttpAiRunEvents_test.cpp",
        "Terminal events, reconnect and missing runs",
    ),
    **{
        name: ("HTTP", "daemon/tests/HttpAiRunnerPullRoutes_test.cpp", "Pull start and job lookup")
        for name in ("post_ai_runner_pull", "get_pull_status")
    },
}

GAPS = {
    "Run the GPU preference persistence check on a configured live daemon.": """
get_translation_gpu_settings set_translation_gpu_enabled
""",
    "An opt-in live HTTP test exercises the pinned upstream OCR language download.": """
list_ocr_packs install_ocr_pack
""",
    "A native-enabled build exercises the pinned upstream pack in an opt-in live HTTP test.": """
list_translation_packs install_translation_pack
""",
    "Exercise target persistence and model requirements with the daemon's native PDF pipeline.": """
get_primary_translation_language set_primary_translation_language set_project_translation_language
get_automatic_pdf_translation_needs
""",
    "Exercise PDF rerun and review decisions through the running daemon.": """
preview_pdf_extraction save_pdf_extraction_preview discard_pdf_extraction_preview
""",
    "Add live ABI evidence for initialization, teardown, errors or host callback ownership as applicable.": """
version register_time_zone_provider register_keyring_provider register_storage_provider configure_git_home
configure_git_certificates trust_git_server
context_open context_destroy error_message error_destroy
""",
    "Exercise rebuild and repair on a damaged or stale index while checking durable project data.": """
database_rebuild repair_project_hierarchy rebuild_project reindex_search
""",
    "Exercise valid device state, unavailable keys, and retry after interrupted recovery.": """
check_project_encryption read_recovery_snapshot restore_recovery_snapshot restore_recovery_snapshot_file restore_recovery_bundle
restore_backup
download_recovery_snapshot generate_password export_project_recovery_token
import_project_recovery_token import_recovery_token_global
""",
    "Exercise provider authorization and callback state with a controlled provider fixture.": """
authorize_google_drive_location finish_google_drive_location
""",
    "Exercise hierarchy or reference resolution across projects and Trash.": """
get_card_any_state get_card_breadcrumbs resolve_card_reference list_link_kinds
""",
    "Exercise local file or provider fixtures and check durable bytes, job outcomes and reported failures.": """
import_asset_file retrieve_asset_file start_asset_import get_asset_import_job get_resource_asset_content
""",
    "Exercise first startup and importing an existing project across reopen.": """
ensure_home_project import_project
""",
    "Exercise due and deferred sync phases, retry and resulting state using a disposable Git remote.": """
sync_project_if_due
""",
    "Exercise revision lookup, comparisons and restoration against independently observed Git history.": """
compare_card_history get_card_history_snapshot restore_card_history_snapshot
""",
    "Exercise deletion scope and durable results across reopen.": """
list_trash empty_trash delete_trash_item delete_project_trash_item
""",
    "Exercise known search matches and indexing after edits or deletes.": """
search_cards search_ai_messages search_resources search_pdf_pages
""",
    "Verify process readiness, health state and shutdown through a running daemon.": """
get_alive get_ping get_health post_bye
""",
    "Verify served content and missing files under a controlled static document root.": """
get_openapi_yaml get_openapi_json get_ai_catalog_yaml get_ai_catalog_json get_git_providers_yaml get_git_providers_json
get_docs get_docs_file
""",
    "Exercise configured providers and verify credential redaction, failure and persisted settings as applicable.": """
list_provider_credentials upsert_provider_credential delete_provider_credential get_local_model_config
put_local_model_config get_ai_project_access set_ai_project_access get_ai_provider_catalog list_provider_settings set_provider_setting delete_provider_setting
""",
    "Exercise browser sign-in with a real provider grant and change or disconnect the resulting account.": """
start_provider_sign_in get_provider_sign_in cancel_provider_sign_in list_provider_accounts
select_provider_account disconnect_provider_account
""",
    "Exercise model discovery with a connected provider plan account.": """
list_provider_plan_models
""",
    "Exercise seeded project/thread/message state and assert changes and scope independently.": """
get_ai_messages get_ai_message get_ai_message_links get_ai_message_backlinks post_ai_messages
patch_ai_messages_message_id delete_ai_messages_message_id post_ai_messages_message_id_restore
post_ai_messages_message_id_links delete_ai_messages_message_id_links post_ai_messages_capture
get_ai_threads get_ai_thread post_ai_threads patch_ai_threads_thread_id delete_ai_threads_thread_id
""",
    "Exercise seeded findings and verify evaluation and dismissal behavior.": """
get_ai_nudges post_ai_nudges_nudge_id_dismiss post_ai_nudges_evaluate
""",
    "Exercise configured and unavailable runners with an independent registry fixture.": """
get_ai_runners get_ai_runner post_ai_runners patch_ai_runners_runner_id delete_ai_runners_runner_id
post_ai_runners_runner_id_retry get_ai_capabilities get_ai_status
""",
    "Exercise seeded runs and verify project/thread scope and persisted results.": """
get_ai_runs get_ai_run decide_ai_cards decide_ai_edit decide_ai_connections decide_ai_plan
""",
    "Exercise a running pull job through SSE, including terminal delivery and resume.": """
get_ai_runner_pull_job_id_events
""",
}

# Explicit exceptions for claims that cover only one of an operation's transports.
OTHER_TRANSPORT_GAPS = {
    "read_holder_message": "Read a device request and a recovery key message through live HTTP conformance.",
    "write_device_request_message": "Write a device request message through live HTTP conformance.",
    "list_project_activity": "Exercise card counts and last changes, trashing included, through live HTTP conformance.",
    "list_missing_projects": "List a removed project through live HTTP conformance.",
    "get_project_settings": "Read the default settings through live HTTP conformance.",
    "update_project_settings": "Turn card titles in Git's history on and off through live HTTP conformance.",
    "remove_missing_project": "Remove a removed project from the list through live HTTP conformance.",
    "open_missing_project": "Bring a removed project back through live HTTP conformance.",
    "list_home_devices": "List this computer in a Home that syncs through live HTTP conformance.",
    "remove_home_device": "Refuse a device that isn't in the list through live HTTP conformance.",
    "restore_home_device": "Refuse a device that never was in the list through live HTTP conformance.",
    "move_card_to_project": "Move a card with a child between two projects through live HTTP conformance.",
    "use_project_as_home": "Refuse a project that isn't a Home through live HTTP conformance.",
    "resolve_conflict_copy": "Exercise a stale review and successful save on a seeded conflict over HTTP.",
    "trash_conflict_copy": "Exercise guarded cleanup of a seeded conflict through live HTTP conformance.",
    "separate_conflict_copy": "Exercise keeping a seeded conflict copy as its own card over HTTP.",
    **{
        name: "Exercise portable declaration CRUD through the live HTTP interface."
        for name in STORAGE_NATIVE
        if name != "list_storage_locations"
    },
}

BEHAVIOR_LIMITS = {
    **{
        name: "The state machine exercises an unset remote. Add successful and conflicting sync with a local remote."
        for name in ("pull_project", "push_project", "sync_project", "get_project_sync_state", "test_project_remote")
    },
    "stream_changes": "Add systematic validation of each named SSE payload against its declared schema.",
    "post_ai_runs": "Add systematic named-event checks with a configured provider and successful run.",
    "get_ai_runs_run_id_events": "Add systematic validation of each named SSE payload against its declared schema.",
}

# Additional reviewed scenarios supplement the primary dispositions above. Each entry names
# only operations whose behavior is asserted, and only the transports the scenario runs through.
# The test ID is exact, including resource parameters. {transport} is the C/HTTP fixture ID.
SCENARIOS = (
    *(("test_tag_assignment", f"test_one_summary_parent[{mode}]",
       "Create only under one parent and protect later work when undoing after restart",
       ("HTTP",), ("preview_ai_summaries", "get_ai_summaries", "run_ai_summaries",
                   "get_ai_assignments", "undo_ai_assignment"))
      for mode in ("plain", "encrypted_git")),
    *(("test_tag_assignment", f"test_one_link_destination[{mode}]",
       "Bind one destination, skip existing and stale notes and undo only a selected reference after restart",
       ("HTTP",), ("preview_ai_links", "get_ai_links", "run_ai_links", "get_ai_assignments", "undo_ai_assignment"))
      for mode in ("plain", "encrypted_git")),
    *(("test_tag_assignment", f"test_one_permission[{mode}]",
       "Apply one scoped tag, skip hostile and edited notes and reverse the save after restarting",
       ("HTTP",), ("preview_ai_tags", "get_ai_tags", "run_ai_tags", "get_ai_assignments", "undo_ai_assignment"))
      for mode in ("plain", "encrypted_git")),
    *(("test_assistant_history", f"test_assignment_saves_are_independent_of_the_conversation[{mode}]",
       "Inspect a reviewed plan after a later edit, conversation deletion and an offline restart",
       ("HTTP",), ("get_ai_assignments", "undo_ai_assignment", "decide_ai_plan", "compare_card_history", "list_project_history"))
      for mode in ("plain", "encrypted_git")),
    ("test_people", "test_my_identity[{transport}]",
     "Choose, correct and clear a project person without changing earlier claims", ("C", "HTTP"),
     ("get_my_identity", "set_my_identity")),
    ("test_people", "test_my_commit_author[{transport}]",
     "Confirm future credit separately from sharing an association", ("C", "HTTP"),
     ("get_my_commit_author", "set_my_commit_author")),
    ("test_people", "test_names_and_paging[{transport}]",
     "Unnamed people, aliases, namesakes, paging and stale choices", ("C", "HTTP"),
     ("create_identity", "get_identity", "list_identities", "set_preferred_name", "add_claim", "withdraw_claim")),
    ("test_people", "test_card_roles_follow_people_through_renames_and_trash[{transport}]",
     "Keep roles distinct across a rename, a correction, trash, restore and purge", ("C", "HTTP"),
     ("list_identity_backlinks", "add_card_link", "remove_card_link", "list_card_links")),
    ("test_people", "test_find_people_by_linked_card[{transport}]",
     "Find a namesake by topic, follow a promise and verify a rename, link correction and rebuild",
     ("C", "HTTP"), ("search_identities", "list_identity_backlinks")),
    ("test_people", "test_identity_search_ranking_and_paging[{transport}]",
     "Rank names, aliases and card evidence with stable scoped cursors", ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_search_by_any_name_word[{transport}]",
     "Page by whole names, leading and later words, and card evidence across rebuilds", ("C", "HTTP"),
     ("search_identities", "list_identities")),
    ("test_people", "test_name_word_boundaries[{transport}]",
     "Use Unicode word boundaries and folded spellings for later words", ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_spelling_variants_rank_after_original_names[{transport}]",
     "Prefer recorded spellings and page through aliases, namesakes and cards", ("C", "HTTP"),
     ("search_identities", "list_identities")),
    ("test_people", "test_apostrophes_and_accents_in_name_words[{transport}]",
     "Match Latin accent and apostrophe variants without stripping other scripts' marks", ("C", "HTTP"),
     ("search_identities",)),
    ("test_people", "test_identity_search_uses_best_card_relevance[{transport}]",
     "Page by best card score and find links through tags", ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_linked_card_word_order[{transport}]",
     "Prefer linked phrases across pages, then require every word on one live card in this project",
     ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_all_words_on_one_card[{transport}]",
     "Page through matching words across card fields and preserve the evidence on rebuild",
     ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_identity_search_literal_phrases[{transport}]",
     "Treat quotes, wildcards and operators literally", ("C", "HTTP"), ("search_identities",)),
    ("test_people", "test_milestone_people[{transport}]",
     "A meeting and opposite commitments on one card, including rescheduling and trash", ("C", "HTTP"),
     ("add_card_milestone", "update_card_milestone", "list_card_milestones", "remove_card_milestone",
      "list_milestones_by_day", "get_calendar")),
    ("test_people", "test_identity_briefing[{transport}]",
     "Follow a person from search to evidence and correct links, claims and promises", ("C", "HTTP"),
     ("get_identity_briefing", "search_identities", "add_card_link", "remove_card_link")),
    ("test_people", "test_identity_milestones[{transport}]",
     "Query opposite promises, participation, date ranges, pages and outcomes on live cards", ("C", "HTTP"),
     ("list_identity_milestones", "list_card_milestones", "add_card_milestone", "update_card_milestone")),
    ("test_people", "test_card_links_stay_in_the_project[{transport}]",
     "Reject foreign Identity targets and backlinks", ("C", "HTTP"),
     ("list_identity_backlinks", "add_card_link", "remove_card_link")),
    ("test_people", "test_git_contributors[{transport}]",
     "Group Git authors at commit time across names, disputes and paginated reads",
     ("C", "HTTP"), ("list_git_contributors",)),
    ("test_people", "test_git_author_history[{transport}]",
     "Refresh exact Git authorship on all history views through rename, disagreement and withdrawal",
     ("C", "HTTP"), ("list_project_history", "list_card_history", "list_resource_history")),
    ("test_people", "test_git_author_autosave_handover[{transport}]",
     "Resolve exact saves on either side of a handover without changing grouping or cursors",
     ("C", "HTTP"), ("list_card_history",)),
    ("test_people", "test_git_author_observations[{transport}]",
     "Page exact author details and times on real commits with distinct committer details",
     ("C", "HTTP"), ("list_git_authors",)),
    ("test_people", "test_contributor_accounts[{transport}]",
     "Page explicit project account claims at a fixed time, including conflicts and withdrawals",
     ("C", "HTTP"), ("list_contributor_accounts",)),
    ("test_people", "test_git_author_associations[{transport}]",
     "Resolve only explicit project matches, inspect evidence and rebuild after withdrawal",
     ("C", "HTTP"), ("confirm_git_author", "resolve_git_author", "list_git_author_claims", "withdraw_claim")),
    ("test_people", "test_git_author_review[{transport}]",
     "Check the reviewed commits and exact live claim IDs in a single project write", ("C", "HTTP"),
     ("apply_git_author_review", "list_git_contributors", "resolve_git_author", "get_claim")),
    ("test_people", "test_git_author_periods_and_disputes[{transport}]",
     "Separate address reuse from disputed and corroborated claims at exact boundaries",
     ("C", "HTTP"), ("confirm_git_author", "resolve_git_author")),
    ("test_people", "test_git_author_fallback_and_malformed_claims[{transport}]",
     "Keep fallback and malformed authors unresolved", ("C", "HTTP"),
     ("confirm_git_author", "resolve_git_author", "list_git_author_claims")),
    ("test_people", "test_identity_group_is_reversible[{transport}]",
     "Keep original references through a chain, cycle, withdrawal and rebuild", ("C", "HTTP"),
     ("propose_identity_match", "decide_identity_match", "get_identity_group", "withdraw_claim")),
    ("test_people", "test_identity_group_disagreements[{transport}]",
     "Keep evidence for reversed proposals and conflicting decisions", ("C", "HTTP"),
     ("propose_identity_match", "decide_identity_match", "get_identity_group", "withdraw_claim")),
    ("test_people", "test_identity_group_scope[{transport}]",
     "Reject self-matches, foreign evidence and decisions about unrelated claims", ("C", "HTTP"),
     ("propose_identity_match", "decide_identity_match", "get_identity_group", "add_claim")),
    ("test_people", "test_resource_attributions_and_corrections[{transport}]",
     "Check both directions, disputed authorship, atomic replacement, metadata restore and removal", ("C", "HTTP"),
     ("add_resource_attribution", "list_resource_attributions", "list_identity_attributions")),
    ("test_people", "test_resource_attributions_require_local_evidence[{transport}]",
     "Reject foreign people, resources and evidence", ("C", "HTTP"),
     ("add_resource_attribution", "list_resource_attributions", "list_identity_attributions")),
    ("test_people", "test_resource_attribution_preserves_attachment_bytes",
     "Retrieve unchanged file bytes and ordered credits after a correction", ("HTTP",),
     ("add_resource_attribution", "list_resource_attributions")),
    ("test_people", "test_independent_claims_and_corrections[{transport}]",
     "Dated relationships with evidence, corrections and withdrawal", ("C", "HTTP"),
     ("add_claim", "get_claim", "list_claims", "withdraw_claim")),
    ("test_people", "test_missing_key_blocks_cached_reads_and_writes[{transport}]",
     "Missing project key bars cached reads and writes", ("C", "HTTP"),
     ("create_identity", "get_identity", "list_identities", "search_identities", "set_preferred_name",
      "get_my_identity", "set_my_identity", "get_my_commit_author", "set_my_commit_author", "add_claim", "get_claim", "list_claims", "withdraw_claim",
      "propose_identity_match", "decide_identity_match", "get_identity_group",
      "list_git_authors", "list_git_contributors", "confirm_git_author", "resolve_git_author", "list_git_author_claims",
      "list_contributor_accounts",
      "apply_git_author_review",
      "add_resource_attribution", "list_resource_attributions", "list_identity_attributions")),
    ("test_provider_sign_in", "test_provider_sign_in_cancellation_and_account_list",
     "Live daemon loopback callback, progress, cancellation and empty account list", ("HTTP",),
     ("start_provider_sign_in", "get_provider_sign_in", "cancel_provider_sign_in", "list_provider_accounts")),
    ("test_text", "test_tokenize_gives_the_search_index_terms_with_utf8_spans[{transport}]",
     "Search index terms with UTF-8 spans, and no language reported", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_rejects_an_empty_language[{transport}]",
     "Reject an empty language", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_accepts_an_explicit_null_language[{transport}]",
     "Accept an explicit null language", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_over_http_requires_language_to_be_given[HTTP]",
     "Reject a request that leaves language out", ("HTTP",), ("tokenize",)),
    ("test_text", "test_the_daemon_limits_tokenize_bodies_and_core_does_not[{transport}]",
     "The daemon's body limit bounds tokens; core's C API has none", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_segments_gives_every_token_with_its_kind[{transport}]",
     "Every token with its kind, words folded, with sentences, segmenter and version", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_index_reports_no_segmenter_or_sentences[{transport}]",
     "index gives kinds, but no segmenter or sentences", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_stems_words_in_the_given_language[{transport}]",
     "Stem case-folded words with Snowball for the language's primary subtag", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_stems_only_case_folds_without_a_known_language[{transport}-None]",
     "Case-fold only, and report no stemmer, without a language", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_stems_only_case_folds_without_a_known_language[{transport}-xx]",
     "Case-fold only, and report no stemmer, in a language Snowball lacks", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_names_the_stopword_list_apart_from_the_stemmer[{transport}]",
     "Name the stopword list used when the language has no stemmer", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_stopwords_in_the_text_language[{transport}-segments]",
     "Mark stopwords in the text's language, as segments", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_stopwords_in_the_text_language[{transport}-stems]",
     "Mark stopwords before stemming, as stems", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_no_stopwords_without_a_list[{transport}-None-segments]",
     "Mark no stopwords without a language", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_no_stopwords_without_a_list[{transport}-zh-segments]",
     "Mark no stopwords in a language without a list", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_no_stopwords_without_a_list[{transport}-en-index]",
     "Mark no stopwords in index", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_marks_exactly_the_listed_stopwords[{transport}]",
     "Mark exactly the words on every stopword list", ("C", "HTTP"), ("tokenize",)),
    ("test_text", "test_tokenize_segments_match_the_python_reference",
     "Match the Python reference on every example text, with core's own segmenter", ("C",), ("tokenize",)),
    ("test_text", "test_segment_gives_tokens_and_sentences_by_utf8_spans[{transport}]",
     "Tokens and sentences by UTF-8 spans: core's own over C, ICU's over HTTP", ("C", "HTTP"), ("segment",)),
    ("test_text", "test_segment_keeps_each_emoji_sequence_whole[{transport}]",
     "Each emoji sequence and punctuation mark is one token, on ICU and core alike", ("C", "HTTP"), ("segment",)),
    ("test_text", "test_segment_gives_each_keycap_its_own_token[{transport}]",
     "Each keycap is a token of its own, and spaces stay outside tokens, on ICU and core alike",
     ("C", "HTTP"), ("segment",)),
    ("test_text", "test_the_daemon_divides_japanese_into_words[HTTP]",
     "ICU divides Japanese into words", ("HTTP",), ("segment",)),
    ("test_text", "test_segment_rejects_an_empty_language[{transport}]",
     "Reject an empty language", ("C", "HTTP"), ("segment",)),
    ("test_text", "test_the_daemon_limits_segment_bodies[HTTP]",
     "The daemon's body limit bounds spans", ("HTTP",), ("segment",)),
    ("test_extractions", "test_pdf_title_is_served_in_attachment_summary",
     "Serve a saved PDF title on its card's attachment summary with project scoping",
     ("HTTP",), ("list_card_attachments",)),
    *(("test_extractions", f"test_automatic_ocr_and_translation_reuse_language_detection[{case}]",
       "Automatic OCR samples French scan pages and returns an observed selection trace",
       ("HTTP",), ("preview_pdf_extraction", "save_pdf_extraction_preview", "get_extraction_ocr"))
      for case in ("scan", "embedded-cover", "french-only", "catalog-cover")),
    ("test_extractions", "test_automatic_ocr_and_translation_reuse_language_detection[conflicting-scans]",
     "Ask for an explicit OCR language when sampled scans give conflicting findings",
     ("HTTP",), ("preview_pdf_extraction",)),
    ("test_extractions", "test_automatic_ocr_and_translation_reuse_language_detection[no-recognizers]",
     "Explain unavailable OCR recognizers when automatic selection cannot obtain a sample",
     ("HTTP",), ("preview_pdf_extraction",)),
    ("test_searchable", "test_reference_candidates_page_live_exact_matches",
     "Paged exact-title candidates exclude Trash, other projects, and weaker matches",
     ("HTTP",), ("list_card_reference_candidates",)),
    ("test_extractions", "test_saved_pdf_text_is_searchable_by_attachment_and_page",
     "Find a saved PDF page with project scoping and pagination, including after a Git recovery",
     ("HTTP",), ("search_pdf_pages",)),
    ("test_extractions", "test_background_french_pdf_translation_survives_restart_and_respects_deletion",
     "Find a saved English translation on its original PDF page after restart and rebuild",
     ("HTTP",), ("search_pdf_pages",)),
    ("test_extractions", "test_automatic_pdf_translation_preserves_target_pages_and_changes_primary",
     "Preserve target-language pages and report the models needed by the new Primary language after restart",
     ("HTTP",), ("get_primary_translation_language", "set_primary_translation_language",
                 "get_automatic_pdf_translation_needs")),
    ("test_extractions", "test_a_project_has_its_own_primary_language",
     "Give one project its own Primary language, keep it after restart, and go back to the daemon's",
     ("HTTP",), ("get_primary_translation_language", "set_project_translation_language",
                 "get_automatic_pdf_translation_needs")),
    ("test_extractions", "test_translation_gpu_preference_defaults_to_cpu_and_survives_restart",
     "Persist the device GPU translation preference with CPU as the default",
     ("HTTP",), ("get_translation_gpu_settings", "set_translation_gpu_enabled")),
    ("test_extractions", "test_ocr_pack_catalog_and_unknown_id",
     "Read the OCR catalog and reject an unlisted pack", ("HTTP",),
     ("list_ocr_packs", "install_ocr_pack")),
    ("test_extractions", "test_reviewed_rerun_can_choose_an_installed_ocr_language[managed]",
     "Install and verify an OCR pack and use it in a preview without restarting", ("HTTP",),
     ("install_ocr_pack", "preview_pdf_extraction", "get_extraction_ocr")),
    ("test_extractions", "test_reviewed_rerun_can_choose_an_installed_ocr_language[system]",
     "Choose the recognition language for a mixed PDF or an image and save it after review", ("HTTP",),
     ("preview_pdf_extraction", "save_pdf_extraction_preview", "get_extraction_ocr")),
    ("test_extractions", "test_translation_pack_catalog_and_unknown_id",
     "Read the daemon's package catalog and reject unsupported installation requests", ("HTTP",),
     ("list_translation_packs", "install_translation_pack")),
    ("test_extractions", "test_managed_translation_pack_download_and_preview",
     "Download the pinned archive and translate with the managed pack across daemon restart", ("HTTP",),
     ("list_translation_packs", "install_translation_pack", "start_translation_preview")),
    ("test_extractions", "test_ocr_preserves_pdf_page_numbers_and_saves_standalone_image_text",
     "Recognize PDF and image text and read OCR provenance after rebuild", ("HTTP",),
     ("get_extraction_ocr", "list_asset_extractions", "preview_pdf_extraction", "save_pdf_extraction_preview")),
    ("test_extractions", "test_pdf_import_restart_review_and_suppression",
     "Real PDF import, restart, review, stale-revision rejection and suppression", ("HTTP",),
     ("preview_pdf_extraction", "save_pdf_extraction_preview", "list_asset_extractions")),
    ("test_extractions", "test_discard_pdf_previews_releases_capacity_without_saving",
     "Discard project-scoped OCR previews idempotently, release capacity, and reject saving a discarded preview",
     ("HTTP",), ("discard_pdf_extraction_preview", "preview_pdf_extraction", "save_pdf_extraction_preview")),
    ("test_extractions", "test_pdf_import_restart_review_and_suppression",
     "Save pages against a pinned extraction, reject foreign sources and read after restart",
     ("HTTP",), ("create_translation", "get_translation", "list_extraction_translations")),
    ("test_extractions", "test_extraction_reads_saved_pages_in_project",
     "Read saved pages and provenance with project scope", ("HTTP",), ("list_asset_extractions",)),
    ("test_backlinks", "test_linkable_backlinks_filter_trashed_sources[list_card_backlinks]",
     "Local/external backlink scope and trashed sources", ("HTTP",), ("list_card_backlinks",)),
    ("test_backlinks", "test_linkable_backlinks_filter_trashed_sources[list_resource_backlinks]",
     "Resource backlink visibility and trashed sources", ("HTTP",), ("list_resource_backlinks",)),
    ("test_backlinks", "test_linkable_backlinks_filter_trashed_sources[list_identity_backlinks]",
     "Identity backlink visibility and trashed sources", ("HTTP",), ("list_identity_backlinks",)),
    ("test_backlinks", "test_linkable_backlinks_filter_trashed_sources[get_ai_message_backlinks]",
     "AI message backlink visibility and trashed sources", ("HTTP",), ("get_ai_message_backlinks",)),
    ("test_trashable", "test_trashable_lifecycle[Card-{transport}]",
     "Card trash, restore and purge across reopen, repeated requests and project scope", ("C", "HTTP"),
     ("trash_card", "restore_card", "list_trash", "delete_project_trash_item")),
    ("test_trashable", "test_trashable_lifecycle[AiMessage-HTTP]",
     "AI message trash, restore and purge across restart, repeated wire errors and scoped purge", ("HTTP",),
     ("delete_ai_messages_message_id", "post_ai_messages_message_id_restore",
      "list_trash", "delete_project_trash_item")),
    ("test_searchable", "test_searchable_project_scope_pagination_and_lifecycle[search_cards]",
     "Card search scope, relevance, snippets, pagination and Trash lifecycle", ("HTTP",), ("search_cards",)),
    ("test_searchable", "test_searchable_project_scope_pagination_and_lifecycle[search_ai_messages]",
     "AI message search scope, relevance, snippets, pagination and Trash lifecycle", ("HTTP",),
     ("search_ai_messages",)),
    ("test_searchable", "test_searchable_project_scope_pagination_and_lifecycle[search_resources]",
     "Resource search scope, relevance, snippets, pagination and deletion", ("HTTP",), ("search_resources",)),
    ("test_tree", "test_tree_move_updates_descendant_breadcrumbs[{transport}]",
     "Subtree moves, descendant breadcrumbs, project scope and cycle rejection", ("C", "HTTP"),
     ("move_card", "get_card_breadcrumbs")),
    ("test_tree", "test_tree_breadcrumbs_follow_trash_and_restore[{transport}]",
     "Breadcrumbs after child promotion, subtree trash and out-of-order restoration", ("C", "HTTP"),
     ("get_card_breadcrumbs", "move_card", "trash_card", "restore_card")),
    ("test_tree", "test_tree_breadcrumbs_reject_trashed_ancestors[{transport}]",
     "Reject a rebuilt live chain through a trashed ancestor and recover after restore", ("C", "HTTP"),
     ("get_card_breadcrumbs",)),
    ("test_tree", "test_card_neighbours_follow_sibling_and_edit_order[{transport}]",
     "Sibling and edit-order neighbours, live cards only, and a trashed card not found", ("C", "HTTP"),
     ("get_card_neighbours",)),
    ("test_git_locks", "test_a_locked_project_refuses_changes_until_its_locks_are_cleared[{transport}]",
     "Refuse a save while Git's lock file is there, and save it once the lock is cleared", ("C", "HTTP"),
     ("clear_git_locks", "update_card")),
    ("test_taggable", "test_taggable_edits_and_project_counts[{transport}]",
     "Case-insensitive tag edits, repeat requests, prose conflicts, scoped counts and Trash", ("C", "HTTP"),
     ("add_card_tag", "remove_card_tag", "list_project_tags")),
    *(("test_term_statistics", f"test_term_statistics_match_counts_from_tokenize[{{transport}}-{language}]",
       f"Match counts from tokenize's stems scheme, and follow Trash, in {language}", ("C", "HTTP"),
       ("get_term_statistics", "tokenize", "trash_card")) for language in ("en", "fr", "None")),
    ("test_term_statistics", "test_term_statistics_share_counts_between_equivalent_tags[{transport}]",
     "Keep counts by the primary subtag", ("C", "HTTP"), ("get_term_statistics",)),
    ("test_term_statistics", "test_term_statistics_refuse_unknown_projects_and_too_many_terms[{transport}]",
     "Refuse an unknown project, more than 1,000 terms and a budget out of range", ("C", "HTTP"),
     ("get_term_statistics",)),
    ("test_term_statistics", "test_term_statistics_with_a_zero_budget_count_nothing[{transport}]",
     "With a zero budget, count nothing and give the counts as they stand", ("C", "HTTP"),
     ("get_term_statistics",)),
    *(("test_keyphrases", f"test_keyphrases_match_the_reference_for_each_example[{{transport}}-{name}]",
       f"Match the Python reference for {name}", ("C", "HTTP"), ("extract_keyphrases", "tokenize"))
      for name in sorted(path.name for path in TEXTS.glob("*.txt"))),
    *(("test_card_revisions", f"{name}[{{transport}}]", behaviour, ("C", "HTTP"), operations)
      for name, behaviour, operations in (
          ("test_a_revision_is_the_file_s_git_blob", "A revision is the Git blob ID of the card's file",
           ("get_card", "update_card")),
          ("test_changes_to_different_parts_are_merged", "Merge changes to different parts of a card",
           ("update_card",)),
          ("test_clashing_changes_are_refused", "Refuse clashing changes and save nothing", ("update_card",)),
          ("test_an_unchecked_save_has_to_be_asked_for", "Replace a card's text unchecked only when asked",
           ("update_card",)),
          ("test_a_revision_of_anything_else_is_refused", "Refuse a revision the card never had", ("update_card",)),
          ("test_a_file_edited_outside_holder_is_merged_too", "Merge with a file edited outside Holder",
           ("get_card", "update_card")),
          ("test_merge_text_keeps_an_editor_s_typing", "Merge an editor's text with the text a save returned",
           ("merge_text", "update_card")),
          ("test_keeping_both_saves_the_new_text_and_a_copy_of_the_old",
           "Save new text and keep the version it replaces as a conflict copy, in one commit",
           ("keep_both_card_versions", "compare_conflict_copy")),
          ("test_keeping_both_replaces_only_the_version_it_names", "Refuse to replace a version the caller hasn't seen",
           ("keep_both_card_versions",)),
          ("test_keeping_both_of_the_same_text_keeps_one", "Make no copy when the text is unchanged",
           ("keep_both_card_versions",)),
      )),
    ("test_keyphrases", "test_keyphrases_match_the_reference_for_generated_texts[{transport}]",
     "Match the Python reference for generated texts, limits and lengths", ("C", "HTTP"),
     ("extract_keyphrases", "tokenize")),
    ("test_keyphrases", "test_keyphrases_merge_stems_and_show_the_usual_spelling[{transport}]",
     "Merge phrases by stem and show the most common spelling", ("C", "HTTP"), ("extract_keyphrases",)),
    ("test_keyphrases", "test_keyphrases_never_begin_or_end_with_a_stopword[{transport}]",
     "Never begin or end with a stopword, and let a repeated phrase hold its words", ("C", "HTTP"),
     ("extract_keyphrases",)),
    ("test_keyphrases", "test_keyphrases_of_markdown_point_into_the_source[{transport}]",
     "Weigh a Markdown heading, leave out code and links, and point into the source", ("C", "HTTP"),
     ("extract_keyphrases",)),
    ("test_keyphrases", "test_keyphrases_of_nothing_are_none[{transport}]",
     "Find none in empty text, stopwords, numbers or punctuation", ("C", "HTTP"), ("extract_keyphrases",)),
    *(("test_keyphrases", f"test_keyphrases_refuse_bad_requests[{{transport}}-request_fields{i}]",
       "Refuse a limit, length or language out of range, and NUL", ("C", "HTTP"), ("extract_keyphrases",))
      for i in range(6)),
    *(("test_card_keyphrases", f"test_card_keyphrases_match_the_reference[{{transport}}-{language}]",
       f"Match the Python reference with project rarity, in {language}", ("C", "HTTP"),
       ("get_card_keyphrases", "get_term_statistics", "tokenize")) for language in ("en", "fr", "None")),
    ("test_card_keyphrases", "test_card_keyphrases_favour_words_rare_in_the_project[{transport}]",
     "Rank a word rare in the project above one on every card", ("C", "HTTP"),
     ("get_card_keyphrases", "extract_keyphrases")),
    ("test_card_keyphrases", "test_card_keyphrases_refuse_missing_and_trashed_cards[{transport}]",
     "Refuse a missing project, a missing card and a trashed card", ("C", "HTTP"), ("get_card_keyphrases", "trash_card")),
    *(("test_card_keyphrases", f"test_card_keyphrases_refuse_bad_requests[{{transport}}-fields{i}]",
       "Refuse a limit, length, language or budget out of range", ("C", "HTTP"), ("get_card_keyphrases",))
      for i in range(7)),
    ("test_card_connections", "test_suggestions_match_the_reference[{transport}]",
     "Match the Python reference for tags and titles, exact first, ranked by project rarity", ("C", "HTTP"),
     ("suggest_card_connections", "get_term_statistics", "tokenize", "list_project_tags")),
    ("test_card_connections", "test_suggestions_match_the_reference_for_generated_projects[{transport}]",
     "Match the Python reference for generated projects whose tags and titles nest", ("C", "HTTP"),
     ("suggest_card_connections", "get_term_statistics", "tokenize", "list_project_tags")),
    ("test_card_connections", "test_tags_of_similar_cards_match_the_reference[{transport}]",
     "Match the Python reference for tags similar cards carry, mentioned ones first", ("C", "HTTP"),
     ("suggest_card_connections", "find_similar_cards", "add_card_tag")),
    ("test_card_connections", "test_suggestions_leave_out_linked_cards_and_keep_existing_links[{transport}]",
     "Leave out linked cards, and keep a link made meanwhile when accepting if absent", ("C", "HTTP"),
     ("suggest_card_connections", "add_card_link")),
    ("test_card_connections", "test_a_zero_budget_matches_without_counting[{transport}]",
     "With a zero budget, match without counting", ("C", "HTTP"), ("suggest_card_connections",)),
    ("test_card_connections", "test_refusals[{transport}]",
     "Refuse a missing card and a limit out of range", ("C", "HTTP"), ("suggest_card_connections",)),
    ("test_similar_cards", "test_similar_cards_match_the_reference[{transport}]",
     "Match the Python reference's scores, order and shared words", ("C", "HTTP"),
     ("find_similar_cards", "get_term_statistics", "tokenize")),
    ("test_similar_cards", "test_listed_tags_and_trashed_cards_do_not_count[{transport}]",
     "Leave out tags listed in front matter, and trashed cards", ("C", "HTTP"),
     ("find_similar_cards", "add_card_tag", "trash_card")),
    ("test_similar_cards", "test_a_zero_budget_counts_nothing[{transport}]",
     "With a zero budget and no counts, find nothing and say so", ("C", "HTTP"), ("find_similar_cards",)),
    ("test_similar_cards", "test_refusals[{transport}]",
     "Refuse a missing card and a limit out of range", ("C", "HTTP"), ("find_similar_cards",)),
    ("test_keyphrases", "test_keyphrases_take_defaults_over_http[HTTP]",
     "Take the default limit and length when left out", ("HTTP",), ("extract_keyphrases",)),
    ("test_keyphrases", "test_the_daemon_limits_keyphrase_bodies[HTTP]",
     "Refuse a body over 100,000 bytes", ("HTTP",), ("extract_keyphrases",)),
)
