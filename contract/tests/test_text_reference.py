"""The Python text reference on cases core's own tests fix, without a core to compare with."""

from test_support.text_reference import pictographs, segments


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


def test_unicode_data_matches_python():
    # contract/data/unicode must follow the Unicode version unicodedata does.
    import unicodedata
    assert unicodedata.unidata_version == "16.0.0"
    assert 0x1F600 in pictographs() and 0xA9 in pictographs()
