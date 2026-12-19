from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.document_revision import DocumentRevision
    from ..models.translation_page import TranslationPage
    from ..models.translation_provenance import TranslationProvenance


T = TypeVar("T", bound="NewTranslation")


@_attrs_define
class NewTranslation:
    """The text and provenance to save as a new translation.

    Attributes:
        source (DocumentRevision): A saved text resource at a particular revision of its project.
        target_language (str): The language tag for the translated text.
        pages (list[TranslationPage]): One entry per source page, in order, including pages with empty text.
        provenance (TranslationProvenance): How the translation was generated, with commit history recording later
            edits.
        title (None | str | Unset): The translation of the original title identified by source_title.
        source_title (None | str | Unset): The original title translated by the caller, independently of the page
            revision.
    """

    source: DocumentRevision
    target_language: str
    pages: list[TranslationPage]
    provenance: TranslationProvenance
    title: None | str | Unset = UNSET
    source_title: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        source = self.source.to_dict()

        target_language = self.target_language

        pages = []
        for pages_item_data in self.pages:
            pages_item = pages_item_data.to_dict()
            pages.append(pages_item)

        provenance = self.provenance.to_dict()

        title: None | str | Unset
        if isinstance(self.title, Unset):
            title = UNSET
        else:
            title = self.title

        source_title: None | str | Unset
        if isinstance(self.source_title, Unset):
            source_title = UNSET
        else:
            source_title = self.source_title

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "source": source,
                "target_language": target_language,
                "pages": pages,
                "provenance": provenance,
            }
        )
        if title is not UNSET:
            field_dict["title"] = title
        if source_title is not UNSET:
            field_dict["source_title"] = source_title

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.document_revision import DocumentRevision
        from ..models.translation_page import TranslationPage
        from ..models.translation_provenance import (
            TranslationProvenance,
        )

        d = dict(src_dict)
        source = DocumentRevision.from_dict(d.pop("source"))

        target_language = d.pop("target_language")

        pages = []
        _pages = d.pop("pages")
        for pages_item_data in _pages:
            pages_item = TranslationPage.from_dict(pages_item_data)

            pages.append(pages_item)

        provenance = TranslationProvenance.from_dict(d.pop("provenance"))

        def _parse_title(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        title = _parse_title(d.pop("title", UNSET))

        def _parse_source_title(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        source_title = _parse_source_title(d.pop("source_title", UNSET))

        new_translation = cls(
            source=source,
            target_language=target_language,
            pages=pages,
            provenance=provenance,
            title=title,
            source_title=source_title,
        )

        return new_translation
