from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="TranslationReference")


@_attrs_define
class TranslationReference:
    """A saved translation linked to an extraction.

    Attributes:
        resource_id (str):
        label (str): The current label of the saved translation.
        created_at (int): When the translation was first saved.
        automatic (bool): Whether Holder saved this translation automatically.
        source_is_current (bool | None | Unset): Whether the pinned extraction matches the current snapshot, if both are
            available.
    """

    resource_id: str
    label: str
    created_at: int
    automatic: bool
    source_is_current: bool | None | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        created_at = self.created_at

        automatic = self.automatic

        source_is_current: bool | None | Unset
        if isinstance(self.source_is_current, Unset):
            source_is_current = UNSET
        else:
            source_is_current = self.source_is_current

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "label": label,
                "created_at": created_at,
                "automatic": automatic,
            }
        )
        if source_is_current is not UNSET:
            field_dict["source_is_current"] = source_is_current

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        created_at = d.pop("created_at")

        automatic = d.pop("automatic")

        def _parse_source_is_current(data: object) -> bool | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(bool | None | Unset, data)

        source_is_current = _parse_source_is_current(d.pop("source_is_current", UNSET))

        translation_reference = cls(
            resource_id=resource_id,
            label=label,
            created_at=created_at,
            automatic=automatic,
            source_is_current=source_is_current,
        )

        return translation_reference
