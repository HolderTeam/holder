"""evaluate_suggestions' measurements on a made-up project, through core's C API."""

import json
import os
import signal
import subprocess
import sys
from pathlib import Path

import pytest

from holder_capi import Core
from test_support.contract import extract
from test_support.suggestion_evaluation import Evaluation, evaluate, opening, sample, without_title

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
        core.call("update_card", project_id=project, card_id=card, update={"content": content, "overwrite": True})
    before = contents(core, project)

    report = evaluate(core.call, project, "en")

    assert contents(core, project) == before
    tags = report["tags"]
    assert (tags["cards"], tags["hidden"], tags["on_no_other_card"]) == (2, 3, 1)
    vocabulary, most_used = tags["approaches"]["mentioned"], tags["approaches"]["most_used"]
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


def test_a_title_ending_in_a_hash_is_hidden():
    assert without_title("# Learn C#\n\nBody", "Learn C#") == "Body"
    assert without_title("## Notes ##\n\nBody", "Notes") == "Body"
    assert without_title("# Other\n\nBody", "Notes") == "# Other\n\nBody"


def test_the_opening_line_leaves_out_link_addresses():
    assert opening("![](holder://resource/r1)\n\n- See [the shed](https://example.org/plans) first") == "See the shed first"


def test_a_seed_picks_the_same_cards_from_every_copy():
    def copy(resource_id):
        return [{"title": f"Card {n}", "content": f"![Photo](holder://resource/{resource_id}-{n}) {n}"} for n in range(20)]

    def picked(resource_id):
        return [card["title"] for card in sample(copy(resource_id), 5, 0)]

    assert picked("first") == picked("second")


def test_a_phrase_isnt_marked_down_for_the_words_titles_leave_out(core):
    project = core.create_project("Phrases")
    text = "The history of Rome is long. Every history of Rome starts with a wolf."
    core.call("create_card", project_id=project, card={"title": "History of Rome", "content": text})
    asked = Evaluation(core.call, project, "en").titles(Evaluation(core.call, project, "en").cards())
    assert asked["approaches"]["best_keyphrase"]["f1"] == 1.0


@pytest.mark.skipif(sys.platform == "win32", reason="Windows has no such signals")
@pytest.mark.parametrize("name", ["SIGTERM", "SIGHUP"])
def test_being_stopped_deletes_the_readable_copy(tmp_path, name):
    scripts = Path(__file__).resolve().parents[2] / "scripts"
    code = f"""
import os, signal, sys, tempfile, time
sys.path.insert(0, {str(scripts)!r})
from evaluate_suggestions import clean_up_when_stopped, readable_copy
tempfile.tempdir = {str(tmp_path)!r}
clean_up = tempfile.TemporaryDirectory.cleanup
def asked_again(folder):
    for number in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        os.kill(os.getpid(), number)
    clean_up(folder)
tempfile.TemporaryDirectory.cleanup = asked_again
clean_up_when_stopped()
with readable_copy() as folder:
    print(folder, flush=True)
    time.sleep(60)
"""
    script = subprocess.Popen([sys.executable, "-c", code], stdout=subprocess.PIPE, text=True)
    folder = Path(script.stdout.readline().strip())
    assert folder.is_dir()
    script.send_signal(getattr(signal, name))
    assert script.wait(timeout=30) == 128 + getattr(signal, name)
    script.stdout.close()
    assert not folder.exists()
