from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.card_reference_candidate import CardReferenceCandidate


T = TypeVar("T", bound="CardReferenceCandidatePage")


@_attrs_define
class CardReferenceCandidatePage:
    """Live candidates ordered by full card ID.

    Attributes:
        candidates (list[CardReferenceCandidate]): The matching cards on this page.
        next_offset (int | Unset): Offset for the next page, absent when there are no more matches.
    """

    candidates: list[CardReferenceCandidate]
    next_offset: int | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        candidates = []
        for candidates_item_data in self.candidates:
            candidates_item = candidates_item_data.to_dict()
            candidates.append(candidates_item)

        next_offset = self.next_offset

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "candidates": candidates,
            }
        )
        if next_offset is not UNSET:
            field_dict["next_offset"] = next_offset

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_reference_candidate import (
            CardReferenceCandidate,
        )

        d = dict(src_dict)
        candidates = []
        _candidates = d.pop("candidates")
        for candidates_item_data in _candidates:
            candidates_item = CardReferenceCandidate.from_dict(candidates_item_data)

            candidates.append(candidates_item)

        next_offset = d.pop("next_offset", UNSET)

        card_reference_candidate_page = cls(
            candidates=candidates,
            next_offset=next_offset,
        )

        return card_reference_candidate_page
