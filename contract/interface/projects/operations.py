"""Public projects operations."""

from typing import Annotated, Literal

from fastapi import Body, Path, Query

from authoring import Contract, Field, Int32, Int64, Timestamp

from ..errors import Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, NotFound, RepositoryLocked
from .devices import ProjectDevice
from .home import HomeProject
from .ids import ProjectId
from .models import (
    MissingProject,
    NewProject,
    Project,
    ProjectCardActivity,
    ProjectListItem,
    ProjectSettings,
    ProjectSettingsUpdate,
    ProjectUpdate,
)


def register(contract: Contract) -> None:
    @contract.core_operation(errors=[KeyringUnavailable, RepositoryLocked])
    def ensure_home_project() -> HomeProject:
        """Make Home, with its welcome card, on a device that has no project; otherwise make sure the device knows its Home.

        Home is named HOME_PROJECT_NAME, is encrypted_git, and holds one card with WELCOME_CARD as its
        content. The check and the making happen together, so calling this again, or from a second
        context, never makes a second Home. Projects that already exist keep their privacy mode. The app
        decides when to call it: the daemon calls it when it starts, and does not serve it over HTTP.

        On a device from before Homes were marked, the encrypted project called HOME_PROJECT_NAME becomes Home, unless
        somebody else could have it: it has synced, has other devices, or was opened from a file. Then it stays an
        ordinary project and the device has no Home yet.
        """

    @contract.core_operation(errors=[RepositoryLocked])
    def import_project(project_root: Annotated[str, Field(min_length=1)]) -> Project:
        """Register a durable plain project in an empty context database.

        The project must be an immediate child of the context's projects directory and
        contain independent ordinary files. This preserves project and card identities,
        rebuilds indexes, and leaves the durable files untouched. Encrypted projects are
        not supported. No other operation may use this context during import.
        """

    @contract.route("GET", "/projects", errors=[])
    def list_projects(
        name: Annotated[Annotated[str, Field(min_length=1)] | None, Query(
            description="Only projects whose name contains this text.")] = None,
        updated_after: Annotated[Timestamp | None, Query(
            description="Only projects last changed at or after this instant.")] = None,
        updated_before: Annotated[Timestamp | None, Query(
            description="Only projects last changed at or before this instant.")] = None,
        order: Annotated[Literal["updated_at_desc", "updated_at_asc", "created_at_desc", "created_at_asc", "name_desc",
                                 "name_asc"] | None, Query(
            description="Omit for Home first, then the latest changed. Without a Home, a project of that name is first.")] = None,
        limit: Annotated[Int32, Query(ge=1, le=1000)] = 100,
        offset: Annotated[Int32, Query(ge=0, description="How many of the ordered projects to skip.")] = 0,
        include_card_counts: Annotated[bool, Query(description="Include each project's counts of live cards.")] = False,
    ) -> list[ProjectListItem]:
        """List the projects on this device.

        Filters combine. Projects that tie in the order keep the order they were stored in.
        """


    @contract.route("GET", "/project-activity", errors=[])
    def list_project_activity() -> list[ProjectCardActivity]:
        """List each project's activity.

        For every project on this device: how many live cards it has, and when a card in it last changed. One call
        for a whole project list, so showing the list doesn't ask once per project.
        """


    @contract.route("GET", "/missing-projects", errors=[KeyringUnavailable, KeyMissing, DataCorrupted])
    def list_missing_projects(
        removed: Annotated[bool, Query(description="List the projects the person removed from their list instead.")] = False,
    ) -> list[MissingProject]:
        """List the person's projects whose cards aren't on this device, by name, and why.

        Home lists every project its person has. A device that has a Home opens the ones that have synced by itself, so
        what is left here needs someone to know about it. On a device without a Home, only projects waiting for their
        first sync are listed.
        """


    @contract.route("POST", "/missing-projects/{project_id}/open",
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def open_missing_project(project_id: Annotated[ProjectId, Path()]) -> Project:
        """Open a project from Home's list on this device, such as one that was taken off it.

        A project whose folder is still here comes back with the cards in it, those that never synced included.
        Otherwise its cards come with its next sync. A project that isn't in Home's list is NotFound. One that is here
        already, that only another device has, or whose record can't be used, is a Conflict. One that was removed from
        the list is in it again.
        """


    @contract.route("POST", "/missing-projects/{project_id}/remove",
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def remove_missing_project(project_id: Annotated[ProjectId, Path()]) -> MissingProject:
        """Remove a project from Home's list, on all of the person's devices.

        For a project they are finished with, that isn't on this device. No device lists it or opens it by itself any
        more; one that has its cards keeps them. Nothing is deleted from a server. Home keeps the project's key, so
        open_missing_project can still bring it back.

        A project that isn't in Home's list is NotFound. One that is on this device, or whose record can't be read, is
        a Conflict. Doing it again changes nothing.
        """


    @contract.route("POST", "/projects/{project_id}/use-as-home",
                    errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def use_project_as_home(project_id: Annotated[ProjectId, Path()]) -> Project:
        """Make the Home a person already has, from another device, this device's Home too.

        Open its recovery file and let its cards arrive first. Only for someone who says it is theirs: this Home is then
        given every project on this device, with its key. The person's other projects follow from its list.

        The Home this device made when it first started goes. Anything the person put in it moves into the other first,
        and keeps its IDs. If that Home has files Holder doesn't know, that is a Conflict and nothing changes. So is a
        Home that hasn't been fetched yet. A project that isn't a Home is InvalidArgument.

        If the Home this device made syncs, the person's other devices have it too. Both Homes sync first, which uses
        the network. If they can't, it fails without being a Conflict, and can be tried again. The other devices then
        follow at their next sync, and bring what they hadn't sent. That Home's repository stays on its server.

        If the key of the Home this device made is gone, what this device's database can still tell moves: cards,
        conversations, people, and what is known about attachments. The attachments themselves stay locked, and cards in
        the Trash stay behind. All but the people get new IDs if that Home synced, as other devices may still have it.
        Its folder stays, in case the key turns up. A keyring that is locked or can't be reached may still have the key,
        so that is KeyringUnavailable and nothing changes.

        Doing it again changes nothing.
        """


    @contract.route("GET", "/projects/{project_id}", errors=[NotFound])
    def get_project(project_id: Annotated[ProjectId, Path()]) -> Project:
        """Fetch a project."""


    @contract.route("POST", "/projects", status=201, errors=[Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def create_project(project: Annotated[NewProject, Body()]) -> Project:
        """Make a project.

        Its repository is made, with its settings, and an encrypted project's key. An ID a project on this device has
        is a Conflict. Making a project that was removed from this device makes it known here again.
        """


    @contract.route("PATCH", "/projects/{project_id}", errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def update_project(project_id: Annotated[ProjectId, Path()], update: Annotated[ProjectUpdate, Body()]) -> Project:
        """Change a project's settings.

        Each field left out keeps its value, and an update that changes nothing writes nothing. The settings are
        committed to the project's repository; a Git remote is set there before it is stored, and one Git does not
        accept is an invalid argument.

        A Home can't be given another name than HOME_PROJECT_NAME: a Conflict. Apps show their own word for it, in the
        person's language.
        """


    @contract.route("GET", "/projects/{project_id}/settings", errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted])
    def get_project_settings(project_id: Annotated[ProjectId, Path()]) -> ProjectSettings:
        """What a project's people chose for it.

        A project that waits for its first sync doesn't have its settings yet, which is a Conflict.
        """


    @contract.route("PATCH", "/projects/{project_id}/settings", errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def update_project_settings(project_id: Annotated[ProjectId, Path()], update: Annotated[ProjectSettingsUpdate, Body()]) -> ProjectSettings:
        """Change what a project's people chose for it.

        The choice is committed to the project's repository, so it reaches everyone who syncs it. An update that changes
        nothing writes nothing. A project that waits for its first sync can't be changed yet, which is a Conflict.
        """


    @contract.route("DELETE", "/projects/{project_id}", errors=[NotFound, Conflict, KeyringUnavailable])
    def delete_project(project_id: Annotated[ProjectId, Path()]) -> Project:
        """Remove a project from this device.

        The project's files and keys are kept, and its removal is remembered, so that looking for projects does not
        bring it back; making it again does. Returns the project as it was.

        This device's Home can't be removed: a Conflict. It holds what opens the person's other projects. Nor can a Home
        that it is becoming part of, once the person's other devices may have been told. For a Home, that takes the
        keyring.
        """

    @contract.core_operation(errors=[NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked])
    def record_project_device(project_id: ProjectId, device: ProjectDevice) -> ProjectDevice:
        """Record a device given access to the project's Git repository.

        Writes it to the project, encrypted for an encrypted project, and commits it under a fixed subject, so the next
        sync shares it. A device recorded again with the same deploy_key_id is updated: fields the new record leaves
        empty keep their earlier values, and added_at keeps the earlier time. Returns the record as stored. A recovered
        project that has not pulled yet is a Conflict: a commit there would start a history unrelated to its remote's.
        """

    @contract.core_operation(errors=[NotFound, KeyringUnavailable, KeyMissing, DataCorrupted])
    def list_project_devices(project_id: ProjectId) -> list[ProjectDevice]:
        """List the devices recorded in the project, oldest first."""

    @contract.core_operation(errors=[NotFound, Conflict, RepositoryLocked])
    def remove_project_device(project_id: ProjectId, deploy_key_id: Annotated[Int64, Field(ge=1)]) -> None:
        """Remove a device's record from the project, and commit that.

        Only the record: removing the access on the Git host is the caller's. A device not recorded is NotFound.
        """
