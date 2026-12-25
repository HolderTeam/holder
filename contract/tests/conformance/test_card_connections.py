"""A card's suggested tags and links through core's C API and the daemon, against the Python reference.

The reference reads each card's title and body as one plain text, as core reads cards that hold no
Markdown, and tokenises each tag and title alone, where core tokenises them in batches.
"""

import math
import os
import random
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract
from test_support.similarity_reference import carried_tags
from test_support.vocabulary_reference import VERSION, caseless, entry, match, rarity, score, tag_spans, tag_words

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")

CARDS = [
    ("Tagged", "Kept for its tags. #machine-learning #garden/roses #poetry/roses #compost #rottnest-island"),
    ("Quartz Garden", "A place."),
    ("quartz garden", "Another, of the same name."),
    ("Rottnest Island", "Where the quokka lives."),
    ("Gardening", "A hobby."),
    ("Garden", "A place again."),
    ("Walking notes", ("I walked to the Quartz Garden and read about machine learning. Roses grow there; "
                       "machines learned nothing. The gardens were quiet, and gardening was hard. "
                       "#compost")),
    ("Island compost", "Rottnest island compost. Quokka-friendly roses and Café gardening."),
    ("Empty", ""),
]


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP card connection conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C card connection conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def project_with_cards(transport, cards=CARDS):
    project = transport.create_project("Card connections")
    ids = [transport.call("create_card", project_id=project, card={"title": title, "content": content})["card_id"]
           for title, content in cards]
    return project, ids


def suggest(transport, project, card, limit=10, budget_ms=2000):
    return transport.call("suggest_card_connections", request={
        "project_id": project, "card_id": card, "language": "en", "limit": limit, "budget_ms": budget_ms})


def tokens_of(transport, text):
    return transport.call("tokenize", request={"text": text, "language": "en", "scheme": "stems"})


def expected(transport, project, ids, index, linked=(), cards=CARDS):
    title, body = cards[index]
    card = ids[index]
    text = f"{title}\n\n{body}"
    read = tokens_of(transport, text)
    title_end = len(title.encode())
    body_start = title_end + 2
    carried = set(transport.call("get_card", project_id=project, card_id=card)["tags"])
    tags = [row["tag"] for row in transport.call("list_project_tags", project_id=project)
            if row["tag"] not in carried]
    others = [(ids[i], cards[i][0]) for i in range(len(cards)) if ids[i] != card]
    same = {}
    for _, other in others:
        same[caseless(other)] = same.get(caseless(other), 0) + 1
    titles = [(other_id, other) for other_id, other in others if other_id not in linked]
    sources = [("tag", tag) for tag in tags] + [("link", pair) for pair in titles]
    entries = [entry(tokens_of(transport, tag_words(tag))["tokens"], True) for tag in tags] + \
        [entry(tokens_of(transport, other)["tokens"], False) for _, other in titles]
    found = match(read["tokens"], read["sentences"], tag_spans(body, body_start), entries)
    terms = sorted({stem for e in found for stem in entries[e].stems})
    stats = transport.call("get_term_statistics", request={"project_id": project, "language": "en", "terms": terms})
    assert stats["complete"]
    rarities = {row["term"]: rarity(stats["counted_cards"], row["cards"]) for row in stats["terms"]}
    length = read["tokens"][-1]["end"] if read["tokens"] else 1
    ranked = []
    named_in_title = set()
    for e, hit in found.items():
        kind, what = sources[e]
        name = what if kind == "tag" else what[1]
        spans = {"title": [], "body": []}
        for start, end in hit.occurrences:
            if start < title_end:
                spans["title"].append({"start": start, "end": end})
            else:
                spans["body"].append({"start": start - body_start, "end": end - body_start})
        ranked.append((not hit.exact, -score(hit.occurrences, entries[e].stems, rarities, title_end, length),
                       hit.occurrences[0][0], name, kind, what, hit.exact, spans))
        if kind == "tag" and any(exact and start < title_end for (start, _), exact in
                                 zip(hit.occurrences, hit.exacts, strict=True)):
            named_in_title.add(what)
    ranked.sort(key=lambda row: row[:4])
    similar = transport.call("find_similar_cards", request={
        "project_id": project, "card_id": card, "language": "en", "limit": 10, "budget_ms": 2000})
    found = [(item["card"]["card_id"], item["score"]) for item in similar["cards"]]
    tags_of = {other: transport.call("get_card", project_id=project, card_id=other)["tags"] for other, _ in found}
    shared = {tag: by for tag, by in carried_tags(found, tags_of, similar["counted_cards"]).items()
              if tag not in carried}
    out = {"tags": [], "links": []}
    for _, negative, _, _, kind, what, exact, spans in ranked:
        if kind == "tag":
            out["tags"].append({"tag": what, "found_by": "vocabulary", "exact": exact, "score": -negative, **spans,
                                "similar_cards": shared.get(what, (0, []))[1]})
        else:
            out["links"].append({"card_id": what[0], "title": what[1], "ambiguous": same[caseless(what[1])] > 1,
                                 "exact": exact, "score": -negative, **spans})
    mentioned = {row["tag"] for row in out["tags"]}
    out["tags"] += [{"tag": tag, "found_by": "similar", "exact": False, "score": 0, "title": [], "body": [],
                     "similar_cards": cards_with} for tag, (_, cards_with) in sorted(shared.items())
                    if tag not in mentioned]
    # Mentioned and on similar cards, then named exactly in the title, then only on similar cards;
    # the rest stay as ranked.
    out["tags"].sort(key=lambda row: (0 if row["tag"] in mentioned else 2, -shared[row["tag"]][0])
                     if row["tag"] in shared else (1 if row["tag"] in named_in_title else 3, 0))
    return out


def comparable(result):
    tags = [{**t, "similar_cards": [card["card_id"] for card in t["similar_cards"]]} for t in result["tags"]]
    links = [{"card_id": item["card"]["card_id"], "title": item["card"]["title"], "ambiguous": item["ambiguous"],
              "exact": item["exact"], "score": item["score"], "title_spans": item["title"], "body": item["body"]}
             for item in result["links"]]
    return tags, links


def check(actual, wanted):
    tags, links = comparable(actual)
    assert [t["tag"] for t in tags] == [t["tag"] for t in wanted["tags"]]
    for got, want in zip(tags, wanted["tags"], strict=True):
        for field in ("found_by", "exact", "title", "body", "similar_cards"):
            assert got[field] == want[field]
        assert math.isclose(got["score"], want["score"], rel_tol=1e-9)
    assert [link["card_id"] for link in links] == [link["card_id"] for link in wanted["links"]]
    for got, want in zip(links, wanted["links"], strict=True):
        assert (got["ambiguous"], got["exact"], got["title_spans"], got["body"]) == \
            (want["ambiguous"], want["exact"], want["title"], want["body"])
        assert math.isclose(got["score"], want["score"], rel_tol=1e-9)


def test_suggestions_match_the_reference(transport):
    project, ids = project_with_cards(transport)
    for index in range(len(CARDS)):
        result = suggest(transport, project, ids[index])
        assert result["version"] == VERSION
        assert result["complete"]
        assert result["language"] == "en"
        check(result, expected(transport, project, ids, index))


def test_suggestions_match_the_reference_for_generated_projects(transport):
    # Few words, so titles and tags overlap and nest often, and many occurrences cover others.
    words = ["moss", "fern", "oak", "rose", "stone", "Moss", "ferns", "the"]
    generator = random.Random(851)
    for _ in range(3):
        cards = [("Tags", " ".join(f"#{a}-{b}" for a, b in zip(words, reversed(words), strict=True)))]
        for _ in range(8):
            title = " ".join(generator.choice(words) for _ in range(generator.randint(1, 3)))
            body = ". ".join(" ".join(generator.choice(words) for _ in range(generator.randint(3, 12)))
                             for _ in range(generator.randint(1, 4)))
            cards.append((title, body))
        project, ids = project_with_cards(transport, cards)
        suggested = 0
        for index in range(len(cards)):
            result = suggest(transport, project, ids[index], limit=50)
            check(result, expected(transport, project, ids, index, cards=cards))
            suggested += len(result["tags"]) + len(result["links"])
        assert suggested > len(cards)


def test_tags_of_similar_cards_match_the_reference(transport):
    # Tags in front matter, so the cards' words alone make them alike.
    topics = {"bread": ["dough", "oven", "flour", "crust"], "garden/beds": ["soil", "compost", "seed", "spade"]}
    generator = random.Random(852)
    cards = []
    for words in topics.values():
        for _ in range(6):
            cards.append((" ".join(generator.sample(words, 2)), " ".join(generator.choices([*words, "warm"], k=8))))
    cards.append(("Loaf", "Dough for bread, with flour, in the oven."))
    cards.append(("Seed list", "Compost, soil, a spade and warm seed. #loaf #list"))
    cards.append(("My list", "Soil, compost, seed and a spade."))
    cards.append(("Lists", "Soil, compost, seed and a spade: a list."))
    project, ids = project_with_cards(transport, cards)
    for i, card in enumerate(ids[:12]):
        tags = [list(topics)[i // 6]] + (["weekend"] if i % 3 else [])
        for tag in tags[:0 if i in (0, 6) else None]:
            transport.call("add_card_tag", project_id=project, card_id=card, tag=tag)
    ways = set()
    for index in (0, 6, 12, 14, 15, 1, 7):
        result = suggest(transport, project, ids[index])
        assert result["complete"]
        check(result, expected(transport, project, ids, index, cards=cards))
        ways |= {(tag["found_by"], bool(tag["similar_cards"])) for tag in result["tags"]}
    assert {("vocabulary", True), ("similar", True)} <= ways
    assert suggest(transport, project, ids[12])["tags"][0]["tag"] == "bread"
    # Named in the title, before a tag only similar cards carry.
    assert [tag["tag"] for tag in suggest(transport, project, ids[14])["tags"][:2]] == ["list", "garden/beds"]
    # An exact mention in the body doesn't count as the title's.
    assert [tag["tag"] for tag in suggest(transport, project, ids[15])["tags"][:2]] == ["garden/beds", "list"]


def test_suggestions_leave_out_linked_cards_and_keep_existing_links(transport):
    project, ids = project_with_cards(transport)
    walking, quartz = ids[6], ids[1]
    before = suggest(transport, project, walking)
    assert quartz in [item["card"]["card_id"] for item in before["links"]]
    # Linked meanwhile, with a label, as sync might: accepting the stale suggestion keeps it.
    link = {"target_type": "card", "target_id": quartz, "label": "made elsewhere"}
    transport.call("add_card_link", project_id=project, card_id=walking, link=link)
    kept = transport.call("add_card_link", project_id=project, card_id=walking,
                          link={"target_type": "card", "target_id": quartz, "if_absent": True})
    assert kept["label"] == "made elsewhere"
    after = suggest(transport, project, walking)
    assert quartz not in [item["card"]["card_id"] for item in after["links"]]
    check(after, expected(transport, project, ids, 6, linked={quartz}))


def test_a_zero_budget_matches_without_counting(transport):
    project, ids = project_with_cards(transport)
    cold = suggest(transport, project, ids[6], budget_ms=0)
    assert not cold["complete"]
    assert cold["counted_cards"] == 0
    assert [t["tag"] for t in cold["tags"]]
    assert suggest(transport, project, ids[6])["complete"]


def test_refusals(transport):
    project, ids = project_with_cards(transport)
    with pytest.raises(OperationError) as missing:
        suggest(transport, project, "missing")
    assert missing.value.kind == "NotFound"
    for limit in (0, 51):
        with pytest.raises(OperationError) as refused:
            suggest(transport, project, ids[0], limit=limit)
        assert refused.value.kind == "InvalidArgument"
