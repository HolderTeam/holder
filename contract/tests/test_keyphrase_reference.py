"""The keyphrase reference on its own, from the text reference's tokens: conformance compares it with core."""

from test_support.keyphrase_reference import rank, trigrams
from test_support.text_reference import segments


def keyphrases(text, limit=10, max_words=3):
    result = segments(text, "en")
    return rank(result["tokens"], result["sentences"], limit, max_words)


def test_a_repeated_phrase_holds_its_words():
    found = keyphrases("Term statistics count terms. Term statistics follow cards. Cards change.")
    keys = [p["key"] for p in found]
    assert "term statistics" in keys
    assert "statistics" not in keys
    assert [p["text"] for p in found if p["key"] == "term statistics"] == ["Term statistics"]


def test_phrases_never_begin_or_end_with_a_stopword_or_hold_only_numbers():
    found = keyphrases("The rate of 42 rose to 43 in the end of the year 2026.", limit=100, max_words=5)
    for phrase in found:
        words = phrase["key"].split()
        assert words[0] not in ("the", "of", "in", "to") and words[-1] not in ("the", "of", "in", "to")
        assert not all(word.isdigit() for word in words)


def test_scores_fall_and_lie_between_0_and_1():
    found = keyphrases("Alpha beta. Gamma alpha. Delta beta alpha. Epsilon.", limit=100)
    scores = [p["score"] for p in found]
    assert scores == sorted(scores, reverse=True)
    assert all(0 < score < 1 for score in scores)


def test_short_keys_are_their_own_trigram():
    assert trigrams("ab") == {"ab"}
    assert trigrams("über") == {"übe", "ber"}


def test_nothing_gives_no_phrases():
    assert keyphrases("") == []
    assert keyphrases("the of and") == []
