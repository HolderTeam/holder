from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.script_summary import ScriptSummary


T = TypeVar("T", bound="ScriptList")


@_attrs_define
class ScriptList:
    """A project's scripts.

    Attributes:
        scripts (list[ScriptSummary]): The scripts, by title.
    """

    scripts: list[ScriptSummary]

    def to_dict(self) -> dict[str, Any]:
        scripts = []
        for scripts_item_data in self.scripts:
            scripts_item = scripts_item_data.to_dict()
            scripts.append(scripts_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "scripts": scripts,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.script_summary import ScriptSummary

        d = dict(src_dict)
        scripts = []
        _scripts = d.pop("scripts")
        for scripts_item_data in _scripts:
            scripts_item = ScriptSummary.from_dict(scripts_item_data)

            scripts.append(scripts_item)

        script_list = cls(
            scripts=scripts,
        )

        return script_list
