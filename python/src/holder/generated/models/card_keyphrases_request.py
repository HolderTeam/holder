from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="CardKeyphrasesRequest")


@_attrs_define
class CardKeyphrasesRequest:
    """A card to find keyphrases in, weighed against its project.

    Attributes:
        project_id (str):
        card_id (str):
        language (None | str): The card's language, or null to read it without one. Required: the caller chooses.
        limit (int | Unset): The most phrases to return. Default: 10.
        max_words (int | Unset): The most words in a phrase. Default: 3.
        budget_ms (int | Unset): How long to spend counting the project's cards that changed, as get_term_statistics
            does, in milliseconds. At least one card is counted,
            and a call may pass its budget by one card's counting and one save. A caller that must keep
            other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With
            0, nothing is counted and nothing is written, for a caller that may not write: counts that
            are behind, or were never made, are incomplete. Default: 2000.
    """

    project_id: str
    card_id: str
    language: None | str
    limit: int | Unset = 10
    max_words: int | Unset = 3
    budget_ms: int | Unset = 2000

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        card_id = self.card_id

        language: None | str
        language = self.language

        limit = self.limit

        max_words = self.max_words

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
        if max_words is not UNSET:
            field_dict["max_words"] = max_words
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

        max_words = d.pop("max_words", UNSET)

        budget_ms = d.pop("budget_ms", UNSET)

        card_keyphrases_request = cls(
            project_id=project_id,
            card_id=card_id,
            language=language,
            limit=limit,
            max_words=max_words,
            budget_ms=budget_ms,
        )

        return card_keyphrases_request
