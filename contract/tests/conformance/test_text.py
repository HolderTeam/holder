"""Tokenize text through core's C API and the daemon, which serves it without a context."""

import json
import os
from pathlib import Path

import pytest

from generators.core.stopwords import stopwords
from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract
from test_support.text_reference import segments

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP text conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C text conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def test_tokenize_gives_the_search_index_terms_with_utf8_spans(transport):
    text = "Café Straße, NAÏVE 3.5!"
    result = transport.call("tokenize", request={"text": text, "language": "fr", "scheme": "index"})
    assert result["scheme"] == "index"
    assert result["language"] is None
    assert result["stemmer"] is None
    assert result["stopwords"] is None
    assert [token["normalized"] for token in result["tokens"]] == ["cafe", "straße", "naive", "3", "5"]
    encoded = text.encode()
    for token in result["tokens"]:
        assert encoded[token["start"]:token["end"]].decode() == token["text"]


def test_tokenize_rejects_an_empty_language(transport):
    with pytest.raises(OperationError) as error:
        transport.call("tokenize", request={"text": "text", "language": "", "scheme": "index"})
    assert error.value.kind == "InvalidArgument"


# The contract currently requires language but lets it be null; #857 is reconsidering how
# presence and nullability are declared, so these cases check today's contract, not a settled rule.
def test_tokenize_accepts_an_explicit_null_language(transport):
    result = transport.call("tokenize", request={"text": "a b", "language": None, "scheme": "index"})
    assert result["language"] is None
    assert [token["normalized"] for token in result["tokens"]] == ["a", "b"]


def test_tokenize_over_http_requires_language_to_be_given(transport):
    if not isinstance(transport, Http):
        pytest.skip("C has no way to leave a field out: NULL is null")
    with pytest.raises(OperationError) as error:
        transport.call("tokenize", request={"text": "a b", "scheme": "index"})
    assert error.value.kind == "InvalidArgument"


def test_the_daemon_limits_tokenize_bodies_and_core_does_not(transport):
    # 100,001 bytes of single-letter tokens would be 50,001 tokens: past the daemon's bound.
    text = "a " * 50_000 + "a"
    if isinstance(transport, Http):
        # A transport limit, not one of tokenize's error kinds: check the daemon's answer directly.
        body = json.dumps({"text": text, "language": None, "scheme": "index"}).encode()
        status, payload = transport.daemon.request("POST", "/text/tokenize", body)
        assert status == 413
        assert payload["error"]["code"] == "payload_too_large"
    else:
        result = transport.call("tokenize", request={"text": text, "language": None, "scheme": "index"})
        assert len(result["tokens"]) == 50_001


def test_tokenize_segments_gives_every_token_with_its_kind(transport):
    result = transport.call("tokenize", request={"text": "Straße RUNNING runs, 3.5. I ❤️ it!",
                                                 "language": "en", "scheme": "segments"})
    assert result["scheme"] == "segments"
    assert result["language"] == "en"
    assert result["stemmer"] is None
    assert result["stopwords"] == "en"
    assert result["version"] >= 1
    assert result["unicode_version"]
    if isinstance(transport, Http):
        assert result["segmenter"].startswith("icu ")
    else:
        assert result["segmenter"] == "utf8proc"
    assert [token["normalized"] for token in result["tokens"]] == [
        "strasse", "running", "runs", ",", "3.5", ".", "i", "❤️", "it", "!"]
    assert [token["kind"] for token in result["tokens"]] == [
        "word", "word", "word", "punctuation", "number", "punctuation", "word", "emoji", "word", "punctuation"]
    assert len(result["sentences"]) == 2


def test_tokenize_index_reports_no_segmenter_or_sentences(transport):
    result = transport.call("tokenize", request={"text": "cats 42", "language": None, "scheme": "index"})
    assert result["segmenter"] is None
    assert result["sentences"] is None
    assert [token["kind"] for token in result["tokens"]] == ["word", "number"]


def test_tokenize_stems_words_in_the_given_language(transport):
    result = transport.call("tokenize", request={"text": "Running RUNS ran", "language": "en-GB",
                                                 "scheme": "stems"})
    assert result["scheme"] == "stems"
    assert result["language"] == "en-GB"
    assert result["stemmer"] == "en"
    assert result["stopwords"] == "en"
    assert [token["normalized"] for token in result["tokens"]] == ["run", "run", "ran"]
    # They name what the scheme chose, whatever the text holds.
    for text in ("", "?!"):
        bare = transport.call("tokenize", request={"text": text, "language": "en", "scheme": "stems"})
        assert (bare["stemmer"], bare["stopwords"]) == ("en", "en")
    assert [token["text"] for token in result["tokens"]] == ["Running", "RUNS", "ran"]


@pytest.mark.parametrize("language", [None, "xx"])
def test_tokenize_stems_only_case_folds_without_a_known_language(transport, language):
    result = transport.call("tokenize", request={"text": "Straße RUNNING", "language": language,
                                                 "scheme": "stems"})
    assert result["language"] == language
    assert result["stemmer"] is None
    assert [token["normalized"] for token in result["tokens"]] == ["strasse", "running"]


def test_tokenize_names_the_stopword_list_apart_from_the_stemmer(transport):
    # Snowball has Norwegian stopwords for nb but no stemmer for it.
    result = transport.call("tokenize", request={"text": "ikke", "language": "nb", "scheme": "stems"})
    assert result["language"] == "nb"
    assert result["stemmer"] is None
    assert result["stopwords"] == "no"
    assert [token["stopword"] for token in result["tokens"]] == [True]



@pytest.mark.parametrize("scheme", ["segments", "stems"])
def test_tokenize_marks_stopwords_in_the_text_language(transport, scheme):
    result = transport.call("tokenize", request={"text": "The cats were under the table. Daß",
                                                 "language": "en", "scheme": scheme})
    assert [(token["text"], token["stopword"]) for token in result["tokens"]] == [
        ("The", True), ("cats", False), ("were", True), ("under", True), ("the", True),
        ("table", False), (".", False), ("Daß", False)]
    result = transport.call("tokenize", request={"text": "Daß ich für dich", "language": "de-AT",
                                                 "scheme": scheme})
    assert all(token["stopword"] for token in result["tokens"])


@pytest.mark.parametrize(("language", "scheme"), [(None, "segments"), ("zh", "segments"), ("en", "index")])
def test_tokenize_marks_no_stopwords_without_a_list(transport, language, scheme):
    result = transport.call("tokenize", request={"text": "the and of", "language": language, "scheme": scheme})
    assert [token["stopword"] for token in result["tokens"]] == [False, False, False]


def test_tokenize_marks_exactly_the_listed_stopwords(transport):
    for language, words in stopwords().items():
        result = transport.call("tokenize", request={"text": " ".join(words), "language": language,
                                                     "scheme": "segments"})
        listed = set(words)
        marked = [token for token in result["tokens"] if token["stopword"]]
        assert all(token["normalized"] in listed for token in marked), language
        assert all(token["stopword"] for token in result["tokens"]
                   if token["kind"] == "word" and token["normalized"] in listed), language
        # Almost every listed word is one token; a few, such as Irish "b'", divide.
        assert len(marked) >= 0.9 * len(words), language


# Over C nothing registers a segmenter, so core divides the text itself; the daemon registers
# ICU's, which divides Chinese, Japanese and Thai into words too.
def test_segment_gives_tokens_and_sentences_by_utf8_spans(transport):
    text = "Café au lait? It's 3.50 today."
    result = transport.call("segment", request={"text": text, "language": None})
    encoded = text.encode()

    def pieces(spans):
        return [encoded[span["start"]:span["end"]].decode() for span in spans]

    if isinstance(transport, Http):
        assert result["segmenter"].startswith("icu ")
    else:
        assert result["segmenter"] == "utf8proc"
    assert pieces(result["tokens"]) == ["Café", "au", "lait", "?", "It's", "3.50", "today", "."]
    assert pieces(result["sentences"]) == ["Café au lait?", "It's 3.50 today."]


def test_the_daemon_divides_japanese_into_words(transport):
    if not isinstance(transport, Http):
        pytest.skip("core's own segmenter keeps a run of Japanese as one word")
    result = transport.call("segment", request={"text": "今日は晴れです。", "language": "ja"})
    assert result["segmenter"].startswith("icu ")
    assert len(result["tokens"]) > 2


def test_segment_keeps_each_emoji_sequence_whole(transport):
    # ICU over HTTP and core's own segmenter over C divide these alike.
    text = "I ❤️ those 👍🏽 🇬🇧 👨‍👩‍👧 1️⃣!?"
    result = transport.call("segment", request={"text": text, "language": None})
    encoded = text.encode()
    assert [encoded[span["start"]:span["end"]].decode() for span in result["tokens"]] == [
        "I", "❤️", "those", "👍🏽", "🇬🇧", "👨‍👩‍👧", "1️⃣", "!", "?"]


def test_segment_gives_each_keycap_its_own_token(transport):
    # Both look past a keycap's marks to the digits and letters around it; core divides them.
    text = "1️⃣2️⃣ Running1️⃣RUNS 12.3️⃣ \u0600 x"
    result = transport.call("segment", request={"text": text, "language": None})
    encoded = text.encode()
    assert [encoded[span["start"]:span["end"]].decode() for span in result["tokens"]] == [
        "1️⃣", "2️⃣", "Running", "1️⃣", "RUNS", "12", ".", "3️⃣", "\u0600", "x"]


def test_segment_rejects_an_empty_language(transport):
    with pytest.raises(OperationError) as error:
        transport.call("segment", request={"text": "a", "language": ""})
    assert error.value.kind == "InvalidArgument"


def test_the_daemon_limits_segment_bodies(transport):
    if not isinstance(transport, Http):
        pytest.skip("core's C API has no limit")
    body = json.dumps({"text": "a " * 50_001, "language": None}).encode()
    status, payload = transport.daemon.request("POST", "/text/segment", body)
    assert status == 413
    assert payload["error"]["code"] == "payload_too_large"


TEXTS = CONTRACT / "data" / "texts"


def examples():
    """Each example text with its language, from names such as note.en.txt; und is none."""
    for path in sorted(TEXTS.glob("*.txt")):
        language = path.suffixes[0].removeprefix(".")
        yield path.name, path.read_text(encoding="utf-8"), None if language == "und" else language


def test_tokenize_segments_match_the_python_reference(tmp_path):
    # The reference reproduces core's fallback segmenter, which C callers get when no host
    # registers one; the daemon registers ICU.
    library = os.environ.get("HOLDER_LIBRARY")
    if not library:
        pytest.skip("set HOLDER_LIBRARY to compare core with the Python reference")
    core = Core(IR, library, tmp_path)
    try:
        for name, text, language in examples():
            for scheme in ("segments", "stems"):
                result = core.call("tokenize", request={"text": text, "language": language, "scheme": scheme})
                expected = segments(text, language)
                assert result["segmenter"] == expected["segmenter"], name
                assert result["sentences"] == expected["sentences"], name
                assert (result["language"], result["stopwords"]) == (language, expected["stopwords"]), name
                assert len(result["tokens"]) == len(expected["tokens"]), (name, scheme)
                for got, want in zip(result["tokens"], expected["tokens"], strict=True):
                    if scheme == "stems" and want["kind"] == "word":
                        # Stems are libstemmer's; the reference stops at folding.
                        got, want = {**got, "normalized": None}, {**want, "normalized": None}
                    assert got == want, (name, scheme)
    finally:
        core.close()

