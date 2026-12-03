from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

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
    """

    source: DocumentRevision
    target_language: str
    pages: list[TranslationPage]
    provenance: TranslationProvenance

    def to_dict(self) -> dict[str, Any]:
        source = self.source.to_dict()

        target_language = self.target_language

        pages = []
        for pages_item_data in self.pages:
            pages_item = pages_item_data.to_dict()
            pages.append(pages_item)

        provenance = self.provenance.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "source": source,
                "target_language": target_language,
                "pages": pages,
                "provenance": provenance,
            }
        )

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

        new_translation = cls(
            source=source,
            target_language=target_language,
            pages=pages,
            provenance=provenance,
        )

        return new_translation
