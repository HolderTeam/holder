from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="HolderMessageFile")


@_attrs_define
class HolderMessageFile:
    """A message written for sending.

    Attributes:
        id (str): The message's ID.
        message (str): The message as its file holds it.
        file_name (str): A name for its file, ending .holder.
    """

    id: str
    message: str
    file_name: str

    def to_dict(self) -> dict[str, Any]:
        id = self.id

        message = self.message

        file_name = self.file_name

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "id": id,
                "message": message,
                "file_name": file_name,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        id = d.pop("id")

        message = d.pop("message")

        file_name = d.pop("file_name")

        holder_message_file = cls(
            id=id,
            message=message,
            file_name=file_name,
        )

        return holder_message_file
