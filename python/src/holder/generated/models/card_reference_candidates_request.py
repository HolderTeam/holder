from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.card_reference_candidates_request_match_kind import (
    CardReferenceCandidatesRequestMatchKind,
)
from ..types import UNSET, Unset

T = TypeVar("T", bound="CardReferenceCandidatesRequest")


@_attrs_define
class CardReferenceCandidatesRequest:
    """Request a page of live matches for an ambiguous card reference.

    Attributes:
        project_id (str):
        reference (str): The reference originally passed to the resolver.
        match_kind (CardReferenceCandidatesRequestMatchKind): The winning match kind returned by the resolver.
        limit (int | Unset): The maximum number of candidates on this page. Default: 8.
        offset (int | Unset): The number of matching cards to skip. Default: 0.
    """

    project_id: str
    reference: str
    match_kind: CardReferenceCandidatesRequestMatchKind
    limit: int | Unset = 8
    offset: int | Unset = 0

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        reference = self.reference

        match_kind = self.match_kind.value

        limit = self.limit

        offset = self.offset

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "reference": reference,
                "match_kind": match_kind,
            }
        )
        if limit is not UNSET:
            field_dict["limit"] = limit
        if offset is not UNSET:
            field_dict["offset"] = offset

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        reference = d.pop("reference")

        match_kind = CardReferenceCandidatesRequestMatchKind(d.pop("match_kind"))

        limit = d.pop("limit", UNSET)

        offset = d.pop("offset", UNSET)

        card_reference_candidates_request = cls(
            project_id=project_id,
            reference=reference,
            match_kind=match_kind,
            limit=limit,
            offset=offset,
        )

        return card_reference_candidates_request
