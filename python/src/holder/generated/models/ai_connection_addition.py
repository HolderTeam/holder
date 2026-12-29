from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.ai_connection_addition_kind import AiConnectionAdditionKind

T = TypeVar("T", bound="AiConnectionAddition")


@_attrs_define
class AiConnectionAddition:
    """One addition chosen in the local review. The model cannot approve it.

    Attributes:
        kind (AiConnectionAdditionKind): An explicit tag or a directed reference to another live card in the same
            project.
        value (str): The tag without #, or the full stable target card ID. No title resolution.
        target_revision (str): The reviewed revision of the link target. Empty for tags.
    """

    kind: AiConnectionAdditionKind
    value: str
    target_revision: str

    def to_dict(self) -> dict[str, Any]:
        kind = self.kind.value

        value = self.value

        target_revision = self.target_revision

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "kind": kind,
                "value": value,
                "target_revision": target_revision,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        kind = AiConnectionAdditionKind(d.pop("kind"))

        value = d.pop("value")

        target_revision = d.pop("target_revision")

        ai_connection_addition = cls(
            kind=kind,
            value=value,
            target_revision=target_revision,
        )

        return ai_connection_addition
