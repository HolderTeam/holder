from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiTagStop")


@_attrs_define
class AiTagStop:
    """End this permission permanently.

    Attributes:
        revoke (bool): Record revocation from Preferences or a stop from the Assistant.
    """

    revoke: bool

    def to_dict(self) -> dict[str, Any]:
        revoke = self.revoke

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "revoke": revoke,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        revoke = d.pop("revoke")

        ai_tag_stop = cls(
            revoke=revoke,
        )

        return ai_tag_stop
