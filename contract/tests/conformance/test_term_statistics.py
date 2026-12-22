"""Term statistics through core's C API and the daemon, against counts from tokenize."""

import os
from collections import Counter
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")

CARDS = [
    ("Libraries", "The library lends 42 libraries' worth of books."),
    ("Running notes", "Runners were running; the run ran on. 3.5 km!"),
    ("Café", "Naïve café owners in Straße 7 — l'été arrive. 🙂"),
    ("Empty", ""),
    ("东京", "我们去北京。Москва — столица."),
]


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP term statistics conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C term statistics conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def recount(transport, cards, language):
    """Each term's card count and occurrences, from tokenize's stems scheme, as a caller could."""
    cards_with, occurrences = Counter(), Counter()
    for title, content in cards:
        terms = Counter()
        for text in (title, content):
            result = transport.call("tokenize", request={"text": text, "language": language, "scheme": "stems"})
            terms.update(token["normalized"] for token in result["tokens"] if token["kind"] in ("word", "number"))
        cards_with.update(terms.keys())
        occurrences.update(terms)
    return cards_with, occurrences


@pytest.mark.parametrize("language", ["en", "fr", None])
def test_term_statistics_match_counts_from_tokenize(transport, language):
    project = transport.create_project("Term statistics")
    ids = [transport.call("create_card", project_id=project, card={"title": title, "content": content})["card_id"]
           for title, content in CARDS]
    cards_with, occurrences = recount(transport, CARDS, language)
    terms = [*sorted(cards_with), "absent"]
    result = transport.call("get_term_statistics", request={"project_id": project, "language": language, "terms": terms})
    assert result["complete"]
    assert result["language"] == language
    assert result["live_cards"] == result["counted_cards"] == len(CARDS)
    assert result["distinct_terms"] == len(cards_with)
    assert result["occurrences"] == sum(occurrences.values())
    assert [(row["term"], row["cards"], row["occurrences"]) for row in result["terms"]] == [
        (term, cards_with[term], occurrences[term]) for term in terms
    ]

    transport.call("trash_card", project_id=project, card_id=ids[0])
    cards_with, occurrences = recount(transport, CARDS[1:], language)
    result = transport.call("get_term_statistics", request={"project_id": project, "language": language, "terms": terms})
    assert result["counted_cards"] == len(CARDS) - 1
    assert result["occurrences"] == sum(occurrences.values())
    assert [row["cards"] for row in result["terms"]] == [cards_with[term] for term in terms]


def test_term_statistics_share_counts_between_equivalent_tags(transport):
    project = transport.create_project("Term statistics tags")
    transport.call("create_card", project_id=project, card={"title": "Runs", "content": "running runner"})
    english = transport.call("get_term_statistics", request={"project_id": project, "language": "en-GB", "terms": ["run"]})
    assert english["language"] == "en"
    assert english["stemmer"] == "en"
    assert english["terms"][0]["cards"] == 1


def test_term_statistics_refuse_unknown_projects_and_too_many_terms(transport):
    with pytest.raises(OperationError) as error:
        transport.call("get_term_statistics", request={"project_id": "missing", "language": "en", "terms": ["a"]})
    assert error.value.kind == "NotFound"
    project = transport.create_project("Term statistics limits")
    with pytest.raises(OperationError) as error:
        transport.call("get_term_statistics", request={"project_id": project, "language": "en", "terms": ["a"] * 1001})
    assert error.value.kind == "InvalidArgument"
    for budget in (-1, 2001):
        with pytest.raises(OperationError) as error:
            transport.call("get_term_statistics", request={"project_id": project, "language": "en", "terms": ["a"],
                                                           "budget_ms": budget})
        assert error.value.kind == "InvalidArgument"
    result = transport.call("get_term_statistics", request={"project_id": project, "language": "en", "terms": ["a"],
                                                            "budget_ms": 1})
    assert result["complete"]


def test_term_statistics_with_a_zero_budget_count_nothing(transport):
    project = transport.create_project("Term statistics peek")
    for title in ("One", "Two"):
        transport.call("create_card", project_id=project, card={"title": title, "content": "Quokka words."})

    def read(budget):
        return transport.call("get_term_statistics", request={"project_id": project, "language": "en",
                                                              "terms": ["quokka"], "budget_ms": budget})

    cold = read(0)
    assert (cold["complete"], cold["live_cards"], cold["counted_cards"]) == (False, 2, 0)
    assert cold["terms"][0]["cards"] == 0
    full = read(2000)
    assert full["complete"]
    assert read(0) == full
