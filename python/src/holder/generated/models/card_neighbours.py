from __future__ import annotations

from collections.abc import Mapping
from typing import TYPE_CHECKING, Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.card_summary import CardSummary


T = TypeVar("T", bound="CardNeighbours")


@_attrs_define
class CardNeighbours:
    """The cards around a live card: edited just before and after it, and beside it among its siblings.

    Attributes:
        newer (CardSummary | None): The live card in the project edited next after this one; null when this one was
            edited last. Cards edited in
            the same second are ordered by card ID.
        older (CardSummary | None): The live card in the project edited just before this one; null when this one was
            edited first.
        next_sibling (CardSummary | None): The live sibling after this one, in sibling order; null when it is the last.
        previous_sibling (CardSummary | None): The live sibling before this one, in sibling order; null when it is the
            first.
    """

    newer: CardSummary | None
    older: CardSummary | None
    next_sibling: CardSummary | None
    previous_sibling: CardSummary | None

    def to_dict(self) -> dict[str, Any]:
        from ..models.card_summary import CardSummary

        newer: dict[str, Any] | None
        if isinstance(self.newer, CardSummary):
            newer = self.newer.to_dict()
        else:
            newer = self.newer

        older: dict[str, Any] | None
        if isinstance(self.older, CardSummary):
            older = self.older.to_dict()
        else:
            older = self.older

        next_sibling: dict[str, Any] | None
        if isinstance(self.next_sibling, CardSummary):
            next_sibling = self.next_sibling.to_dict()
        else:
            next_sibling = self.next_sibling

        previous_sibling: dict[str, Any] | None
        if isinstance(self.previous_sibling, CardSummary):
            previous_sibling = self.previous_sibling.to_dict()
        else:
            previous_sibling = self.previous_sibling

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "newer": newer,
                "older": older,
                "next_sibling": next_sibling,
                "previous_sibling": previous_sibling,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.card_summary import CardSummary

        d = dict(src_dict)

        def _parse_newer(data: object) -> CardSummary | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                newer_type_0 = CardSummary.from_dict(data)

                return newer_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(CardSummary | None, data)

        newer = _parse_newer(d.pop("newer"))

        def _parse_older(data: object) -> CardSummary | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                older_type_0 = CardSummary.from_dict(data)

                return older_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(CardSummary | None, data)

        older = _parse_older(d.pop("older"))

        def _parse_next_sibling(data: object) -> CardSummary | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                next_sibling_type_0 = CardSummary.from_dict(data)

                return next_sibling_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(CardSummary | None, data)

        next_sibling = _parse_next_sibling(d.pop("next_sibling"))

        def _parse_previous_sibling(data: object) -> CardSummary | None:
            if data is None:
                return data
            try:
                if not isinstance(data, dict):
                    raise TypeError()
                previous_sibling_type_0 = CardSummary.from_dict(data)

                return previous_sibling_type_0
            except (TypeError, ValueError, AttributeError, KeyError):
                pass
            return cast(CardSummary | None, data)

        previous_sibling = _parse_previous_sibling(d.pop("previous_sibling"))

        card_neighbours = cls(
            newer=newer,
            older=older,
            next_sibling=next_sibling,
            previous_sibling=previous_sibling,
        )

        return card_neighbours
