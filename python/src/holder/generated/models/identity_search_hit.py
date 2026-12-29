from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.identity_card_match import IdentityCardMatch
    from ..models.identity_name_match import IdentityNameMatch


T = TypeVar("T", bound="IdentitySearchHit")


@_attrs_define
class IdentitySearchHit:
    """One person and the reasons they matched, even when someone else shares their name.

    Attributes:
        identity_id (str):
        preferred_name (None | str): The selected live spelling, or null if none is available.
        matched_name (IdentityNameMatch | None): The highest-ranked matching name, breaking ties by folded spelling then
            claim ID, or null for a card-only match.
        cards (list[IdentityCardMatch]): Up to three matching cards by relevance, breaking ties by card ID.
        matching_card_count (int): The total number of distinct live cards matching this query for this person.
    """

    identity_id: str
    preferred_name: None | str
    matched_name: IdentityNameMatch | None
    cards: list[IdentityCardMatch]
    matching_card_count: int

    def to_dict(self) -> dict[str, Any]:
        from ..models.identity_name_match import IdentityNameMatch

        identity_id = self.identity_id

        preferred_name: None | str
        preferred_name = self.preferred_name

        matched_name: dict[str, Any] | None
        if isinstance(self.matched_name, IdentityNameMatch):
            matched_name = self.matched_name.to_dict()
        else:
            matched_name = self.matched_name

        cards = []
        for cards_item_data in self.cards:
            cards_item = cards_item_data.to_dict()
            cards.append(cards_item)

        matching_card_count = self.matching_card_count

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "identity_id": identity_id,
                "preferred_name": preferred_name,
                "matched_name": matched_name,
                "cards": cards,
                "matching_card_count": matching_card_count,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.identity_card_match import IdentityCardMatch
        from ..models.identity_name_match import IdentityNameMatch

        d = dict(src_dict)
        identity_id = d.pop("identity_id")

        def _parse_preferred_name(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        preferred_name = _parse_preferred_name(d.pop("preferred_name"))

        def _parse_matched_name(data: object) -> IdentityNameMatch | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                matched_name_type_0 = IdentityNameMatch.from_dict(data)

                return matched_name_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(IdentityNameMatch | None, data)

        matched_name = _parse_matched_name(d.pop("matched_name"))

        cards = []
        _cards = d.pop("cards")
        for cards_item_data in _cards:
            cards_item = IdentityCardMatch.from_dict(cards_item_data)

            cards.append(cards_item)

        matching_card_count = d.pop("matching_card_count")

        identity_search_hit = cls(
            identity_id=identity_id,
            preferred_name=preferred_name,
            matched_name=matched_name,
            cards=cards,
            matching_card_count=matching_card_count,
        )

        return identity_search_hit
