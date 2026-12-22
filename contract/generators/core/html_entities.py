"""Core's table of HTML's named character references, generated from the contract's data
(data/html/entities.txt)."""

from __future__ import annotations

from pathlib import Path

from generators.clang_format import clang_format
from generators.common import header_lines

PATH = "core/src/text/HtmlEntityData.cpp"
ENTITIES = Path(__file__).resolve().parents[2] / "data" / "html" / "entities.txt"


def entities() -> list[tuple[str, str]]:
    """Each name, without & and ;, with the text it stands for, sorted by name."""
    out = []
    for line in ENTITIES.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        name, codes = line.split("\t")
        out.append((name, "".join(chr(int(code, 16)) for code in codes.split(" "))))
    return sorted(out)


def literal(text: str) -> str:
    """[text] as a C++ string literal, every byte escaped so no character is misread."""
    return '"' + "".join(f"\\x{byte:02X}" for byte in text.encode()) + '"'


def generate_html_entities() -> str:
    table = entities()
    lines = header_lines(["data/html"], "HTML's named character references, sorted by name, with the UTF-8 "
                         "each stands for. See contract/data/html/README.md.", "cpp")
    lines += ['#include "text/HtmlEntities.h"', "", "#include <array>", "", "namespace holder::text {",
              "namespace {", "", f"constexpr std::array<HtmlEntity, {len(table)}> kEntities{{{{"]
    lines += [f'    {{"{name}", {literal(text)}}},' for name, text in table]
    lines += ["}};", "", "} // namespace", "",
              "std::span<const HtmlEntity> html_entities() { return kEntities; }", "",
              "} // namespace holder::text", ""]
    return clang_format("\n".join(lines), PATH)
