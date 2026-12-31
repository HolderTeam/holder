from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.identity_match_review_decision import IdentityMatchReviewDecision
from ..types import UNSET, Unset

if TYPE_CHECKING:
    from ..models.claim_reference import ClaimReference


T = TypeVar("T", bound="IdentityMatchReview")


@_attrs_define
class IdentityMatchReview:
    """One independent decision about a particular proposal.

    Attributes:
        decision (IdentityMatchReviewDecision): Confirm or decline the proposed association.
        source (ClaimReference | None | Unset): Evidence for this decision.
        asserted_by (None | str | Unset): Who made this decision, if known.
    """

    decision: IdentityMatchReviewDecision
    source: ClaimReference | None | Unset = UNSET
    asserted_by: None | str | Unset = UNSET

    def to_dict(self) -> dict[str, Any]:
        from ..models.claim_reference import ClaimReference

        decision = self.decision.value

        source: dict[str, Any] | None | Unset
        if isinstance(self.source, Unset):
            source = UNSET
        elif isinstance(self.source, ClaimReference):
            source = self.source.to_dict()
        else:
            source = self.source

        asserted_by: None | str | Unset
        if isinstance(self.asserted_by, Unset):
            asserted_by = UNSET
        else:
            asserted_by = self.asserted_by

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "decision": decision,
            }
        )
        if source is not UNSET:
            field_dict["source"] = source
        if asserted_by is not UNSET:
            field_dict["asserted_by"] = asserted_by

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.claim_reference import ClaimReference

        d = dict(src_dict)
        decision = IdentityMatchReviewDecision(d.pop("decision"))

        def _parse_source(data: object) -> ClaimReference | None | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                source_type_0 = ClaimReference.from_dict(data)

                return source_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(ClaimReference | None | Unset, data)

        source = _parse_source(d.pop("source", UNSET))

        def _parse_asserted_by(data: object) -> None | str | Unset:
            if data is None:
                return data
            if isinstance(data, Unset):
                return data
            return cast(None | str | Unset, data)

        asserted_by = _parse_asserted_by(d.pop("asserted_by", UNSET))

        identity_match_review = cls(
            decision=decision,
            source=source,
            asserted_by=asserted_by,
        )

        return identity_match_review
