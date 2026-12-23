from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="CardConnectionsRequest")


@_attrs_define
class CardConnectionsRequest:
    """A card to suggest tags and links for, from its project's own vocabulary.

    Attributes:
        project_id (str):
        card_id (str):
        language (None | str): The card's language, or null to read it without one. Required: the caller chooses.
        limit (int | Unset): The most tags, and the most links, to suggest. Default: 10.
        budget_ms (int | Unset): How long to spend counting the project's changed cards, in milliseconds, as
            get_card_keyphrases does: with 0, nothing is counted and nothing is written. Matching isn't
            budgeted: it starts afresh each call, so a budget would keep a large project from ever being
            matched in full. It stops early, between batches of tags and titles, only while people's
            work is waiting. Default: 2000.
    """

    project_id: str
    card_id: str
    language: None | str
    limit: int | Unset = 10
    budget_ms: int | Unset = 2000

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        card_id = self.card_id

        language: None | str
        language = self.language

        limit = self.limit

        budget_ms = self.budget_ms

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "card_id": card_id,
                "language": language,
            }
        )
        if limit is not UNSET:
            field_dict["limit"] = limit
        if budget_ms is not UNSET:
            field_dict["budget_ms"] = budget_ms

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        card_id = d.pop("card_id")

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        limit = d.pop("limit", UNSET)

        budget_ms = d.pop("budget_ms", UNSET)

        card_connections_request = cls(
            project_id=project_id,
            card_id=card_id,
            language=language,
            limit=limit,
            budget_ms=budget_ms,
        )

        return card_connections_request
