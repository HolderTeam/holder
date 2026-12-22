"""Unicode's character data as core uses it, from the contract's copy (data/unicode).

Standard library only, so the Python text reference runs without the generators' dependencies.
"""

from __future__ import annotations

from pathlib import Path

UNICODE = Path(__file__).resolve().parents[1] / "data" / "unicode"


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


def emoji_presentation() -> frozenset[int]:
    """Code points that show as emoji by default, without a variation selector."""
    return frozenset(unicode_properties(UNICODE / "emoji-data.txt", {"Emoji_Presentation"}))


def ranges(codes: frozenset[int]) -> list[tuple[int, int]]:
    """[codes] as sorted, inclusive, non-adjacent ranges."""
    out: list[tuple[int, int]] = []
    for code in sorted(codes):
        if out and out[-1][1] + 1 == code:
            out[-1] = (out[-1][0], code)
        else:
            out.append((code, code))
    return out
