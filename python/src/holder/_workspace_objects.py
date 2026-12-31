"""Connect the Python objects to the operations of an open private workspace."""

from __future__ import annotations

from collections.abc import Callable, Mapping
from enum import Enum
from typing import TYPE_CHECKING, Any

from ._workspace_adapters import (
    CARD_ATTACH_NATIVE,
    CARD_ATTACHMENTS_NATIVE,
    CARD_BACKLINKS_NATIVE,
    CARD_BREADCRUMBS_NATIVE,
    CARD_COMPARE_NATIVE,
    CARD_CREATE_NATIVE,
    CARD_DETACH_NATIVE,
    CARD_HISTORY_RESTORE_NATIVE,
    CARD_LINK_ADD_NATIVE,
    CARD_LINK_REMOVE_NATIVE,
    CARD_LINKS_NATIVE,
    CARD_LIST_NATIVE,
    CARD_MILESTONE_CREATE_NATIVE,
    CARD_MILESTONE_DELETE_NATIVE,
    CARD_MILESTONE_UPDATE_NATIVE,
    CARD_MILESTONES_NATIVE,
    CARD_MOVE_NATIVE,
    CARD_NATIVE,
    CARD_PAGE_NATIVE,
    CARD_RESTORE_NATIVE,
    CARD_SEARCH_NATIVE,
    CARD_SNAPSHOT_NATIVE,
    CARD_TAG_ADD_NATIVE,
    CARD_TAG_REMOVE_NATIVE,
    CARD_TRASH_NATIVE,
    CARD_UPDATE_NATIVE,
    MILESTONES_BY_DAY_NATIVE,
    MILESTONES_BY_INSTANT_NATIVE,
    PROJECT_HISTORY_NATIVE,
    PROJECT_TAGS_NATIVE,
    RESOURCE_BACKLINKS_NATIVE,
    RESOURCE_CREATE_NATIVE,
    RESOURCE_DELETE_NATIVE,
    RESOURCE_HISTORY_LIST_NATIVE,
    RESOURCE_HISTORY_RESTORE_NATIVE,
    RESOURCE_HISTORY_SNAPSHOT_NATIVE,
    RESOURCE_NATIVE,
    RESOURCE_SEARCH_NATIVE,
    RESOURCE_UPDATE_NATIVE,
    RESOURCES_NATIVE,
    STORAGE_LOCATION_CREATE_NATIVE,
    STORAGE_LOCATION_DELETE_NATIVE,
    STORAGE_LOCATION_NATIVE,
    STORAGE_LOCATION_UPDATE_NATIVE,
    STORAGE_LOCATIONS_NATIVE,
    card_attach_route,
    card_attachments_route,
    card_backlinks_route,
    card_breadcrumbs_route,
    card_compare_route,
    card_create_route,
    card_detach_route,
    card_history_restore_route,
    card_link_add_route,
    card_link_remove_route,
    card_links_route,
    card_list_route,
    card_milestone_create_route,
    card_milestone_delete_route,
    card_milestone_update_route,
    card_milestones_route,
    card_move_route,
    card_page_route,
    card_restore_route,
    card_route,
    card_search_route,
    card_snapshot_route,
    card_tag_add_route,
    card_tag_remove_route,
    card_trash_route,
    card_update_route,
    milestones_by_day_route,
    milestones_by_instant_route,
    project_history_route,
    project_tags_route,
    resource_backlinks_route,
    resource_create_route,
    resource_delete_route,
    resource_history_list_route,
    resource_history_restore_route,
    resource_history_snapshot_route,
    resource_route,
    resource_search_route,
    resource_update_route,
    resources_route,
    storage_location_create_route,
    storage_location_delete_route,
    storage_location_route,
    storage_location_update_route,
    storage_locations_route,
)
from .exceptions import DaemonRequiredError, ProtocolError
from .generated import models
from .generated.api import default as routes
from .generated.api.default import (
    get_projects_project_id_identities_identity_id_milestones as identity_milestones_route,
)
from .generated.types import Unset
from .models.project import ProjectCollection

if TYPE_CHECKING:
    from .cards import EmbeddedWorkspace


def parse_workspace_response[Response](
    decode: Callable[[Mapping[str, Any]], Response], payload: Mapping[str, Any]
) -> Response:
    try:
        return decode(payload)
    except (ValueError, TypeError, KeyError, AttributeError) as error:
        raise ProtocolError("Invalid private workspace response") from error


# The object models consume the same response types regardless of where the
# operation ran. Requests with a body pass its fields as a record.
_CARD_ROUTES = {
    card_page_route: CARD_PAGE_NATIVE,
    card_route: CARD_NATIVE,
    card_breadcrumbs_route: CARD_BREADCRUMBS_NATIVE,
    card_search_route: CARD_SEARCH_NATIVE,
    routes.post_card_references_resolve: (
        "resolve_card_reference",
        models.CardReferenceResolveDataResponse,
    ),
    card_create_route: CARD_CREATE_NATIVE,
    card_update_route: CARD_UPDATE_NATIVE,
    card_move_route: CARD_MOVE_NATIVE,
    card_trash_route: CARD_TRASH_NATIVE,
    card_restore_route: CARD_RESTORE_NATIVE,
    card_tag_add_route: CARD_TAG_ADD_NATIVE,
    card_tag_remove_route: CARD_TAG_REMOVE_NATIVE,
    card_links_route: CARD_LINKS_NATIVE,
    card_backlinks_route: CARD_BACKLINKS_NATIVE,
    card_link_add_route: CARD_LINK_ADD_NATIVE,
    card_link_remove_route: CARD_LINK_REMOVE_NATIVE,
    card_milestones_route: CARD_MILESTONES_NATIVE,
    card_milestone_create_route: CARD_MILESTONE_CREATE_NATIVE,
    card_milestone_update_route: CARD_MILESTONE_UPDATE_NATIVE,
    card_milestone_delete_route: CARD_MILESTONE_DELETE_NATIVE,
    card_list_route: CARD_LIST_NATIVE,
    card_snapshot_route: CARD_SNAPSHOT_NATIVE,
    card_compare_route: CARD_COMPARE_NATIVE,
    card_history_restore_route: CARD_HISTORY_RESTORE_NATIVE,
}

_WORKSPACE_ROUTES = {
    routes.get_projects: ("_list_project_page", models.ProjectListItemListResponse),
    routes.get_projects_project_id: ("get_project", models.ProjectResponse),
    routes.patch_projects_project_id: ("update_project", models.ProjectResponse),
    project_tags_route: PROJECT_TAGS_NATIVE,
    project_history_route: PROJECT_HISTORY_NATIVE,
    milestones_by_day_route: MILESTONES_BY_DAY_NATIVE,
    milestones_by_instant_route: MILESTONES_BY_INSTANT_NATIVE,
    resources_route: RESOURCES_NATIVE,
    resource_search_route: RESOURCE_SEARCH_NATIVE,
    resource_route: RESOURCE_NATIVE,
    resource_backlinks_route: RESOURCE_BACKLINKS_NATIVE,
    resource_history_list_route: RESOURCE_HISTORY_LIST_NATIVE,
    resource_history_restore_route: RESOURCE_HISTORY_RESTORE_NATIVE,
    resource_history_snapshot_route: RESOURCE_HISTORY_SNAPSHOT_NATIVE,
    resource_create_route: RESOURCE_CREATE_NATIVE,
    resource_update_route: RESOURCE_UPDATE_NATIVE,
    resource_delete_route: RESOURCE_DELETE_NATIVE,
    card_attachments_route: CARD_ATTACHMENTS_NATIVE,
    card_attach_route: CARD_ATTACH_NATIVE,
    card_detach_route: CARD_DETACH_NATIVE,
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
        elif endpoint is routes.get_projects_project_id_identities_identity_id_briefing:
            data = self._workspace._call("get_identity_briefing", *args, **params)
            response = models.IdentityBriefingResponse
        elif endpoint is identity_milestones_route:
            data = self._workspace._call("list_identity_milestones", *args, **params)
            response = models.MilestonePageResponse
        elif endpoint is routes.post_projects:
            data = self._create_project(*args)
            response = models.ProjectResponse
        elif endpoint is routes.get_trash:
            data = self._workspace.list_trash(
                params["project_id"], type=params.get("type_")
            )
            response = models.TrashItemListResponse
        elif endpoint is storage_locations_route:
            data = self._workspace.list_storage_locations(params["project_id"])
            _, response = STORAGE_LOCATIONS_NATIVE
            metadata["preferred_location_id"] = None
        elif endpoint is storage_location_route:
            operation, response = STORAGE_LOCATION_NATIVE
            data = self._workspace._call(operation, *args)
        elif endpoint is storage_location_create_route:
            data = self._create_location(*args)
            _, response = STORAGE_LOCATION_CREATE_NATIVE
        elif endpoint is storage_location_update_route:
            data = self._update_location(*args)
            _, response = STORAGE_LOCATION_UPDATE_NATIVE
        elif endpoint is storage_location_delete_route:
            operation, response = STORAGE_LOCATION_DELETE_NATIVE
            data = {"location_id": self._workspace._call(operation, *args)}
        elif endpoint is routes.delete_trash:
            return self._workspace._call(
                "empty_trash", params["project_id"], params["type_"]
            )
        else:
            raise DaemonRequiredError(
                "This operation requires a running Holder installation"
            )

        envelope = parse_workspace_response(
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
