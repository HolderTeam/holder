"""How well suggestions recover what a card's writer chose: hide a card's tags or title, then ask.

Works on any object whose call(operation, **arguments) reaches core, and changes the project it is
given, so give it a copy. What it returns holds only totals: never a tag, a title or a name.
"""

from __future__ import annotations

import hashlib
import re
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass, field
from typing import Any

from .vocabulary_reference import TAG, caseless, tag_words

CUTOFFS = (1, 3, 5, 10)
SUGGESTIONS = 50
HIDDEN_TITLE = "-"
"""A title can't be empty; this one has no words."""
HEADING = re.compile(r"^#{1,6}[ \t]+(.*?)(?:[ \t]+#+)?[ \t]*$")
"""A run of #s closes a heading only after a space: "# Learn C#" is titled "Learn C#"."""
LINK = re.compile(r"!?\[([^\]]*)\]\([^)]*\)")
RESOURCE_ID = re.compile(r"(holder://resource/)[\w-]+")
Call = Callable[..., Any]


@dataclass
class Ranking:
    """Totals for one way of suggesting, over every card asked about."""

    cards: int = 0
    answered: int = 0
    hidden: int = 0
    found: dict[int, int] = field(default_factory=lambda: dict.fromkeys(CUTOFFS, 0))
    shown: dict[int, int] = field(default_factory=lambda: dict.fromkeys(CUTOFFS, 0))
    reciprocal: float = 0.0

    def add(self, suggested: list[str], hidden: set[str]) -> None:
        self.cards += 1
        self.answered += bool(suggested)
        self.hidden += len(hidden)
        for cutoff in CUTOFFS:
            top = suggested[:cutoff]
            self.found[cutoff] += len(hidden.intersection(top))
            self.shown[cutoff] += len(top)
        self.reciprocal += next((1 / rank for rank, tag in enumerate(suggested, 1) if tag in hidden), 0.0)

    def report(self) -> dict[str, Any]:
        """recall: hidden tags found in the first k. precision: of the first k shown, those hidden."""
        return {
            "answered": ratio(self.answered, self.cards),
            "recall": {k: ratio(n, self.hidden) for k, n in self.found.items()},
            "precision": {k: ratio(n, self.shown[k]) for k, n in self.found.items()},
            "mean_reciprocal_rank": ratio(self.reciprocal, self.cards),
        }


@dataclass
class Overlap:
    """Totals for one way of titling a card: the words it shares with the title that was hidden."""

    cards: int = 0
    answered: int = 0
    precision: float = 0.0
    recall: float = 0.0
    f1: float = 0.0

    def add(self, suggested: set[str], hidden: set[str]) -> None:
        shared = len(suggested & hidden)
        self.cards += 1
        self.answered += bool(suggested)
        self.precision += ratio(shared, len(suggested))
        self.recall += ratio(shared, len(hidden))
        self.f1 += ratio(2 * shared, len(suggested) + len(hidden))

    def report(self) -> dict[str, Any]:
        """Each card counts the same, however long its title."""
        return {"answered": ratio(self.answered, self.cards), "precision": ratio(self.precision, self.cards),
                "recall": ratio(self.recall, self.cards), "f1": ratio(self.f1, self.cards)}


def ratio(part: float, whole: float) -> float:
    return part / whole if whole else 0.0


def without_title(content: str, title: str) -> str:
    """The content less a first line that repeats the title, as a heading or plain, as the apps
    write it."""
    lines = content.split("\n")
    first = next((i for i, line in enumerate(lines) if line.strip()), None)
    if first is None:
        return content
    line = lines[first].strip()
    heading = HEADING.match(line)
    if caseless(title.strip()) not in (caseless(line), caseless(heading[1].strip()) if heading else None):
        return content
    return "\n".join(lines[first + 1:]).lstrip("\n")


def without_tag_line(content: str) -> str:
    """The content less its last line, when that holds only tags."""
    text = content.rstrip()
    rest, _, last = text.rpartition("\n")
    return rest.rstrip() if last.strip() and all(map(TAG.fullmatch, last.split())) else content


def has_tags_to_hide(card: dict[str, Any]) -> bool:
    return bool(card["removable_tags"]) or without_tag_line(card["content"]) != card["content"]


def opening(content: str) -> str:
    """The first line with any words, without its Markdown markers or its links' addresses."""
    lines = (LINK.sub(r"\1", line).strip().lstrip("#>*-+ \t") for line in content.split("\n"))
    return next((line for line in lines if any(c.isalnum() for c in line)), "")


def cards_of(call: Call, project_id: str) -> Iterator[dict[str, Any]]:
    cursor = None
    while True:
        page = call("list_cards", project_id=project_id, include_content=False, cursor=cursor)
        yield from page["items"]
        cursor = page["next_cursor"]
        if cursor is None:
            return


def sample(cards: Iterable[dict[str, Any]], count: int | None, seed: int) -> list[dict[str, Any]]:
    """The same cards for the same seed. A copy's card IDs are new, so their text orders them, less
    the IDs of its attachments, which are new too."""
    def key(card: dict[str, Any]) -> bytes:
        content = RESOURCE_ID.sub(r"\1", card["content"])
        return hashlib.sha256(f"{seed}\0{card['title']}\0{content}".encode()).digest()
    return sorted(cards, key=key)[:count]


class Evaluation:
    """One project's copy, read in one language."""

    def __init__(self, call: Call, project_id: str, language: str | None):
        self.call, self.project_id, self.language = call, project_id, language
        self.words: dict[str, str] = {}

    def cards(self) -> list[dict[str, Any]]:
        return [self.call("get_card", project_id=self.project_id, card_id=row["card_id"])
                for row in cards_of(self.call, self.project_id)]

    def ask(self, operation: str, card_id: str, **options: Any) -> dict[str, Any]:
        """The operation's answer once every card is counted."""
        while True:
            answer = self.call(operation, request={
                "project_id": self.project_id, "card_id": card_id, "language": self.language, **options})
            if answer["complete"]:
                return answer

    def stems(self, text: str) -> list[dict[str, Any]]:
        tokens = self.call("tokenize", request={"text": text, "language": self.language, "scheme": "stems"})["tokens"]
        return [token for token in tokens if token["kind"] in ("word", "number")]

    def tag_key(self, tag: str) -> str:
        """A tag's words as keyphrases write their keys."""
        if tag not in self.words:
            self.words[tag] = " ".join(token["normalized"] for token in self.stems(tag_words(tag)))
        return self.words[tag]

    def title_words(self, text: str) -> set[str]:
        return {token["normalized"] for token in self.stems(text) if not token["stopword"]}

    def restore(self, card: dict[str, Any]) -> None:
        self.call("update_card", project_id=self.project_id, card_id=card["card_id"],
                  update={"title": card["title"], "content": card["content"], "overwrite": True})

    def tags(self, cards: list[dict[str, Any]]) -> dict[str, Any]:
        """Hides the tags Holder keeps for each card, and those on a last line of nothing but tags.
        A tag also written in the card's prose stays: there it's part of what the card says."""
        rankings = {name: Ranking() for name in ("suggested", "mentioned", "keyphrases", "most_used")}
        only_here = 0
        for card in cards:
            target = {"project_id": self.project_id, "card_id": card["card_id"]}
            listed: list[str] = []
            try:
                self.call("update_card", **target,
                          update={"content": without_tag_line(card["content"]), "overwrite": True})
                listed = self.call("get_card", **target)["removable_tags"]
                for tag in listed:
                    self.call("remove_card_tag", **target, tag=tag)
                hidden = set(card["tags"]) - set(self.call("get_card", **target)["tags"])
                if not hidden:
                    continue
                counts = {row["tag"]: row["card_count"]
                          for row in self.call("list_project_tags", project_id=self.project_id)}
                # A tag no other card has can't be suggested from the project's own.
                only_here += len(hidden - counts.keys())
                hidden &= counts.keys()
                if hidden:
                    for name, suggested in self.suggested_tags(card, counts).items():
                        rankings[name].add(suggested, hidden)
            finally:
                # Before the text: a tag that's written there isn't added.
                for tag in listed:
                    self.call("add_card_tag", **target, tag=tag)
                self.restore(card)
        any_ranking = rankings["suggested"]
        return {"cards": any_ranking.cards, "hidden": any_ranking.hidden, "on_no_other_card": only_here,
                "approaches": {name: ranking.report() for name, ranking in rankings.items()}}

    def suggested_tags(self, card: dict[str, Any], counts: dict[str, int]) -> dict[str, list[str]]:
        card_id = card["card_id"]
        carried = set(self.call("get_card", project_id=self.project_id, card_id=card_id)["tags"])
        free = sorted((tag for tag in counts if tag not in carried), key=lambda tag: (-counts[tag], tag))
        named: dict[str, list[str]] = {}
        for tag in free:
            named.setdefault(self.tag_key(tag), []).append(tag)
        phrases = self.ask("get_card_keyphrases", card_id, limit=SUGGESTIONS)["keyphrases"]
        connections = self.ask("suggest_card_connections", card_id, limit=SUGGESTIONS)
        return {
            "suggested": [suggestion["tag"] for suggestion in connections["tags"]],
            "mentioned": [suggestion["tag"] for suggestion in connections["tags"]
                          if suggestion["found_by"] == "vocabulary"],
            "keyphrases": [tag for phrase in phrases for tag in named.get(phrase["key"], [])],
            "most_used": free[:SUGGESTIONS],
        }

    def titles(self, cards: list[dict[str, Any]]) -> dict[str, Any]:
        """Hides each card's title, and a first line that repeats it."""
        overlaps = {name: Overlap() for name in ("best_keyphrase", "best_3_keyphrases", "opening_line")}
        for card in cards:
            content = without_title(card["content"], card["title"])
            hidden = self.title_words(card["title"])
            if not hidden or not self.title_words(content):
                continue
            try:
                self.call("update_card", project_id=self.project_id, card_id=card["card_id"],
                          update={"title": HIDDEN_TITLE, "content": content, "overwrite": True})
                # Read as the title is, so the "of" inside a phrase doesn't count against it.
                phrases = [self.title_words(phrase["text"]) for phrase in
                           self.ask("get_card_keyphrases", card["card_id"], limit=3)["keyphrases"]]
            finally:
                self.restore(card)
            overlaps["best_keyphrase"].add(set().union(*phrases[:1]), hidden)
            overlaps["best_3_keyphrases"].add(set().union(*phrases), hidden)
            overlaps["opening_line"].add(self.title_words(opening(content)), hidden)
        return {"cards": overlaps["opening_line"].cards,
                "approaches": {name: overlap.report() for name, overlap in overlaps.items()}}


def evaluate(call: Call, project_id: str, language: str | None, count: int | None = None,
             seed: int = 0) -> dict[str, Any]:
    """Totals for up to count tagged cards, and up to count cards with titles."""
    evaluation = Evaluation(call, project_id, language)
    cards = evaluation.cards()
    return {
        "language": language, "seed": seed, "live_cards": len(cards),
        "tags": evaluation.tags(sample((card for card in cards if has_tags_to_hide(card)), count, seed)),
        "titles": evaluation.titles(sample(cards, count, seed)),
    }
