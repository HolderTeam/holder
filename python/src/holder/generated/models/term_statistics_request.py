from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

from ..types import UNSET, Unset

T = TypeVar("T", bound="TermStatisticsRequest")


@_attrs_define
class TermStatisticsRequest:
    """Terms to count across one project's cards, in one language.

    Attributes:
        project_id (str):
        language (None | str): The language to tokenise the cards with, or null to tokenise them without one. Counts are
            kept by the primary subtag, so en and en-GB share them. Required: the caller chooses.
        terms (list[str]): At most 1,000 terms, together at most 64 KiB, as tokenize's stems scheme normalises them:
            lookups are exact.
        budget_ms (int | Unset): How long to spend counting cards that changed, in milliseconds. At least one card is
            counted,
            and a call may pass its budget by one card's counting and one save. A caller that must keep
            other writes waiting briefly, such as Android's save lane, asks for short reads in turn. With
            0, nothing is counted and nothing is written, for a caller that may not write: counts that
            are behind, or were never made, are incomplete. Default: 2000.
    """

    project_id: str
    language: None | str
    terms: list[str]
    budget_ms: int | Unset = 2000

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        language: None | str
        language = self.language

        terms = self.terms

        budget_ms = self.budget_ms

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "language": language,
                "terms": terms,
            }
        )
        if budget_ms is not UNSET:
            field_dict["budget_ms"] = budget_ms

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        project_id = d.pop("project_id")

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        terms = cast(list[str], d.pop("terms"))

        budget_ms = d.pop("budget_ms", UNSET)

        term_statistics_request = cls(
            project_id=project_id,
            language=language,
            terms=terms,
            budget_ms=budget_ms,
        )

        return term_statistics_request
