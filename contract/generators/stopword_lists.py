"""Snowball's stopword lists as core uses them, from the contract's data (data/stopwords).

Standard library only, so the Python text reference runs without the generators' dependencies.
"""

from __future__ import annotations

import json
import unicodedata
from pathlib import Path

DATA = Path(__file__).resolve().parents[1] / "data" / "stopwords"


def fold(word: str) -> str:
    """word as core's tokeniser folds words: canonical caseless matching, so NFD, case-folded, NFC."""
    return unicodedata.normalize("NFC", unicodedata.normalize("NFD", word).casefold())


def parse(text: str) -> list[str]:
    """The words of a Snowball stopword list: on each line, the words before any `|`."""
    return [word for line in text.splitlines() for word in line.split("|", 1)[0].split()]


def stopwords(directory: Path = DATA) -> dict[str, list[str]]:
    """Each list's folded words, sorted, by ISO 639-1 code, with ’ as well as ' in words that have one."""
    lists = {}
    for code in json.loads((directory / "languages.json").read_text(encoding="utf-8")):
        words = {fold(word) for word in parse((directory / f"{code}.txt").read_text(encoding="utf-8"))}
        words |= {word.replace("'", "’") for word in words if "'" in word}
        lists[code] = sorted(words, key=lambda word: word.encode())
    return lists


def codes(directory: Path = DATA) -> dict[str, str]:
    """Every code that selects a list, mapped to the list's ISO 639-1 code."""
    languages = json.loads((directory / "languages.json").read_text(encoding="utf-8"))
    selectors = {code: code for code in languages}
    selectors |= {alias: code for code, entry in languages.items() for alias in entry["aliases"]}
    return dict(sorted(selectors.items()))
