"""A card's keyphrases through core's C API and the daemon, against the Python reference.

The reference reads the title and body as one plain text, the title weighed as a top heading,
and takes rarity from get_term_statistics: these cards hold no Markdown, so that is what core
reads too.
"""

import math
import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract
from test_support.keyphrase_reference import VERSION, rank, rarity

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
HEADING = 3.0

CARDS = [
    ("Quokka notes", ("Holder keeps notes about the quokka. The quokka lives on Rottnest Island. "
                      "Holder notes say the quokka smiles.")),
    ("Garden plan", "Holder keeps the garden plan. Tomatoes need sun; the garden needs water."),
    ("Reading list", "Holder keeps a reading list. The list holds novels and the odd garden book."),
    ("Empty", ""),
    ("Café", "Naïve café owners in Straße 7 — l'été arrive. Holder notes 🙂"),
]


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP card keyphrase conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C card keyphrase conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def project_with_cards(transport):
    project = transport.create_project("Card keyphrases")
    ids = [transport.call("create_card", project_id=project, card={"title": title, "content": content})["card_id"]
           for title, content in CARDS]
    return project, ids


def card_keyphrases(transport, project, card, language, limit=10, max_words=3):
    return transport.call("get_card_keyphrases", request={
        "project_id": project, "card_id": card, "language": language, "limit": limit, "max_words": max_words})


def counted(language):
    """The primary subtag a project's terms are counted with."""
    return language.split("-")[0].lower() if language else None


def expected(transport, project, title, body, language, limit, max_words):
    text = f"{title}\n\n{body}"
    language = counted(language)
    tokens = transport.call("tokenize", request={"text": text, "language": language, "scheme": "stems"})
    title_end = len(title.encode())
    weights = [HEADING if token["start"] < title_end else 1.0 for token in tokens["tokens"]]
    terms = sorted({token["normalized"] for token in tokens["tokens"] if token["kind"] in ("word", "number")})
    stats = transport.call("get_term_statistics", request={"project_id": project, "language": language, "terms": terms})
    assert stats["complete"]
    rarities = {row["term"]: rarity(stats["counted_cards"], row["cards"]) for row in stats["terms"]}
    out = []
    for phrase in rank(tokens["tokens"], tokens["sentences"], limit, max_words, weights, rarities=rarities):
        spans = phrase.pop("occurrences")
        out.append({**phrase,
                    "title": [span for span in spans if span["start"] < title_end],
                    "body": [{"start": span["start"] - title_end - 2, "end": span["end"] - title_end - 2}
                             for span in spans if span["start"] >= title_end]})
    return tokens, stats, out


@pytest.mark.parametrize("language", ["en", "en-GB", "fr", None])
def test_card_keyphrases_match_the_reference(transport, language):
    project, ids = project_with_cards(transport)
    for (title, body), card in zip(CARDS, ids, strict=True):
        for limit, max_words in ((10, 3), (100, 5)):
            result = card_keyphrases(transport, project, card, language, limit, max_words)
            tokens, stats, want = expected(transport, project, title, body, language, limit, max_words)
            assert (result["language"], result["stemmer"], result["stopwords"], result["segmenter"]) == (
                counted(language), tokens["stemmer"], tokens["stopwords"], tokens["segmenter"])
            assert (result["version"], result["text_version"]) == (VERSION, tokens["version"])
            assert (result["live_cards"], result["counted_cards"], result["complete"]) == (
                stats["live_cards"], stats["counted_cards"], True)
            got = result["keyphrases"]
            assert [(p["key"], p["text"], p["title"], p["body"]) for p in got] == [
                (p["key"], p["text"], p["title"], p["body"]) for p in want], title
            for have, wanted in zip(got, want, strict=True):
                assert math.isclose(have["score"], wanted["score"], rel_tol=1e-12)
            for phrase in got:
                for part, spans in ((title, phrase["title"]), (body, phrase["body"])):
                    for span in spans:
                        assert 0 <= span["start"] < span["end"] <= len(part.encode())


def test_card_keyphrases_favour_words_rare_in_the_project(transport):
    project, _ = project_with_cards(transport)
    title, body = "Zebra", "Holder quokka."
    alone = transport.call("extract_keyphrases", request={
        "text": f"# {title}\n\n{body}", "language": "en", "format": "markdown", "limit": 10, "max_words": 1})
    keys = [p["key"] for p in alone["keyphrases"]]
    assert keys.index("holder") < keys.index("quokka")
    card = transport.call("create_card", project_id=project, card={"title": title, "content": body})["card_id"]
    keys = [p["key"] for p in card_keyphrases(transport, project, card, "en", max_words=1)["keyphrases"]]
    # "holder" is on almost every card, "quokka" on two.
    assert keys.index("quokka") < keys.index("holder")


def test_card_keyphrases_refuse_missing_and_trashed_cards(transport):
    project, ids = project_with_cards(transport)
    for missing_project, card in ((project, "missing-card"), ("missing-project", ids[0])):
        with pytest.raises(OperationError) as error:
            card_keyphrases(transport, missing_project, card, "en")
        assert error.value.kind == "NotFound"
    transport.call("trash_card", project_id=project, card_id=ids[0])
    with pytest.raises(OperationError) as error:
        card_keyphrases(transport, project, ids[0], "en")
    assert error.value.kind == "NotFound"
    # A card with only a title reads its title.
    assert [p["key"] for p in card_keyphrases(transport, project, ids[3], "en")["keyphrases"]] == ["empti"]


@pytest.mark.parametrize("fields", [{"limit": 0}, {"limit": 101}, {"max_words": 0}, {"max_words": 6},
                                    {"language": ""}, {"budget_ms": -1}, {"budget_ms": 2001}])
def test_card_keyphrases_refuse_bad_requests(transport, fields):
    project, ids = project_with_cards(transport)
    request = {"project_id": project, "card_id": ids[0], "language": "en", "limit": 10, "max_words": 3, **fields}
    with pytest.raises(OperationError) as error:
        transport.call("get_card_keyphrases", request=request)
    assert error.value.kind == "InvalidArgument"


@pytest.mark.parametrize("language", ["en-GB", "en-US-u-va-posix"])
def test_card_keyphrases_read_the_card_as_its_project_is_counted(transport, language):
    # A fuller tag may divide words otherwise, as ICU's POSIX variant divides "quartz.zephyr": the
    # card is read with the counts' language, so every word ranked has its own count.
    project = transport.create_project(f"Card keyphrases {language}")
    def create(title, content):
        return transport.call("create_card", project_id=project, card={"title": title, "content": content})["card_id"]

    card = create("Minerals", "Quartz.zephyr and quartz, again quartz.zephyr.")
    create("Other", "Nothing of the kind.")
    result = card_keyphrases(transport, project, card, language)
    assert result["language"] == counted(language)
    words = sorted({word for phrase in result["keyphrases"] for word in phrase["key"].split(" ")})
    stats = transport.call("get_term_statistics", request={"project_id": project, "language": language,
                                                           "terms": words})
    assert stats["complete"]
    assert all(row["cards"] == 1 for row in stats["terms"]), stats["terms"]
