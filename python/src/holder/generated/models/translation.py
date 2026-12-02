from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.document_revision import DocumentRevision
    from ..models.translation_page import TranslationPage
    from ..models.translation_provenance import TranslationProvenance


T = TypeVar("T", bound="Translation")


@_attrs_define
class Translation:
    """A saved translation of one PDF extraction into the requested language.

    Attributes:
        source (DocumentRevision): A saved text resource at a particular revision of its project.
        target_language (str): The language tag for the translated text.
        pages (list[TranslationPage]): One entry per source page, in order, including pages with empty text.
        provenance (TranslationProvenance): How the translation was generated, with commit history recording later
            edits.
        resource_id (str):
        project_id (str):
        created_at (int): When the translation was first saved.
    """

    source: DocumentRevision
    target_language: str
    pages: list[TranslationPage]
    provenance: TranslationProvenance
    resource_id: str
    project_id: str
    created_at: int

    def to_dict(self) -> dict[str, Any]:
        source = self.source.to_dict()

        target_language = self.target_language

        pages = []
        for pages_item_data in self.pages:
            pages_item = pages_item_data.to_dict()
            pages.append(pages_item)

        provenance = self.provenance.to_dict()

        resource_id = self.resource_id

        project_id = self.project_id

        created_at = self.created_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "source": source,
                "target_language": target_language,
                "pages": pages,
                "provenance": provenance,
                "resource_id": resource_id,
                "project_id": project_id,
                "created_at": created_at,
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

        resource_id = d.pop("resource_id")

        project_id = d.pop("project_id")

        created_at = d.pop("created_at")

        translation = cls(
            source=source,
            target_language=target_language,
            pages=pages,
            provenance=provenance,
            resource_id=resource_id,
            project_id=project_id,
            created_at=created_at,
        )

        return translation
