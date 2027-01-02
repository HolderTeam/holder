from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.script_run import ScriptRun


T = TypeVar("T", bound="ScriptRunDetails")


@_attrs_define
class ScriptRunDetails:
    """A run, with what it ran and printed.

    Attributes:
        run (ScriptRun): One time a script ran on this computer.
        code (str): The code that ran. The card may have changed since.
        output (str): What it printed; only the end when that is long.
    """

    run: ScriptRun
    code: str
    output: str

    def to_dict(self) -> dict[str, Any]:
        run = self.run.to_dict()

        code = self.code

        output = self.output

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "run": run,
                "code": code,
                "output": output,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.script_run import ScriptRun

        d = dict(src_dict)
        run = ScriptRun.from_dict(d.pop("run"))

        code = d.pop("code")

        output = d.pop("output")

        script_run_details = cls(
            run=run,
            code=code,
            output=output,
        )

        return script_run_details
