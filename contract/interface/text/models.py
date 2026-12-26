"""Values exchanged by text processing operations."""

from typing import Annotated, Literal

from authoring import Field, Float64, Int32, Record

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
    of its own, as does a punctuation mark beside it. Only whitespace lies between them. Emoji and
    symbols beside a word are tokens of their own, as in "shoes" and "❤️", or "#" and "hashtag":
    a card's tags come from its tag operations, not from here. So are numbers words don't hold,
    such as ², ½ and ①."""
    sentences: list[Span]
    """Each sentence, without the spaces around it."""


type TextFormat = Literal["plain", "markdown"]
"""How a text is written. markdown is CommonMark with GitHub's tables, strikethrough, task lists and
bare links, as cards are written."""


class MergeTextRequest(Record):
    """Two edits of one text, and the text both started from."""

    base: str
    """The text both edits started from."""
    mine: str
    """One edit."""
    theirs: str
    """The other edit."""


class MergedText(Record):
    """Two edits of one text, merged."""

    text: str | None
    """The text with both edits; null when they clash, changing the same lines or lines next to each other."""


class KeyphraseRequest(Record):
    """Text to find keyphrases in, and how many."""

    text: str
    """The text to read."""
    language: Annotated[str, Field(min_length=1)] | None
    """The text's language, or null to read it without one. Required: the caller chooses."""
    format: TextFormat
    """How the text is written. For markdown, headings, emphasis and link text weigh more; code,
    HTML, link targets and markup are left out."""
    limit: Annotated[Int32, Field(ge=1, le=100)] = 10
    """The most phrases to return."""
    max_words: Annotated[Int32, Field(ge=1, le=5)] = 3
    """The most words in a phrase."""


class Keyphrase(Record):
    """One phrase that says what the text is about."""

    text: str
    """The phrase as written most often, its words joined by single spaces: what to show people,
    never a stem."""
    key: str
    """The phrase's words as tokenize's stems scheme normalises them, joined by single spaces:
    the same for "Search indexes" and "search index", and comparable with term statistics."""
    score: Float64
    """How well the phrase describes the text, above 0 and below 1, higher being better.
    Comparable within one result, not across texts."""
    occurrences: list[Span]
    """Where the phrase occurs, in text order, from its first word's start to its last word's
    end."""


class Keyphrases(Record):
    """The best phrases of one input text, best first."""

    language: str | None
    """The language the request gave."""
    stemmer: Annotated[str, Field(min_length=1)] | None
    """The code that chose the stemmer keys use, as tokenize's stems scheme reports it."""
    stopwords: Annotated[str, Field(min_length=1)] | None
    """The stopword list phrases may not begin or end with, as tokenize's stems scheme reports it."""
    segmenter: Annotated[str, Field(min_length=1)]
    """What divided the text, as segment reports it."""
    version: Annotated[Int32, Field(ge=1)]
    """Holder's version of keyphrase extraction, raised whenever its candidates, scoring or
    merging change."""
    text_version: Annotated[Int32, Field(ge=1)]
    """The version of the stems scheme keys come from, as tokenize reports it."""
    unicode_version: Annotated[str, Field(min_length=1)]
    """The Unicode version core's character data follows, such as 16.0.0."""
    keyphrases: list[Keyphrase]
    """The phrases, best first; equal scores in text order."""
