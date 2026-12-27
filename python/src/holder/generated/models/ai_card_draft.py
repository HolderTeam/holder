from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AiCardDraft")


@_attrs_define
class AiCardDraft:
    """The exact title and body reviewed by the person creating a root card.

    Attributes:
        title (str): A nonblank single line of up to 512 UTF-8 bytes.
        content (str): The reviewed Markdown body, up to 32 KiB.
    """

    title: str
    content: str

    def to_dict(self) -> dict[str, Any]:
        title = self.title

        content = self.content

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "title": title,
                "content": content,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        title = d.pop("title")

        content = d.pop("content")

        ai_card_draft = cls(
            title=title,
            content=content,
        )

        return ai_card_draft
