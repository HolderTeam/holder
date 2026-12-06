from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.search_pdf_page import SearchPdfPage


T = TypeVar("T", bound="SearchResource")


@_attrs_define
class SearchResource:
    """A match in a resource's descriptive metadata or a saved PDF page.

    Attributes:
        resource_id (str): The matching resource's ID.
        label (str): The resource's current label.
        snippet (str): A highlighted excerpt from the matching metadata or page.
        rank (float): The FTS relevance score. Lower scores rank first.
        pdf_page (SearchPdfPage | Unset): The location of a match in a saved PDF extraction.
    """

    resource_id: str
    label: str
    snippet: str
    rank: float
    pdf_page: SearchPdfPage | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        snippet = self.snippet

        rank = self.rank

        pdf_page: dict[str, Any] | Unset = UNSET
        if not isinstance(self.pdf_page, Unset):
            pdf_page = self.pdf_page.to_dict()

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "resource_id": resource_id,
                "label": label,
                "snippet": snippet,
                "rank": rank,
            }
        )
        if pdf_page is not UNSET:
            field_dict["pdf_page"] = pdf_page

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.search_pdf_page import SearchPdfPage

        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        snippet = d.pop("snippet")

        rank = d.pop("rank")

        _pdf_page = d.pop("pdf_page", UNSET)
        pdf_page: SearchPdfPage | Unset
        if isinstance(_pdf_page, Unset):
            pdf_page = UNSET
        else:
            pdf_page = SearchPdfPage.from_dict(_pdf_page)

        search_resource = cls(
            resource_id=resource_id,
            label=label,
            snippet=snippet,
            rank=rank,
            pdf_page=pdf_page,
        )

        return search_resource
