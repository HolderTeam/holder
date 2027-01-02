from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.script_run import ScriptRun
    from ..models.script_summary import ScriptSummary


T = TypeVar("T", bound="ScriptDetails")


@_attrs_define
class ScriptDetails:
    """A script, whether it may run here, and what it did here.

    Attributes:
        script (ScriptSummary): A script in a project's list.
        code (None | str): The card's first block of Python, which is what runs. Null when it has none.
        allowed_code (None | str): The code allowed last, to show what changed. Null when nothing is allowed.
        allowed_at (int | None): When that was, in seconds since 1970.
        runs (list[ScriptRun]): Its runs on this computer, the latest first. Old ones are dropped.
    """

    script: ScriptSummary
    code: None | str
    allowed_code: None | str
    allowed_at: int | None
    runs: list[ScriptRun]

    def to_dict(self) -> dict[str, Any]:
        script = self.script.to_dict()

        code: None | str
        code = self.code

        allowed_code: None | str
        allowed_code = self.allowed_code

        allowed_at: int | None
        allowed_at = self.allowed_at

        runs = []
        for runs_item_data in self.runs:
            runs_item = runs_item_data.to_dict()
            runs.append(runs_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "script": script,
                "code": code,
                "allowed_code": allowed_code,
                "allowed_at": allowed_at,
                "runs": runs,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.script_run import ScriptRun
        from ..models.script_summary import ScriptSummary

        d = dict(src_dict)
        script = ScriptSummary.from_dict(d.pop("script"))

        def _parse_code(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        code = _parse_code(d.pop("code"))

        def _parse_allowed_code(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        allowed_code = _parse_allowed_code(d.pop("allowed_code"))

        def _parse_allowed_at(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        allowed_at = _parse_allowed_at(d.pop("allowed_at"))

        runs = []
        _runs = d.pop("runs")
        for runs_item_data in _runs:
            runs_item = ScriptRun.from_dict(runs_item_data)

            runs.append(runs_item)

        script_details = cls(
            script=script,
            code=code,
            allowed_code=allowed_code,
            allowed_at=allowed_at,
            runs=runs,
        )

        return script_details
