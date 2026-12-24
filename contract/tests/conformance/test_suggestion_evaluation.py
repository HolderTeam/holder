"""evaluate_suggestions' measurements on a made-up project, through core's C API."""

import json
import os
from pathlib import Path

import pytest

from holder_capi import Core
from test_support.contract import extract
from test_support.suggestion_evaluation import evaluate

IR = extract(Path(__file__).resolve().parents[2], "interface")

CARDS = [
    # Says its tags in words, so both are found: one Holder keeps, one on both its list and its last line.
    ("Allotment", "# Allotment\n\nThe compost heap is full of worms. Turn the compost heap weekly.\n\n#worms",
     ["compost", "worms"]),
    # Never mentions its tag, which only the most used finds.
    ("Saturday", "# Saturday\n\nTook the ferry to the island.\n\n#compost", []),
    # Its tag is on no other card.
    ("Ledger", "Totals for the year.", ["accounts"]),
    # Written in prose, so it isn't hidden.
    ("Heap", "Ask about #compost and #worms again.", []),
    ("Bins", "Three bins behind the shed.", []),
]


@pytest.fixture
def core(tmp_path):
    library = os.environ.get("HOLDER_LIBRARY")
    if not library:
        pytest.skip("set HOLDER_LIBRARY to run the suggestion evaluation")
    core = Core(IR, library, tmp_path)
    try:
        yield core
    finally:
        core.close()


def contents(core, project):
    rows = core.call("list_cards", project_id=project)["items"]
    cards = [core.call("get_card", project_id=project, card_id=row["card_id"]) for row in rows]
    return sorted((card["title"], card["content"], card["tags"], card["removable_tags"]) for card in cards)


def test_hidden_tags_and_titles_are_scored_and_put_back(core):
    project = core.create_project("Evaluated")
    for title, content, tags in CARDS:
        # Tagged before the text says so too, as a tag already written isn't added.
        card = core.call("create_card", project_id=project, card={"title": title, "content": ""})["card_id"]
        for tag in tags:
            core.call("add_card_tag", project_id=project, card_id=card, tag=tag)
        core.call("update_card", project_id=project, card_id=card, update={"content": content})
    before = contents(core, project)

    report = evaluate(core.call, project, "en")

    assert contents(core, project) == before
    tags = report["tags"]
    assert (tags["cards"], tags["hidden"], tags["on_no_other_card"]) == (2, 3, 1)
    vocabulary, most_used = tags["approaches"]["vocabulary"], tags["approaches"]["most_used"]
    assert vocabulary["answered"] == 0.5
    assert vocabulary["recall"][10] == pytest.approx(2 / 3)
    assert vocabulary["precision"][10] == 1.0
    assert most_used["recall"][10] == 1.0
    assert most_used["precision"][10] < 1.0
    assert report["titles"]["cards"] == len(CARDS)
    # Totals only: nothing anyone wrote.
    written = json.dumps(report).lower()
    assert not any(word in written for word in ("compost", "worms", "accounts", "allotment", "ledger", "evaluated"))
    assert evaluate(core.call, project, "en") == report
