"""Core's stopword table, generated from the contract's stopword lists (data/stopwords)."""

from __future__ import annotations

import json
import unicodedata
from pathlib import Path

from generators.clang_format import clang_format
from generators.common import header_lines

DATA = Path(__file__).resolve().parents[2] / "data" / "stopwords"
PATH = "core/src/text/StopwordData.cpp"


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


def cpp_string(text: str) -> str:
    return json.dumps(text, ensure_ascii=False)


def generate_stopwords(directory: Path = DATA) -> str:
    lists = stopwords(directory)
    lines = header_lines(["data/stopwords"], "Snowball's stopword lists, folded as the tokeniser folds "
                         "words. BSD-3-Clause: see contract/data/stopwords/LICENSE.", "cpp")
    lines += ['#include "text/Stopwords.h"', "", "#include <array>", "", "namespace holder::text {", "namespace {", ""]
    for code, words in lists.items():
        lines.append(f"constexpr std::array<std::string_view, {len(words)}> k_{code}{{")
        lines += [f"    {cpp_string(word)}," for word in words]
        lines += ["};", ""]
    selectors = codes(directory)
    lines.append(f"constexpr std::array<StopwordList, {len(selectors)}> kLists{{{{")
    lines += [f"    {{{cpp_string(code)}, {cpp_string(target)}, k_{target}}}," for code, target in selectors.items()]
    lines += ["}};", "", "} // namespace", "",
              "std::span<const StopwordList> stopword_lists() { return kLists; }", "",
              "} // namespace holder::text", ""]
    return clang_format("\n".join(lines), PATH)
