"""The Python text reference on cases core's own tests fix, without a core to compare with."""

import subprocess
import sys
import unicodedata
from pathlib import Path

import pytest

from test_support.text_reference import pictographs, segments

CONTRACT = Path(__file__).resolve().parents[1]


def tokens(text, language=None):
    return [(token["text"], token["kind"]) for token in segments(text, language)["tokens"]]


def test_words_join_across_apostrophes_and_stops_and_marks_stand_alone():
    assert tokens("can't 3.5 1,000 !?") == [
        ("can't", "word"), ("3.5", "number"), ("1,000", "number"), ("!", "punctuation"), ("?", "punctuation")]


def test_emoji_are_one_token_each_and_lone_pictographs_are_symbols():
    assert tokens("❤️ 👨‍👩‍👧 👍🏽 🇬🇧🇫🇷 © ❤") == [
        ("❤️", "emoji"), ("👨‍👩‍👧", "emoji"), ("👍🏽", "emoji"), ("🇬🇧", "emoji"), ("🇫🇷", "emoji"),
        ("©", "symbol"), ("❤", "symbol")]


def test_keycaps_within_a_token_stand_alone():
    assert tokens("Running1️⃣RUNS 12.3️⃣") == [
        ("Running", "word"), ("1️⃣", "emoji"), ("RUNS", "word"), ("12", "number"), (".", "punctuation"),
        ("3️⃣", "emoji")]


def test_sentences_end_at_stops_with_their_quotes_but_not_at_abbreviations():
    text = 'See e.g. this. "Really?!" she said. 今日は晴れです。明天见！'
    found = [text.encode()[span["start"]:span["end"]].decode() for span in segments(text, None)["sentences"]]
    assert found == ["See e.g. this.", '"Really?!"', "she said.", "今日は晴れです。", "明天见！"]


def test_words_are_folded_and_marked_as_stopwords_in_the_language():
    result = segments("Daß ich ikke", "nb")
    assert result["stopwords"] == "no"
    assert [(token["normalized"], token["stopword"]) for token in result["tokens"]] == [
        ("dass", False), ("ich", False), ("ikke", True)]
    assert segments("the", "zh")["stopwords"] is None
    assert segments("the", None)["tokens"][0]["stopword"] is False


def test_example_texts_keep_to_characters_every_unicode_version_knows():
    # Python, utf8proc and contract/data/unicode can follow different Unicode versions; they agree
    # on characters all of them know. On Python 3.12 (Unicode 15.0) this keeps the examples there.
    for path in sorted((Path(__file__).resolve().parents[1] / "data" / "texts").glob("*.txt")):
        for char in path.read_text(encoding="utf-8"):
            assert unicodedata.category(char) != "Cn", (path.name, f"U+{ord(char):04X}")
    assert 0x1F600 in pictographs() and 0xA9 in pictographs()


def test_text_core_refuses_is_refused():
    for text in ("A\0B", "A\ud800B"):
        with pytest.raises(ValueError):
            segments(text, None)


def test_the_reference_needs_only_the_standard_library():
    # -S leaves out site-packages, so Pydantic and the generators' other dependencies.
    code = "import test_support.text_reference as t; print(len(t.segments('Hello there.', 'en')['tokens']))"
    result = subprocess.run([sys.executable, "-S", "-c", code], cwd=CONTRACT, capture_output=True, text=True, check=False)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == "3"


def test_pictographs_shown_as_emoji_by_default_are_emoji():
    england = "🏴\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F"
    assert tokens(f"😀 ⌚ {england}") == [("😀", "emoji"), ("⌚", "emoji"), (england, "emoji")]
    # Shown as text by default, or asked to be by U+FE0E.
    assert tokens("© ❤ ™ 😀\ufe0e") == [("©", "symbol"), ("❤", "symbol"), ("™", "symbol"), ("😀\ufe0e", "symbol")]
