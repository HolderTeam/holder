from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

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
        pdf_page (None | SearchPdfPage | Unset): The attachment and page for a PDF passage match.
    """

    resource_id: str
    label: str
    snippet: str
    rank: float
    pdf_page: None | SearchPdfPage | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.search_pdf_page import SearchPdfPage

        resource_id = self.resource_id

        label = self.label

        snippet = self.snippet

        rank = self.rank

        pdf_page: dict[str, Any] | None | Unset
        if isinstance(self.pdf_page, Unset):
            pdf_page = UNSET
        elif isinstance(self.pdf_page, SearchPdfPage):
            pdf_page = self.pdf_page.to_dict()
        else:
            pdf_page = self.pdf_page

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

        def _parse_pdf_page(data: object) -> None | SearchPdfPage | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                pdf_page_type_0 = SearchPdfPage.from_dict(data)

                return pdf_page_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(None | SearchPdfPage | Unset, data)

        pdf_page = _parse_pdf_page(d.pop("pdf_page", UNSET))

        search_resource = cls(
            resource_id=resource_id,
            label=label,
            snippet=snippet,
            rank=rank,
            pdf_page=pdf_page,
        )

        return search_resource
