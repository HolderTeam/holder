from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="DocumentTitle")


@_attrs_define
class DocumentTitle:
    """The accepted title of a document and where it came from.

    Attributes:
        text (str): The original-language title.
        method (str): The source, such as pdf_metadata, filename, page_layout, model or user.
    """

    text: str
    method: str

    def to_dict(self) -> dict[str, Any]:
        text = self.text

        method = self.method

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "text": text,
                "method": method,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        text = d.pop("text")

        method = d.pop("method")

        document_title = cls(
            text=text,
            method=method,
        )

        return document_title
