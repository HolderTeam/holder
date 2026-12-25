"""Vocabulary matching as core's suggest_card_connections does it, for plain text cards.

Standard library only: tokenize's stems output for the card and for each tag or title is its input,
and get_term_statistics gives rarity. Core's Markdown reading is checked by core's own tests.
"""

from __future__ import annotations

import math
import re
import unicodedata
from dataclasses import dataclass, field

from .keyphrase_reference import rarity, sentence_indices

VERSION = 2
"""Raised whenever matching or ranking change, as core's kConnectionsVersion."""
MAX_TITLE_WORDS = 8
TITLE_WEIGHT = 3.0
UNITS = ("word", "number")
JOINERS = ("-", "_", "/", "'", "\u2019")
TAG = re.compile(r"#[A-Za-z][A-Za-z0-9_/-]*")


def caseless(text: str) -> str:
    """Unicode's canonical caseless key, as core's caseless_key gives it."""
    return unicodedata.normalize("NFC", unicodedata.normalize("NFD", text).casefold())


def tag_words(tag: str) -> str:
    """The words a tag matches as: its last part, split at - and _."""
    return tag.rsplit("/", 1)[-1].replace("-", " ").replace("_", " ")


@dataclass
class Entry:
    stems: list[str]
    folded: list[str]
    exact_only: bool = False


def entry(tokens: list[dict], tag: bool) -> Entry:
    """A tag's or title's words from its own tokens; no stems when it can't match."""
    units = [token for token in tokens if token["kind"] in UNITS]
    out = Entry([token["normalized"] for token in units], [caseless(token["text"]) for token in units],
                exact_only=not tag and len(units) == 1)
    has_word = any(token["kind"] == "word" and not token["stopword"] for token in units)
    if not has_word or (not tag and len(units) > MAX_TITLE_WORDS):
        out.stems = []
    return out


def tag_spans(body: str, body_start: int) -> list[tuple[int, int]]:
    """The card's own tag occurrences, in the card's text."""
    return [(body_start + found.start(), body_start + found.end()) for found in TAG.finditer(body)]


@dataclass
class Match:
    exact: bool = False
    occurrences: list[tuple[int, int]] = field(default_factory=list)
    exacts: list[bool] = field(default_factory=list)


def match(tokens: list[dict], sentences: list[dict], left_out: list[tuple[int, int]],
          entries: list[Entry]) -> dict[int, Match]:
    """Each entry that occurs, by its index."""
    sentence_of = sentence_indices(tokens, sentences)
    units: list[tuple[int, bool]] = []  # Token index, joined to the unit before.
    divided, run_sentence = True, None
    for i, token in enumerate(tokens):
        if any(token["start"] < end and start < token["end"] for start, end in left_out):
            divided = True
            continue
        if token["kind"] not in UNITS:
            if token["text"] not in JOINERS:
                divided = True
            continue
        units.append((i, not divided and run_sentence == sentence_of[i]))
        run_sentence, divided = sentence_of[i], False
    found: dict[int, Match] = {}
    for u in range(len(units)):
        for e, item in enumerate(entries):
            n = len(item.stems)
            if not n or u + n > len(units):
                continue
            if any(tokens[units[u + k][0]]["normalized"] != item.stems[k] for k in range(n)):
                continue
            if not all(units[u + k][1] for k in range(1, n)):
                continue
            exact = all(caseless(tokens[units[u + k][0]]["text"]) == item.folded[k] for k in range(n))
            if item.exact_only and not exact:
                continue
            hit = found.setdefault(e, Match())
            hit.occurrences.append((tokens[units[u][0]]["start"], tokens[units[u + n - 1][0]]["end"]))
            hit.exacts.append(exact)
    # An occurrence within a longer one of another entry gives way to it.
    spans = [span for hit in found.values() for span in hit.occurrences]

    def covered(span: tuple[int, int]) -> bool:
        return any(start <= span[0] and span[1] <= end and end - start > span[1] - span[0]
                   for start, end in spans)

    out: dict[int, Match] = {}
    for e, hit in found.items():
        kept = [(span, exact) for span, exact in zip(hit.occurrences, hit.exacts, strict=True) if not covered(span)]
        if kept:
            out[e] = Match(any(exact for _, exact in kept), [span for span, _ in kept], [exact for _, exact in kept])
    return out


def score(occurrences: list[tuple[int, int]], stems: list[str], rarities: dict[str, float],
          title_end: int, length: int) -> float:
    """How strongly a card mentions an entry, above 0 and below 1."""
    mean = sum(rarities[stem] for stem in stems) / len(stems)
    mentions = sum(TITLE_WEIGHT if start < title_end else 1.0 for start, _ in occurrences)
    early = 1 + 0.5 * (1 - occurrences[0][0] / max(1, length))
    strength = mean * math.log2(1 + mentions) * early
    return strength / (1 + strength)


__all__ = ["VERSION", "Entry", "Match", "caseless", "entry", "match", "rarity", "score", "tag_spans",
           "tag_words"]
