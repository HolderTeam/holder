from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.history_object_kind import HistoryObjectKind
from ..models.pull_clash_side import PullClashSide

T = TypeVar("T", bound="PullClash")


@_attrs_define
class PullClash:
    """A change to a project file other than a card that could not be combined with another device's change to it.
    The version that was not kept is in project history.

        Attributes:
            kind (HistoryObjectKind):
            path (str): The file, relative to the project, as project history names it.
            label (None | str): What the file describes, such as a resource's label; null when it has no name.
            field (None | str): The part both devices changed, such as "name"; null when it is the whole file.
            kept (PullClashSide):
            dropped_text (None | str): The text that was not kept, so it can be shown or put back; null when it was not
                short text.
    """

    kind: HistoryObjectKind
    path: str
    label: None | str
    field: None | str
    kept: PullClashSide
    dropped_text: None | str

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind.value

        path = self.path

        label: None | str
        label = self.label

        field: None | str
        field = self.field

        kept = self.kept.value

        dropped_text: None | str
        dropped_text = self.dropped_text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "path": path,
                "label": label,
                "field": field,
                "kept": kept,
                "dropped_text": dropped_text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = HistoryObjectKind(d.pop("kind"))

        path = d.pop("path")

        def _parse_label(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        label = _parse_label(d.pop("label"))

        def _parse_field(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        field = _parse_field(d.pop("field"))

        kept = PullClashSide(d.pop("kept"))

        def _parse_dropped_text(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        dropped_text = _parse_dropped_text(d.pop("dropped_text"))

        pull_clash = cls(
            kind=kind,
            path=path,
            label=label,
            field=field,
            kept=kept,
            dropped_text=dropped_text,
        )

        return pull_clash
