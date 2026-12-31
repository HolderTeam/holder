from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiTagConfirmation")


@_attrs_define
class AiTagConfirmation:
    """Explicit confirmation after inspecting the preview or a pause.

    Attributes:
        confirmation (str): Echo the one-use confirmation. Replays cannot launch or resume again.
    """

    confirmation: str

    def to_dict(self) -> dict[str, Any]:
        confirmation = self.confirmation

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "confirmation": confirmation,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        confirmation = d.pop("confirmation")

        ai_tag_confirmation = cls(
            confirmation=confirmation,
        )

        return ai_tag_confirmation
