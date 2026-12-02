from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.extraction_page import ExtractionPage
    from ..models.extraction_provenance import ExtractionProvenance
    from ..models.extraction_source import ExtractionSource


T = TypeVar("T", bound="Extraction")


@_attrs_define
class Extraction:
    """A durable project resource containing extracted text and its source.

    Attributes:
        extraction_id (str):
        project_id (str):
        source (ExtractionSource): The exact asset bytes from which text was extracted.
        provenance (ExtractionProvenance): The operation, tool and settings that produced this revision.
        pages (list[ExtractionPage]): All pages in source order, including pages with empty text.
        created_at (int): When the extraction was saved.
    """

    extraction_id: str
    project_id: str
    source: ExtractionSource
    provenance: ExtractionProvenance
    pages: list[ExtractionPage]
    created_at: int

    def to_dict(self) -> dict[str, Any]:
        extraction_id = self.extraction_id

        project_id = self.project_id

        source = self.source.to_dict()

        provenance = self.provenance.to_dict()

        pages = []
        for pages_item_data in self.pages:
            pages_item = pages_item_data.to_dict()
            pages.append(pages_item)

        created_at = self.created_at

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "extraction_id": extraction_id,
                "project_id": project_id,
                "source": source,
                "provenance": provenance,
                "pages": pages,
                "created_at": created_at,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.extraction_page import ExtractionPage
        from ..models.extraction_provenance import ExtractionProvenance
        from ..models.extraction_source import ExtractionSource

        d = dict(src_dict)
        extraction_id = d.pop("extraction_id")

        project_id = d.pop("project_id")

        source = ExtractionSource.from_dict(d.pop("source"))

        provenance = ExtractionProvenance.from_dict(d.pop("provenance"))

        pages = []
        _pages = d.pop("pages")
        for pages_item_data in _pages:
            pages_item = ExtractionPage.from_dict(pages_item_data)

            pages.append(pages_item)

        created_at = d.pop("created_at")

        extraction = cls(
            extraction_id=extraction_id,
            project_id=project_id,
            source=source,
            provenance=provenance,
            pages=pages,
            created_at=created_at,
        )

        return extraction
