from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.identity_match_state import IdentityMatchState

T = TypeVar("T", bound="IdentityMatch")


@_attrs_define
class IdentityMatch:
    """Live evidence for one unordered pair. Open each claim ID with get_claim.

    Attributes:
        first_id (str):
        second_id (str):
        state (IdentityMatchState): Only a confirmed pair connects records. Active confirmations and declines together
            mean disputed.
        proposal_ids (list[str]): Unwithdrawn same_person_as claims in either direction, by ID.
        confirmation_ids (list[str]): Live confirmations of those proposals, by ID. Each decision's subject identifies
            its proposal.
        decline_ids (list[str]): Live declines of those proposals, by ID.
    """

    first_id: str
    second_id: str
    state: IdentityMatchState
    proposal_ids: list[str]
    confirmation_ids: list[str]
    decline_ids: list[str]

    def to_dict(self) -> dict[str, Any]:
        first_id = self.first_id

        second_id = self.second_id

        state = self.state.value

        proposal_ids = self.proposal_ids

        confirmation_ids = self.confirmation_ids

        decline_ids = self.decline_ids

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "first_id": first_id,
                "second_id": second_id,
                "state": state,
                "proposal_ids": proposal_ids,
                "confirmation_ids": confirmation_ids,
                "decline_ids": decline_ids,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        first_id = d.pop("first_id")

        second_id = d.pop("second_id")

        state = IdentityMatchState(d.pop("state"))

        proposal_ids = cast(list[str], d.pop("proposal_ids"))

        confirmation_ids = cast(list[str], d.pop("confirmation_ids"))

        decline_ids = cast(list[str], d.pop("decline_ids"))

        identity_match = cls(
            first_id=first_id,
            second_id=second_id,
            state=state,
            proposal_ids=proposal_ids,
            confirmation_ids=confirmation_ids,
            decline_ids=decline_ids,
        )

        return identity_match
