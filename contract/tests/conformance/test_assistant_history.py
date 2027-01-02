"""Check attribution across real saves, project boundaries and daemon restarts."""

import json
import os
from pathlib import Path
from uuid import uuid4

import pytest

from holder_capi import OperationError
from holder_http import Daemon, Http
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]


@pytest.mark.parametrize("privacy", ["plain", "encrypted_git"])
def test_assignment_saves_are_independent_of_the_conversation(monkeypatch, privacy):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to exercise Assistant history")
    monkeypatch.setenv("HOLDER_MODEL_RUNNER_FAKE", "1")
    daemon = Daemon(binary)
    try:
        exercise_history(daemon, privacy, monkeypatch)
    finally:
        daemon.close()


def exercise_history(daemon, privacy, monkeypatch):
    api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon,
               legacy_bad_request_operations=("post_ai_threads",))
    project = api.call("create_project", project={"name": "Research", "privacy_mode": privacy})["project_id"]
    other = api.create_project("Other")
    thread = str(uuid4())
    with pytest.raises(OperationError) as refused:
        api.call("post_ai_threads", request={"project_id": project, "thread_id": "notes", "title": "Notes"})
    assert refused.value.kind == "InvalidArgument"
    api.call("post_ai_threads", request={"project_id": project, "thread_id": thread, "title": "Notes"})
    card = api.call("create_card", project_id=project, card={"title": "Source", "content": "Original"})
    key = {"project_id": project, "card_id": card["card_id"]}

    def history():
        return api.call("get_ai_assignments", project_id=project)

    def change(kind, value, source="source", title=""):
        return {"kind": kind, "value": value, "source": source, "title": title, "target_id": "", "target_revision": ""}

    def apply(changes, before=""):
        current = api.call("get_card", **key)
        common = {"project_id": project, "thread_id": thread}
        run = dict(**common, model="fake-echo", prompt="Organise notes", plan_revision=current["revision"], plan_lookups=True,
                   context={"card_id": card["card_id"]})
        status, _, stream = daemon.exchange("POST", "/ai/runs", json.dumps(run).encode())
        assert status == 200 and b"event: done" in stream, stream[:600]
        event = next(line for line in stream.splitlines() if line.startswith(b"data:"))
        run_id = json.loads(event[5:])["run_id"]
        request = dict(**common, card_id=card["card_id"], source_revision=current["revision"],
                       changes=changes, action="apply", before=before)
        return lambda: api.call("decide_ai_plan", run_id=run_id, request=request)

    assert not history()
    first = apply([change("create", "Private body", "A", "Private title"), change("edit", "Summary"),
                   change("tag", "gardening"), change("link", "A")], "Original")
    result = first()
    assert [row["status"] for row in result] == ["created", "updated", "added", "added"]
    assert not card["written_by_ai"]
    assert not api.call("get_card", **key)["written_by_ai"]
    assert api.call("get_card", project_id=project, card_id=result[0]["card_id"])["written_by_ai"]
    saved, = history()
    assert "Private" not in str(saved) and "gardening" not in str(saved)
    assert len({row["commit_oid"] for row in saved["changes"]}) == 4
    assert saved["changes"][-1]["target_id"] == result[0]["card_id"]
    api.call("update_card", **key, update={"content": "Later human edit", "overwrite": True})
    api.call("update_card", project_id=project, card_id=result[0]["card_id"],
             update={"title": "Renamed later", "overwrite": True})
    assert not api.call("get_card", **key)["written_by_ai"]
    assert not api.call("get_card", project_id=project, card_id=result[0]["card_id"])["written_by_ai"]
    entries = api.call("list_card_history", **key)["entries"]
    assert sum(entry["summary"].startswith("Edited by AI") for entry in entries) == 1
    assert all("Written by AI" not in entry["summary"] for entry in entries)
    second = apply([change("tag", "botany")])
    assert second()[0]["status"] == "added"
    assert first() == result
    latest, original = history()
    assert original == saved and latest["assignment_id"] != saved["assignment_id"]
    assert api.call("get_ai_assignments", project_id=other) == []
    assert api.call("get_ai_assignments", project_id=project, cursor=latest["assignment_id"]) == [saved]

    api.call("delete_ai_threads_thread_id", thread_id=thread)
    monkeypatch.setenv("HOLDER_MODEL_RUNNER_FAKE", "0")
    monkeypatch.setenv("HOLDER_MODEL_RUNNER_PORT", "0")
    monkeypatch.setenv("HOLDER_MODEL_RUNNER_BIN", "/nonexistent/ollama")
    daemon.restart()
    assert history() == [latest, saved]
    activities = api.call("list_project_history", project_id=project)["activities"]
    messages = {event["oid"]: event["message"] for event in activities}
    for row in saved["changes"]:
        message = messages[row["commit_oid"]]
        assert "Assistant" in message and "Private" not in message and "gardening" not in message
        if row["kind"] == "create":
            assert message == "Assistant plan added a card"
        if row["kind"] == "edit":
            assert message == "Assistant plan edited a card"
        if row["kind"] == "link":
            assert message == "Assistant plan added a link"
        status, response = daemon.request(
            "GET", f"/projects/{project}/history/cards/{row['card_id']}/compare?mode=change&to_oid={row['commit_oid']}"
        )
        assert status == 200, response
        comparison = response["data"]
        assert comparison["after"]["oid"] == row["commit_oid"]
        assert "Later human edit" not in str(comparison)
        if row["kind"] == "create":
            assert comparison["after"]["title"] == "Private title"
        if row["kind"] == "edit":
            assert comparison["before"]["body"] == "Original"
            assert comparison["after"]["body"] == "Summary"
        if row["kind"] == "tag":
            assert comparison["added_tags"] == ["gardening"]
        if row["kind"] == "link":
            oid = row["commit_oid"]
            status, destination = daemon.request(
                "GET", f"/projects/{project}/history/cards/{row['target_id']}/compare?mode=since&from_oid={oid}&to_oid={oid}"
            )
            assert status == 200, destination
            target = destination["data"]["after"]
            assert target["oid"] == oid and target["title"] == "Private title"

    saves = [row["commit_oid"] for row in saved["changes"]]

    def undo(selected, preview=""):
        request = {"project_id": project, "saves": selected, "trash": [], "preview": preview,
                   "action": "undo" if preview else "preview"}
        return api.call("undo_ai_assignment", assignment_id=saved["assignment_id"], request=request)

    def outcomes(summary):
        return [step["status"] for step in summary["changes"]]

    partial = saves[2:3]
    preview = undo(partial)
    assert outcomes(preview) == ["ready"], preview
    assert preview["changes"][0]["value"] == "gardening"
    assert history() == [latest, saved]
    assert outcomes(undo(partial, preview["preview"])) == ["undone"]
    daemon.restart()
    assert outcomes(undo(partial, preview["preview"])) == ["undone"]
    preview = undo(saves)
    assert outcomes(preview) == ["changed", "changed", "undone", "ready"], preview
    link = preview["changes"][3]
    assert link["target_title"] == "Renamed later"
    assert link["value"] == result[0]["card_id"]
    assert "Renamed later" not in str(history())
    assert outcomes(undo(saves, preview["preview"])) == ["changed", "changed", "undone", "undone"]
    current = api.call("get_card", **key)
    assert current["content"] == "Later human edit"
    assert current["tags"] == ["botany"]
    assert api.call("list_card_links", **key) == []
    assert api.call("get_card", project_id=project, card_id=result[0]["card_id"])["title"] == "Renamed later"
    daemon.restart()
    newest, recorded = history()
    assert newest == latest
    assert [row["undo_status"] for row in recorded["changes"]] == ["changed", "changed", "undone", "undone"]
    undo_ids = {row["undo_oid"] for row in recorded["changes"][2:]}
    assert len(undo_ids) == 2 and not undo_ids.intersection(saves)
    messages = api.call("list_project_history", project_id=project)["activities"]
    assert {event["message"] for event in messages if event["oid"] in undo_ids} == {
        "Undid Assistant plan tag", "Undid Assistant plan link"
    }


@pytest.mark.parametrize("privacy", ["plain", "encrypted_git"])
def test_only_credit_an_assistant_for_its_own_text(monkeypatch, privacy):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to exercise Assistant edits")
    monkeypatch.setenv("HOLDER_MODEL_RUNNER_FAKE", "1")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.call("create_project", project={"name": "Drafts", "privacy_mode": privacy})["project_id"]
        common = {"project_id": project, "thread_id": str(uuid4())}
        api.call("post_ai_threads", request=dict(**common, title="Proofreading"))
        for before, credited, edited, expected in [
            ("My own work", False, False, "Edited by AI"),
            ("", False, False, "Written by AI"),
            ("Assistant draft", True, False, "Written by AI"),
            ("Assistant draft", True, True, ""),
        ]:
            card = api.call("create_card", project_id=project,
                            card={"title": "Notes", "content": before, "written_by_ai": credited})
            key = {"project_id": project, "card_id": card["card_id"]}
            run = dict(**common, model="fake-echo", prompt="Proofread", edit_revision=card["revision"],
                       context={"card_id": card["card_id"]})
            status, _, stream = daemon.exchange("POST", "/ai/runs", json.dumps(run).encode())
            assert status == 200 and b"event: done" in stream, stream[:600]
            event = next(line for line in stream.splitlines() if line.startswith(b"data:"))
            run_id = json.loads(event[5:])["run_id"]
            request = dict(**common, card_id=card["card_id"], action="apply", before=before,
                           source_revision=card["revision"], base_revision=card["revision"],
                           after=before + "." if before else "First draft", edited_by_user=edited)
            result, = api.call("decide_ai_edit", run_id=run_id, request=request)
            assert result["status"] == "updated"
            assert api.call("get_card", **key)["written_by_ai"] == (expected == "Written by AI")
            api.call("update_card", **key, update={"content": "Human follow-up", "overwrite": True})
            entries = api.call("list_card_history", **key)["entries"]
            assert "by AI" not in entries[0]["summary"]
            if expected:
                assert entries[1]["summary"].startswith(expected), entries
            if privacy == "encrypted_git":
                assert all("Assistant" not in save["message"] for entry in entries for save in entry["saves"])
    finally:
        daemon.close()
