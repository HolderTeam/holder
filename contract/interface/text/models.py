"""Values exchanged by text processing operations."""

from typing import Annotated, Literal

from authoring import Field, Int32, Record

type TokenScheme = Literal["index", "segments", "stems"]
"""A named way of splitting and normalising text. index does what Holder's search index does;
segments gives every token segment finds, with words case-folded; stems also reduces each word
to its stem in the text's language."""

type TokenKind = Literal["word", "number", "punctuation", "symbol", "emoji"]
"""What a token is, from its characters: a word has a letter; a number has a digit and no letter;
punctuation has neither but a punctuation mark; an emoji is a pictograph shown as one, such as
😀, ❤️ or 👍🏽, a keycap such as 1️⃣ or a flag; anything else is a symbol, such as ©, a lone ❤, or 😀
followed by U+FE0E, which asks for text."""


class TokenizeRequest(Record):
    """Text to split into tokens, and how."""

    text: str
    """The text to split."""
    language: Annotated[str, Field(min_length=1)] | None
    """The text's language, or null to process it without one. Required: the caller chooses."""
    scheme: TokenScheme
    """The scheme to split and normalise with."""


class Span(Record):
    """A run of the input text, by UTF-8 byte offsets."""

    start: Annotated[Int32, Field(ge=0)]
    """Offset of the run's first byte."""
    end: Annotated[Int32, Field(ge=0)]
    """Offset just past the run's last byte."""


class Token(Record):
    """One token of the input text."""

    start: Annotated[Int32, Field(ge=0)]
    """Offset of the token's first byte in the UTF-8 input."""
    end: Annotated[Int32, Field(ge=0)]
    """Offset just past the token's last byte."""
    text: str
    """The token as it appears in the input."""
    kind: TokenKind
    """What the token is, so callers can keep only the kinds they need."""
    normalized: str
    """The token as the scheme compares it. index keeps at most the whole characters within the
    first 32,768 bytes, the most of a term search stores. segments case-folds words and numbers;
    stems case-folds them, then stems words when the language has a stemmer. Other kinds keep
    their text as written."""
    stopword: bool
    """Whether the token is a word on the language's stopword list, such as "the" or "und", so
    callers can set aside words that carry little meaning. Only segments and stems mark them, and
    only when the language has a list (Snowball's, in contract/data/stopwords); false otherwise."""


class Tokenization(Record):
    """The tokens of one input text, in order."""

    scheme: TokenScheme
    """The scheme that produced the tokens."""
    language: str | None
    """The language the request gave, or null when it gave none and for index, which uses none."""
    stemmer: Annotated[str, Field(min_length=1)] | None
    """The code that chose the stemmer stems used, the language's primary subtag such as en, or
    null when it had none: for segments and index, and for stems without a language Snowball
    knows."""
    stopwords: Annotated[str, Field(min_length=1)] | None
    """The ISO 639-1 code of the stopword list the scheme used, such as no for nb, or null when it
    had none: for index, and without a language that has a list."""
    segmenter: Annotated[str, Field(min_length=1)] | None
    """What divided the text, as segment reports it, or null for index, which divides it as
    search does."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of its schemes, raised whenever their splitting, folding, stemming or
    stopwords change, so stored results can tell they are stale."""
    unicode_version: Annotated[str, Field(min_length=1)]
    """The Unicode version core's character data follows, such as 16.0.0."""
    tokens: list[Token]
    """Every token, in input order: for segments and stems, everything but spaces."""
    sentences: list[Span] | None
    """Each sentence, as segment finds them, or null for index."""


class SegmentRequest(Record):
    """Text to divide into tokens and sentences."""

    text: str
    """The text to divide."""
    language: Annotated[str, Field(min_length=1)] | None
    """The text's language, or null to divide it without one. Required: the caller chooses."""


class Segmentation(Record):
    """The tokens and sentences of one input text, in order."""

    segmenter: Annotated[str, Field(min_length=1)]
    """What divided the text: the host's segmenter, such as ICU's, or core's own fallback."""
    tokens: list[Span]
    """Every run of the text that isn't whitespace: each word, number, punctuation mark, symbol
    and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a token becomes a token
    of its own, as does a punctuation mark beside it. Only whitespace lies between them."""
    sentences: list[Span]
    """Each sentence, without the spaces around it."""
