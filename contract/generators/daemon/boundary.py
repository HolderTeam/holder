"""Validated runtime bindings and supported shapes for complete daemon boundaries.

Only the explicitly selected operations migrate. Public metadata comes from the
compiler result; C++ handler names, services and exception types belong here.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import Annotated, Literal

from pydantic import BaseModel, ConfigDict, StringConstraints

from compiler.ir import (
    ContractView,
    FieldView,
    HttpBindingView,
    ListType,
    LiteralType,
    MapType,
    NamedType,
    NullableType,
    OperationView,
    RecordView,
    ScalarType,
    StreamType,
    TypeRef,
)

from ..common import Unsupported

CppName = Annotated[str, StringConstraints(pattern=r"^[A-Za-z_][A-Za-z_0-9]*(::[A-Za-z_][A-Za-z_0-9]*)*$")]
Header = Annotated[str, StringConstraints(pattern=r"^api/[A-Za-z_0-9/]+\.h$")]
Service = Literal[
    "db", "secret_store", "git_ops", "uuid_v4", "events", "started_at", "host", "fts", "registry", "socket",
    "translation_jobs", "provider_sessions", "github_sharing", "device_invitations", "scripts",
    "nudge_wording", "tag_assignments",
]
SERVICE_TYPES = {
    "db": "holder::platform::Db&",
    "secret_store": "holder::privacy::SecretStore*",
    "registry": "holder::llm::RunnerRegistry*",
    "fts": "holder::index::FtsIndexer*",
    "host": "const std::optional<std::string>&",
    "started_at": "std::chrono::steady_clock::time_point",
    "events": "holder::api::support::EventService*",
    "git_ops": "holder::git::GitOps*",
    "uuid_v4": "const std::function<std::string()>&",
    "socket": "holder::api::support::RequestSocket*",
    "translation_jobs": "holder::api::TranslationPreviewJobs*",
    "provider_sessions": "holder::auth::chadjeopardy::SessionManager*",
    "github_sharing": "holder::github::GitHubSharing*",
    "device_invitations": "holder::home::DeviceInvitations*",
    "scripts": "holder::scripts::Scripts*",
    "nudge_wording": "holder::ai::NudgeWording*",
    "tag_assignments": "holder::api::TagAssignments*",
}
CORE_RECORDS = frozenset({
    "DeviceKeyOwner", "DeviceRequest", "Extraction", "NewTranslation", "ProjectStorageLocation",
})
CONSTRAINTS = ("min_length", "max_length", "pattern", "ge", "le", "gt", "lt", "format")


class BoundaryBinding(BaseModel):
    model_config = ConfigDict(extra="forbid", frozen=True)

    handler: CppName
    header: Header | None = None
    services: tuple[Service, ...]
    arguments: tuple[str, ...]
    exceptions: dict[CppName, int]
    exception_codes: dict[CppName, str] = {}
    transport_statuses: tuple[Literal[204, 503], ...] = ()
    download_headers: tuple[str, ...] = ()
    media_type: Literal[
        "application/json", "application/yaml", "text/plain", "text/event-stream",
        "text/html", "application/octet-stream", "*/*",
    ] = "application/json"
    preserve_ai_request_body: bool = False
    preserve_status_error_codes: bool = False
    fallback_error_status: Literal[400, 500] = 500
    response_mode: Literal["raw", "envelope", "stream"] = "raw"
    named_event_constructors: bool = False
    # Diagnostic wording is a backend convention; the field is supplied by the IR.
    map_value_error: str = "{field} values must be strings"
    # Legacy lookups pass opaque, percent-decoded IDs through to the project store.
    opaque_query: str | None = None
    missing_query_message: str | None = None


def bindings(contract: ContractView) -> dict[str, BoundaryBinding]:
    storage_lists = [
        operation.name for operation in contract.operations
        if (role := operation.resource_operation) is not None
        and (role.resource, role.trait, role.role) == ("ProjectStorageLocation", "standard", "list")
    ]
    if len(storage_lists) != 1:
        raise Unsupported("daemon boundary requires exactly one standard storage location list")
    location_errors = {"holder::api::LocationNotFound": 404, "holder::api::SecretStoreUnavailable": 503}
    locked_project_errors = {
        "holder::contract::KeyMissing": 409,
        "holder::contract::KeyringUnavailable": 503,
        "holder::contract::DataCorrupted": 500,
    }
    locked_project_codes = {
        "holder::contract::KeyMissing": "key_missing",
        "holder::contract::KeyringUnavailable": "keyring_unavailable",
        "holder::contract::DataCorrupted": "data_corrupted",
    }
    git_locked = "holder::model::GitLockedError"
    git_lock_codes = {git_locked: "repository_locked"}
    message_errors = {"holder::api::AiMessageNotFound": 404}
    github_errors = {
        "holder::api::GitHubForbidden": 403,
        "holder::api::GitHubNotFound": 404,
        "holder::api::GitHubConflict": 409,
        "holder::api::GitHubFailed": 502,
        "holder::api::GitHubUnavailable": 503,
    }
    home_invitation_errors = {
        "holder::api::HomeInvitationNotFound": 404,
        "holder::api::HomeInvitationConflict": 409,
        "holder::api::HomeInvitationsUnavailable": 503,
    }
    return {
        **{
            name: BoundaryBinding(
                handler=f"holder::api::{name}",
                header="api/HomeInvitations.h",
                services=("device_invitations",),
                arguments=arguments,
                exceptions={error: status for error, status in home_invitation_errors.items() if status in statuses},
                response_mode="envelope",
            )
            for name, arguments, statuses in (
                ("start_home_invitation", (), {503}),
                ("get_home_invitation", ("invitation_id",), {404, 503}),
                ("type_home_invitation_number", ("invitation_id", "request"), {404, 409, 503}),
                ("cancel_home_invitation", ("invitation_id",), {404, 503}),
            )
        },
        **{
            name: BoundaryBinding(
                handler=f"holder::api::{name}",
                header="api/GitHubSharing.h",
                services=("github_sharing", *services),
                arguments=arguments,
                exceptions={error: status for error, status in github_errors.items() if status in statuses},
                response_mode="envelope",
            )
            for name, services, arguments, statuses in (
                ("get_github_account", (), (), {503}),
                ("sign_out_of_github", (), (), {503}),
                ("start_github_sign_in", (), (), {403, 502, 503}),
                ("get_github_sign_in", (), ("attempt_id",), {404, 503}),
                ("cancel_github_sign_in", (), ("attempt_id",), {404, 503}),
                *((name, services, ("project_id", *arguments), {403, 404, 409, 502, 503}) for name, services, arguments in (
                    ("get_project_github_sharing", ("db",), ()),
                    ("list_github_contributors", ("db",), ()),
                    ("invite_github_contributor", ("db",), ("request",)),
                    ("cancel_github_invitation", ("db",), ("invitation_id", "login")),
                    ("remove_github_contributor", ("db", "fts", "git_ops"), ("account_id",)),
                    ("set_up_github_repository", ("db", "fts", "git_ops"), ()),
                    ("write_github_share_file", ("db", "fts"), ("request",)),
                    ("join_github_project", ("db",), ("request",)),
                )),
            )
        },
        **{
            name: BoundaryBinding(
                handler=f"holder::api::{name}",
                header="api/ProviderSignIn.h",
                services=("db", "provider_sessions") if name == "list_provider_plan_models" else ("provider_sessions",),
                arguments=arguments,
                exceptions={
                    "holder::api::ProviderSignInNotFound": 404,
                    "holder::api::ProviderSignInUnavailable": 503,
                    **({"holder::api::ProviderPlanUnavailable": 503}
                       if name == "list_provider_plan_models" else {}),
                    **({"holder::api::ProviderSignInConflict": 409}
                       if name == "start_provider_sign_in" else {}),
                },
                preserve_status_error_codes=True,
            )
            for name, arguments in {
                "start_provider_sign_in": ("provider", "account", "mode"),
                "get_provider_sign_in": ("provider", "attempt"),
                "cancel_provider_sign_in": ("provider", "attempt"),
                "list_provider_accounts": ("provider",),
                "list_provider_plan_models": ("provider",),
                "select_provider_account": ("provider", "account"),
                "disconnect_provider_account": ("provider", "account"),
            }.items()
        },
        "get_local_model_config": BoundaryBinding(
            handler="holder::api::get_local_model_config",
            header="api/AiLocalModelConfig.h",
            services=("db",),
            arguments=(),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "put_local_model_config": BoundaryBinding(
            handler="holder::api::put_local_model_config",
            header="api/AiLocalModelConfig.h",
            services=("db",),
            arguments=("request",),
            exceptions={},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "get_ai_project_access": BoundaryBinding(
            handler="holder::api::get_ai_project_access",
            services=("db",),
            arguments=(),
            exceptions={},
        ),
        "set_ai_project_access": BoundaryBinding(
            handler="holder::api::set_ai_project_access",
            services=("db", "tag_assignments"),
            arguments=("request",),
            exceptions={},
        ),
        "list_provider_settings": BoundaryBinding(
            handler="holder::api::list_provider_settings",
            services=("db",),
            arguments=(),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "set_provider_setting": BoundaryBinding(
            handler="holder::api::set_provider_setting",
            services=("db",),
            arguments=("request",),
            exceptions={},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_provider_setting": BoundaryBinding(
            handler="holder::api::delete_provider_setting",
            services=("db",),
            arguments=("provider",),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "list_provider_credentials": BoundaryBinding(
            handler="holder::api::list_provider_credentials",
            services=("db",),
            arguments=(),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "upsert_provider_credential": BoundaryBinding(
            handler="holder::api::upsert_provider_credential",
            services=("db", "secret_store"),
            arguments=("request",),
            header="api/ProviderCredentials.h",
            exceptions={
                "holder::api::ProviderCredentialSecretFailure": 503,
                "holder::api::SecretStoreUnavailable": 503,
            },
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_provider_credential": BoundaryBinding(
            handler="holder::api::delete_provider_credential",
            services=("db", "secret_store"),
            arguments=("provider",),
            header="api/ProviderCredentials.h",
            exceptions={
                "holder::api::ProviderCredentialSecretFailure": 503,
                "holder::api::SecretStoreUnavailable": 503,
            },
            preserve_status_error_codes=True,
        ),
        "get_ai_provider_catalog": BoundaryBinding(
            handler="holder::api::get_ai_provider_catalog",
            header="api/AiProviderCatalog.h",
            services=("db",),
            arguments=(),
            exceptions={"holder::api::AiProviderCatalogMissing": 400},
            preserve_status_error_codes=True,
        ),
        "get_ai_nudges": BoundaryBinding(
            handler="holder::api::get_ai_nudges",
            services=("db",),
            arguments=("project_id", "card_id"),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "post_ai_nudges_evaluate": BoundaryBinding(
            handler="holder::api::post_ai_nudges_evaluate",
            services=("db", "nudge_wording"),
            arguments=("candidate",),
            exceptions={},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "post_ai_nudges_nudge_id_dismiss": BoundaryBinding(
            handler="holder::api::post_ai_nudges_nudge_id_dismiss",
            header="api/AiNudges.h",
            services=("db",),
            arguments=("nudge_id",),
            exceptions={"holder::api::AiNudgeNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "get_pull_status": BoundaryBinding(
            handler="holder::api::get_pull_status",
            header="api/RunnerPull.h",
            services=("registry",),
            arguments=("runner_id", "job_id"),
            exceptions={"holder::api::RunnerNotConfigured": 404, "holder::api::PullJobNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "post_ai_runner_pull": BoundaryBinding(
            handler="holder::api::post_ai_runner_pull",
            header="api/RunnerPull.h",
            services=("registry",),
            arguments=("request",),
            exceptions={"holder::api::RunnerNotConfigured": 404, "holder::api::RunnerUnavailable": 503},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "get_ai_runner_pull_job_id_events": BoundaryBinding(
            handler="holder::api::get_ai_runner_pull_job_id_events",
            header="api/RunnerPull.h",
            services=("registry", "events"),
            arguments=("runner_id", "last_event_id", "job_id"),
            exceptions={"holder::api::RunnerNotConfigured": 404, "holder::api::PullJobNotFound": 404},
            response_mode="stream",
            media_type="text/event-stream",
            transport_statuses=(204, 503),
            preserve_status_error_codes=True,
        ),
        "get_ai_runners": BoundaryBinding(
            handler="holder::api::get_ai_runners",
            services=("registry",),
            arguments=(),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "get_ai_runner": BoundaryBinding(
            handler="holder::api::get_ai_runner",
            header="api/AiRunnerRead.h",
            services=("registry",),
            arguments=("runner_id",),
            exceptions={"holder::api::AiRunnerNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "post_ai_runners": BoundaryBinding(
            handler="holder::api::post_ai_runners",
            header="api/AiRunnerWrite.h",
            services=("db", "registry", "uuid_v4"),
            arguments=("request",),
            exceptions={},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "patch_ai_runners_runner_id": BoundaryBinding(
            handler="holder::api::patch_ai_runners_runner_id",
            header="api/AiRunnerWrite.h",
            services=("db", "registry"),
            arguments=("runner_id", "request"),
            exceptions={"holder::api::AiRunnerNotFound": 404},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_ai_runners_runner_id": BoundaryBinding(
            handler="holder::api::delete_ai_runners_runner_id",
            header="api/AiRunnerWrite.h",
            services=("db", "registry"),
            arguments=("runner_id",),
            exceptions={"holder::api::AiRunnerNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "post_ai_runners_runner_id_retry": BoundaryBinding(
            handler="holder::api::post_ai_runners_runner_id_retry",
            header="api/AiRunnerWrite.h",
            services=("registry",),
            arguments=("runner_id",),
            exceptions={"holder::api::AiRunnerNotFound": 404, "holder::api::AiRunnerNotConfigured": 404},
            preserve_status_error_codes=True,
        ),
        "get_ai_status": BoundaryBinding(
            handler="holder::api::get_ai_status",
            services=("db", "registry"),
            arguments=(),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "get_ai_capabilities": BoundaryBinding(
            handler="holder::api::get_ai_capabilities",
            services=("db", "registry"),
            arguments=("runner_id",),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "get_ai_threads": BoundaryBinding(
            handler="holder::api::get_ai_threads",
            services=("db",),
            arguments=("project_id",),
            exceptions=locked_project_errors,
            exception_codes=locked_project_codes,
            preserve_status_error_codes=True,
        ),
        "get_ai_thread": BoundaryBinding(
            handler="holder::api::get_ai_thread",
            header="api/AiThreadRead.h",
            services=("db",),
            arguments=("thread_id",),
            exceptions={"holder::api::AiThreadNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "post_ai_threads": BoundaryBinding(
            handler="holder::api::post_ai_threads",
            header="api/AiThreadWrite.h",
            services=("db", "uuid_v4"),
            arguments=("request",),
            exceptions={"holder::model::ConflictError": 409, git_locked: 409, **locked_project_errors},
            exception_codes={**git_lock_codes, **locked_project_codes},
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "patch_ai_threads_thread_id": BoundaryBinding(
            handler="holder::api::patch_ai_threads_thread_id",
            header="api/AiThreadRead.h",
            services=("db",),
            arguments=("thread_id", "request"),
            exceptions={"holder::api::AiThreadNotFound": 404, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_ai_threads_thread_id": BoundaryBinding(
            handler="holder::api::delete_ai_threads_thread_id",
            header="api/AiThreadRead.h",
            services=("db",),
            arguments=("thread_id",),
            exceptions={"holder::api::AiThreadNotFound": 404, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_status_error_codes=True,
        ),
        "get_ai_messages": BoundaryBinding(
            handler="holder::api::get_ai_messages",
            header="api/AiMessageRead.h",
            services=("db", "fts"),
            arguments=("thread_id", "include_deleted"),
            exceptions={},
            preserve_status_error_codes=True,
            missing_query_message="missing thread_id",
        ),
        "get_ai_message": BoundaryBinding(
            handler="holder::api::get_ai_message",
            header="api/AiMessageRead.h",
            services=("db", "fts"),
            arguments=("message_id",),
            exceptions=message_errors,
            preserve_status_error_codes=True,
        ),
        "get_ai_message_links": BoundaryBinding(
            handler="holder::api::get_ai_message_links",
            header="api/AiMessageRead.h",
            services=("db", "fts"),
            arguments=("message_id", "include_deleted"),
            exceptions=message_errors,
            preserve_status_error_codes=True,
        ),
        "get_ai_message_backlinks": BoundaryBinding(
            handler="holder::api::get_ai_message_backlinks",
            header="api/AiMessageRead.h",
            services=("db", "fts"),
            arguments=("message_id", "include_deleted"),
            exceptions=message_errors,
            preserve_status_error_codes=True,
        ),
        "post_ai_messages": BoundaryBinding(
            handler="holder::api::post_ai_messages",
            header="api/AiMessageWrite.h",
            services=("db", "fts", "uuid_v4"),
            arguments=("request",),
            exceptions={"holder::model::ConflictError": 409, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "patch_ai_messages_message_id": BoundaryBinding(
            handler="holder::api::patch_ai_messages_message_id",
            header="api/AiMessageWrite.h",
            services=("db", "fts"),
            arguments=("message_id", "request"),
            exceptions={**message_errors, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_ai_messages_message_id": BoundaryBinding(
            handler="holder::api::delete_ai_messages_message_id",
            header="api/AiMessageWrite.h",
            services=("db", "fts"),
            arguments=("message_id",),
            exceptions={**message_errors, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_status_error_codes=True,
        ),
        "post_ai_messages_message_id_restore": BoundaryBinding(
            handler="holder::api::post_ai_messages_message_id_restore",
            header="api/AiMessageWrite.h",
            services=("db", "fts"),
            arguments=("message_id",),
            exceptions={**message_errors, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_status_error_codes=True,
        ),
        "post_ai_messages_capture": BoundaryBinding(
            handler="holder::api::post_ai_messages_capture",
            header="api/AiMessageWrite.h",
            services=("db", "fts", "uuid_v4"),
            arguments=("request",),
            exceptions={"holder::api::AiCaptureNotFound": 404, "holder::model::ConflictError": 409, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "post_ai_messages_message_id_links": BoundaryBinding(
            handler="holder::api::post_ai_messages_message_id_links",
            header="api/AiMessageWrite.h",
            services=("db", "fts"),
            arguments=("message_id", "request"),
            exceptions={**message_errors, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "delete_ai_messages_message_id_links": BoundaryBinding(
            handler="holder::api::delete_ai_messages_message_id_links",
            header="api/AiMessageWrite.h",
            services=("db", "fts"),
            arguments=("message_id", "request"),
            exceptions={**message_errors, git_locked: 409},
            exception_codes=git_lock_codes,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        **{
            f"{action}_ai_{kind}": BoundaryBinding(
                handler=f"holder::api::{action}_ai_{kind}",
                header="api/AiRuns.h",
                services=(
                    ("db", "fts", "git_ops", "registry", "secret_store", "provider_sessions", "tag_assignments")
                    if action in ("preview", "run") else ("db", "tag_assignments")
                ),
                arguments=arguments,
                exceptions={},
            )
            for kind in ("tags", "links", "summaries")
            for action, arguments in (
                ("preview", ("request",)),
                ("get", ()),
                ("run", ("assignment_id", "request")),
                ("stop", ("assignment_id", "request")),
            )
        },
        "get_ai_assignments": BoundaryBinding(
            handler="holder::api::get_ai_assignments",
            header="api/AiRuns.h",
            services=("db", "tag_assignments"),
            arguments=("project_id", "cursor"),
            exceptions={},
        ),
        "undo_ai_assignment": BoundaryBinding(
            handler="holder::api::undo_ai_assignment",
            header="api/AiRuns.h",
            services=("db", "fts", "git_ops", "tag_assignments"),
            arguments=("assignment_id", "request"),
            exceptions={},
        ),
        "decide_ai_plan": BoundaryBinding(
            handler="holder::api::decide_ai_plan",
            header="api/AiRuns.h",
            services=("db", "fts", "git_ops"),
            arguments=("run_id", "request"),
            exceptions={},
        ),
        "decide_ai_connections": BoundaryBinding(
            handler="holder::api::decide_ai_connections",
            header="api/AiRuns.h",
            services=("db", "fts", "git_ops"),
            arguments=("run_id", "request"),
            exceptions={},
        ),
        "decide_ai_edit": BoundaryBinding(
            handler="holder::api::decide_ai_edit",
            header="api/AiRuns.h",
            services=("db", "fts", "git_ops"),
            arguments=("run_id", "request"),
            exceptions={},
        ),
        "decide_ai_cards": BoundaryBinding(
            handler="holder::api::decide_ai_cards",
            header="api/AiRuns.h",
            services=("db", "fts", "git_ops"),
            arguments=("run_id", "request"),
            exceptions={},
        ),
        "get_ai_runs": BoundaryBinding(
            handler="holder::api::get_ai_runs",
            header="api/AiRuns.h",
            services=("db",),
            arguments=("project_id", "thread_id"),
            exceptions={},
            preserve_status_error_codes=True,
        ),
        "get_ai_run": BoundaryBinding(
            handler="holder::api::get_ai_run",
            header="api/AiRuns.h",
            services=("db",),
            arguments=("run_id",),
            exceptions={"holder::api::AiRunNotFound": 404},
            preserve_status_error_codes=True,
        ),
        "post_ai_runs": BoundaryBinding(
            handler="holder::api::post_ai_runs",
            header="api/AiRuns.h",
            services=("socket", "db", "fts", "secret_store", "registry", "uuid_v4", "events", "provider_sessions"),
            arguments=("request",),
            exception_codes=git_lock_codes,
            exceptions={
                git_locked: 409,
                "holder::api::AiRunUnavailable": 503,
                "holder::api::SecretStoreUnavailable": 503,
            },
            response_mode="stream",
            media_type="text/event-stream",
            named_event_constructors=True,
            preserve_ai_request_body=True,
            preserve_status_error_codes=True,
        ),
        "get_ai_runs_run_id_events": BoundaryBinding(
            handler="holder::api::get_ai_runs_run_id_events",
            header="api/AiRuns.h",
            services=("db", "events"),
            arguments=("last_event_id", "run_id"),
            exceptions={"holder::api::AiRunNotFound": 404},
            response_mode="stream",
            media_type="text/event-stream",
            named_event_constructors=True,
            transport_statuses=(204, 503),
            preserve_status_error_codes=True,
        ),
        "get_openapi_yaml": BoundaryBinding(
            handler="holder::api::download_openapi_yaml",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={},
            media_type="application/yaml",
        ),
        "get_openapi_json": BoundaryBinding(
            handler="holder::api::download_openapi_json",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={},
        ),
        "get_ai_catalog_yaml": BoundaryBinding(
            handler="holder::api::download_ai_catalog_yaml",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={"holder::api::StaticFileNotFound": 404},
            media_type="application/yaml",
        ),
        "get_ai_catalog_json": BoundaryBinding(
            handler="holder::api::download_ai_catalog_json",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={"holder::api::StaticFileNotFound": 404},
        ),
        "get_git_providers_yaml": BoundaryBinding(
            handler="holder::api::download_git_providers_yaml",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={"holder::api::StaticFileNotFound": 404},
            media_type="application/yaml",
        ),
        "get_git_providers_json": BoundaryBinding(
            handler="holder::api::download_git_providers_json",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={"holder::api::StaticFileNotFound": 404},
        ),
        "get_docs": BoundaryBinding(
            handler="holder::api::get_docs",
            header="api/StaticFiles.h",
            services=(),
            arguments=(),
            exceptions={"holder::api::StaticFileNotFound": 404},
            media_type="text/html",
        ),
        "get_docs_file": BoundaryBinding(
            handler="holder::api::get_docs_file",
            header="api/StaticFiles.h",
            services=(),
            arguments=("file",),
            exceptions={"holder::api::StaticFileNotFound": 404},
            media_type="*/*",
        ),
        "get_alive": BoundaryBinding(
            handler="holder::api::check_alive",
            header="api/Alive.h",
            services=(),
            arguments=(),
            exceptions={},
        ),
        "get_ping": BoundaryBinding(
            handler="holder::api::get_ping",
            header="api/Ping.h",
            services=(),
            arguments=(),
            exceptions={},
            media_type="text/plain",
        ),
        "get_health": BoundaryBinding(
            handler="holder::api::get_health",
            header="api/Health.h",
            services=("db", "started_at"),
            arguments=(),
            exceptions={},
        ),
        "post_bye": BoundaryBinding(
            handler="holder::api::say_goodbye",
            header="api/Bye.h",
            services=(),
            arguments=(),
            exceptions={},
        ),
        "authorize_google_drive_location": BoundaryBinding(
            handler="holder::api::post_locations_location_id_oauth_google_drive_authorize",
            header="api/GoogleDriveOAuth.h",
            services=("db", "host"),
            arguments=("location_id",),
            exceptions={"std::runtime_error": 400},
        ),
        "finish_google_drive_location": BoundaryBinding(
            handler="holder::api::get_locations_location_id_oauth_google_drive_callback",
            header="api/GoogleDriveOAuth.h",
            services=("db", "secret_store", "git_ops", "host"),
            arguments=("location_id", "code", "state", "error"),
            exceptions={},
            media_type="text/html",
        ),
        "get_resource_asset_content": BoundaryBinding(
            handler="holder::api::get_resources_resource_id_assets_asset_id_content",
            header="api/AssetContent.h",
            services=("db", "secret_store", "git_ops", "uuid_v4"),
            arguments=("resource_id", "asset_id", "placement_id"),
            exceptions={
                "holder::api::support::StorageBadRequest": 400,
                "holder::api::AssetContentNotFound": 404,
                "holder::api::support::StorageConflict": 409,
                "holder::api::support::StorageBindingRequired": 409,
                "holder::api::support::StorageIntegrityFailed": 422,
                "holder::api::support::StorageGatewayFailure": 502,
                "holder::api::support::StorageUnavailable": 503,
                "holder::api::support::StorageCapacityExceeded": 507,
            },
            media_type="application/octet-stream",
            fallback_error_status=400,
            download_headers=("Content-Type", "Content-Disposition"),
        ),
        "download_recovery_snapshot": BoundaryBinding(
            handler="holder::api::download_recovery_snapshot",
            services=("db", "fts", "secret_store", "git_ops", "uuid_v4"),
            arguments=("project_id", "stream"),
            exceptions={
                "holder::contract::NotFound": 404,
                "holder::contract::KeyMissing": 409,
                "holder::contract::KeyringUnavailable": 503,
                "holder::contract::DataCorrupted": 500,
                "std::length_error": 413,
            },
            exception_codes={
                "holder::contract::KeyMissing": "key_missing",
                "holder::contract::KeyringUnavailable": "keyring_unavailable",
                "holder::contract::DataCorrupted": "data_corrupted",
                "std::length_error": "snapshot_too_large",
            },
            media_type="application/octet-stream",
        ),
        "put_location_binding": BoundaryBinding(
            handler="holder::api::put_locations_location_id_binding",
            header="api/LocationWrite.h",
            services=("db", "secret_store"),
            arguments=("location_id", "request"),
            exceptions=location_errors,
            map_value_error="binding {field} must be strings",
        ),
        storage_lists[0]: BoundaryBinding(
            handler="holder::api::get_locations",
            header="api/LocationRead.h",
            services=("db", "secret_store"),
            arguments=("project_id",),
            exceptions=locked_project_errors,
            exception_codes=locked_project_codes,
        ),
        "put_preferred_location": BoundaryBinding(
            handler="holder::api::put_locations_preferred",
            header="api/LocationWrite.h",
            services=("db", "secret_store"),
            arguments=("request",),
            exceptions=location_errors,
        ),
        "delete_location_binding": BoundaryBinding(
            handler="holder::api::delete_locations_location_id_binding",
            header="api/LocationWrite.h",
            services=("db", "secret_store"),
            arguments=("location_id",),
            exceptions=location_errors,
        ),
        "test_location": BoundaryBinding(
            handler="holder::api::post_locations_location_id_test",
            header="api/LocationWrite.h",
            services=("db", "secret_store", "uuid_v4"),
            arguments=("location_id",),
            exceptions={
                **location_errors,
                "holder::api::support::StorageBadRequest": 400,
                "holder::api::support::StorageConflict": 409,
                "holder::api::support::StorageBindingRequired": 409,
                "holder::api::support::StorageIntegrityFailed": 422,
                "holder::api::support::StorageGatewayFailure": 502,
                "holder::api::support::StorageUnavailable": 503,
                "holder::api::support::StorageCapacityExceeded": 507,
            },
        ),
        "get_event_cursor": BoundaryBinding(
            handler="holder::api::get_events_cursor",
            header="api/EventCursor.h",
            services=("db", "events"),
            arguments=("project_id",),
            exceptions={
                "holder::api::EventCursorProjectNotFound": 404,
                "holder::api::ChangeFeedUnavailable": 503,
                "holder::api::ProjectUnavailable": 503,
            },
        ),
        "stream_changes": BoundaryBinding(
            handler="holder::api::get_events",
            header="api/EventCursor.h",
            services=("db", "events"),
            arguments=("project_id", "last_revision", "last_event_id"),
            response_mode="stream",
            media_type="text/event-stream",
            opaque_query="project_id",
            exceptions={
                "holder::api::EventCursorProjectNotFound": 404,
                "holder::api::ChangeFeedUnavailable": 503,
                "holder::api::ProjectUnavailable": 503,
            },
        ),
        "start_asset_import": BoundaryBinding(
            handler="holder::api::post_imports",
            header="api/AssetImportWrite.h",
            services=("db", "secret_store", "git_ops", "uuid_v4"),
            arguments=("request",),
            exceptions={
                "holder::api::AssetImportLocationNotFound": 404,
                "holder::api::support::StorageBindingRequired": 409,
                "holder::api::AssetImportUnavailable": 501,
                "holder::api::SecretStoreUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "get_asset_import_job": BoundaryBinding(
            handler="holder::api::get_import_job",
            header="api/AssetImportRead.h",
            services=(),
            arguments=("job_id",),
            exceptions={"holder::api::AssetImportJobNotFound": 404},
            response_mode="envelope",
        ),
        **{
            name: BoundaryBinding(
                handler=f"holder::api::{name}",
                header="api/ScriptPythonRoutes.h",
                services=("scripts",),
                arguments=(),
                exceptions=exceptions,
                response_mode="envelope",
            )
            for name, exceptions in (
                ("get_script_python", {}),
                ("install_script_python", {"holder::scripts::PythonUnavailable": 503}),
                ("cancel_script_python_install", {}),
                ("remove_script_python", {
                    "holder::scripts::PythonBusy": 409, "holder::scripts::PythonUnavailable": 503,
                }),
            )
        },
        **{
            name: BoundaryBinding(
                handler=f"holder::api::{name}",
                header="api/ScriptRoutes.h",
                services=services,
                arguments=arguments,
                exceptions={f"holder::scripts::{error}": status for error, status in exceptions.items()},
                response_mode="envelope",
            )
            for name, services, arguments, exceptions in (
                ("list_scripts", ("db", "scripts"), ("project_id",), {"ScriptNotFound": 404, "ScriptUnavailable": 503}),
                ("get_script", ("db", "scripts"), ("project_id", "card_id"), {"ScriptNotFound": 404, "ScriptUnavailable": 503}),
                ("allow_script", ("db", "scripts"), ("project_id", "card_id", "permission"), {
                    "ScriptNotFound": 404, "ScriptBusy": 409, "ScriptUnavailable": 503,
                }),
                ("forbid_script", ("db", "scripts"), ("project_id", "card_id"), {"ScriptNotFound": 404, "ScriptUnavailable": 503}),
                ("run_script", ("db", "scripts"), ("project_id", "card_id"), {
                    "ScriptNotAllowed": 403, "ScriptNotFound": 404, "ScriptBusy": 409, "ScriptUnavailable": 503,
                }),
                ("get_script_run", ("scripts",), ("run_id",), {"ScriptNotFound": 404}),
                ("stop_script_run", ("scripts",), ("run_id",), {"ScriptNotFound": 404}),
            )
        },
        "list_ocr_packs": BoundaryBinding(
            handler="holder::api::list_ocr_packs",
            header="api/OcrPacks.h",
            services=(),
            arguments=(),
            exceptions={},
            response_mode="envelope",
        ),
        "install_ocr_pack": BoundaryBinding(
            handler="holder::api::install_ocr_pack",
            header="api/OcrPacks.h",
            services=(),
            arguments=("pack_id",),
            exceptions={
                "holder::api::OcrPackNotFound": 404,
                "holder::api::OcrPackConflict": 409,
                "holder::api::OcrPackUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "list_translation_packs": BoundaryBinding(
            handler="holder::api::list_translation_packs",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=(),
            exceptions={},
            response_mode="envelope",
        ),
        "install_translation_pack": BoundaryBinding(
            handler="holder::api::install_translation_pack",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=("pack_id",),
            exceptions={
                "holder::api::TranslationPreviewNotFound": 404,
                "holder::api::TranslationPreviewUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "get_translation_gpu_settings": BoundaryBinding(
            handler="holder::api::get_translation_gpu_settings",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=(),
            exceptions={},
        ),
        "set_translation_gpu_enabled": BoundaryBinding(
            handler="holder::api::set_translation_gpu_enabled",
            header="api/TranslationPreviewRoutes.h",
            services=("db", "translation_jobs"),
            arguments=("request",),
            exceptions={},
        ),
        "get_primary_translation_language": BoundaryBinding(
            handler="holder::api::get_primary_translation_language",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=(),
            exceptions={},
        ),
        "set_primary_translation_language": BoundaryBinding(
            handler="holder::api::set_primary_translation_language",
            header="api/TranslationPreviewRoutes.h",
            services=("db", "translation_jobs"),
            arguments=("request",),
            exceptions={},
        ),
        "set_project_translation_language": BoundaryBinding(
            handler="holder::api::set_project_translation_language",
            header="api/TranslationPreviewRoutes.h",
            services=("db", "translation_jobs"),
            arguments=("project_id", "request"),
            exceptions={"holder::api::TranslationPreviewNotFound": 404},
            response_mode="envelope",
        ),
        "get_automatic_pdf_translation_needs": BoundaryBinding(
            handler="holder::api::get_automatic_pdf_translation_needs",
            header="api/TranslationPreviewRoutes.h",
            services=("db", "translation_jobs"),
            arguments=("project_id", "extraction_id"),
            exceptions={"holder::api::TranslationPreviewNotFound": 404},
            response_mode="envelope",
        ),
        "start_translation_preview": BoundaryBinding(
            handler="holder::api::start_translation_preview",
            header="api/TranslationPreviewRoutes.h",
            services=("db", "translation_jobs"),
            arguments=("project_id", "request"),
            exceptions={
                "holder::api::TranslationPreviewNotFound": 404,
                "holder::api::TranslationPreviewUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "get_translation_preview_job": BoundaryBinding(
            handler="holder::api::get_translation_preview_job",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=("project_id", "job_id"),
            exceptions={"holder::api::TranslationPreviewNotFound": 404},
            response_mode="envelope",
        ),
        "discard_translation_preview": BoundaryBinding(
            handler="holder::api::discard_translation_preview",
            header="api/TranslationPreviewRoutes.h",
            services=("translation_jobs",),
            arguments=("project_id", "job_id"),
            exceptions={},
            response_mode="envelope",
        ),
        "preview_pdf_extraction": BoundaryBinding(
            handler="holder::api::preview_pdf_extraction",
            header="api/ExtractionPreview.h",
            services=("db", "secret_store", "git_ops", "uuid_v4"),
            arguments=("project_id", "resource_id", "asset_id", "extraction_id", "ocr_language"),
            exceptions={
                "holder::api::ExtractionNotFound": 404,
                "holder::api::ExtractionConflict": 409,
                "holder::api::ExtractionUnprocessable": 422,
                "holder::api::ExtractionUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "save_pdf_extraction_preview": BoundaryBinding(
            handler="holder::api::save_pdf_extraction_preview",
            header="api/ExtractionPreview.h",
            services=("db", "git_ops"),
            arguments=("project_id", "preview_id", "decision"),
            exceptions={
                "holder::api::ExtractionNotFound": 404,
                "holder::api::ExtractionConflict": 409,
                "holder::api::ExtractionUnprocessable": 422,
                "holder::api::ExtractionUnavailable": 503,
            },
            response_mode="envelope",
        ),
        "discard_pdf_extraction_preview": BoundaryBinding(
            handler="holder::api::discard_pdf_extraction_preview",
            header="api/ExtractionPreview.h",
            services=(),
            arguments=("project_id", "preview_id"),
            exceptions={},
            response_mode="envelope",
        ),
    }


@dataclass(frozen=True)
class BoundaryRoute:
    operation: OperationView
    http: HttpBindingView
    runtime: BoundaryBinding


class BoundaryPlan:
    """Validate selected routes once before emitting types, codecs or dispatch."""

    def __init__(self, contract: ContractView, runtime: dict[str, BoundaryBinding] | None = None):
        self.contract = contract
        declared = bindings(contract)
        runtime = declared if runtime is None else runtime
        if runtime.keys() != declared.keys():
            raise Unsupported(
                f"daemon boundary bindings differ: missing={sorted(declared.keys() - runtime.keys())}, "
                f"unexpected={sorted(runtime.keys() - declared.keys())}"
            )
        self.routes: list[BoundaryRoute] = []
        self.records: list[RecordView] = []
        self._done: set[str] = set()
        self._active: set[str] = set()
        for name, wiring in runtime.items():
            operations = [operation for operation in contract.operations if operation.name == name]
            http = [binding for binding in contract.http if binding.operation == name]
            if len(operations) != 1 or not operations[0].daemon_only or len(http) != 1:
                raise Unsupported(f"{name}: complete daemon boundary requires one daemon-only HTTP operation")
            operation, binding = operations[0], http[0]
            stream = wiring.response_mode == "stream"
            media_type = wiring.media_type
            text = media_type == "text/plain"
            html = media_type == "text/html"
            binary = media_type in {"application/octet-stream", "*/*"}
            document_kind = {"application/json": "json", "application/yaml": "string"}.get(media_type)
            document = binding.raw_schema == {} and self.resolve(operation.returns).kind == document_kind
            if wiring.transport_statuses and not stream:
                raise Unsupported(f"{name}: transport statuses require a streamed response")
            if wiring.named_event_constructors and not stream:
                raise Unsupported(f"{name}: named event constructors require a streamed response")
            if binding.response_mode != wiring.response_mode or binding.response_media_type != media_type:
                raise Unsupported(f"{name}: complete daemon boundary requires a {wiring.response_mode} {media_type} response")
            if (
                (not stream and (binding.headers or binding.sse_events))
                or binding.created_when
                or (binding.raw_schema is not None and not document)
            ):
                raise Unsupported(f"{name}: unsupported daemon boundary HTTP metadata")
            parameter_names = [parameter.name for parameter in operation.parameters]
            if len(wiring.arguments) != len(set(wiring.arguments)) or set(wiring.arguments) != set(parameter_names):
                raise Unsupported(f"{name}: runtime argument inventory differs from the declaration")
            if len(wiring.services) != len(set(wiring.services)):
                raise Unsupported(f"{name}: duplicate runtime service")
            if not wiring.exception_codes.keys() <= wiring.exceptions.keys():
                raise Unsupported(f"{name}: a coded error requires a runtime exception binding")
            if wiring.preserve_ai_request_body and binding.body is None:
                raise Unsupported(f"{name}: AI request-body compatibility requires a request body")
            body_names = {binding.body} if binding.body else set()
            if set(parameter_names) != set(binding.path_parameters) | set(binding.query) | set(binding.headers) | body_names:
                raise Unsupported(f"{name}: every parameter must be in the path, query, headers, or body")
            if wiring.opaque_query is not None and wiring.opaque_query not in binding.query:
                raise Unsupported(f"{name}: opaque lookup must be a query parameter")
            for parameter in operation.parameters:
                ref = self.resolve(parameter.type)
                if parameter.name == wiring.opaque_query and not (
                    isinstance(ref, NullableType) and self.resolve(ref.value).kind == "string"
                    and ref.min_length in {None, 1} and ref.max_length is None
                    and all(getattr(self.resolve(ref.value), key) is None for key in CONSTRAINTS)
                ):
                    raise Unsupported(f"{name}: opaque lookup supports only optional non-empty text")
                if parameter.name == binding.body:
                    if not isinstance(ref, NamedType):
                        raise Unsupported(f"{name}: body must be a required named record")
                    if "default" in parameter.model_fields_set and not (
                        parameter.default is None and wiring.preserve_ai_request_body
                        and all(field.omittable for field in self.fields(self.contract.record(ref.name)))
                    ):
                        raise Unsupported(f"{name}: optional daemon body must have only omittable fields")
                elif (
                    parameter.name in (*binding.query, *binding.headers) and isinstance(ref, NullableType)
                    and "default" in parameter.model_fields_set and parameter.default is None
                    and self.resolve(ref.value).kind == "string"
                ):
                    inner = self.resolve(ref.value)
                    if parameter.name in binding.query and inner.pattern is not None:
                        inner = inner.model_copy(update={"pattern": None})
                    self.reach(inner)
                    if parameter.name in binding.headers and any(
                        getattr(ref, key) is not None or getattr(inner, key) is not None for key in CONSTRAINTS
                    ):
                        raise Unsupported(f"{name}: unsupported nullable header constraint")
                    if any(getattr(ref, key) is not None for key in CONSTRAINTS if key not in {"min_length", "max_length"}):
                        raise Unsupported(f"{name}: unsupported nullable query constraint")
                    continue
                elif parameter.name in binding.query and ref.kind == "bool" and type(parameter.default) is bool:
                    pass
                elif (
                    parameter.name in binding.query and isinstance(ref, LiteralType)
                    and ref.values == [0, 1]
                    and "default" in parameter.model_fields_set and parameter.default is None
                ):
                    # The legacy API uses optional integer flags, with distinct wire values 0 and 1.
                    if any(getattr(ref, key) is not None for key in CONSTRAINTS):
                        raise Unsupported(f"{name}: unsupported binary query flag constraint")
                    continue
                elif ref.kind != "string" or "default" in parameter.model_fields_set:
                    raise Unsupported(f"{name}: path and query parameters must be required strings")
                self.reach(parameter.type)
                if (
                    parameter.name == binding.body and self.contract.record(ref.name).open
                    and not wiring.preserve_ai_request_body
                ):
                    raise Unsupported(f"{name}: open daemon request records need an explicit compatibility review")
            if stream:
                if not isinstance(operation.returns, StreamType) or not binding.sse_events:
                    raise Unsupported(f"{name}: streamed boundary needs named events")
                if len(binding.headers) > 1:
                    raise Unsupported(f"{name}: streamed boundary supports at most one optional text header")
                for event in binding.sse_events.values():
                    self.reach(NamedType(kind="named", name=event.name))
            elif document:
                expected_kind = "string" if media_type == "application/yaml" else "json"
                if self.resolve(operation.returns).kind != expected_kind or wiring.response_mode != "raw":
                    raise Unsupported(f"{name}: document boundary needs a raw {expected_kind} response")
            elif html or binary:
                expected_kind = "bytes" if binary else "string"
                if self.resolve(operation.returns).kind != expected_kind or wiring.response_mode != "raw":
                    raise Unsupported(f"{name}: hosted {media_type} boundary needs a raw {expected_kind} response")
            elif text:
                result = self.resolve(operation.returns)
                if not isinstance(result, LiteralType) or not result.values or wiring.response_mode != "raw":
                    raise Unsupported(f"{name}: plain text boundary needs a raw string literal")
                self.reach(result)
            else:
                if not isinstance(self.resolve(operation.returns), NamedType):
                    raise Unsupported(f"{name}: response must be a named record")
                self.reach(operation.returns)
            if contract.openapi is None:
                raise Unsupported(f"{name}: the compiler's OpenAPI artifact is required")
            endpoint = contract.openapi["paths"][binding.path][binding.method.lower()]
            responses = endpoint["responses"]
            success = responses.get(str(binding.status), {}).get("content", {})
            if stream:
                headers = [item for item in endpoint.get("parameters", ()) if item["in"] == "header"]
                if len(headers) != len(binding.headers) or any(header.get("required") is not False for header in headers):
                    raise Unsupported(f"{name}: missing optional stream header alias")
                schema = success.get(media_type, {}).get("schema", {})
                items = schema.get("anyOf", [schema])
                if success.keys() != {media_type} or {item.get("$ref") for item in items} != {
                    f"#/components/schemas/{event.name}" for event in binding.sse_events.values()
                }:
                    raise Unsupported(f"{name}: stream event schema differs from the declaration")
            elif html or binary or document:
                if success != {media_type: {"schema": {"type": "string"}}}:
                    raise Unsupported(f"{name}: raw {media_type} response schema differs from the declaration")
                if binary:
                    headers = responses[str(binding.status)].get("headers", {})
                    if headers.keys() != set(wiring.download_headers) or any(
                        header.get("schema") != {"type": "string"} for header in headers.values()
                    ):
                        raise Unsupported(f"{name}: download response headers differ from the runtime binding")
            elif text:
                schema = success.get(media_type, {}).get("schema", {})
                result = self.resolve(operation.returns)
                if success.keys() != {media_type} or schema.get("type") != "string" or schema.get("enum") != result.values:
                    raise Unsupported(f"{name}: plain text response schema differs from the declaration")
            else:
                schema = dict(success.get("application/json", {}).get("schema", {}))
                if schema.get("type") == "string" and "$ref" in schema:
                    schema.pop("type")  # FastAPI inherits the raw response class's schema hint.
                data_schema = {"$ref": f"#/components/schemas/{self.resolve(operation.returns).name}"}
                if wiring.response_mode == "envelope":
                    response_ref = schema.get("$ref", "").removeprefix("#/components/schemas/")
                    envelope = contract.openapi["components"]["schemas"].get(response_ref, {})
                    properties = envelope.get("properties", {})
                    matches_response = (
                        envelope.get("type") == "object"
                        and set(envelope.get("required", ())) == {"ok", "data"}
                        and properties.keys() == {"ok", "data"}
                        and properties["ok"].get("type") == "boolean"
                        and properties["ok"].get("const") is True
                        and properties["data"] == data_schema
                    )
                else:
                    matches_response = schema == data_schema
                if success.keys() != {"application/json"} or not matches_response:
                    raise Unsupported(f"{name}: success schema differs from the declared response record")
            if 204 in wiring.transport_statuses:
                response = responses.get("204")
                if response is None or response.get("content"):
                    raise Unsupported(f"{name}: stream completion needs a declared empty 204 response")
            error_statuses = {400, 500, *wiring.exceptions.values(), *wiring.transport_statuses} - {204}
            supported = {str(status) for status in (binding.status, *error_statuses, *wiring.transport_statuses)}
            for status, response in responses.items():
                schema = response.get("content", {}).get("application/json", {}).get("schema", {})
                if status == "422" and schema == {"$ref": "#/components/schemas/HTTPValidationError"}:
                    continue  # The daemon answers malformed requests with its declared 400.
                if status not in supported:
                    raise Unsupported(f"{name}: response status {status} has no runtime binding")
            for status in sorted(error_statuses):
                if str(status) not in responses:
                    raise Unsupported(f"{name}: exception status {status} is not declared")
                content = responses[str(status)].get("content", {})
                # FastAPI inherits the SSE response class's media type for error models.
                schema = content.get("application/json", content.get(media_type, {})).get("schema", {})
                if schema != {"$ref": "#/components/schemas/ErrorResponse"}:
                    raise Unsupported(f"{name}: status {status} must use the declared ErrorResponse")
            self.routes.append(BoundaryRoute(operation, binding, wiring))
        self.errors, self.error_constants = self._error_records()

    def resolve(self, ref: TypeRef) -> TypeRef:
        seen = set()
        while isinstance(ref, NamedType):
            aliases = [alias for alias in self.contract.aliases if alias.name == ref.name]
            if not aliases:
                break
            if ref.name in seen or ref.arguments or any(getattr(ref, key) is not None for key in CONSTRAINTS):
                raise Unsupported(f"{ref.name}: unsupported daemon boundary alias")
            seen.add(ref.name)
            ref = aliases[0].type
        return ref

    def reach(self, ref: TypeRef) -> None:
        ref = self.resolve(ref)
        allowed = {"min_length", "max_length"} if ref.kind == "string" else set()
        if any(getattr(ref, key) is not None for key in set(CONSTRAINTS) - allowed):
            raise Unsupported(f"{ref.kind}: unsupported daemon boundary constraints")
        if isinstance(ref, NamedType):
            if ref.arguments or ref.name in self._active:
                raise Unsupported(f"{ref.name}: generic or recursive daemon boundary record")
            if ref.name in self._done:
                return
            try:
                record = self.contract.record(ref.name)
            except ValueError as error:
                raise Unsupported(f"{ref.name}: unknown daemon boundary record") from error
            if record.name in CORE_RECORDS:
                return
            if record.type_parameters:
                raise Unsupported(f"{record.name}: generic daemon boundary record")
            self._active.add(ref.name)
            if record.base:
                self.reach(NamedType(kind="named", name=record.base))
            for field in record.fields:
                self.reach(field.type)
                if "default" in field.model_fields_set:
                    if field.omittable:
                        raise Unsupported(f"{record.name}.{field.name}: default and omission cannot be combined")
                    default_ref = self.resolve(field.type)
                    if isinstance(default_ref, NullableType):
                        if field.default is None:
                            continue
                        default_ref = self.resolve(default_ref.value)
                    if not (
                        (default_ref.kind == "string" and isinstance(field.default, str))
                        or (default_ref.kind == "bool" and type(field.default) is bool)
                    ):
                        raise Unsupported(f"{record.name}.{field.name}: unsupported daemon boundary default")
                    if default_ref.kind == "string":
                        try:
                            field.default.encode("utf-8")
                        except UnicodeError as error:
                            raise Unsupported(f"{record.name}.{field.name}: invalid text default") from error
                        if (
                            "\0" in field.default
                            or len(field.default) < (default_ref.min_length or 0)
                            or (default_ref.max_length is not None and len(field.default) > default_ref.max_length)
                        ):
                            raise Unsupported(f"{record.name}.{field.name}: invalid text default")
            self._active.remove(ref.name)
            self._done.add(ref.name)
            self.records.append(record)
        elif isinstance(ref, NullableType):
            if isinstance(self.resolve(ref.value), NullableType):
                raise Unsupported("nested nullable aliases are not supported in daemon boundaries")
            self.reach(ref.value)
        elif isinstance(ref, MapType):
            values = self.resolve(ref.values)
            nullable = isinstance(values, NullableType)
            if nullable:
                values = self.resolve(values.value)
            if values.kind != "string" and (nullable or values.kind != "json"):
                raise Unsupported("daemon boundary maps require string or JSON values")
            self.reach(ref.values)
        elif isinstance(ref, ListType):
            items = self.resolve(ref.items)
            if not isinstance(items, NamedType) and (
                items.kind != "string" or any(getattr(items, key) is not None for key in CONSTRAINTS)
            ):
                raise Unsupported(f"{items.kind}: unsupported daemon boundary list item type")
            self.reach(ref.items)
        elif isinstance(ref, LiteralType) and ref.values and all(isinstance(value, str) for value in ref.values):
            return
        elif ref.kind not in {"string", "bool", "int32", "int64", "float64", "json"}:
            raise Unsupported(f"{ref.kind}: unsupported daemon boundary type")

    def fields(self, record: RecordView) -> tuple[FieldView, ...]:
        if record.base:
            return (*self.fields(self.contract.record(record.base)), *record.fields)
        return tuple(record.fields)

    def _error_records(self) -> tuple[list[RecordView], dict[tuple[str, str], bool]]:
        """The standard runtime error objects' public fields come from FastAPI's artifact."""
        schemas = self.contract.openapi["components"]["schemas"]
        records = []
        constants = {}
        for name in ("Error", "ErrorResponse"):
            schema = schemas.get(name, {})
            properties = schema.get("properties", {})
            if schema.get("type") != "object" or set(schema.get("required", [])) != properties.keys():
                raise Unsupported(f"{name}: unsupported daemon error schema")
            fields = []
            for key, value in properties.items():
                if set(value) - {"type", "title", "description", "const", "$ref"}:
                    raise Unsupported(f"{name}.{key}: unsupported daemon error constraints")
                if value.get("type") in {"string", "boolean"}:
                    ref = ScalarType(kind="string" if value["type"] == "string" else "bool")
                    if "const" in value:
                        if type(value["const"]) is not bool:
                            raise Unsupported(f"{name}.{key}: unsupported error constant")
                        constants[(name, key)] = value["const"]
                elif value == {"$ref": "#/components/schemas/Error"}:
                    ref = NamedType(name="Error")
                else:
                    raise Unsupported(f"{name}.{key}: unsupported daemon error field")
                fields.append(FieldView(name=key, type=ref))
            records.append(RecordView(name=name, fields=fields))
        return records, constants
