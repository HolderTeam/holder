from __future__ import annotations

from collections.abc import Mapping
from typing import (
    TYPE_CHECKING,
    Any,
    Literal,
    TypeVar,
    cast,
)

from attrs import define as _attrs_define
from typing_extensions import Self

if TYPE_CHECKING:
    from ..models.token import Token


T = TypeVar("T", bound="Tokenization")


@_attrs_define
class Tokenization:
    """The tokens of one input text, in order.

    Attributes:
        scheme (Literal['index']):
        language (None | str): The language the scheme used, or null when it processed the text without one.
        tokens (list[Token]): Every token, in input order.
    """

    scheme: Literal["index"]
    language: None | str
    tokens: list[Token]

    def to_dict(self) -> dict[str, Any]:
        scheme = self.scheme

        language: None | str
        language = self.language

        tokens = []
        for tokens_item_data in self.tokens:
            tokens_item = tokens_item_data.to_dict()
            tokens.append(tokens_item)

        field_dict: dict[str, Any] = {}

        field_dict.update(
            {
                "scheme": scheme,
                "language": language,
                "tokens": tokens,
            }
        )

        return field_dict

    @classmethod
    def from_dict(cls, src_dict: Mapping[str, Any]) -> Self:
        from ..models.token import Token

        d = dict(src_dict)
        scheme = cast(Literal["index"], d.pop("scheme"))
        if scheme != "index":
            raise ValueError(f"scheme must match const 'index', got '{scheme}'")

        def _parse_language(data: object) -> None | str:
            if data is None:
                return data
            return cast(None | str, data)

        language = _parse_language(d.pop("language"))

        tokens = []
        _tokens = d.pop("tokens")
        for tokens_item_data in _tokens:
            tokens_item = Token.from_dict(tokens_item_data)

            tokens.append(tokens_item)

        tokenization = cls(
            scheme=scheme,
            language=language,
            tokens=tokens,
        )

        return tokenization
