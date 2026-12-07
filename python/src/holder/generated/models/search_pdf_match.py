from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.search_pdf_page import SearchPdfPage


T = TypeVar("T", bound="SearchPdfMatch")


@_attrs_define
class SearchPdfMatch:
    """A match on a single page of a saved PDF extraction.

    Attributes:
        resource_id (str): The resource carrying the PDF attachment.
        label (str): The resource's current label.
        snippet (str): A highlighted excerpt from the page.
        rank (float): The FTS relevance score. Lower scores rank first.
        pdf_page (SearchPdfPage): The location of a match in a saved PDF extraction.
        extraction_id (str): The saved extraction that produced this match.
        page_text_sha256 (str): The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex.
    """

    resource_id: str
    label: str
    snippet: str
    rank: float
    pdf_page: SearchPdfPage
    extraction_id: str
    page_text_sha256: str

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        snippet = self.snippet

        rank = self.rank

        pdf_page = self.pdf_page.to_dict()

        extraction_id = self.extraction_id

        page_text_sha256 = self.page_text_sha256

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "label": label,
                "snippet": snippet,
                "rank": rank,
                "pdf_page": pdf_page,
                "extraction_id": extraction_id,
                "page_text_sha256": page_text_sha256,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.search_pdf_page import SearchPdfPage

        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        snippet = d.pop("snippet")

        rank = d.pop("rank")

        pdf_page = SearchPdfPage.from_dict(d.pop("pdf_page"))

        extraction_id = d.pop("extraction_id")

        page_text_sha256 = d.pop("page_text_sha256")

        search_pdf_match = cls(
            resource_id=resource_id,
            label=label,
            snippet=snippet,
            rank=rank,
            pdf_page=pdf_page,
            extraction_id=extraction_id,
            page_text_sha256=page_text_sha256,
        )

        return search_pdf_match
