from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubSentRequestText")


@_attrs_define
class GitHubSentRequestText:
    """What someone sent to ask for their device to be added.

    Attributes:
        text (str): A Holder Message, the request as text, or only the device's public key.
    """

    text: str

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        text = d.pop("text")

        git_hub_sent_request_text = cls(
            text=text,
        )

        return git_hub_sent_request_text
