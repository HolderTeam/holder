"""Similar cards as core's find_similar_cards scores them, comparing every card.

Standard library only: tokenize's stems output and get_term_statistics are its input. Core may find
its candidates another way in a large project, so there it promises these scores and this order for
the cards it returns, not that it returns the same ones.
"""

from __future__ import annotations

import math
from collections import Counter
from collections.abc import Mapping

from .keyphrase_reference import rarity

VERSION = 1
"""Raised whenever finding or scoring change, as core's kSimilarityVersion."""
MAX_SHARED = 5


def counted(tokens: list[dict]) -> Counter[str]:
    """A card's terms, with how often each occurs."""
    return Counter(token["normalized"] for token in tokens if token["kind"] in ("word", "number"))


def telling(tokens: list[dict]) -> dict[str, str]:
    """The card's terms that aren't only stopwords, each as it is first written."""
    written: dict[str, str] = {}
    said: set[str] = set()
    for token in tokens:
        if token["kind"] in ("word", "number"):
            written.setdefault(token["normalized"], token["text"])
            if not token["stopword"]:
                said.add(token["normalized"])
    return {term: text for term, text in written.items() if term in said}


def similar(card: str, tokens: Mapping[str, list[dict]], cards_with: Mapping[str, int],
            limit: int) -> list[tuple[str, float, list[str]]]:
    """Each similar card's ID, score and shared words, best first."""
    total = len(tokens)
    weights = {
        other: {term: (1 + math.log(n)) * rarity(total, cards_with[term]) for term, n in counted(read).items()}
        for other, read in tokens.items()
    }
    mine = weights[card]
    words = telling(tokens[card])
    found = []
    for other, theirs in weights.items():
        products = {term: value * mine[term] for term, value in theirs.items() if term in mine}
        shared = sorted((term for term in products if term in words), key=lambda term: (-products[term], term))
        if other == card or not shared:
            continue
        score = sum(products.values()) / (math.hypot(*mine.values()) * math.hypot(*theirs.values()))
        found.append((other, min(1.0, score), [words[term] for term in shared[:MAX_SHARED]]))
    return sorted(found, key=lambda row: (-row[1], row[0]))[:limit]
