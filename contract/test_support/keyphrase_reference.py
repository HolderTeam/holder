"""Keyphrase extraction as core does it, for plain text, from tokenize's stems output.

Holder's own algorithm, written from the published description of YAKE (Campos et al., 2020), not
from its code. Standard library only: core's tokens, kinds, stems and stopword marks are its
input, so it needs no stemmer. Core's Markdown weighting is checked by core's own tests.
"""

from __future__ import annotations

import math
import unicodedata
from dataclasses import dataclass, field

VERSION = 1
"""Raised whenever candidates, scoring or merging change, as core's kKeyphraseVersion."""
SIMILARITY = 0.8
"""Phrases whose keys share at least this Dice coefficient of character trigrams are near-duplicates."""
UNITS = ("word", "number")


@dataclass
class Term:
    stop: bool = False
    occurrences: int = 0
    sentences: list[int] = field(default_factory=list)
    upper: int = 0  # Capitalised, away from its sentence's first word.
    acronyms: int = 0
    left: list[str] = field(default_factory=list)
    right: list[str] = field(default_factory=list)
    score: float = 0.0


@dataclass
class Candidate:
    terms: list[str]
    weight: float = 0.0
    spellings: dict[str, int] = field(default_factory=dict)
    occurrences: list[tuple[int, int]] = field(default_factory=list)


def capitalised(text: str) -> bool:
    return unicodedata.category(text[0]) in ("Lu", "Lt")


def acronym(text: str) -> bool:
    letters = [c for c in text if unicodedata.category(c).startswith("L")]
    return len(letters) >= 2 and not any(unicodedata.category(c) == "Ll" for c in letters)


def median(values: list[int]) -> float:
    ordered = sorted(values)
    middle = len(ordered) // 2
    if len(ordered) % 2:
        return float(ordered[middle])
    return (ordered[middle - 1] + ordered[middle]) / 2


def trigrams(key: str) -> set[str]:
    return {key} if len(key) < 3 else {key[i:i + 3] for i in range(len(key) - 2)}


def similar(a: set[str], b: set[str]) -> bool:
    return 2 * len(a & b) / (len(a) + len(b)) >= SIMILARITY


def contains(words: list[str], part: list[str]) -> bool:
    """Whether [part] is a run of [words]."""
    return any(words[i:i + len(part)] == part for i in range(len(words) - len(part) + 1))


def runs(tokens: list[dict], sentence_of: list[int], breaks: set[int]) -> list[list[int]]:
    """Runs of adjacent words and numbers within one sentence, unbroken by Markdown."""
    out: list[list[int]] = []
    run: list[int] = []
    for i, token in enumerate(tokens):
        if token["kind"] not in UNITS:
            run = []
            continue
        if run and (run[-1] != i - 1 or sentence_of[run[-1]] != sentence_of[i] or i in breaks):
            run = []
        if not run:
            out.append(run)
        run.append(i)
    return out


def sentence_indices(tokens: list[dict], sentences: list[dict]) -> list[int]:
    """Each token's sentence: the first that ends after the token starts."""
    out, at = [], 0
    for token in tokens:
        while at < len(sentences) - 1 and sentences[at]["end"] <= token["start"]:
            at += 1
        out.append(at)
    return out


def rarity(counted: int, cards: int) -> float:
    """How much rarer than usual a term is across [counted] cards when [cards] of them hold it."""
    return 1 + math.log((counted + 1) / (cards + 1))


def score_terms(tokens: list[dict], sentence_of: list[int], found: list[list[int]],
                sentence_count: int, rarities: dict[str, float]) -> dict[str, Term]:
    terms: dict[str, Term] = {}
    first_in_sentence: set[int] = set()
    seen_sentences: set[int] = set()
    for i, token in enumerate(tokens):
        if token["kind"] in UNITS and sentence_of[i] not in seen_sentences:
            seen_sentences.add(sentence_of[i])
            first_in_sentence.add(i)
    for run in found:
        for k, i in enumerate(run):
            token = tokens[i]
            term = terms.setdefault(token["normalized"], Term())
            term.stop = term.stop or token["stopword"]
            term.occurrences += 1
            term.sentences.append(sentence_of[i])
            if i not in first_in_sentence and capitalised(token["text"]):
                term.upper += 1
            if acronym(token["text"]):
                term.acronyms += 1
            if k > 0:
                term.left.append(tokens[run[k - 1]]["normalized"])
            if k + 1 < len(run):
                term.right.append(tokens[run[k + 1]]["normalized"])
    content = [term for term in terms.values() if not term.stop]
    if not content:
        return terms
    counts = [term.occurrences for term in content]
    mean = sum(counts) / len(counts)
    squares = 0.0
    for count in counts:  # Added in order, as core does: sum() compensates.
        squares += (count - mean) ** 2
    spread = math.sqrt(squares / len(counts))
    most = max(counts)
    for word, term in terms.items():
        if term.stop:
            continue
        casing = max(term.upper, term.acronyms) / (1 + math.log(term.occurrences))
        position = math.log(math.log(4 + median(term.sentences)))  # Sentences counted from 1.
        frequency = term.occurrences / (mean + spread)
        left = len(set(term.left)) / len(term.left) if term.left else 0.0
        right = len(set(term.right)) / len(term.right) if term.right else 0.0
        relatedness = 1 + (left + right) * term.occurrences / most
        different = len(set(term.sentences)) / sentence_count
        term.score = relatedness * position / (casing + frequency / relatedness + different / relatedness)
        if word in rarities:
            term.score /= rarities[word]
    return terms


def rank(tokens: list[dict], sentences: list[dict], limit: int, max_words: int,
         weights: list[float] | None = None, breaks: set[int] | None = None,
         rarities: dict[str, float] | None = None) -> list[dict]:
    """The best [limit] phrases of up to [max_words] words, best first. [rarities] divide terms' scores."""
    weights = weights or [1.0] * len(tokens)
    sentence_of = sentence_indices(tokens, sentences)
    found = runs(tokens, sentence_of, breaks or set())
    terms = score_terms(tokens, sentence_of, found, max(1, len(sentences)), rarities or {})
    candidates: dict[str, Candidate] = {}
    order: list[str] = []
    for run in found:
        for start in range(len(run)):
            for end in range(start + 1, min(len(run), start + max_words) + 1):
                picked = [tokens[i] for i in run[start:end]]
                words = [token["normalized"] for token in picked]
                if terms[words[0]].stop or terms[words[-1]].stop:
                    continue
                if all(token["kind"] == "number" for token in picked):
                    continue
                key = " ".join(words)
                if key not in candidates:
                    candidates[key] = Candidate(words)
                    order.append(key)
                candidate = candidates[key]
                candidate.weight += max(weights[i] for i in run[start:end])
                spelling = " ".join(token["text"] for token in picked)
                candidate.spellings[spelling] = candidate.spellings.get(spelling, 0) + 1
                candidate.occurrences.append((picked[0]["start"], picked[-1]["end"]))
    # A phrase that only ever occurs within a longer one, as "statistics" within "term
    # statistics", is that phrase: once it repeats, so that one occurrence is no evidence.
    within = set()
    for key in order:
        candidate = candidates[key]
        count = len(candidate.occurrences)
        if count < 2:
            continue
        for start in range(len(candidate.terms)):
            for end in range(start + 1, len(candidate.terms) + 1):
                part = " ".join(candidate.terms[start:end])
                if part != key and part in candidates and len(candidates[part].occurrences) == count:
                    within.add(part)
    scored = []
    for key in order:
        if key in within:
            continue
        candidate = candidates[key]
        product, total, content = 1.0, 0.0, 0
        for word in candidate.terms:
            if not terms[word].stop:
                product *= terms[word].score
                total += terms[word].score
                content += 1
        mean = product ** (1 / content)
        scored.append((mean / (candidate.weight * (1 + total / content)), candidate.occurrences[0][0], key))
    scored.sort()
    kept: list[tuple[list[str], set[str]]] = []
    out = []
    for value, _, key in scored:
        if len(out) == limit:
            break
        candidate = candidates[key]
        grams = trigrams(key)
        # Near-duplicates of a better phrase add nothing, nor do longer ones around it that occur
        # only once: a repeated phrase is evidence of its own.
        once = len(candidate.occurrences) == 1
        if any(similar(grams, other) or (once and contains(candidate.terms, better)) for better, other in kept):
            continue
        kept.append((candidate.terms, grams))
        best = max(candidate.spellings.values())
        text = next(spelling for spelling, count in candidate.spellings.items() if count == best)
        out.append({"text": text, "key": key, "score": 1 / (1 + value),
                    "occurrences": [{"start": start, "end": end} for start, end in candidate.occurrences]})
    return out
