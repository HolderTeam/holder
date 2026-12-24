from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="GitHubDeviceAccessMessage")


@_attrs_define
class GitHubDeviceAccessMessage:
    """This device's request, to send to the repository's owner by hand.

    Attributes:
        file_name (str): A name for its file, ending .holder.
        message (str): The request as a Holder Message, for a file.
        text (str): The request as text, to paste.
    """

    file_name: str
    message: str
    text: str

    def to_dict(self) -> dict[str, Any]:
        file_name = self.file_name

        message = self.message

        text = self.text

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "file_name": file_name,
                "message": message,
                "text": text,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        file_name = d.pop("file_name")

        message = d.pop("message")

        text = d.pop("text")

        git_hub_device_access_message = cls(
            file_name=file_name,
            message=message,
            text=text,
        )

        return git_hub_device_access_message
