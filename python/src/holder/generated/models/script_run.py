from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.script_run_status import ScriptRunStatus

T = TypeVar("T", bound="ScriptRun")


@_attrs_define
class ScriptRun:
    """One time a script ran on this computer.

    Attributes:
        run_id (str): The run's ID.
        card_id (str): The script's card.
        started_at (int): When it started, in seconds since 1970.
        ended_at (int | None): When it ended; null while it runs, or when Holder stopped before it could tell.
        status (ScriptRunStatus): How it went. An interrupted run was ended because Holder ended.
    """

    run_id: str
    card_id: str
    started_at: int
    ended_at: int | None
    status: ScriptRunStatus

    def to_dict(self) -> dict[str, Any]:
        run_id = self.run_id

        card_id = self.card_id

        started_at = self.started_at

        ended_at: int | None
        ended_at = self.ended_at

        status = self.status.value

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "run_id": run_id,
                "card_id": card_id,
                "started_at": started_at,
                "ended_at": ended_at,
                "status": status,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        run_id = d.pop("run_id")

        card_id = d.pop("card_id")

        started_at = d.pop("started_at")

        def _parse_ended_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        ended_at = _parse_ended_at(d.pop("ended_at"))

        status = ScriptRunStatus(d.pop("status"))

        script_run = cls(
            run_id=run_id,
            card_id=card_id,
            started_at=started_at,
            ended_at=ended_at,
            status=status,
        )

        return script_run
