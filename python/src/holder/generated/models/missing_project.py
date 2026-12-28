from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.missing_project_reason import MissingProjectReason

T = TypeVar("T", bound="MissingProject")


@_attrs_define
class MissingProject:
    """One of the person's projects whose cards aren't on this device.

    Attributes:
        project_id (str):
        name (None | str): The project's name; null when Home's record of it can't be read.
        reason (MissingProjectReason): Why its cards aren't here.

            removed_here: it was taken off this device. never_synced: only the device that made it has its cards, and that
            device has to sync it first. not_fetched: it is among this device's projects, but its first sync hasn't worked
            yet.
            cannot_open: Home lists it, but this device couldn't open it.
        can_be_opened (bool): Whether open_missing_project has what it needs. One that is not_fetched needs a sync
            instead.
        error (None | str): What went wrong, for a not_fetched project when it was last synced; null when nothing did.
    """

    project_id: str
    name: None | str
    reason: MissingProjectReason
    can_be_opened: bool
    error: None | str

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        name: None | str
        name = self.name

        reason = self.reason.value

        can_be_opened = self.can_be_opened

        error: None | str
        error = self.error

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "name": name,
                "reason": reason,
                "can_be_opened": can_be_opened,
                "error": error,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        def _parse_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        name = _parse_name(d.pop("name"))

        reason = MissingProjectReason(d.pop("reason"))

        can_be_opened = d.pop("can_be_opened")

        def _parse_error(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        error = _parse_error(d.pop("error"))

        missing_project = cls(
            project_id=project_id,
            name=name,
            reason=reason,
            can_be_opened=can_be_opened,
            error=error,
        )

        return missing_project
