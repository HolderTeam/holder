from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.script_summary_permission import ScriptSummaryPermission

if TYPE_CHECKING:
    from ..models.script_run import ScriptRun


T = TypeVar("T", bound="ScriptSummary")


@_attrs_define
class ScriptSummary:
    """A script in a project's list.

    Attributes:
        card_id (str): The script's card.
        revision (str):
        title (str): The card's title.
        description (str): The first paragraph of the card, before its code. May be empty.
        permission (ScriptSummaryPermission): Whether it may run on this computer. changed means that other code was
            allowed, and it has to be again.
        last_run (None | ScriptRun): Its latest run on this computer.
    """

    card_id: str
    revision: str
    title: str
    description: str
    permission: ScriptSummaryPermission
    last_run: None | ScriptRun

    def to_dict(self) -> dict[str, Any]:
        from ..models.script_run import ScriptRun

        card_id = self.card_id

        revision = self.revision

        title = self.title

        description = self.description

        permission = self.permission.value

        last_run: dict[str, Any] | None
        if isinstance(self.last_run, ScriptRun):
            last_run = self.last_run.to_dict()
        else:
            last_run = self.last_run

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "card_id": card_id,
                "revision": revision,
                "title": title,
                "description": description,
                "permission": permission,
                "last_run": last_run,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.script_run import ScriptRun

        d = dict(src_dict)
        card_id = d.pop("card_id")

        revision = d.pop("revision")

        title = d.pop("title")

        description = d.pop("description")

        permission = ScriptSummaryPermission(d.pop("permission"))

        def _parse_last_run(data: object) -> None | ScriptRun:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                last_run_type_0 = ScriptRun.from_dict(data)

                return last_run_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(None | ScriptRun, data)

        last_run = _parse_last_run(d.pop("last_run"))

        script_summary = cls(
            card_id=card_id,
            revision=revision,
            title=title,
            description=description,
            permission=permission,
            last_run=last_run,
        )

        return script_summary
