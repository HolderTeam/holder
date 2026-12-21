from __future__ import annotations

from collections.abc import Mapping
from typing import Any, TypeVar

from attrs import define as _attrs_define
from typing_extensions import Self

from ..models.token_kind import TokenKind

T = TypeVar("T", bound="Token")


@_attrs_define
class Token:
    """One token of the input text.

    Attributes:
        start (int): Offset of the token's first byte in the UTF-8 input.
        end (int): Offset just past the token's last byte.
        text (str): The token as it appears in the input.
        kind (TokenKind):
        normalized (str): The token as the scheme compares it. index keeps at most the whole characters within the
            first 32,768 bytes, the most of a term search stores. segments case-folds words and numbers;
            stems case-folds them, then stems words when the language has a stemmer. Other kinds keep
            their text as written.
        stopword (bool): Whether the token is a word on the language's stopword list, such as "the" or "und", so
            callers can set aside words that carry little meaning. Only segments and stems mark them, and
            only when the language has a list (Snowball's, in contract/data/stopwords); false otherwise.
    """

    start: int
    end: int
    text: str
    kind: TokenKind
    normalized: str
    stopword: bool

    def to_dict(self) -> dict[str, Any]:
        start = self.start

        end = self.end

        text = self.text

        kind = self.kind.value

        normalized = self.normalized

        stopword = self.stopword

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "start": start,
                "end": end,
                "text": text,
                "kind": kind,
                "normalized": normalized,
                "stopword": stopword,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        d = dict(src_dict)
        start = d.pop("start")

        end = d.pop("end")

        text = d.pop("text")

        kind = TokenKind(d.pop("kind"))

        normalized = d.pop("normalized")

        stopword = d.pop("stopword")

        token = cls(
            start=start,
            end=end,
            text=text,
            kind=kind,
            normalized=normalized,
            stopword=stopword,
        )

        return token
