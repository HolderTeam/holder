"""An independent Python reference for core's text algorithms, from the standard library and the
contract's data alone, for trying ideas and as the oracle conformance checks core against.

Covers what core computes itself: the fallback segmenter (core/src/text/Segment.cpp), token
kinds, keycap splitting, case folding and stopword marking, so the segments scheme in full and
stems apart from stemming. index is SQLite's own tokenizer, and stemming is libstemmer's, so both
are checked against fixed outputs instead.

Unicode's grapheme and emoji properties come from contract/data/unicode (16.0.0); other properties
come from Python's unicodedata, which may follow an older version, as utf8proc may. They agree on
characters every version knows, which the example texts keep to. Grapheme clusters follow UAX #29 except GB9c (Indic conjunct clusters), which
only matters for a cluster that starts with a mark or symbol and then runs into Indic letters.
"""

from __future__ import annotations

import re
import unicodedata
from dataclasses import dataclass
from functools import cache
from pathlib import Path

from generators.stopword_lists import codes, fold, stopwords

UNICODE = Path(__file__).resolve().parents[1] / "data" / "unicode"
SEGMENTER = "utf8proc"
"""What core's fallback segmenter reports itself as."""


def unicode_properties(path: Path, wanted: set[str] | None = None) -> dict[int, str]:
    """Each code point's property value from a UCD file of `range ; value` lines."""
    values = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        points, value = (part.strip() for part in line.split(";")[:2])
        if wanted is not None and value not in wanted:
            continue
        first, _, last = points.partition("..")
        for code in range(int(first, 16), int(last or first, 16) + 1):
            values[code] = value
    return values


@cache
def grapheme_classes() -> dict[int, str]:
    return unicode_properties(UNICODE / "GraphemeBreakProperty.txt")


@cache
def pictographs() -> frozenset[int]:
    return frozenset(unicode_properties(UNICODE / "emoji-data.txt", {"Extended_Pictographic"}))


@dataclass(frozen=True)
class Character:
    code: int
    start: int
    end: int
    category: str

    @property
    def grapheme_class(self) -> str:
        return grapheme_classes().get(self.code, "Other")


def characters(text: str) -> list[Character]:
    """[text]'s characters with their UTF-8 byte spans."""
    out, offset = [], 0
    for char in text:
        size = len(char.encode())
        out.append(Character(ord(char), offset, offset + size, unicodedata.category(char)))
        offset += size
    return out


def letter(c: Character) -> bool:
    return c.category in ("Lu", "Ll", "Lt", "Lm", "Lo")


def digit(c: Character) -> bool:
    return c.category in ("Nd", "Nl", "No")


def mark(c: Character) -> bool:
    return c.category in ("Mn", "Mc", "Me")


def punctuation(c: Character) -> bool:
    return c.category.startswith("P")


def numeric(c: Character) -> bool:
    """A digit, or a sign written before one, such as U+0600 ARABIC NUMBER SIGN."""
    return digit(c) or (c.category == "Cf" and c.grapheme_class == "Prepend")


def format_character(c: Character) -> bool:
    """An invisible character a word looks past, such as a soft hyphen; not a zero-width space."""
    return c.category == "Cf" and c.code != 0x200B and c.grapheme_class != "Prepend"


def starts_word(c: Character) -> bool:
    return letter(c) or numeric(c) or c.category == "Pc"


def joins_letters(code: int) -> bool:
    return code in (0x27, 0x2E, 0x2019, 0xB7, 0x2027)


def joins_digits(code: int) -> bool:
    return code in (0x2C, 0x3B) or joins_letters(code)


def paragraph_end(code: int) -> bool:
    return code in (0x0A, 0x0D, 0x85, 0x2028, 0x2029)


def space(c: Character) -> bool:
    return c.category == "Zs" or c.code in (0x09, 0x0B, 0x0C) or paragraph_end(c.code)


def ideographic_stop(code: int) -> bool:
    return code in (0x3002, 0xFF01, 0xFF1F, 0xFF61)


def sentence_stop(code: int) -> bool:
    return code in (0x2E, 0x21, 0x3F, 0x203C, 0x2047, 0x2048, 0x2049) or ideographic_stop(code)


def closes(c: Character) -> bool:
    return c.category in ("Pe", "Pf") or c.code in (0x22, 0x27)


HANGUL = {"L": {"L", "V", "LV", "LVT"}, "LV": {"V", "T"}, "V": {"V", "T"}, "LVT": {"T"}, "T": {"T"}}


def cluster_end(text: list[Character], start: int) -> int:
    """Where the grapheme cluster starting at [start] ends, stopping at whitespace (UAX #29)."""
    regional = 1 if text[start].grapheme_class == "Regional_Indicator" else 0
    # GB11: inside a pictograph followed by Extend*, then after that sequence's ZWJ.
    emoji = text[start].code in pictographs()
    after_emoji_joiner = False
    end = start + 1
    while end < len(text) and not space(text[end]):
        before, after = text[end - 1].grapheme_class, text[end].grapheme_class
        joined = (
            (before == "CR" and after == "LF")
            or (before not in ("Control", "CR", "LF") and after not in ("Control", "CR", "LF") and (
                after in HANGUL.get(before, ())
                or after in ("Extend", "ZWJ", "SpacingMark")
                or before == "Prepend"
                or (after_emoji_joiner and text[end].code in pictographs())
                or (before == after == "Regional_Indicator" and regional % 2 == 1)
            ))
        )
        if not joined:
            break
        after_emoji_joiner = emoji and after == "ZWJ"
        emoji = (emoji and after == "Extend") or text[end].code in pictographs()
        regional = regional + 1 if after == "Regional_Indicator" else 0
        end += 1
    return end


def token_spans(text: list[Character]) -> list[tuple[int, int]]:
    out, i = [], 0
    while i < len(text):
        if space(text[i]):
            i += 1
            continue
        if not starts_word(text[i]):
            end = cluster_end(text, i)
            out.append((text[i].start, text[end - 1].end))
            i = end
            continue
        start, last, base = text[i].start, i, i
        i += 1
        while i < len(text):
            c = text[i]
            if starts_word(c):
                last = base = i
                i += 1
                continue
            if mark(c) or format_character(c):
                last = i
                i += 1
                continue
            if i + 1 >= len(text):
                break
            before, after = text[base], text[i + 1]
            if not ((letter(before) and letter(after) and joins_letters(c.code))
                    or (numeric(before) and numeric(after) and joins_digits(c.code))):
                break
            last = base = i + 1
            i += 2
        out.append((start, text[last].end))
    return out


def sentence_spans(text: list[Character]) -> list[tuple[int, int]]:
    out: list[tuple[int, int]] = []
    current: list[int] | None = None

    def close():
        nonlocal current
        if current is not None and current[1] > current[0]:
            out.append((current[0], current[1]))
        current = None

    i = 0
    while i < len(text):
        c = text[i]
        if space(c):
            if paragraph_end(c.code):
                close()
            i += 1
            continue
        if current is None:
            current = [c.start, c.end]
        current[1] = c.end
        if not sentence_stop(c.code):
            i += 1
            continue
        ideographic, full_stops_only, after = ideographic_stop(c.code), c.code == 0x2E, i + 1
        while after < len(text) and (sentence_stop(text[after].code) or closes(text[after])):
            ideographic = ideographic or ideographic_stop(text[after].code)
            if sentence_stop(text[after].code) and text[after].code != 0x2E:
                full_stops_only = False
            current[1] = text[after].end
            after += 1
        ends = after == len(text) or ideographic
        if not ends and space(text[after]):
            # A full stop before a lower-case word is an abbreviation, as in "e.g. this".
            word = after
            while word < len(text) and space(text[word]) and not paragraph_end(text[word].code):
                word += 1
            ends = not full_stops_only or word == len(text) or text[word].category != "Ll"
        if ends:
            close()
        i = after
    close()
    return out


def keycap_base(code: int) -> bool:
    return 0x30 <= code <= 0x39 or code in (0x23, 0x2A)


def split_keycaps(text: str, tokens: list[tuple[int, int]]) -> list[tuple[int, int]]:
    """Each keycap within a token, such as 1️⃣, as a token of its own, with punctuation beside it."""
    encoded, out = text.encode(), []
    for token_start, token_end in tokens:
        piece = encoded[token_start:token_end].decode()
        if "⃣" not in piece:
            out.append((token_start, token_end))
            continue
        chars = characters(piece)

        def at(first, last, chars=chars, token_start=token_start):
            return (token_start + chars[first].start, token_start + chars[last].end)

        def rest(first, last, cut_before, cut_after, chars=chars, at=at):
            def cut(i):
                return chars[i].category in ("Pd", "Ps", "Pe", "Pi", "Pf", "Po") or format_character(chars[i])

            while cut_before and first < last and cut(first):
                out.append(at(first, first))
                first += 1
            end = last
            while cut_after and end > first and cut(end - 1):
                end -= 1
            if first < end:
                out.append(at(first, end - 1))
            out.extend(at(i, i) for i in range(end, last))

        start, i = 0, 0
        while i < len(chars):
            if keycap_base(chars[i].code):
                cap = i + 1
                if cap < len(chars) and chars[cap].code == 0xFE0F:
                    cap += 1
                if cap < len(chars) and chars[cap].code == 0x20E3:
                    rest(start, i, start > 0, True)
                    out.append(at(i, cap))
                    start, i = cap + 1, cap
            i += 1
        rest(start, len(chars), start > 0, False)
    return out


def token_kind(token: str) -> str:
    chars = characters(token)
    regional = sum(c.grapheme_class == "Regional_Indicator" for c in chars)
    pictograph = any(c.code in pictographs() for c in chars)
    presentation = any(c.code in (0xFE0F, 0x200D) or 0x1F3FB <= c.code <= 0x1F3FF for c in chars)
    if any(c.code == 0x20E3 for c in chars) or regional >= 2 or (pictograph and presentation):
        return "emoji"
    if any(letter(c) for c in chars):
        return "word"
    if any(digit(c) for c in chars):
        return "number"
    if any(punctuation(c) for c in chars):
        return "punctuation"
    return "symbol"


def primary_subtag(language: str) -> str:
    """The tag's lower-cased primary subtag, or "" when it isn't two or three letters."""
    subtag = re.split("[-_]", language, maxsplit=1)[0]
    return subtag.lower() if 2 <= len(subtag) <= 3 and subtag.isascii() and subtag.isalpha() else ""


@cache
def stopword_lists() -> tuple[dict[str, str], dict[str, frozenset[str]]]:
    return codes(), {code: frozenset(words) for code, words in stopwords().items()}


def segments(text: str, language: str | None) -> dict:
    """The segments scheme, as core gives it with its fallback segmenter: a Tokenization's fields
    apart from version and unicode_version. Text core refuses, with a NUL or a lone surrogate,
    which isn't UTF-8, raises ValueError."""
    if "\0" in text or any(0xD800 <= ord(c) <= 0xDFFF for c in text):
        raise ValueError("Text must be valid UTF-8 without NUL characters.")
    chars = characters(text)
    encoded = text.encode()
    selectors, lists = stopword_lists()
    stopword_list = selectors.get(primary_subtag(language)) if language else None
    tokens = []
    for start, end in split_keycaps(text, token_spans(chars)):
        piece = encoded[start:end].decode()
        kind = token_kind(piece)
        normalized = fold(piece) if kind in ("word", "number") else piece
        tokens.append({"start": start, "end": end, "text": piece, "kind": kind, "normalized": normalized,
                       "stopword": kind == "word" and stopword_list is not None
                       and normalized in lists[stopword_list]})
    return {
        "scheme": "segments", "language": language, "stemmer": None, "stopwords": stopword_list,
        "segmenter": SEGMENTER, "tokens": tokens,
        "sentences": [{"start": start, "end": end} for start, end in sentence_spans(chars)],
    }
