from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.search_pdf_page import SearchPdfPage
    from ..models.search_text_range import SearchTextRange


T = TypeVar("T", bound="SearchPdfMatch")


@_attrs_define
class SearchPdfMatch:
    """A page matching either saved extracted text or a saved translation.

    Attributes:
        resource_id (str): The resource carrying the PDF attachment.
        label (str): The resource's current label.
        snippet (str): A plain-text excerpt from the page.
        rank (float): The FTS relevance score. Lower scores rank first.
        pdf_page (SearchPdfPage): The location of a match in an attached PDF.
        extraction_id (str): The saved extraction that matched or served as the source for the translation.
        page_text_sha256 (str): The SHA-256 of the exact matched page text encoded as UTF-8, in lower-case hex.
        snippet_ranges (list[SearchTextRange]): The matched ranges in the excerpt, in order without overlaps.
        page_match_ranges (list[SearchTextRange]): The matched ranges in the full page identified by page_text_sha256,
            in order without overlaps.
        translation_id (None | str | Unset): The saved translation that matched, if the query matched translated text.
        attachment_sha256 (None | str | Unset): The plaintext hash of the PDF attachment at the time of the match.
    """

    resource_id: str
    label: str
    snippet: str
    rank: float
    pdf_page: SearchPdfPage
    extraction_id: str
    page_text_sha256: str
    snippet_ranges: list[SearchTextRange]
    page_match_ranges: list[SearchTextRange]
    translation_id: None | str | Unset = UNSET
    attachment_sha256: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        resource_id = self.resource_id

        label = self.label

        snippet = self.snippet

        rank = self.rank

        pdf_page = self.pdf_page.to_dict()

        extraction_id = self.extraction_id

        page_text_sha256 = self.page_text_sha256

        snippet_ranges = []
        for snippet_ranges_item_data in self.snippet_ranges:
            snippet_ranges_item = snippet_ranges_item_data.to_dict()
            snippet_ranges.append(snippet_ranges_item)

        page_match_ranges = []
        for page_match_ranges_item_data in self.page_match_ranges:
            page_match_ranges_item = page_match_ranges_item_data.to_dict()
            page_match_ranges.append(page_match_ranges_item)

        translation_id: None | str | Unset
        if isinstance(self.translation_id, Unset):
            translation_id = UNSET
        else:
            translation_id = self.translation_id

        attachment_sha256: None | str | Unset
        if isinstance(self.attachment_sha256, Unset):
            attachment_sha256 = UNSET
        else:
            attachment_sha256 = self.attachment_sha256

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
                "snippet_ranges": snippet_ranges,
                "page_match_ranges": page_match_ranges,
            }
        )
        if translation_id is not UNSET:
            field_dict["translation_id"] = translation_id
        if attachment_sha256 is not UNSET:
            field_dict["attachment_sha256"] = attachment_sha256

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.search_pdf_page import SearchPdfPage
        from ..models.search_text_range import SearchTextRange

        d = dict(src_dict)
        resource_id = d.pop("resource_id")

        label = d.pop("label")

        snippet = d.pop("snippet")

        rank = d.pop("rank")

        pdf_page = SearchPdfPage.from_dict(d.pop("pdf_page"))

        extraction_id = d.pop("extraction_id")

        page_text_sha256 = d.pop("page_text_sha256")

        snippet_ranges = []
        _snippet_ranges = d.pop("snippet_ranges")
        for snippet_ranges_item_data in _snippet_ranges:
            snippet_ranges_item = SearchTextRange.from_dict(snippet_ranges_item_data)

            snippet_ranges.append(snippet_ranges_item)

        page_match_ranges = []
        _page_match_ranges = d.pop("page_match_ranges")
        for page_match_ranges_item_data in _page_match_ranges:
            page_match_ranges_item = SearchTextRange.from_dict(
                page_match_ranges_item_data
            )

            page_match_ranges.append(page_match_ranges_item)

        def _parse_translation_id(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        translation_id = _parse_translation_id(d.pop("translation_id", UNSET))

        def _parse_attachment_sha256(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        attachment_sha256 = _parse_attachment_sha256(d.pop("attachment_sha256", UNSET))

        search_pdf_match = cls(
            resource_id=resource_id,
            label=label,
            snippet=snippet,
            rank=rank,
            pdf_page=pdf_page,
            extraction_id=extraction_id,
            page_text_sha256=page_text_sha256,
            snippet_ranges=snippet_ranges,
            page_match_ranges=page_match_ranges,
            translation_id=translation_id,
            attachment_sha256=attachment_sha256,
        )

        return search_pdf_match
