"""Values exchanged by text processing operations."""

from typing import Annotated, Literal

from authoring import Field, Int32, Record

type TokenScheme = Literal["index", "words", "stems"]
"""A named way of splitting and normalising text. index does what Holder's search index does;
words gives the words segment finds, case-folded; stems also reduces each to its stem in the
text's language."""


class TokenizeRequest(Record):
    """Text to split into tokens, and how."""

    text: str
    """The text to split."""
    language: Annotated[str, Field(min_length=1)] | None
    """The text's language, or null to process it without one. Required: the caller chooses."""
    scheme: TokenScheme
    """The scheme to split and normalise with."""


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
    first 32,768 bytes, the most of a term search stores. words gives the word case-folded; stems
    gives it case-folded, then stemmed when the language has a stemmer."""


class Tokenization(Record):
    """The tokens of one input text, in order."""

    scheme: TokenScheme
    """The scheme that produced the tokens."""
    language: str | None
    """The language the scheme used, or null when it processed the text without one: words reports
    the language it gave the segmenter, and stems reports null when no language was given or none
    of its stemmers knows it."""
    tokens: list[Token]
    """Every token, in input order."""


class SegmentRequest(Record):
    """Text to divide into words and sentences."""

    text: str
    """The text to divide."""
    language: Annotated[str, Field(min_length=1)] | None
    """The text's language, or null to divide it without one. Required: the caller chooses."""


class Span(Record):
    """A run of the input text, by UTF-8 byte offsets."""

    start: Annotated[Int32, Field(ge=0)]
    """Offset of the run's first byte."""
    end: Annotated[Int32, Field(ge=0)]
    """Offset just past the run's last byte."""


class Segmentation(Record):
    """The words and sentences of one input text, in order."""

    segmenter: Annotated[str, Field(min_length=1)]
    """What divided the text: the host's segmenter, such as ICU's, or core's own fallback."""
    words: list[Span]
    """Each word, number or ideograph run; spaces and punctuation between them are left out."""
    sentences: list[Span]
    """Each sentence, without the spaces around it."""
