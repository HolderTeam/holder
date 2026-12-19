"""Values exchanged by text processing operations."""

from typing import Annotated, Literal

from authoring import Field, Int32, Record

type TokenScheme = Literal["index"]
"""A named way of splitting and normalising text. index does what Holder's search index does."""


class Token(Record):
    """One token of the input text."""

    start: Annotated[Int32, Field(ge=0)]
    """Offset of the token's first byte in the UTF-8 input."""
    end: Annotated[Int32, Field(ge=0)]
    """Offset just past the token's last byte."""
    text: str
    """The token as it appears in the input."""
    normalized: str
    """The token as the scheme compares it. index keeps at most the whole characters within the
    first 32,768 bytes, the most of a term search stores."""


class Tokenization(Record):
    """The tokens of one input text, in order."""

    scheme: TokenScheme
    """The scheme that produced the tokens."""
    language: str | None
    """The language the scheme used, or null when it processed the text without one."""
    tokens: list[Token]
    """Every token, in input order."""
