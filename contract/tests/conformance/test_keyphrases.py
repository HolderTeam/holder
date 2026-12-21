"""Extract keyphrases through core's C API and the daemon, against the Python reference.

The reference takes tokenize's stems output from the same transport, so it checks scoring and
merging whichever segmenter divided the text: core's own over C, ICU's over HTTP.
"""

import json
import math
import os
from pathlib import Path

import pytest
from hypothesis import HealthCheck, given, settings
from hypothesis import strategies as st

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract
from test_support.keyphrase_reference import VERSION, rank

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
TEXTS = CONTRACT / "data" / "texts"
SETTINGS = settings(max_examples=int(os.environ.get("HOLDER_CONFORMANCE_EXAMPLES", "25")), deadline=None,
                    suppress_health_check=[HealthCheck.function_scoped_fixture])


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP keyphrase conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C keyphrase conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def extract_keyphrases(transport, text, language, fmt="plain", limit=10, max_words=3):
    return transport.call("extract_keyphrases", request={
        "text": text, "language": language, "format": fmt, "limit": limit, "max_words": max_words})


def check_against_reference(transport, text, language, limit=10, max_words=3):
    result = extract_keyphrases(transport, text, language, limit=limit, max_words=max_words)
    tokens = transport.call("tokenize", request={"text": text, "language": language, "scheme": "stems"})
    assert (result["language"], result["stemmer"], result["stopwords"], result["segmenter"]) == (
        language, tokens["stemmer"], tokens["stopwords"], tokens["segmenter"])
    assert (result["version"], result["text_version"]) == (VERSION, tokens["version"])
    assert result["unicode_version"] == tokens["unicode_version"]
    expected = rank(tokens["tokens"], tokens["sentences"], limit, max_words)
    got = result["keyphrases"]
    assert [(p["key"], p["text"], p["occurrences"]) for p in got] == [
        (p["key"], p["text"], p["occurrences"]) for p in expected]
    for have, want in zip(got, expected, strict=True):
        assert math.isclose(have["score"], want["score"], rel_tol=1e-12)
        assert 0 < have["score"] < 1
    return result


def examples():
    for path in sorted(TEXTS.glob("*.txt")):
        language = path.suffixes[0].removeprefix(".")
        yield path.name, path.read_text(encoding="utf-8"), None if language == "und" else language


@pytest.mark.parametrize("name", [name for name, _, _ in examples()])
def test_keyphrases_match_the_reference_for_each_example(transport, name):
    _, text, language = next(example for example in examples() if example[0] == name)
    for limit, max_words in ((10, 3), (100, 5), (3, 1)):
        check_against_reference(transport, text, language, limit, max_words)


WORDS = ["search", "index", "Search", "indexes", "card", "cards", "Holder", "the", "of", "and", "a",
         "API", "NASA", "term", "statistics", "42", "3.5", "über", "Straße", "running", "runs"]


@SETTINGS
@given(st.lists(st.one_of(st.sampled_from(WORDS), st.sampled_from([".", ",", "!", "\n\n", "🙂", "-"])),
                max_size=80),
       st.sampled_from(["en", "de", None]),
       st.integers(1, 100), st.integers(1, 5))
def test_keyphrases_match_the_reference_for_generated_texts(transport, pieces, language, limit, max_words):
    check_against_reference(transport, " ".join(pieces), language, limit, max_words)


def test_keyphrases_merge_stems_and_show_the_usual_spelling(transport):
    text = ("Search indexes keep terms. The search index updates. A search index is rebuilt. "
            "Libraries and a library.")
    result = extract_keyphrases(transport, text, "en")
    phrases = {p["key"]: p for p in result["keyphrases"]}
    assert phrases["search index"]["text"] == "search index"
    assert len(phrases["search index"]["occurrences"]) == 3
    assert phrases["librari"]["text"] in ("Libraries", "library")
    encoded = text.encode()
    for phrase in result["keyphrases"]:
        for span in phrase["occurrences"]:
            assert encoded[span["start"]:span["end"]].decode().lower().startswith(phrase["text"].lower()[:3])


def test_keyphrases_never_begin_or_end_with_a_stopword(transport):
    text = "The Bank of England raised the rate of interest. Later the Bank of England met again."
    result = extract_keyphrases(transport, text, "en", limit=100)
    keys = [p["key"] for p in result["keyphrases"]]
    assert all(not key.startswith(("the ", "of ")) and not key.endswith((" the", " of")) for key in keys)
    # Repeated, the phrase holds its words: "bank" and "england" alone give way to it.
    assert "bank of england" in keys
    assert "bank" not in keys and "england" not in keys


def test_keyphrases_of_markdown_point_into_the_source(transport):
    text = "# Search index\n\nThe **search** index keeps `code words` and [link text](https://example.com).\n"
    result = extract_keyphrases(transport, text, "en", fmt="markdown", limit=100)
    keys = [p["key"] for p in result["keyphrases"]]
    assert keys[0] == "search index"
    assert not any("code" in key or "exampl" in key or "https" in key for key in keys)
    encoded = text.encode()
    spans = [encoded[s["start"]:s["end"]].decode() for s in result["keyphrases"][0]["occurrences"]]
    assert spans == ["Search index", "search** index"]


def test_keyphrases_of_nothing_are_none(transport):
    for text in ("", "the of and", "42 3.5", "!?"):
        assert extract_keyphrases(transport, text, "en")["keyphrases"] == []


@pytest.mark.parametrize("request_fields", [{"limit": 0}, {"limit": 101}, {"max_words": 0}, {"max_words": 6},
                                            {"language": ""}, {"text": "a\u0000b"}])
def test_keyphrases_refuse_bad_requests(transport, request_fields):
    if "\u0000" in request_fields.get("text", "") and not isinstance(transport, Http):
        pytest.skip("a C string ends at its NUL")
    request = {"text": "text", "language": "en", "format": "plain", "limit": 10, "max_words": 3, **request_fields}
    with pytest.raises(OperationError) as error:
        transport.call("extract_keyphrases", request=request)
    assert error.value.kind == "InvalidArgument"


def test_keyphrases_take_defaults_over_http(transport):
    if not isinstance(transport, Http):
        pytest.skip("C passes NULL for a default: covered by the C header's contract")
    body = json.dumps({"text": " ".join(f"word{i} topic{i}." for i in range(30)), "language": "en",
                       "format": "plain"}).encode()
    status, payload = transport.daemon.request("POST", "/text/keyphrases", body)
    assert status == 200
    phrases = payload["data"]["keyphrases"]
    assert len(phrases) == 10
    assert all(len(p["key"].split()) <= 3 for p in phrases)


def test_the_daemon_limits_keyphrase_bodies(transport):
    if not isinstance(transport, Http):
        pytest.skip("core's C API has no limit")
    body = json.dumps({"text": "a " * 50_001, "language": None, "format": "plain"}).encode()
    status, payload = transport.daemon.request("POST", "/text/keyphrases", body)
    assert status == 413
    assert payload["error"]["code"] == "payload_too_large"
