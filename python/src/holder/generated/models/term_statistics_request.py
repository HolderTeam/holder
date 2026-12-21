from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar, cast

from attrs import define as _attrs_define
from typing_extensions import Self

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
    """

    project_id: str
    language: None | str
    terms: list[str]

    def to_dict(self) -> dict[str, Any]:
        project_id = self.project_id

        language: None | str
        language = self.language

        terms = self.terms

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "project_id": project_id,
                "language": language,
                "terms": terms,
            }
        )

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

        term_statistics_request = cls(
            project_id=project_id,
            language=language,
            terms=terms,
        )

        return term_statistics_request
