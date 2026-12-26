from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="CardVersionToKeep")


@_attrs_define
class CardVersionToKeep:
    """New text for a card, and the version of the card it replaces.

    Attributes:
        replaced_revision (str):
        content (str): The card's new body, which can be empty.
        title (str | Unset): The card's new title. Left out, the title stays as it is.
    """

    replaced_revision: str
    content: str
    title: str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        replaced_revision = self.replaced_revision

        content = self.content

        title = self.title

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "replaced_revision": replaced_revision,
                "content": content,
            }
        )
        if title is not UNSET:
            field_dict["title"] = title

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        replaced_revision = d.pop("replaced_revision")

        content = d.pop("content")

        title = d.pop("title", UNSET)

        card_version_to_keep = cls(
            replaced_revision=replaced_revision,
            content=content,
            title=title,
        )

        return card_version_to_keep
