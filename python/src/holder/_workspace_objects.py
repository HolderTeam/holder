"""Connect the Python objects to the operations of an open private workspace."""

from __future__ import annotations

from collections.abc import Callable, Mapping
from enum import Enum
from typing import TYPE_CHECKING, Any

from .exceptions import DaemonRequiredError, ProtocolError
from .generated import models
from .generated.api import default as routes
from .generated.types import Unset
from .models.project import ProjectCollection

if TYPE_CHECKING:
    from .cards import EmbeddedWorkspace


def _parse_workspace_response[Response](
    decode: Callable[[Mapping[str, Any]], Response], payload: Mapping[str, Any]
) -> Response:
    try:
        return decode(payload)
    except (ValueError, TypeError, KeyError, AttributeError) as error:
        raise ProtocolError("Invalid private workspace response") from error


# The object models consume the same response types regardless of where the
# operation ran. Requests with a body pass its fields as a record.
_CARD_ROUTES = {
    routes.get_projects_project_id_cards: (
        "list_cards",
        models.CardListItemPageResponse,
    ),
    routes.get_projects_project_id_cards_card_id: ("get_card", models.CardResponse),
    routes.get_projects_project_id_cards_card_id_breadcrumbs: (
        "get_card_breadcrumbs",
        models.CardBreadcrumbListResponse,
    ),
    routes.get_search_cards: ("search_cards", models.SearchCardListResponse),
    routes.post_card_references_resolve: (
        "resolve_card_reference",
        models.CardReferenceResolveDataResponse,
    ),
    routes.post_projects_project_id_cards: ("create_card", models.CardResponse),
    routes.patch_projects_project_id_cards_card_id: (
        "update_card",
        models.CardResponse,
    ),
    routes.post_projects_project_id_cards_card_id_move: (
        "move_card",
        models.CardResponse,
    ),
    routes.delete_projects_project_id_cards_card_id: (
        "trash_card",
        models.CardResponse,
    ),
    routes.post_projects_project_id_cards_card_id_restore: (
        "restore_card",
        models.CardResponse,
    ),
    routes.put_projects_project_id_cards_card_id_tags_tag: (
        "add_card_tag",
        models.CardResponse,
    ),
    routes.delete_projects_project_id_cards_card_id_tags_tag: (
        "remove_card_tag",
        models.CardResponse,
    ),
    routes.get_projects_project_id_cards_card_id_links: (
        "list_card_links",
        models.LinkListResponse,
    ),
    routes.get_projects_project_id_cards_card_id_backlinks: (
        "list_card_backlinks",
        models.LinkListResponse,
    ),
    routes.post_projects_project_id_cards_card_id_links: (
        "add_card_link",
        models.LinkResponse,
    ),
    routes.delete_projects_project_id_cards_card_id_links: (
        "remove_card_link",
        models.LinkListResponse,
    ),
    routes.get_projects_project_id_cards_card_id_milestones: (
        "list_card_milestones",
        models.MilestoneListResponse,
    ),
    routes.post_projects_project_id_cards_card_id_milestones: (
        "add_card_milestone",
        models.MilestoneResponse,
    ),
    routes.patch_projects_project_id_cards_card_id_milestones_milestone_id: (
        "update_card_milestone",
        models.MilestoneResponse,
    ),
    routes.delete_projects_project_id_cards_card_id_milestones_milestone_id: (
        "remove_card_milestone",
        models.MilestoneListResponse,
    ),
    routes.get_projects_project_id_history_cards_card_id: (
        "list_card_history",
        models.CardHistoryPageResponse,
    ),
    routes.get_projects_project_id_history_cards_card_id_snapshot: (
        "get_card_history_snapshot",
        models.CardHistorySnapshotResponse,
    ),
    routes.get_projects_project_id_history_cards_card_id_compare: (
        "compare_card_history",
        models.CardHistoryComparisonResponse,
    ),
    routes.post_projects_project_id_history_cards_card_id_restore: (
        "restore_card_history_snapshot",
        models.CardHistoryRestoreResultResponse,
    ),
}

_WORKSPACE_ROUTES = {
    routes.get_projects: ("_list_project_page", models.ProjectListItemListResponse),
    routes.get_projects_project_id: ("get_project", models.ProjectResponse),
    routes.patch_projects_project_id: ("update_project", models.ProjectResponse),
    routes.get_projects_project_id_tags: (
        "list_project_tags",
        models.TagCountListResponse,
    ),
    routes.get_projects_project_id_history: (
        "list_project_history",
        models.ProjectHistoryPageResponse,
    ),
    routes.get_projects_project_id_milestones_days: (
        "list_milestones_by_day",
        models.MilestoneListResponse,
    ),
    routes.get_projects_project_id_milestones_instants: (
        "list_milestones_by_instant",
        models.MilestoneListResponse,
    ),
    routes.get_projects_project_id_resources: (
        "list_resources",
        models.ResourceListResponse,
    ),
    routes.get_projects_project_id_resources_resource_id: (
        "get_resource",
        models.ResourceResponse,
    ),
    routes.get_projects_project_id_resources_resource_id_backlinks: (
        "list_resource_backlinks",
        models.LinkListResponse,
    ),
    routes.post_projects_project_id_resources: (
        "create_resource",
        models.ResourceResponse,
    ),
    routes.patch_projects_project_id_resources_resource_id: (
        "update_resource",
        models.ResourceResponse,
    ),
    routes.delete_projects_project_id_resources_resource_id: (
        "delete_resource",
        models.ResourceResponse,
    ),
    routes.get_projects_project_id_cards_card_id_resources: (
        "list_card_resources",
        models.ResourceListResponse,
    ),
    routes.put_projects_project_id_cards_card_id_resources_resource_id: (
        "attach_card_resource",
        models.ResourceListResponse,
    ),
    routes.delete_projects_project_id_cards_card_id_resources_resource_id: (
        "detach_card_resource",
        models.ResourceListResponse,
    ),
}


class WorkspaceObjects:
    def __init__(self, workspace: EmbeddedWorkspace) -> None:
        self._workspace = workspace
        self.projects = ProjectCollection(self)

    def _active(self) -> None:
        self._workspace._active()

    def _call(
        self,
        endpoint: Any,
        *args: Any,
        write: bool = False,
        body: Any = None,
        return_envelope: bool = False,
        **kwargs: Any,
    ) -> Any:
        self._active()
        params = {
            name: value.value if isinstance(value, Enum) else value
            for name, value in kwargs.items()
            if not isinstance(value, Unset)
        }
        if body is not None:
            args = (*args, body.to_dict())

        metadata: dict[str, Any] = {}
        if endpoint in _CARD_ROUTES:
            method, response = _CARD_ROUTES[endpoint]
            data = getattr(self._workspace.card_operations, method)(*args, **params)
        elif endpoint in _WORKSPACE_ROUTES:
            method, response = _WORKSPACE_ROUTES[endpoint]
            data = getattr(self._workspace, method)(*args, **params)
        elif endpoint is routes.post_projects:
            data = self._create_project(*args)
            response = models.ProjectResponse
        elif endpoint is routes.get_trash:
            data = self._workspace.list_trash(
                params["project_id"], type=params.get("type_")
            )
            response = models.TrashItemListResponse
        elif endpoint is routes.get_locations:
            data = self._workspace.list_storage_locations(params["project_id"])
            response = models.StorageLocationListResponse
            metadata["preferred_location_id"] = None
        elif endpoint is routes.get_locations_location_id:
            data = self._workspace._call("get_storage_location", *args)
            response = models.ProjectStorageLocationResponse
        elif endpoint is routes.post_locations:
            data = self._create_location(*args)
            response = models.ProjectStorageLocationResponse
        elif endpoint is routes.patch_locations_location_id:
            data = self._update_location(*args)
            response = models.ProjectStorageLocationResponse
        elif endpoint is routes.delete_locations_location_id:
            return self._workspace._call("delete_storage_location", *args)
        elif endpoint is routes.delete_trash:
            return self._workspace._call(
                "empty_trash", params["project_id"], params["type_"]
            )
        else:
            raise DaemonRequiredError(
                "This operation requires a running Holder installation"
            )

        envelope = _parse_workspace_response(
            response.from_dict, {"ok": True, "data": data, **metadata}
        )
        return envelope if return_envelope else envelope.data

    def _create_project(self, options: dict[str, Any]) -> Any:
        if options.get("privacy_mode", "plain") != "plain" or "root_path" in options:
            raise DaemonRequiredError(
                "Encrypted projects and custom project directories require a running Holder installation"
            )
        return self._workspace._call(
            "create_project", options["name"], id_scheme=options.get("id_scheme")
        )

    def _create_location(self, options: dict[str, Any]) -> Any:
        if options["provider"] != "local_directory" or options.get("configuration"):
            raise DaemonRequiredError(
                "Configurable storage providers require a running Holder installation"
            )
        return self._workspace.create_local_storage_location(
            options["project_id"], name=options["name"]
        )

    def _update_location(self, location_id: str, options: dict[str, Any]) -> Any:
        if "configuration" in options:
            raise DaemonRequiredError(
                "Storage configuration requires a running Holder installation"
            )
        return self._workspace._call(
            "rename_storage_location", location_id, options["name"]
        )

    def import_asset_file(self, *args: Any, **kwargs: Any) -> Any:
        return self._workspace.import_asset_file(*args, **kwargs)

    def delete_trash_item(self, *args: Any, **kwargs: Any) -> Any:
        return self._workspace.delete_trash_item(*args, **kwargs)

    def download_asset_to(self, *args: Any, **kwargs: Any) -> Any:
        return self._workspace.download_asset_to(*args, **kwargs)
