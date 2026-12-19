from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.attachment_translation import AttachmentTranslation


T = TypeVar("T", bound="AttachmentSummary")


@_attrs_define
class AttachmentSummary:
    """One file attached to a card, and what Holder has made from it. A resource with several
    files has a summary for each, in the resource's order.

        Attributes:
            resource_id (str):
            asset_id (str): The resource's file.
            file_name (str): The file's name when it was imported.
            media_type (str): The file's media type, such as application/pdf.
            title (None | str): The saved document title when available, with a fallback for older documents.
            page_count (int | None): The number of pages in the saved text, or none when there is no text yet.
            extraction_id (None | str): The saved text's resource, or none when there is no text yet.
            translations (list[AttachmentTranslation]): Saved translations of the text, newest first.
    """

    resource_id: str
    asset_id: str
    file_name: str
    media_type: str
    title: None | str
    page_count: int | None
    extraction_id: None | str
    translations: list[AttachmentTranslation]

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        asset_id = self.asset_id

        file_name = self.file_name

        media_type = self.media_type

        title: None | str
        title = self.title

        page_count: int | None
        page_count = self.page_count

        extraction_id: None | str
        extraction_id = self.extraction_id

        translations = []
        for translations_item_data in self.translations:
            translations_item = translations_item_data.to_dict()
            translations.append(translations_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "asset_id": asset_id,
                "file_name": file_name,
                "media_type": media_type,
                "title": title,
                "page_count": page_count,
                "extraction_id": extraction_id,
                "translations": translations,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.attachment_translation import (
            AttachmentTranslation,
        )

        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        asset_id = d.pop("asset_id")

        file_name = d.pop("file_name")

        media_type = d.pop("media_type")

        def _parse_title(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        title = _parse_title(d.pop("title"))

        def _parse_page_count(data: object) -> int | None:
            if data is None:
                return data
            return cast(int | None, data)

        page_count = _parse_page_count(d.pop("page_count"))

        def _parse_extraction_id(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        extraction_id = _parse_extraction_id(d.pop("extraction_id"))

        translations = []
        _translations = d.pop("translations")
        for translations_item_data in _translations:
            translations_item = AttachmentTranslation.from_dict(translations_item_data)

            translations.append(translations_item)

        attachment_summary = cls(
            resource_id=resource_id,
            asset_id=asset_id,
            file_name=file_name,
            media_type=media_type,
            title=title,
            page_count=page_count,
            extraction_id=extraction_id,
            translations=translations,
        )

        return attachment_summary
