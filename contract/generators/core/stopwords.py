"""Core's stopword table, generated from the contract's stopword lists (data/stopwords)."""

from __future__ import annotations

import json
from pathlib import Path

from generators.clang_format import clang_format
from generators.common import header_lines
from generators.stopword_lists import DATA, codes, fold, parse, stopwords

__all__ = ["DATA", "PATH", "codes", "fold", "generate_stopwords", "parse", "stopwords"]

PATH = "core/src/text/StopwordData.cpp"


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
