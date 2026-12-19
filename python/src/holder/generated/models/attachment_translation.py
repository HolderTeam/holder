from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

T = TypeVar("T", bound="AttachmentTranslation")


@_attrs_define
class AttachmentTranslation:
    """A saved translation of an attachment's text.

    Attributes:
        resource_id (str):
        target_language (str): The language the text was translated into.
        source_language (None | str): The language the text was translated from, when recorded.
        title (None | str): The saved translated title, or a legacy text title when available.
        processor (str): The tool or provider that made the translation.
        automatic (bool): Whether Holder saved this translation automatically.
        source_is_current (bool | None): Whether it was made from the text in the summary's extraction_id as that text
            is now, if
            known. A translation of another saved text of the same file is never current.
    """

    resource_id: str
    target_language: str
    source_language: None | str
    title: None | str
    processor: str
    automatic: bool
    source_is_current: bool | None

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        target_language = self.target_language

        source_language: None | str
        source_language = self.source_language

        title: None | str
        title = self.title

        processor = self.processor

        automatic = self.automatic

        source_is_current: bool | None
        source_is_current = self.source_is_current

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "target_language": target_language,
                "source_language": source_language,
                "title": title,
                "processor": processor,
                "automatic": automatic,
                "source_is_current": source_is_current,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        target_language = d.pop("target_language")

        def _parse_source_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        source_language = _parse_source_language(d.pop("source_language"))

        def _parse_title(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        title = _parse_title(d.pop("title"))

        processor = d.pop("processor")

        automatic = d.pop("automatic")

        def _parse_source_is_current(data: object) -> bool | None:
            if data is None:
                return data
            return cast(bool | None, data)

        source_is_current = _parse_source_is_current(d.pop("source_is_current"))

        attachment_translation = cls(
            resource_id=resource_id,
            target_language=target_language,
            source_language=source_language,
            title=title,
            processor=processor,
            automatic=automatic,
            source_is_current=source_is_current,
        )

        return attachment_translation
