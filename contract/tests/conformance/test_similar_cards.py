"""Similar cards through core's C API and the daemon, against the Python reference."""

import math
import os
import random
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract
from test_support.similarity_reference import MAX_SHARED, VERSION, counted, similar

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")

CARDS = [
    ("Tomatoes", "Tomatoes need compost and warm soil. Water the tomatoes daily."),
    ("Compost heap", "Turn the compost weekly. Warm compost makes good soil."),
    ("Growing a tomato", "The first tomato was ripe in July."),
    ("Sourdough", "Feed the starter daily with flour and water."),
    ("Café opening hours", "The café opens at 9."),
    ("Only stopwords", "The and of it was."),
    ("Empty", ""),
]


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP similar card conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C similar card conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def project_with_cards(transport, cards=CARDS):
    project = transport.create_project("Similar cards")
    ids = [transport.call("create_card", project_id=project, card={"title": title, "content": content})["card_id"]
           for title, content in cards]
    return project, ids


def find(transport, project, card, limit=10, budget_ms=2000):
    return transport.call("find_similar_cards", request={
        "project_id": project, "card_id": card, "language": "en", "limit": limit, "budget_ms": budget_ms})


def tokens_of(transport, title, body):
    # Counted apart, so nothing runs from the title into the body.
    return [token for text in (title, body) if text for token in transport.call(
        "tokenize", request={"text": text, "language": "en", "scheme": "stems"})["tokens"]]


def check(transport, project, ids, cards, limit=10):
    tokens = {card: tokens_of(transport, *text) for card, text in zip(ids, cards, strict=True)}
    terms = sorted({term for read in tokens.values() for term in counted(read)})
    stats = transport.call("get_term_statistics", request={"project_id": project, "language": "en", "terms": terms})
    assert stats["complete"]
    cards_with = {row["term"]: row["cards"] for row in stats["terms"]}
    results = 0
    for card in ids:
        result = find(transport, project, card, limit)
        assert (result["version"], result["complete"], result["language"]) == (VERSION, True, "en")
        assert result["counted_cards"] == result["live_cards"] == len(ids)
        wanted = similar(card, tokens, cards_with, len(ids))
        scores = {other: (score, shared) for other, score, shared in wanted}
        assert len(result["cards"]) == min(limit, len(wanted))
        # Rounding may put scores this close in either order, so each place is compared by score.
        for got, want in zip(result["cards"], wanted, strict=False):
            score, shared = scores[got["card"]["card_id"]]
            assert got["card"]["title"] == cards[ids.index(got["card"]["card_id"])][0]
            assert math.isclose(got["score"], score, rel_tol=1e-9)
            assert math.isclose(got["score"], want[1], rel_tol=1e-9)
            assert sorted(got["shared"]) == sorted(shared) or len(shared) == MAX_SHARED
        results += len(result["cards"])
    return results


def test_similar_cards_match_the_reference(transport):
    project, ids = project_with_cards(transport)
    check(transport, project, ids, CARDS)
    found = find(transport, project, ids[0])["cards"]
    assert {item["card"]["title"] for item in found[:2]} == {"Growing a tomato", "Compost heap"}
    assert next(item for item in found if item["card"]["card_id"] == ids[2])["shared"] == ["Tomatoes"]
    # Stopwords alone make no two cards similar.
    assert find(transport, project, ids[5])["cards"] == []
    assert find(transport, project, ids[6])["cards"] == []

    generator = random.Random(852)
    words = ["moss", "fern", "ferns", "oak", "rose", "Roses", "stone", "the", "and", "7"]
    cards = [(" ".join(generator.choices(words, k=2)), " ".join(generator.choices(words, k=generator.randint(0, 12))))
             for _ in range(12)]
    project, ids = project_with_cards(transport, cards)
    assert check(transport, project, ids, cards, limit=5) > len(cards)


def test_listed_tags_and_trashed_cards_do_not_count(transport):
    project, ids = project_with_cards(transport)
    before = find(transport, project, ids[3])
    for card in (ids[3], ids[4]):
        transport.call("add_card_tag", project_id=project, card_id=card, tag="quokka")
    assert find(transport, project, ids[3])["cards"] == before["cards"]
    assert ids[1] in [item["card"]["card_id"] for item in find(transport, project, ids[0])["cards"]]
    transport.call("trash_card", project_id=project, card_id=ids[1])
    after = find(transport, project, ids[0])
    assert after["complete"]
    assert ids[1] not in [item["card"]["card_id"] for item in after["cards"]]


def test_a_zero_budget_counts_nothing(transport):
    project, ids = project_with_cards(transport)
    cold = find(transport, project, ids[0], budget_ms=0)
    assert (cold["complete"], cold["counted_cards"], cold["cards"]) == (False, 0, [])
    warm = find(transport, project, ids[0])
    assert warm["complete"]
    assert find(transport, project, ids[0], budget_ms=0) == warm


def test_refusals(transport):
    project, ids = project_with_cards(transport)
    with pytest.raises(OperationError) as missing:
        find(transport, project, "missing")
    assert missing.value.kind == "NotFound"
    for limit in (0, 51):
        with pytest.raises(OperationError) as refused:
            find(transport, project, ids[0], limit=limit)
        assert refused.value.kind == "InvalidArgument"
