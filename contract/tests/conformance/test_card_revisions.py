"""Save a card's text from the revision it was read at, through core's C API and the daemon."""

import json
import os
import subprocess
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
LIST = "Milk\n\nFlour\n\nEggs\n"


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP revision conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C revision conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


@pytest.fixture
def card(transport):
    """The card's operations, bound to a new project and card."""
    project = transport.create_project("Revisions")
    first = transport.call("create_card", project_id=project, card={"title": "List", "content": LIST})
    where = {"project_id": project, "card_id": first["card_id"]}

    class Bound:
        start = first["revision"]
        root = Path(transport.call("get_project", project_id=project)["root_path"])
        path = root / first["rel_path"]

        def read(self):
            return transport.call("get_card", **where)

        def save(self, base=None, **update):
            return transport.call("update_card", **where, update={**update, **({"base_revision": base} if base else {})})

        def refused(self, base=None, **update):
            before = self.path.read_bytes()
            with pytest.raises(OperationError) as error:
                self.save(base, **update)
            assert self.path.read_bytes() == before
            return error.value.kind

    return Bound()


def blob_id(path):
    return subprocess.run(["git", "hash-object", "--no-filters", str(path)], capture_output=True, text=True,
                          check=True).stdout.strip()


def test_a_revision_is_the_file_s_git_blob(card):
    assert card.start == card.read()["revision"] == blob_id(card.path)
    saved = card.save(card.start, content="Milk\n")
    assert saved["revision"] == blob_id(card.path) != card.start
    # Nothing to save keeps the revision.
    assert card.save(saved["revision"], content="Milk\n")["revision"] == saved["revision"]


def test_changes_to_different_parts_are_merged(card):
    other = card.save(card.start, content="Milk\n\nFlour\n\nEggs and butter\n")
    merged = card.save(card.start, content="Oat milk\n\nFlour\n\nEggs\n", title="Shopping")
    assert merged["content"] == "Oat milk\n\nFlour\n\nEggs and butter\n"
    assert merged["title"] == "Shopping"
    assert merged["revision"] not in (card.start, other["revision"])
    assert card.read() == merged
    # A title sent as it was read doesn't undo a new one.
    assert card.save(card.start, title="List")["title"] == "Shopping"


def test_clashing_changes_are_refused(card):
    card.save(card.start, content="Rice milk\n\nFlour\n\nEggs\n", title="Food")
    assert card.refused(card.start, content="Oat milk\n\nFlour\n\nEggs\n") == "Conflict"
    assert card.refused(card.start, title="Shopping") == "Conflict"
    # The title would merge, but the change is refused as a whole.
    assert card.refused(card.start, title="Food", content="Oat milk\n\nFlour\n\nEggs\n") == "Conflict"
    assert card.save(card.start, title="Food", content="Rice milk\n\nFlour\n\nEggs\n") == card.read()


def test_an_unchecked_save_has_to_be_asked_for(card):
    assert card.refused(content="Milk\n") == card.refused(title="Food") == "InvalidArgument"
    assert card.refused(card.start, content="Milk\n", overwrite=True) == "InvalidArgument"
    card.save(card.start, content="Rice milk\n")
    assert card.save(content="Oat milk\n", overwrite=True)["content"] == "Oat milk\n"
    # Its place needs neither.
    assert card.save(sort_key=3.0)["sort_key"] == 3.0


def test_a_revision_of_anything_else_is_refused(transport, card):
    card.save(card.start, content="Milk\n")
    project = card.read()["project_id"]
    other = transport.call("create_card", project_id=project, card={"title": "Other", "content": LIST})
    commit = subprocess.run(["git", "-C", str(card.root), "rev-parse", "HEAD"], capture_output=True, text=True,
                            check=True).stdout.strip()
    for revision in ("0" * 40, "x" * 40, commit, other["revision"]):
        assert card.refused(revision, content="Eggs\n") == "Conflict", revision


def test_a_file_edited_outside_holder_is_merged_too(card):
    edited = card.path.read_text(encoding="utf-8").replace("Eggs", "Eggs and butter")
    card.path.write_text(edited, encoding="utf-8")
    read = card.read()
    assert (read["revision"], read["content"]) == (blob_id(card.path), "Milk\n\nFlour\n\nEggs and butter\n")

    merged = card.save(card.start, content="Oat milk\n\nFlour\n\nEggs\n")
    assert merged["content"] == "Oat milk\n\nFlour\n\nEggs and butter\n"
    # Git never had the outside edit in a commit, but a client that read it can still save from it.
    again = card.save(read["revision"], title="Shopping", content="Milk\n\nFlour\n\nEggs and butter\n")
    assert (again["title"], again["content"]) == ("Shopping", merged["content"])


def test_merge_text_keeps_an_editor_s_typing(transport, card):
    card.save(card.start, content="Milk\n\nFlour\n\nEggs and butter\n")
    sent = "Oat milk\n\nFlour\n\nEggs\n"
    saved = card.save(card.start, content=sent)
    typed = "Oat milk, two\n\nFlour\n\nEggs\n"

    def merge(base, mine, theirs):
        return transport.call("merge_text", request={"base": base, "mine": mine, "theirs": theirs})["text"]

    shown = merge(sent, typed, saved["content"])
    assert shown == "Oat milk, two\n\nFlour\n\nEggs and butter\n"
    assert card.save(saved["revision"], content=shown)["content"] == shown
    assert merge(sent, "Oat milk\n\nFlour\n\nNo eggs\n", saved["content"]) is None
    if isinstance(transport, Http):
        body = json.dumps({"base": "a\0", "mine": "a", "theirs": "a"}).encode()
        assert transport.daemon.request("POST", "/text/merge", body)[0] == 400


def commits(card):
    return int(subprocess.run(["git", "-C", str(card.root), "rev-list", "--count", "HEAD"], capture_output=True,
                              text=True, check=True).stdout)


def test_keeping_both_saves_the_new_text_and_a_copy_of_the_old(transport, card):
    where = {"project_id": card.read()["project_id"], "card_id": card.read()["card_id"]}
    transport.call("add_card_tag", **where, tag="shopping")
    transport.call("add_card_milestone", **where, milestone={"kind": "due", "dates": [
        {"role": "at", "date": "2027-01-02"}]})
    theirs = card.save(card.start, content="Rice milk\n\nFlour\n\nEggs\n", title="Food")
    mine = "Oat milk\n\nFlour\n\nEggs\n"
    assert card.refused(card.start, content=mine) == "Conflict"

    before = commits(card)
    kept = transport.call("keep_both_card_versions", **where,
                          version={"replaced_revision": theirs["revision"], "content": mine})
    assert commits(card) == before + 1
    assert kept["card"] == card.read()
    assert (kept["card"]["title"], kept["card"]["content"]) == ("Food", mine)
    copy = kept["copy_card"]
    assert copy == transport.call("get_card", project_id=where["project_id"], card_id=copy["card_id"])
    assert (copy["title"], copy["content"], copy["tags"]) == ("Food (conflicted copy)", theirs["content"], ["shopping"])
    milestones = transport.call("list_card_milestones", project_id=where["project_id"], card_id=copy["card_id"])
    assert [milestone["dates"][0]["date"] for milestone in milestones] == ["2027-01-02"]

    # It is settled like a copy a sync made.
    pair = transport.call("compare_conflict_copy", project_id=where["project_id"], copy_id=copy["card_id"])
    assert (pair["original"], pair["copy_card"]) == (kept["card"], copy)


def test_keeping_both_replaces_only_the_version_it_names(transport, card):
    where = {"project_id": card.read()["project_id"], "card_id": card.read()["card_id"]}

    def keep(revision, **version):
        return transport.call("keep_both_card_versions", **where, version={"replaced_revision": revision, **version})

    seen = card.save(card.start, content="Rice milk\n")
    # The card moves on again, in Holder or outside it, after the editor read it.
    card.save(seen["revision"], content="Soya milk\n")
    for revision in (card.start, seen["revision"], "0" * 40):
        before = card.path.read_bytes(), commits(card)
        with pytest.raises(OperationError) as error:
            keep(revision, content="Oat milk\n")
        assert error.value.kind == "Conflict"
        assert (card.path.read_bytes(), commits(card)) == before

    card.path.write_text(card.path.read_text(encoding="utf-8").replace("Soya", "Goat"), encoding="utf-8")
    kept = keep(card.read()["revision"], content="Oat milk\n", title="Mine")
    assert (kept["card"]["title"], kept["card"]["content"]) == ("Mine", "Oat milk\n")
    assert (kept["copy_card"]["title"], kept["copy_card"]["content"]) == ("List (conflicted copy)", "Goat milk\n")


def test_keeping_both_of_the_same_text_keeps_one(transport, card):
    before = commits(card)
    kept = transport.call("keep_both_card_versions", project_id=card.read()["project_id"],
                          card_id=card.read()["card_id"], version={"replaced_revision": card.start, "content": LIST})
    assert kept == {"card": card.read(), "copy_card": None}
    assert commits(card) == before
