"""Exercise the stdio bridge as a subprocess against a real daemon."""

import argparse
import base64
import contextlib
import json
import os
import secrets
import socket
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path
from urllib.error import HTTPError
from urllib.request import Request, urlopen

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("daemon", type=Path)
parser.add_argument("bridge", type=Path)
parser.add_argument("--cli", type=Path, help="also exercise named connections with holderctl")
parser.add_argument("--ollama", metavar="MODEL", help="run only the live local model check")
options = parser.parse_args()
if options.ollama is not None and not __debug__:
    parser.error("The model check needs Python assertions. Run without -O.")
DAEMON, BRIDGE = options.daemon.resolve(), options.bridge.resolve()
PROJECT = "019786ae-cc34-7e4a-944b-dc318abc8298"
VERSION = "2026-07-28"
LEGACY = "2025-11-25"


def send(process, method, request_id=None, **params):
    message = {"jsonrpc": "2.0", "method": method, "params": params}
    if request_id is not None:
        message["id"] = request_id
    process.stdin.write(json.dumps(message).encode("utf-8") + b"\n")
    process.stdin.flush()


def receive(process):
    reply = json.loads(process.stdout.readline())
    assert reply["jsonrpc"] == "2.0", reply
    return reply


def result(process, request_id):
    reply = receive(process)
    assert reply["id"] == request_id and "result" in reply, reply
    return reply["result"]


def shutdown(process):
    process.stdin.close()
    assert process.wait(timeout=3) == 0
    assert not process.stdout.read()
    assert not process.stderr.read()


@contextlib.contextmanager
def bridge(port, env, *, named=False):
    args = [] if port is None else ["--port", str(port)]
    if named:
        args = ["--connection"]
    with subprocess.Popen(
        [str(BRIDGE), *args],
        env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    ) as process:
        try:
            yield process
        finally:
            if process.poll() is None:
                process.kill()


def test_available_daemon(port, env, card, rest):
    expected_tools = {
        "compare_card_history", "download_attachment", "get_attachment_import", "get_calendar", "get_card", "get_card_breadcrumbs",
        "extract_keyphrases", "find_similar_cards", "get_card_history_snapshot", "get_card_keyphrases", "get_card_metadata", "get_card_neighbours", "get_resource", "get_resource_history_snapshot", "get_term_statistics",
        "get_extraction_ocr", "get_translation", "list_extraction_translations",
        "get_identity", "get_identity_group", "get_identity_briefing", "get_claim", "list_identities", "search_identities", "list_identity_backlinks", "list_identity_milestones", "list_claims",
        "list_git_authors", "list_git_contributors", "list_git_author_claims", "resolve_git_author",
        "list_contributor_accounts",
        "list_resource_attributions", "list_identity_attributions",
        "list_asset_extractions", "list_card_attachments", "list_card_backlinks", "list_card_history",
        "list_card_links", "list_card_milestones",
        "list_card_reference_candidates", "list_card_resources", "list_cards",
        "list_milestones_by_day", "list_milestones_by_instant", "list_project_history", "list_project_tags",
        "list_resource_backlinks", "list_resource_history", "list_resources", "list_trash",
        "resolve_card_reference", "search_ai_messages", "search_cards", "search_pdf_pages", "search_resources",
        "segment", "suggest_card_connections", "tokenize",
    }
    metadata = {
        "io.modelcontextprotocol/protocolVersion": VERSION,
        "io.modelcontextprotocol/clientCapabilities": {},
    }
    with bridge(port, env) as process:
        send(process, "server/discover", "discover", _meta=metadata)
        assert result(process, "discover")["supportedVersions"] == [VERSION]
        send(process, "tools/list", 2, _meta=metadata)
        tools = {tool["name"]: tool for tool in result(process, 2)["tools"]}
        assert tools.keys() == expected_tools, (sorted(expected_tools - tools.keys()), sorted(tools.keys() - expected_tools))
        assert tools["get_translation"]["annotations"]["readOnlyHint"] is True
        assert tools["list_card_attachments"]["annotations"]["readOnlyHint"] is True
        resolve = tools["resolve_card_reference"]
        assert resolve["annotations"]["readOnlyHint"] is True
        assert set(resolve["inputSchema"]["properties"]["request"]["required"]) == {"reference", "scope"}
        send(process, "tools/call", 3, _meta=metadata, name="get_card",
             arguments={"project_id": PROJECT, "card_id": card["card_id"]})
        send(process, "tools/call", 4, _meta=metadata, name="get_card",
             arguments={"project_id": "other", "card_id": card["card_id"]})
        replies = {reply["id"]: reply["result"] for reply in (receive(process), receive(process))}
        assert replies[3]["structuredContent"]["data"] == card
        assert replies[4]["isError"] is True
        card_args = {"card_id": card["card_id"]}
        send(process, "tools/call", "card-metadata", _meta=metadata, name="get_card_metadata", arguments=card_args)
        card_metadata = result(process, "card-metadata")["structuredContent"]["data"]
        assert card_metadata == rest(f"/projects/{PROJECT}/cards/{card['card_id']}/metadata")
        assert "content" not in card_metadata
        send(process, "tools/call", "metadata-outside-grant", _meta=metadata, name="get_card_metadata",
             arguments={**card_args, "project_id": "other"})
        denied = result(process, "metadata-outside-grant")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        send(process, "tools/call", "attachments", _meta=metadata,
             name="list_card_attachments", arguments=card_args)
        assert result(process, "attachments")["structuredContent"]["data"] == []
        send(process, "tools/call", "attachments-outside-grant", _meta=metadata,
             name="list_card_attachments", arguments={**card_args, "project_id": "other"})
        denied = result(process, "attachments-outside-grant")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        reference = {"reference": card["title"], "scope": "live"}
        send(process, "tools/call", "resolve-card-reference", _meta=metadata, name="resolve_card_reference",
             arguments={"request": reference})
        resolved = result(process, "resolve-card-reference")["structuredContent"]["data"]
        assert resolved["status"] == "resolved"
        assert resolved["match_kind"] == "exact_title"
        assert resolved["card"]["card_id"] == card["card_id"]
        candidates_request = {"reference": card["title"], "match_kind": resolved["match_kind"], "limit": 1}
        send(process, "tools/call", "list-card-reference-candidates", _meta=metadata,
             name="list_card_reference_candidates", arguments={"request": candidates_request})
        assert result(process, "list-card-reference-candidates")["structuredContent"]["data"] == {
            "candidates": [resolved["card"]],
        }
        send(process, "tools/call", "list-foreign-reference-candidates", _meta=metadata,
             name="list_card_reference_candidates", arguments={"request": {**candidates_request, "project_id": "other"}})
        denied = result(process, "list-foreign-reference-candidates")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        send(process, "tools/call", "resolve-foreign-reference", _meta=metadata, name="resolve_card_reference",
             arguments={"request": {**reference, "project_id": "other"}})
        denied = result(process, "resolve-foreign-reference")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        send(process, "tools/call", "resolve-null-project", _meta=metadata, name="resolve_card_reference",
             arguments={"request": {**reference, "project_id": None}})
        assert result(process, "resolve-null-project")["isError"] is True
        send(process, "tools/call", "write-disabled", _meta=metadata, name="create_card",
             arguments={"card": {"title": "Must stay read-only"}})
        denied = receive(process)
        assert denied["id"] == "write-disabled" and denied["error"]["code"] == -32602
        send(process, "tools/call", "upload-disabled", _meta=metadata, name="import_attachment", arguments={})
        denied = receive(process)
        assert denied["id"] == "upload-disabled" and denied["error"]["code"] == -32602
        send(process, "tools/call", "project-history", _meta=metadata, name="list_project_history",
             arguments={"kind": "card", "limit": 1})
        history = result(process, "project-history")["structuredContent"]["data"]
        assert len(history["activities"]) == 1
        send(process, "tools/call", "card-history", _meta=metadata, name="list_card_history",
             arguments=card_args)
        history = result(process, "card-history")["structuredContent"]["data"]
        oid = history["entries"][0]["last_oid"]
        send(process, "tools/call", "snapshot", _meta=metadata, name="get_card_history_snapshot",
             arguments={**card_args, "oid": oid})
        saved = result(process, "snapshot")["structuredContent"]["data"]
        assert saved["card_id"] == card["card_id"] and saved["snapshot"]["oid"] == oid
        assert saved["snapshot"]["exists"] is True and saved["snapshot"]["title"] == card["title"]
        send(process, "tools/call", "compare", _meta=metadata, name="compare_card_history",
             arguments={**card_args, "to_oid": oid, "mode": "change"})
        comparison = result(process, "compare")["structuredContent"]["data"]
        assert comparison["after"] == saved["snapshot"]
        assert comparison["before"]["exists"] is False
        send(process, "tools/call", "history-limit", _meta=metadata, name="list_card_history",
             arguments={**card_args, "limit": 51})
        assert result(process, "history-limit")["isError"] is True
        send(process, "tools/call", "history-outside-grant", _meta=metadata, name="list_project_history",
             arguments={"project_id": "other"})
        denied = result(process, "history-outside-grant")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        instant = "2040-12-05T12:00:00+00:00"
        milestone = rest(f"/projects/{PROJECT}/cards/{card['card_id']}/milestones", {
            "dates": [{"role": "due", "date": "2026-12-04"}, {"role": "occurred", "datetime": instant}],
        })
        day_window = {"first_day": "2026-12-04", "last_day": "2026-12-04"}
        send(process, "tools/call", "milestone-days", _meta=metadata, name="list_milestones_by_day",
             arguments={**day_window, "role": "due"})
        assert result(process, "milestone-days")["structuredContent"]["data"] == [milestone]
        send(process, "tools/call", "milestone-role-filter", _meta=metadata, name="list_milestones_by_day",
             arguments={**day_window, "role": "occurred"})
        assert result(process, "milestone-role-filter")["structuredContent"]["data"] == []
        epoch = int(datetime.fromisoformat(instant).timestamp())
        instant_window = {"first_instant": epoch, "last_instant": epoch}
        send(process, "tools/call", "milestone-instants", _meta=metadata, name="list_milestones_by_instant",
             arguments=instant_window)
        assert result(process, "milestone-instants")["structuredContent"]["data"] == [milestone]
        send(process, "tools/call", "milestones-invalid-instant", _meta=metadata, name="list_milestones_by_instant",
             arguments={**instant_window, "first_instant": epoch + 0.5})
        assert result(process, "milestones-invalid-instant")["isError"] is True
        send(process, "tools/call", "milestones-outside-grant", _meta=metadata, name="list_milestones_by_instant",
             arguments={**instant_window, "project_id": "other"})
        denied = result(process, "milestones-outside-grant")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."

        rest("/projects", {"name": "Search isolation", "project_id": "other", "privacy_mode": "plain"})
        messages = []
        for project_id in (PROJECT, "other"):
            captured = rest("/ai/messages/capture", {
                "project_id": project_id, "prompt": "starlight in the project conversation", "response": "Noted.",
            })
            messages.append(captured["user_message_id"])
        send(process, "tools/call", "search-messages", _meta=metadata, name="search_ai_messages",
             arguments={"q": "starlight"})
        matches = result(process, "search-messages")["structuredContent"]["data"]
        assert [match["message_id"] for match in matches] == messages[:1]
        assert "starlight" in matches[0]["snippet"]
        send(process, "tools/call", "message-search-other-project", _meta=metadata, name="search_ai_messages",
             arguments={"q": "starlight", "project_id": "other"})
        denied = result(process, "message-search-other-project")
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        send(process, "tools/call", "message-search-limit", _meta=metadata, name="search_ai_messages",
             arguments={"q": "starlight", "limit": 101})
        assert result(process, "message-search-limit")["isError"] is True

        rest(f"/ai/messages/{messages[0]}", method="DELETE")
        send(process, "tools/call", "search-after-trash", _meta=metadata, name="search_ai_messages",
             arguments={"q": "starlight"})
        assert result(process, "search-after-trash")["structuredContent"]["data"] == []

        resources = [rest(f"/projects/{project_id}/resources", {
            "type": "book", "label": "Field guide", "metadata": {"topic": ["starlight"]},
        }) for project_id in (PROJECT, "other")]
        send(process, "tools/call", "search-resources", _meta=metadata, name="search_resources",
             arguments={"q": "starlight"})
        matches = result(process, "search-resources")["structuredContent"]["data"]
        assert [match["resource_id"] for match in matches] == [resources[0]["resource_id"]]
        assert matches[0]["snippet"] == "[starlight]"
        send(process, "tools/call", "resource-search-other-project", _meta=metadata, name="search_resources",
             arguments={"q": "starlight", "project_id": "other"})
        denied = result(process, "resource-search-other-project")
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        shutdown(process)

    with bridge(port, env) as process:
        send(process, "initialize", 1, protocolVersion=LEGACY, capabilities={},
             clientInfo={"name": "holder-bridge-test", "version": "1"})
        assert result(process, 1)["protocolVersion"] == LEGACY
        send(process, "notifications/initialized")
        send(process, "tools/list", 2)
        discovered = result(process, 2)
        assert sorted(tool["name"] for tool in discovered["tools"]) == sorted(expected_tools)
        assert "resultType" not in discovered
        send(process, "tools/call", 3, name="get_card",
             arguments={"project_id": PROJECT, "card_id": card["card_id"]})
        # Adding the milestone changed the card's updated_at after it was created.
        current_card = rest(f"/projects/{PROJECT}/cards/{card['card_id']}")
        assert result(process, 3)["structuredContent"]["data"] == current_card
        send(process, "tools/call", "list", name="list_cards",
             arguments={"parent": "roots"})
        page = result(process, "list")["structuredContent"]["data"]
        assert [item["card_id"] for item in page["items"]] == [card["card_id"]]
        assert "content" not in page["items"][0]
        send(process, "tools/call", 4, name="unknown", arguments={})
        assert receive(process)["error"]["code"] == -32602
        shutdown(process)

    with bridge(port, dict(env, HOLDER_MCP_TOKEN=secrets.token_urlsafe(32))) as process:
        send(process, "server/discover", 1, _meta=metadata)
        assert receive(process)["error"]["message"].startswith("Holder MCP access was rejected")
        shutdown(process)


def test_write_tools(port, env, rest, fetch):
    metadata = {
        "io.modelcontextprotocol/protocolVersion": VERSION,
        "io.modelcontextprotocol/clientCapabilities": {},
        "io.modelcontextprotocol/clientInfo": {"name": "spoofed-client", "version": "1"},
    }
    with bridge(port, env) as process:
        send(process, "tools/list", 1, _meta=metadata)
        tools = {tool["name"]: tool for tool in result(process, 1)["tools"]}
        assert "delete_project_trash_item" not in tools
        assert "delete_resource" not in tools
        assert "restore_card_history_snapshot" not in tools
        assert "restore_resource_history_snapshot" not in tools
        assert "children" not in tools["trash_card"]["inputSchema"]["properties"]
        send(process, "tools/call", "purge-denied", _meta=metadata, name="delete_project_trash_item",
             arguments={"id": "some-card"})
        assert receive(process)["error"]["code"] == -32602
        for name in ("create_card", "add_card_milestone", "create_translation", "create_identity", "add_claim"):
            assert tools[name]["annotations"]["readOnlyHint"] is False
            assert tools[name]["annotations"]["idempotentHint"] is False
        assert tools["add_resource_attribution"]["annotations"]["destructiveHint"] is True
        assert tools["withdraw_claim"]["annotations"]["destructiveHint"] is True
        assert tools["set_preferred_name"]["annotations"]["destructiveHint"] is True
        send(process, "tools/call", "person", _meta=metadata, name="create_identity", arguments={})
        person = result(process, "person")["structuredContent"]["data"]
        assert person["project_id"] == PROJECT
        send(process, "tools/call", "alias", _meta=metadata, name="add_claim", arguments={"claim": {
            "subject": {"object_type": "identity", "object_id": person["identity_id"]},
            "property": "known_as", "value": {"kind": "text", "text": "Alice"},
        }})
        claim = result(process, "alias")["structuredContent"]["data"]
        assert claim["value"] == {"kind": "text", "text": "Alice"}
        assert tools["list_claims"]["inputSchema"]["properties"]["limit"]["maximum"] == 100
        send(process, "tools/call", "claims", _meta=metadata, name="list_claims",
             arguments={"object_type": "identity", "object_id": person["identity_id"], "limit": 1})
        page = result(process, "claims")["structuredContent"]["data"]
        assert page == {"items": [claim], "next_cursor": None}

        assert tools["confirm_git_author"]["annotations"]["destructiveHint"] is True
        assert tools["apply_git_author_review"]["annotations"]["destructiveHint"] is True
        author = {"name": "Bob", "email": "2+bob@users.noreply.github.com"}
        match = {"confirmation": {**author, "identity_id": person["identity_id"]}}
        send(process, "tools/call", "git-confirm", _meta=metadata, name="confirm_git_author", arguments=match)
        saved = result(process, "git-confirm")["structuredContent"]["data"]
        send(process, "tools/call", "git-resolve", _meta=metadata, name="resolve_git_author",
             arguments={**author, "authored_at": 42})
        resolved = result(process, "git-resolve")["structuredContent"]["data"]
        assert resolved["identity_id"] == person["identity_id"]
        assert resolved["claim_ids"] == [saved["claim_id"]]
        send(process, "tools/call", "git-observe", _meta=metadata, name="list_git_authors", arguments={"limit": 1})
        assert len(result(process, "git-observe")["structuredContent"]["data"]["items"]) == 1
        send(process, "tools/call", "directory", _meta=metadata, name="list_git_contributors", arguments={"limit": 1})
        directory = result(process, "directory")["structuredContent"]["data"]
        assert directory["items"][0]["commit_count"] == 1
        assert directory["items"][0]["authors"][0]["example_oid"] == directory["head_oid"]

        assert tools["decide_identity_match"]["annotations"]["destructiveHint"] is True
        other = rest(f"/projects/{PROJECT}/identities", {})["identity_id"]
        start = {"identity_id": person["identity_id"]}
        send(process, "tools/call", "proposal", _meta=metadata, name="propose_identity_match",
             arguments={**start, "proposal": {"other_id": other}})
        proposal = result(process, "proposal")["structuredContent"]["data"]
        review = {"claim_id": proposal["claim_id"], "review": {"decision": "confirm"}}
        send(process, "tools/call", "outside", _meta=metadata, name="decide_identity_match",
             arguments={**review, "project_id": "other"})
        assert result(process, "outside")["isError"] is True
        send(process, "tools/call", "decision", _meta=metadata, name="decide_identity_match", arguments=review)
        decision = result(process, "decision")["structuredContent"]["data"]
        send(process, "tools/call", "group", _meta=metadata, name="get_identity_group", arguments=start)
        group = result(process, "group")["structuredContent"]["data"]
        assert group["identity_ids"] == sorted([person["identity_id"], other])
        assert group["matches"][0]["confirmation_ids"] == [decision["claim_id"]]

        send(process, "tools/call", 2, _meta=metadata, name="create_card",
             arguments={"project_id": "other", "card": {"title": "Denied"}})
        denied = result(process, 2)
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."

        send(process, "tools/call", 3, _meta=metadata, name="create_card",
             arguments={"card": {"title": "Write through MCP"}})
        card = result(process, 3)["structuredContent"]["data"]
        assert card["project_id"] == PROJECT and card["title"] == "Write through MCP"
        person_link = {"target_type": "identity", "target_id": person["identity_id"], "kind": "about"}
        send(process, "tools/call", "about", _meta=metadata, name="add_card_link",
             arguments={"card_id": card["card_id"], "link": person_link})
        assert result(process, "about")["isError"] is False
        send(process, "tools/call", "about-alice", _meta=metadata, name="list_identity_backlinks",
             arguments={"identity_id": person["identity_id"]})
        about, = result(process, "about-alice")["structuredContent"]["data"]
        assert about["source_id"] == card["card_id"] and about["kind"] == "about"
        send(process, "tools/call", "find-alice", _meta=metadata, name="search_identities",
             arguments={"q": "write through"})
        hit, = result(process, "find-alice")["structuredContent"]["data"]["items"]
        assert hit["identity_id"] == person["identity_id"]
        assert hit["cards"][0]["roles"] == ["about"]
        send(process, "tools/call", "remove-about", _meta=metadata, name="remove_card_link",
             arguments={"card_id": card["card_id"], **person_link})
        assert result(process, "remove-about")["isError"] is False
        path = f"/projects/{PROJECT}/cards/{card['card_id']}"
        history_path = f"/projects/{PROJECT}/history/cards/{card['card_id']}"
        oid = rest(history_path)["entries"][0]["last_oid"]
        send(process, "tools/call", "revision-restore-denied", _meta=metadata,
             name="restore_card_history_snapshot", arguments={"card_id": card["card_id"], "oid": oid})
        assert receive(process)["error"]["code"] == -32602

        send(process, "tools/call", 4, _meta=metadata, name="add_card_milestone",
             arguments={"card_id": card["card_id"], "milestone": {
                 "dates": [{"role": "due", "date": "2026-12-04"}],
                 "people": [{"identity_id": person["identity_id"], "role": "responsible"}]}})
        milestone = result(process, 4)["structuredContent"]["data"]
        assert milestone["card_id"] == card["card_id"]
        assert milestone["dates"] == [{"role": "due", "date": "2026-12-04"}]
        persisted_card = rest(path)
        assert persisted_card["card_id"] == card["card_id"] and persisted_card["title"] == card["title"]
        assert rest(f"{path}/milestones") == [milestone]
        assert tools["list_identity_milestones"]["inputSchema"]["properties"]["limit"]["maximum"] == 100
        send(process, "tools/call", "alice-promises", _meta=metadata, name="list_identity_milestones",
             arguments={"identity_id": person["identity_id"], "role": "responsible", "outcome": "outstanding"})
        assert result(process, "alice-promises")["structuredContent"]["data"] == {
            "items": [milestone], "next_cursor": None}
        send(process, "tools/call", "foreign-promises", _meta=metadata, name="list_identity_milestones",
             arguments={"project_id": "other", "identity_id": person["identity_id"]})
        assert result(process, "foreign-promises")["isError"] is True
        notes = rest(f"/projects/{PROJECT}/cards", {"title": "Meeting notes"})
        plan = rest(f"/projects/{PROJECT}/cards/{notes['card_id']}/milestones", {
            "kind": "meeting", "dates": [{"role": "start", "datetime": "2026-06-01T23:50:00Z"}],
            "people": [{"identity_id": person["identity_id"], "role": "participant"}]})
        briefing = {"identity_id": person["identity_id"], "since": "2026-06-01T00:00:00Z",
                    "as_of": "2026-06-02T00:00:00Z", "until": "2026-06-03T00:00:00Z"}
        assert tools["get_identity_briefing"]["inputSchema"]["properties"]["limit"]["maximum"] == 20
        send(process, "tools/call", "briefing", _meta=metadata, name="get_identity_briefing",
             arguments=briefing)
        evidence = result(process, "briefing")["structuredContent"]["data"]
        assert evidence["responsible"] == [milestone] and evidence["viewer_id"] is None
        assert evidence["unconfirmed_instants"] == [plan]
        assert evidence["recorded_instants"] == evidence["upcoming_instants"] == []
        send(process, "tools/call", "denied-briefing", _meta=metadata, name="get_identity_briefing",
             arguments={**briefing, "project_id": "other"})
        assert result(process, "denied-briefing")["isError"] is True
        send(process, "tools/call", 5, _meta=metadata, name="update_card",
             arguments={"card_id": card["card_id"], "update": {"title": "Renamed", "content": "Release notes",
                                                                  "base_revision": persisted_card["revision"]}})
        updated = result(process, 5)["structuredContent"]["data"]
        assert updated["title"] == "Renamed" and updated["content"] == "Release notes"

        send(process, "tools/call", 6, _meta=metadata, name="update_card_milestone",
             arguments={"card_id": card["card_id"], "milestone_id": milestone["milestone_id"],
                        "update": {"dates": [{"role": "due", "date": "2026-12-11"}]}})
        changed = result(process, 6)["structuredContent"]["data"]
        assert changed["milestone_id"] == milestone["milestone_id"]
        assert changed["dates"] == [{"role": "due", "date": "2026-12-11"}]
        assert rest(f"{path}/milestones") == [changed]

        send(process, "tools/call", 7, _meta=metadata, name="add_card_tag",
             arguments={"card_id": card["card_id"], "tag": "release"})
        assert result(process, 7)["structuredContent"]["data"]["tags"] == ["release"]
        send(process, "tools/call", 8, _meta=metadata, name="remove_card_tag",
             arguments={"card_id": card["card_id"], "tag": "release"})
        assert result(process, 8)["structuredContent"]["data"]["tags"] == []

        parent = rest(f"/projects/{PROJECT}/cards", {"title": "Parent"})
        send(process, "tools/call", 9, _meta=metadata, name="move_card",
             arguments={"card_id": card["card_id"],
                        "move": {"intent": "into", "target_card_id": parent["card_id"]}})
        moved = result(process, 9)["structuredContent"]["data"]
        assert moved["parent_card_id"] == parent["card_id"]
        assert rest(path) == moved
        link = {"target_type": "card", "target_id": parent["card_id"]}
        foreign = {**link, "target_project_id": "other"}
        rest(f"{path}/links", foreign)
        for request_id, name, arguments in (
            (10, "add_card_link", {"link": foreign}),
            (11, "remove_card_link", foreign),
        ):
            send(process, "tools/call", request_id, _meta=metadata, name=name,
                 arguments={"card_id": card["card_id"], **arguments})
            denied = result(process, request_id)
            assert denied["isError"] is True
            assert denied["content"][0]["text"] == "MCP links must stay inside the authorized project"

        send(process, "tools/call", 12, _meta=metadata, name="add_card_link",
             arguments={"card_id": card["card_id"], "link": link})
        added = result(process, 12)["structuredContent"]["data"]
        assert added["target_project_id"] == PROJECT and added["target_id"] == parent["card_id"]
        send(process, "tools/call", 13, _meta=metadata, name="remove_card_link",
             arguments={"card_id": card["card_id"], **link})
        assert result(process, 13)["structuredContent"]["data"] == []
        assert [item["target_project_id"] for item in rest(f"{path}/links")] == ["other"]

        send(process, "tools/call", 14, _meta=metadata, name="remove_card_milestone",
             arguments={"card_id": card["card_id"], "milestone_id": milestone["milestone_id"]})
        assert result(process, 14)["structuredContent"]["data"] == []
        assert rest(f"{path}/milestones") == []
        send(process, "tools/call", "subtree", _meta=metadata, name="trash_card",
             arguments={"card_id": parent["card_id"], "children": "trash_subtree"})
        assert result(process, "subtree")["isError"] is True
        assert rest(path)["parent_card_id"] == parent["card_id"]

        send(process, "tools/call", 15, _meta=metadata, name="trash_card",
             arguments={"card_id": parent["card_id"]})
        trashed = result(process, 15)["structuredContent"]["data"]
        assert trashed["card_id"] == parent["card_id"] and trashed["deleted_at"] is not None
        assert rest(path)["parent_card_id"] is None

        send(process, "tools/call", 16, _meta=metadata, name="list_trash", arguments={})
        items = result(process, 16)["structuredContent"]["data"]
        assert [(item["type"], item["card_id"]) for item in items] == [("card", parent["card_id"])]

        send(process, "tools/call", 17, _meta=metadata, name="restore_card",
             arguments={"card_id": parent["card_id"]})
        restored = result(process, 17)["structuredContent"]["data"]
        assert restored["deleted_at"] is None
        assert rest(f"/projects/{PROJECT}/cards/{parent['card_id']}") == restored
        assert rest(path)["parent_card_id"] is None
        assert rest(f"/trash?project_id={PROJECT}&type=card") == []
        resource_schema = tools["create_resource"]["inputSchema"]["properties"]["resource"]
        assert "resource_id" not in resource_schema["properties"]
        assert resource_schema["additionalProperties"] is False
        route = f"/projects/{PROJECT}/resources"
        send(process, "tools/call", 18, _meta=metadata, name="create_resource",
             arguments={"resource": {"type": "book", "label": "Reference", "metadata": {"author": ["A. Smith"]}}})
        resource = result(process, 18)["structuredContent"]["data"]
        match = {"resource_id": resource["resource_id"], "attribution": {
            "identity_id": person["identity_id"], "role": "creator",
            "credit": {"field": "author", "index": 0, "text": "A. Smith"}}}
        send(process, "tools/call", "foreign-credit", _meta=metadata, name="add_resource_attribution",
             arguments={**match, "project_id": "other"})
        assert result(process, "foreign-credit")["isError"] is True
        send(process, "tools/call", "credit", _meta=metadata, name="add_resource_attribution", arguments=match)
        credit = result(process, "credit")["structuredContent"]["data"]
        for name, args in (("list_resource_attributions", {"resource_id": resource["resource_id"]}),
                           ("list_identity_attributions", {"identity_id": person["identity_id"]})):
            send(process, "tools/call", name, _meta=metadata, name=name, arguments={**args, "role": "creator"})
            assert result(process, name)["structuredContent"]["data"]["items"] == [credit]
        resource_path = f"{route}/{resource['resource_id']}"
        send(process, "tools/call", "delete-resource-denied", _meta=metadata, name="delete_resource",
             arguments={"resource_id": resource["resource_id"]})
        assert receive(process)["error"]["code"] == -32602
        assert rest(resource_path) == resource

        send(process, "tools/call", 19, _meta=metadata, name="update_resource",
             arguments={"resource_id": resource["resource_id"], "update": {"label": "Release reference"}})
        updated = result(process, 19)["structuredContent"]["data"]
        assert updated["label"] == "Release reference" and rest(resource_path) == updated
        send(process, "tools/call", 20, _meta=metadata, name="list_resources", arguments={})
        assert result(process, 20)["structuredContent"]["data"] == [updated]

        attachment = {"card_id": card["card_id"], "resource_id": resource["resource_id"]}
        send(process, "tools/call", 21, _meta=metadata, name="attach_card_resource", arguments=attachment)
        assert result(process, 21)["structuredContent"]["data"] == [updated]
        send(process, "tools/call", 22, _meta=metadata, name="list_resource_backlinks",
             arguments={"resource_id": resource["resource_id"]})
        backlinks = result(process, 22)["structuredContent"]["data"]
        assert [(item["source_id"], item["kind"]) for item in backlinks] == [(card["card_id"], "attachment")]
        send(process, "tools/call", 23, _meta=metadata, name="detach_card_resource", arguments=attachment)
        assert result(process, 23)["structuredContent"]["data"] == []
        assert rest(f"{path}/resources") == [] and rest(resource_path) == updated

        rest("/projects", {"name": "Another project", "project_id": "other", "privacy_mode": "plain"})
        foreign_resource = rest("/projects/other/resources", {"type": "book", "label": "Private reference"})
        send(process, "tools/call", 24, _meta=metadata, name="attach_card_resource",
             arguments={**attachment, "resource_id": foreign_resource["resource_id"]})
        assert result(process, 24)["isError"] is True
        assert rest(f"{path}/resources") == []
        send(process, "tools/call", 25, _meta=metadata, name="create_resource",
             arguments={"resource": {"resource_id": foreign_resource["resource_id"], "type": "book", "label": "Denied"}})
        denied = result(process, 25)
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Holder assigns the resource ID for this MCP tool"
        location = rest("/locations", {"project_id": PROJECT, "name": "MCP attachments", "provider": "local_directory"})
        location_id = location["location_id"]
        objects = Path(env["XDG_DATA_HOME"]).parent / "objects"
        rest(f"/locations/{location_id}/binding", {"values": {"root_path": str(objects)}}, method="PUT")
        upload = {"card_id": card["card_id"], "location_id": location_id, "filename": "example.txt",
                  "content_base64": base64.b64encode(b"Hello\x00MCP\n").decode("ascii")}
        upload_fields = tools["import_attachment"]["inputSchema"]["properties"]
        assert upload_fields["filename"]["maxLength"] == 128
        assert upload_fields["content_base64"]["maxLength"] == 4 * ((32 * 1024 + 2) // 3)
        send(process, "tools/call", "upload-source-path", _meta=metadata, name="import_attachment",
             arguments={**upload, "source_path": "local-file.txt"})
        denied = result(process, "upload-source-path")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Unknown attachment argument."
        send(process, "tools/call", "unsafe-filename", _meta=metadata, name="import_attachment",
             arguments={**upload, "filename": "../outside.txt"})
        assert result(process, "unsafe-filename")["isError"] is True
        send(process, "tools/call", "invalid-base64", _meta=metadata, name="import_attachment",
             arguments={**upload, "content_base64": "a==="})
        assert result(process, "invalid-base64")["isError"] is True
        send(process, "tools/call", "upload", _meta=metadata, name="import_attachment", arguments=upload)
        queued = result(process, "upload")
        assert queued["isError"] is False, queued
        queued_data = queued["structuredContent"]["data"]
        assert queued_data.keys() == {"job_id", "status"}
        assert queued_data["status"] == "queued"
        job_id = queued_data["job_id"]
        for attempt in range(50):
            send(process, "tools/call", f"poll-{attempt}", _meta=metadata, name="get_attachment_import",
                 arguments={"job_id": job_id})
            job = result(process, f"poll-{attempt}")["structuredContent"]["data"]
            if job["status"] in {"completed", "failed"}:
                break
            time.sleep(0.1)
        assert job["status"] == "completed", job
        assert job == rest(f"/imports/{job_id}")

        download = {"resource_id": job["resource_id"], "asset_id": job["asset_id"]}
        send(process, "tools/call", "download", _meta=metadata, name="download_attachment", arguments=download)
        downloaded = result(process, "download")["structuredContent"]["data"]
        assert downloaded["filename"] == "example.txt"
        assert downloaded["byte_size"] == len(b"Hello\x00MCP\n")
        assert downloaded["content_base64"] == upload["content_base64"]
        for name, payload in (
            ("import_attachment", queued_data),
            ("get_attachment_import", job),
            ("download_attachment", downloaded),
        ):
            output = tools[name]["outputSchema"]
            assert output["required"] == ["data"] and output["additionalProperties"] is False
            data_schema = output["properties"]["data"]
            assert set(data_schema["required"]) == payload.keys()
            assert data_schema["properties"].keys() == payload.keys()
            assert data_schema["additionalProperties"] is False
        download_fields = tools["download_attachment"]["outputSchema"]["properties"]["data"]["properties"]
        assert download_fields["byte_size"]["maximum"] == 128 * 1024
        assert download_fields["content_base64"]["maxLength"] == 4 * ((128 * 1024 + 2) // 3)
        assert [item["resource_id"] for item in rest(f"{path}/resources")] == [job["resource_id"]]
        send(process, "tools/call", "list-imported-attachment", _meta=metadata,
             name="list_card_attachments", arguments={"card_id": card["card_id"]})
        attachments = result(process, "list-imported-attachment")["structuredContent"]["data"]
        assert attachments == rest(f"{path}/attachments")
        assert len(attachments) == 1
        assert attachments[0]["file_name"] == "example.txt"
        assert attachments[0]["asset_id"] == job["asset_id"]

        def asset_placement(project, imported):
            resource = rest(f"/projects/{project}/resources/{imported['resource_id']}")
            return resource["assets"][0]["placements"][0]["placement_id"]

        def content_route(resource_id, asset_id, placement_id=None):
            route = f"/resources/{resource_id}/assets/{asset_id}/content"
            return route if placement_id is None else f"{route}?placement_id={placement_id}"

        placement_id = asset_placement(PROJECT, job)
        explicit = {**download, "placement_id": placement_id}
        send(process, "tools/call", "explicit-placement", _meta=metadata, name="download_attachment",
             arguments=explicit)
        assert result(process, "explicit-placement")["structuredContent"]["data"] == downloaded
        for arguments in (download, explicit, {**download, "placement_id": ""}):
            assert fetch(content_route(**arguments)) == b"Hello\x00MCP\n"

        other_card = rest("/projects/other/cards", {"title": "Foreign attachment", "content": ""})
        other_location = rest("/locations", {"project_id": "other", "name": "Other attachments",
                                             "provider": "local_directory"})["location_id"]
        rest(f"/locations/{other_location}/binding",
             {"values": {"root_path": str(objects.parent / "other-objects")}}, method="PUT")
        other_source = objects.parent / "other.txt"
        other_source.write_bytes(b"Different project\n")
        other_job = rest("/imports", {"project_id": "other", "card_id": other_card["card_id"],
                                      "location_id": other_location, "source_path": str(other_source)})
        for _ in range(50):
            other_job = rest(f"/imports/{other_job['job_id']}")
            if other_job["status"] in {"completed", "failed"}:
                break
            time.sleep(0.1)
        assert other_job["status"] == "completed", other_job
        other_download = {"resource_id": other_job["resource_id"], "asset_id": other_job["asset_id"]}

        for case, arguments in (
            ("wrong-resource", {**download, "resource_id": updated["resource_id"]}),
            ("wrong-asset", {**download, "asset_id": other_download["asset_id"]}),
            ("wrong-placement", {**download, "placement_id": asset_placement("other", other_job)}),
            ("wrong-project", other_download),
        ):
            send(process, "tools/call", case, _meta=metadata, name="download_attachment", arguments=arguments)
            denied = result(process, case)
            assert denied["isError"] is True
            assert denied["content"][0]["text"] == "The requested Holder item was not found.", denied
            if case != "wrong-project":
                fetch(content_route(**arguments), status=404)
        assert fetch(content_route(**other_download)) == b"Different project\n"

        send(process, "tools/call", "oversized-upload", _meta=metadata, name="import_attachment",
             arguments={**upload, "content_base64": base64.b64encode(b"x" * (32 * 1024 + 1)).decode("ascii")})
        assert result(process, "oversized-upload")["isError"] is True

        local_file = objects.parent / "large.txt"
        local_file.write_bytes(b"x" * (128 * 1024 + 1))
        rest_job = rest("/imports", {"project_id": PROJECT, "card_id": card["card_id"],
                                     "location_id": location_id, "source_path": str(local_file)})
        send(process, "tools/call", "rest-job", _meta=metadata, name="get_attachment_import",
             arguments={"job_id": rest_job["job_id"]})
        assert result(process, "rest-job")["isError"] is True
        for _ in range(50):
            rest_job = rest(f"/imports/{rest_job['job_id']}")
            if rest_job["status"] in {"completed", "failed"}:
                break
            time.sleep(0.1)
        assert rest_job["status"] == "completed", rest_job
        send(process, "tools/call", "oversized-download", _meta=metadata, name="download_attachment",
             arguments={"resource_id": rest_job["resource_id"], "asset_id": rest_job["asset_id"]})
        denied = result(process, "oversized-download")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Attachment exceeds the MCP download size limit."
        audit_path = Path(env["XDG_DATA_HOME"]) / "holder/server/logs/mcp-audit.jsonl"
        for _ in range(50):
            audit_text = audit_path.read_text(encoding="utf-8")
            if '"phase":"import_completed"' in audit_text:
                break
            time.sleep(0.1)
        entries = [json.loads(line) for line in audit_text.splitlines()]
        assert entries and all(entry["agent"] == "mcp-smoke-agent" for entry in entries)
        assert all(entry["project_id"] == PROJECT for entry in entries)
        assert all(entry["timestamp"] > 0 for entry in entries)
        assert "spoofed-client" not in audit_text and env["HOLDER_MCP_TOKEN"] not in audit_text
        assert "Release notes" not in audit_text and upload["content_base64"] not in audit_text
        create_events = [entry for entry in entries if entry["tool"] == "create_card"]
        succeeded = next(entry for entry in create_events if entry["phase"] == "succeeded")
        assert succeeded["ids"] == {"card_id": card["card_id"]}
        assert any(entry["phase"] == "started" and entry["audit_id"] == succeeded["audit_id"]
                   for entry in create_events)
        assert any(entry["phase"] == "error" for entry in create_events)
        imported = next(entry for entry in entries if entry["phase"] == "import_completed")
        assert imported["ids"]["job_id"] == job_id
        assert any(entry["phase"] == "queued" and entry["audit_id"] == imported["audit_id"]
                   for entry in entries)

        audit_path.rename(audit_path.with_suffix(".saved"))
        audit_path.mkdir()
        send(process, "tools/call", "audit-unavailable", _meta=metadata, name="create_card",
             arguments={"card": {"title": "This write should be blocked"}})
        blocked = result(process, "audit-unavailable")
        assert blocked["isError"] is True
        assert blocked["content"][0]["text"] == "MCP writes require an available audit log."
        send(process, "tools/call", "after-block", _meta=metadata, name="list_cards", arguments={})
        cards = result(process, "after-block")["structuredContent"]["data"]["items"]
        assert "This write should be blocked" not in {item["title"] for item in cards}
        audit_path.rmdir()
        audit_path.with_suffix(".saved").rename(audit_path)
        shutdown(process)


def test_creation_retries(port, env):
    meta = {"io.modelcontextprotocol/protocolVersion": VERSION, "io.modelcontextprotocol/clientCapabilities": {}}
    card_args = {"card": {"title": "Retry-safe creation"}, "idempotency_key": "card-retry"}
    uncertain_args = {
        "card_id": "missing-card", "milestone": {"dates": []}, "idempotency_key": "uncertain-milestone",
    }
    with bridge(port, env) as process:
        for rid in (1, 2):
            send(process, "tools/call", rid, _meta=meta, name="create_card", arguments=card_args)
        calls = [receive(process)["result"] for _ in range(2)]
        card = next(call["structuredContent"]["data"] for call in calls
                    if not call["isError"] and "data" in call["structuredContent"])
        for call in calls:
            if not call["isError"]:
                shape = call["structuredContent"]
                assert (shape.get("data") or shape["receipt"])["card_id"] == card["card_id"]
        send(process, "tools/call", 3, _meta=meta, name="create_card",
             arguments={**card_args, "project_id": PROJECT})
        assert result(process, 3)["structuredContent"]["data"] == card
        send(process, "tools/call", 4, _meta=meta, name="create_card",
             arguments={**card_args, "card": {"title": "Different payload"}})
        conflict = result(process, 4)
        assert conflict["isError"] is True and "different arguments" in conflict["content"][0]["text"]
        send(process, "tools/call", 5, _meta=meta, name="list_cards", arguments={})
        items = result(process, 5)["structuredContent"]["data"]["items"]
        assert [item["card_id"] for item in items if item["title"] == card["title"]] == [card["card_id"]]

        for tool, args, field in (
            ("add_card_milestone", {"card_id": card["card_id"], "milestone": {"dates": []}}, "milestone_id"),
            ("create_resource", {"resource": {"type": "book", "label": "Retry-safe resource"}}, "resource_id"),
        ):
            args["idempotency_key"] = "same-key-for-different-tools"
            send(process, "tools/call", 6, _meta=meta, name=tool, arguments=args)
            original = result(process, 6)["structuredContent"]["data"]
            send(process, "tools/call", 7, _meta=meta, name=tool, arguments=args)
            assert result(process, 7)["structuredContent"]["data"][field] == original[field]
        send(process, "tools/call", 8, _meta=meta, name="add_card_milestone", arguments=uncertain_args)
        assert result(process, 8)["isError"] is True
        shutdown(process)
    return card_args, card["card_id"], uncertain_args


def test_creation_after_restart(port, env, args, card_id, uncertain_args):
    meta = {"io.modelcontextprotocol/protocolVersion": VERSION, "io.modelcontextprotocol/clientCapabilities": {}}
    with bridge(port, env) as process:
        send(process, "tools/call", 1, _meta=meta, name="create_card", arguments=args)
        replay = result(process, 1)
        assert replay["structuredContent"] == {"receipt": {"card_id": card_id}}
        send(process, "tools/call", 2, _meta=meta, name="add_card_milestone", arguments=uncertain_args)
        uncertain = result(process, 2)
        assert uncertain["isError"] is True and "outcome is uncertain" in uncertain["content"][0]["text"]
        shutdown(process)


def test_full_project_grant(port, env, rest):
    meta = {"io.modelcontextprotocol/protocolVersion": VERSION, "io.modelcontextprotocol/clientCapabilities": {}}
    parent = rest(f"/projects/{PROJECT}/cards", {"title": "Parent"})
    child = rest(f"/projects/{PROJECT}/cards", {"title": "Child", "parent_card_id": parent["card_id"]})
    with bridge(port, env) as process:
        send(process, "tools/list", 1, _meta=meta)
        tools = {tool["name"]: tool for tool in result(process, 1)["tools"]}
        assert "delete_project_trash_item" in tools
        assert tools["restore_card_history_snapshot"]["annotations"]["destructiveHint"] is True
        assert "children" in tools["trash_card"]["inputSchema"]["properties"]

        send(process, "tools/call", 2, _meta=meta, name="trash_card",
             arguments={"card_id": parent["card_id"], "children": "trash_subtree"})
        assert result(process, 2)["isError"] is False
        send(process, "tools/call", 3, _meta=meta, name="list_trash", arguments={})
        trashed = result(process, 3)["structuredContent"]["data"]
        assert {item["card_id"] for item in trashed} == {parent["card_id"], child["card_id"]}

        send(process, "tools/call", 4, _meta=meta, name="restore_card",
             arguments={"card_id": parent["card_id"]})
        assert result(process, 4)["structuredContent"]["data"]["deleted_at"] is None
        send(process, "tools/call", 5, _meta=meta, name="delete_project_trash_item",
             arguments={"id": child["card_id"], "project_id": "other"})
        assert result(process, 5)["isError"] is True
        send(process, "tools/call", 6, _meta=meta, name="delete_project_trash_item",
             arguments={"id": child["card_id"]})
        assert result(process, 6)["structuredContent"]["data"]["card_id"] == child["card_id"]
        assert rest(f"/trash?project_id={PROJECT}&type=card") == []

        card = rest(f"/projects/{PROJECT}/cards", {"title": "Saved title", "content": "Saved content"})
        card_id = card["card_id"]
        path = f"/projects/{PROJECT}/cards/{card_id}"
        history_path = f"/projects/{PROJECT}/history/cards/{card_id}"
        saved_oid = rest(history_path)["entries"][0]["last_oid"]
        rest(path, {"title": "Edited title", "content": "Edited content", "base_revision": card["revision"]},
             method="PATCH")
        edited_oid = rest(history_path)["entries"][0]["last_oid"]

        restore_args = {"card_id": card_id, "oid": saved_oid}
        send(process, "tools/call", "revision-outside-grant", _meta=meta, name="restore_card_history_snapshot",
             arguments={**restore_args, "project_id": "other"})
        denied = result(process, "revision-outside-grant")
        assert denied["isError"] is True
        assert denied["content"][0]["text"] == "Access to this project was not granted."
        assert rest(path)["title"] == "Edited title"

        send(process, "tools/call", "revision-restore", _meta=meta, name="restore_card_history_snapshot",
             arguments=restore_args)
        restored = result(process, "revision-restore")["structuredContent"]["data"]
        assert restored["restored_from_oid"] == saved_oid
        assert restored["result_oid"] not in (saved_oid, edited_oid)
        assert rest(path)["title"] == "Saved title"
        assert rest(path)["content"] == "Saved content"
        assert rest(f"{history_path}/snapshot?oid={edited_oid}")["snapshot"]["title"] == "Edited title"

        assert tools["delete_resource"]["annotations"]["destructiveHint"] is True
        resources_path = f"/projects/{PROJECT}/resources"
        resource = rest(resources_path, {"type": "book", "label": "Reference"})
        resource_id = resource["resource_id"]
        assert rest(f"{path}/resources/{resource_id}", method="PUT") == [resource]
        assert tools["restore_resource_history_snapshot"]["annotations"]["destructiveHint"] is True
        resource_path = f"{resources_path}/{resource_id}"
        resource_history = f"/projects/{PROJECT}/history/resources/{resource_id}"
        saved_resource_oid = rest(resource_history)["revisions"][0]["oid"]
        rest(resource_path, {"type": "article", "label": "Edited reference"}, method="PATCH")
        send(process, "tools/call", "restore-resource-metadata", _meta=meta,
             name="restore_resource_history_snapshot", arguments={"resource_id": resource_id, "oid": saved_resource_oid})
        restored_resource = result(process, "restore-resource-metadata")["structuredContent"]["data"]
        assert restored_resource["restored_from_oid"] == saved_resource_oid
        assert rest(resource_history)["head_oid"] == restored_resource["result_oid"]
        resource = rest(resource_path)
        assert resource["type"] == "book" and resource["label"] == "Reference"
        assert rest(f"{path}/resources")[0]["resource_id"] == resource_id

        rest("/projects", {"name": "Another project", "project_id": "other", "privacy_mode": "plain"})
        foreign = rest("/projects/other/resources", {"type": "book", "label": "Other reference"})
        foreign_id = foreign["resource_id"]
        send(process, "tools/call", "delete-foreign-resource", _meta=meta, name="delete_resource",
             arguments={"resource_id": foreign_id})
        assert result(process, "delete-foreign-resource")["isError"] is True
        assert rest(f"/projects/other/resources/{foreign_id}") == foreign

        send(process, "tools/call", "delete-resource", _meta=meta, name="delete_resource",
             arguments={"resource_id": resource_id})
        assert result(process, "delete-resource")["structuredContent"]["data"] == resource
        assert rest(resources_path) == []
        assert rest(f"{path}/links") == []
        shutdown(process)


def test_cancellation(env):
    metadata = {
        "io.modelcontextprotocol/protocolVersion": VERSION,
        "io.modelcontextprotocol/clientCapabilities": {},
    }
    with socket.socket() as listener:
        listener.settimeout(3)
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        for cancel_with_notification in (True, False):
            with bridge(listener.getsockname()[1], env) as process:
                send(process, "tools/list", "cancelled", _meta=metadata)
                stream, _ = listener.accept()
                with stream, stream.makefile("rb") as reader:
                    stream.settimeout(3)
                    headers = {}
                    reader.readline()
                    while (line := reader.readline()).strip():
                        key, value = line.split(b":", 1)
                        headers[key.lower()] = value.strip()
                    reader.read(int(headers[b"content-length"]))
                    if cancel_with_notification:
                        send(process, "notifications/cancelled", requestId="cancelled")
                    else:
                        process.stdin.close()
                    # Closing the cancelled connection can yield EOF or a TCP reset.
                    with contextlib.suppress(ConnectionResetError):
                        assert reader.read(1) == b""
                if cancel_with_notification:
                    send(process, "ping", "after-cancel")
                    assert result(process, "after-cancel") == {}
                shutdown(process)


@contextlib.contextmanager
def running_daemon(root, env):
    info_path = root / "data/holder/server/holder.json"
    info_path.unlink(missing_ok=True)
    log_path = root / "daemon.stderr.log"
    with log_path.open("wb") as log, subprocess.Popen(
        [str(DAEMON), "--port", "0"], cwd=DAEMON.parent, env=env,
        stdout=subprocess.DEVNULL, stderr=log,
    ) as daemon:
        try:
            for _ in range(200):
                if (exit_code := daemon.poll()) is not None:
                    raise AssertionError(
                        f"holderd exited during startup with status {exit_code}:\n"
                        + log_path.read_text(encoding="utf-8", errors="replace")
                    )
                try:
                    info = json.loads(info_path.read_text(encoding="utf-8"))
                    break
                except (FileNotFoundError, PermissionError):
                    pass  # Windows can refuse it while the daemon puts it in place.
                time.sleep(0.05)
            else:
                raise AssertionError(
                    "holderd did not publish its server info within 10 seconds:\n"
                    + log_path.read_text(encoding="utf-8", errors="replace")
                )
            yield info
        finally:
            if daemon.poll() is None:
                daemon.terminate()
            daemon.wait(timeout=10)


def test_named_connection(env, card, meta):
    def cli(*args, success=True):
        completed = subprocess.run([str(options.cli), "mcp", *args, "--json"], env=env,
                                   capture_output=True, timeout=5)
        assert (completed.returncode == 0) == success, completed.stderr
        if success:
            return json.loads(completed.stdout)["data"]

    cli("grant", "Desk", "--project", PROJECT, "--minutes", "0", success=False)
    cli("grant", "Desk", "--project", PROJECT, "--minutes", "5", "--until-revoked", success=False)
    assert cli("list") == {"connections": []}
    issued = cli("grant", "Desk", "--project", PROJECT)
    summary = issued["connection"]
    assert summary["expires_at"] - summary["created_at"] == 7200
    assert cli("list") == {"connections": [summary]}
    # Explicit named mode must never fall back to the default cross-project credential.
    missing = subprocess.run([str(BRIDGE), "--connection"], env=env, capture_output=True, timeout=5)
    assert missing.returncode == 2 and not missing.stdout
    with bridge(None, dict(env, HOLDER_MCP_TOKEN=issued["token"]), named=True) as client:
        send(client, "tools/call", 1, _meta=meta, name="get_card", arguments={"card_id": card["card_id"]})
        assert result(client, 1)["structuredContent"]["data"]["content"] == "Private"
        assert cli("revoke", summary["connection_id"]) == {"connections": []}
        send(client, "tools/call", 2, _meta=meta, name="get_card", arguments={"card_id": card["card_id"]})
        assert receive(client)["error"]["code"] == -32000
        shutdown(client)
    permanent = cli("grant", "Library", "--project", PROJECT, "--until-revoked")
    assert permanent["connection"]["expires_at"] is None
    return permanent


def test_default_daemon(root):
    root.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith("HOLDER_MCP_")}
    env.update(XDG_DATA_HOME=str(root / "data"), XDG_CONFIG_HOME=str(root / "config"),
               XDG_CACHE_HOME=str(root / "cache"), HOLDER_PROJECTS_ROOT=str(root / "projects"),
               HOLDER_TEST_KEYSTORE_DIR=str(root / "keystore"))
    meta = {"io.modelcontextprotocol/protocolVersion": VERSION, "io.modelcontextprotocol/clientCapabilities": {}}
    with running_daemon(root, env) as info:
        assert info["mcp_read_only"]
        def rest(path, body=None, method=None):
            payload = None if body is None else json.dumps(body).encode()
            request = Request(f"http://127.0.0.1:{info['port']}{path}", payload, method=method, headers={
                "Authorization": f"Bearer {info['auth_token']}", "Content-Type": "application/json",
            })
            with urlopen(request, timeout=5) as response:
                return json.load(response)["data"]

        with bridge(None, env) as process:
            send(process, "tools/list", 1, _meta=meta)
            tools = result(process, 1)["tools"]
            assert tools and all(t["annotations"]["readOnlyHint"] for t in tools)
            send(process, "tools/call", 2, _meta=meta, name="list_cards", arguments={})
            assert result(process, 2)["structuredContent"]["data"]["items"]
            rest("/projects", {"name": "Private", "project_id": PROJECT, "privacy_mode": "plain"})
            card = rest(f"/projects/{PROJECT}/cards", {"title": "My beacon", "content": "Private", "created_at": 1})
            def access(allowed, *projects):
                return {"cloud_allowed": allowed, "projects": [
                    {"project_id": project, "cloud_allowed": own} for project, own in projects]}

            def allow(project, allowed):
                return rest("/ai/project-access", {"project_id": project, "cloud_allowed": allowed}, "PUT")

            assert rest("/ai/project-access") == access(True)
            assert allow(PROJECT, True) == access(True, (PROJECT, True))
            assert allow(None, False) == access(False, (PROJECT, True))
            try:
                rest("/ai/runs", {"prompt": "test", "provider": "chadjeopardy", "cloud_auth": "api_key"})
            except HTTPError as error:
                assert error.code == 503 and json.load(error)["error"]["code"] == "cloud_ai_blocked"
            else:
                raise AssertionError("A restricted device allowed a cloud run outside any project")
            try:
                allow(None, None)
            except HTTPError as error:
                assert error.code == 400
            else:
                raise AssertionError("The device's own choice was removed")
            assert allow(PROJECT, None) == access(False)
            assert allow(None, True) == access(True)
            assert allow(PROJECT, False) == access(True, (PROJECT, False))
            if options.cli:
                permanent = test_named_connection(env, card, meta)
                assert rest("/ai/project-access") == access(True, (PROJECT, False))
            for auth in ("plan", "api_key"):
                try:
                    rest("/ai/runs", {"prompt": "test", "provider": "chadjeopardy",
                                      "cloud_auth": auth, "project_id": PROJECT})
                except HTTPError as error:
                    assert error.code == 503 and json.load(error)["error"]["code"] == "cloud_ai_blocked"
                else:
                    raise AssertionError("A restricted project allowed a cloud run")
            send(process, "tools/call", 3, _meta=meta, name="list_cards", arguments={})
            assert result(process, 3)["isError"]
            send(process, "tools/call", 4, _meta=meta, name="get_card",
                 arguments={"project_id": PROJECT, "card_id": card["card_id"]})
            assert result(process, 4)["structuredContent"]["data"]["content"] == "Private"
            send(process, "tools/call", 5, _meta=meta, name="resolve_card_reference",
                 arguments={"request": {"project_id": PROJECT, "reference": "My beacon", "scope": "live"}})
            assert result(process, 5)["structuredContent"]["data"]["card"]["card_id"] == card["card_id"]
            send(process, "tools/call", 6, _meta=meta, name="trash_card",
                 arguments={"project_id": PROJECT, "card_id": card["card_id"]})
            assert receive(process)["error"]["code"] == -32602
            shutdown(process)
        with bridge(info["port"], dict(env, HOLDER_MCP_TOKEN=secrets.token_urlsafe(32))) as process:
            send(process, "tools/list", 1, _meta=meta)
            assert receive(process)["error"]["code"] == -32000
            shutdown(process)
    with running_daemon(root, dict(env, HOLDER_MCP_USE_DAEMON_AUTH="0")) as disabled:
        assert "mcp_read_only" not in disabled
        if options.cli:
            blocked = subprocess.run([str(options.cli), "mcp", "grant", "Desk", "--project", PROJECT],
                                     capture_output=True, env=env, timeout=5)
            assert blocked.returncode != 0 and not blocked.stdout
            with bridge(disabled["port"], dict(env, HOLDER_MCP_TOKEN=permanent["token"])) as client:
                send(client, "tools/list", 1, _meta=meta)
                assert receive(client)["error"]["code"] == -32000
                shutdown(client)
        with bridge(disabled["port"], dict(env, HOLDER_MCP_TOKEN=disabled["auth_token"])) as process:
            send(process, "tools/list", 1, _meta=meta)
            assert receive(process)["error"]["code"] == -32000
            shutdown(process)

    if options.cli:
        with running_daemon(root, env):
            with bridge(None, dict(env, HOLDER_MCP_TOKEN=permanent["token"]), named=True) as client:
                send(client, "tools/call", 1, _meta=meta, name="get_card", arguments={"card_id": card["card_id"]})
                assert result(client, 1)["structuredContent"]["data"]["content"] == "Private"
                shutdown(client)
            listing = subprocess.check_output([str(options.cli), "mcp", "list"], env=env, timeout=5)
            assert b"Library" in listing and b"until revoked" in listing and b"holder_mcp_" not in listing


def test_daemon(root, *, allow_writes, full=False, owner=False):
    root.mkdir()
    env = dict(os.environ, XDG_DATA_HOME=str(root / "data"), XDG_CONFIG_HOME=str(root / "config"),
               XDG_CACHE_HOME=str(root / "cache"), HOLDER_PROJECTS_ROOT=str(root / "projects"),
               HOLDER_TEST_KEYSTORE_DIR=str(root / "keystore"),
               HOLDER_MCP_PROJECT=PROJECT, HOLDER_MCP_TOKEN=secrets.token_urlsafe(32),
               HOLDER_MCP_AGENT_NAME="mcp-smoke-agent")
    env.pop("HOLDER_MCP_ALLOW_WRITES", None)
    env.pop("HOLDER_MCP_USE_DAEMON_AUTH", None)
    if options.ollama is not None:
        # The test client talks directly to its loopback model. Keep the daemon
        # from probing or starting a separately configured runner.
        env["HOLDER_MODEL_RUNNER_FAKE"] = "1"
    if owner:
        env.pop("HOLDER_MCP_TOKEN")
        env["HOLDER_MCP_USE_DAEMON_AUTH"] = "1"
    elif allow_writes:
        env["HOLDER_MCP_ALLOW_WRITES"] = "full" if full else "1"
    with running_daemon(root, env) as info:
        port = info["port"]

        def rest(path, body=None, *, method=None):
            payload = None if body is None else json.dumps(body).encode()
            request = Request(f"http://127.0.0.1:{port}{path}", payload, method=method, headers={
                "Authorization": f"Bearer {info['auth_token']}", "Content-Type": "application/json",
            })
            with urlopen(request, timeout=5) as response:
                return json.load(response)["data"]

        def fetch(path, *, status=200):
            request = Request(f"http://127.0.0.1:{port}{path}", headers={
                "Authorization": f"Bearer {info['auth_token']}",
            })
            try:
                response = urlopen(request, timeout=5)
            except HTTPError as error:
                response = error
            with response:
                assert response.code == status, (path, response.code, response.read())
                return response.read()

        rest("/projects", {"name": "MCP test", "project_id": PROJECT, "privacy_mode": "plain"})
        if options.ollama is not None:
            from mcp_local_model import check_retrieval

            with bridge(port, env) as process:
                request_id = 0

                def request(method, **params):
                    nonlocal request_id
                    request_id += 1
                    send(process, method, request_id, _meta={
                        "io.modelcontextprotocol/protocolVersion": VERSION,
                        "io.modelcontextprotocol/clientCapabilities": {},
                    }, **params)
                    return result(process, request_id)

                check_retrieval(options.ollama, PROJECT, VERSION, rest, request)
                shutdown(process)
            return
        if owner:
            client_env = dict(env, HOLDER_MCP_TOKEN=info["auth_token"])
            test_full_project_grant(port, client_env, rest)
            with bridge(port, dict(env, HOLDER_MCP_TOKEN=secrets.token_urlsafe(32))) as process:
                send(process, "tools/list", 1, _meta={
                    "io.modelcontextprotocol/protocolVersion": VERSION,
                    "io.modelcontextprotocol/clientCapabilities": {},
                })
                assert receive(process)["error"]["code"] == -32000
                shutdown(process)
        elif full:
            test_full_project_grant(port, env, rest)
        elif allow_writes:
            test_write_tools(port, env, rest, fetch)
            replay_args = test_creation_retries(port, env)
        else:
            card = rest(f"/projects/{PROJECT}/cards", {
                "title": "Bridge test", "content": "Body text", "created_at": 1,
            })
            test_available_daemon(port, env, card, rest)
            assert not (root / "data/holder/server/logs/mcp-audit.jsonl").exists()
    with bridge(port, client_env if owner else env) as process:
        send(process, "server/discover", 1, _meta={
            "io.modelcontextprotocol/protocolVersion": VERSION,
            "io.modelcontextprotocol/clientCapabilities": {},
        })
        assert receive(process)["error"]["code"] == -32000
        shutdown(process)
    if owner:
        meta = {"io.modelcontextprotocol/protocolVersion": VERSION, "io.modelcontextprotocol/clientCapabilities": {}}
        with running_daemon(root, env) as restarted:
            with bridge(restarted["port"], client_env) as process:
                send(process, "tools/list", 1, _meta=meta)
                assert receive(process)["error"]["code"] == -32000
                shutdown(process)
            with bridge(restarted["port"], dict(env, HOLDER_MCP_TOKEN=restarted["auth_token"])) as process:
                send(process, "tools/list", 1, _meta=meta)
                assert "delete_project_trash_item" in {tool["name"] for tool in result(process, 1)["tools"]}
                shutdown(process)
    if allow_writes and not full and not owner:
        with running_daemon(root, env) as info:
            test_creation_after_restart(info["port"], env, *replay_args)
    if not allow_writes:
        test_cancellation(env)


if options.ollama is not None:
    with tempfile.TemporaryDirectory(prefix="holder-mcp-local-") as temp:
        test_daemon(Path(temp) / "read", allow_writes=False)
    sys.exit(0)


with tempfile.TemporaryDirectory(prefix="holder-mcp-test-") as temp:
    test_default_daemon(Path(temp) / "default")
    test_daemon(Path(temp) / "read", allow_writes=False)
    test_daemon(Path(temp) / "write", allow_writes=True)
    test_daemon(Path(temp) / "full", allow_writes=True, full=True)
    test_daemon(Path(temp) / "owner", allow_writes=True, owner=True)
