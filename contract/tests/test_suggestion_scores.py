"""The scores evaluate_suggestions prints, worked by hand; conformance runs it against core."""

import pytest

from test_support.suggestion_evaluation import Overlap, Ranking, opening, sample, without_tag_line, without_title


def test_a_ranking_counts_hidden_tags_among_the_first_shown():
    ranking = Ranking()
    ranking.add(["roses", "compost", "worms", "tools"], {"compost", "tools"})
    ranking.add([], {"roses"})
    report = ranking.report()
    assert report["answered"] == 0.5
    assert report["recall"] == pytest.approx({1: 0, 3: 1 / 3, 5: 2 / 3, 10: 2 / 3})
    # Only what was shown counts: four suggestions are four, even of the first ten.
    assert report["precision"] == pytest.approx({1: 0, 3: 1 / 3, 5: 2 / 4, 10: 2 / 4})
    assert report["mean_reciprocal_rank"] == pytest.approx((1 / 2 + 0) / 2)


def test_an_overlap_weighs_each_card_the_same():
    overlap = Overlap()
    overlap.add({"quartz", "garden"}, {"quartz", "garden", "wall", "plan"})
    overlap.add(set(), {"roses"})
    assert overlap.report() == pytest.approx(
        {"answered": 0.5, "precision": 1 / 2, "recall": 0.5 / 2, "f1": (4 / 6) / 2})


def test_nothing_to_score_scores_nothing():
    assert Ranking().report()["recall"] == dict.fromkeys((1, 3, 5, 10), 0.0)
    assert Overlap().report()["f1"] == 0.0


@pytest.mark.parametrize("content, left", [
    ("# Quartz Garden\n\nRoses.", "Roses."),
    ("\n## quartz garden ##\nRoses.", "Roses."),
    ("# Quartz Gardens\n\nRoses.", "# Quartz Gardens\n\nRoses."),
    ("Quartz garden\n\nRoses.", "Roses."),
    ("Quartz Garden plan\n\nRoses.", "Quartz Garden plan\n\nRoses."),
    ("", ""),
])
def test_only_a_first_line_that_repeats_the_title_goes(content, left):
    assert without_title(content, "Quartz Garden") == left


@pytest.mark.parametrize("content, left", [
    ("Roses.\n\n#garden/roses  #Worms\n", "Roses."),
    ("#worms", ""),
    ("Roses.\n\nAbout #worms", "Roses.\n\nAbout #worms"),
    ("#worms\n\nRoses.\n", "#worms\n\nRoses.\n"),
    ("# Roses", "# Roses"),
    ("", ""),
])
def test_only_a_last_line_of_nothing_but_tags_goes(content, left):
    assert without_tag_line(content) == left


def test_the_opening_is_the_first_line_with_words():
    assert opening("\n---\n\n> ## Roses first\nThen worms.") == "Roses first"
    assert opening("---\n") == ""


def test_a_sample_follows_the_text_not_the_ids():
    cards = [{"card_id": str(i), "title": f"Card {i}", "content": "Text"} for i in range(20)]
    copied = [{**card, "card_id": f"new {card['card_id']}"} for card in reversed(cards)]
    chosen = [card["title"] for card in sample(cards, 5, seed=1)]
    assert len(chosen) == 5
    assert [card["title"] for card in sample(copied, 5, seed=1)] == chosen
    assert [card["title"] for card in sample(cards, 5, seed=2)] != chosen
    assert len(sample(cards, None, seed=1)) == 20
