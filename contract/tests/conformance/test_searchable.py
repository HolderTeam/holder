"""Exercise project search through each compiled Searchable operation."""

import os
from pathlib import Path

import pytest

from holder_http import Http, HttpOperationError, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
SEARCHES = [
    operation for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["trait"], role["role"]) == ("searchable", "search")
]


def test_reference_candidates_page_live_exact_matches():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run reference candidate conformance")
    http = Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    project = http.create_project("Reference candidates")
    other_project = http.create_project("Other reference candidates")

    def create(project_id, title):
        return http.call("create_card", project_id=project_id, card={"title": title, "content": ""})["card_id"]

    matches = sorted(create(project, "Notes") for _ in range(3))
    create(project, "NOTES")
    create(other_project, "Notes")
    trashed = create(project, "Notes")
    http.call("trash_card", project_id=project, card_id=trashed)
    request = {"project_id": project, "reference": "Notes"}
    resolved = http.call("resolve_card_reference", request={**request, "scope": "live"})
    assert resolved["status"] == "ambiguous"
    request |= {"match_kind": resolved["match_kind"], "limit": 2}
    first = http.call("list_card_reference_candidates", request=request)
    assert [candidate["card_id"] for candidate in first["candidates"]] == matches[:2]
    assert first["next_offset"] == 2
    last = http.call("list_card_reference_candidates", request={**request, "offset": first["next_offset"]})
    assert [candidate["card_id"] for candidate in last["candidates"]] == matches[2:]
    assert "next_offset" not in last


@pytest.mark.parametrize("operation", SEARCHES, ids=lambda op: op["name"])
def test_searchable_project_scope_pagination_and_lifecycle(operation):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run Searchable conformance")
    http = Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    role = operation["resource_operation"]
    resource, identity = role["resource"], role["identity"]
    project = http.create_project(f"{resource} search")
    other_project = http.create_project(f"Other {resource} search")

    if resource == "Card":
        def create(project_id, content):
            return http.call("create_card", project_id=project_id, card={
                "title": "Search fixture", "content": content,
            })[identity]

        remove, restore = "trash_card", "restore_card"
        scope = {"project_id": project}
    elif resource == "AiMessage":
        # Only a capture still starts a thread that takes these messages.
        threads = {
            project_id: http.call("post_ai_messages_capture", request={
                "project_id": project_id, "prompt": "Search fixture", "response": "Reply",
            })["thread_id"]
            for project_id in (project, other_project)
        }

        def create(project_id, content):
            return http.call("post_ai_messages", request={
                "thread_id": threads[project_id], "role": "user", "source": "manual", "content": content,
            })[identity]

        remove, restore = "delete_ai_messages_message_id", "post_ai_messages_message_id_restore"
        scope = {}
    else:
        assert resource == "Resource"

        def create(project_id, content):
            return http.call("create_resource", project_id=project_id, resource={
                "type": "book", "label": "Search fixture", "metadata": {"description": [content]},
            })[identity]

        remove, restore = "delete_resource", None
        scope = {"project_id": project}

    term = "telescope"
    first = create(project, f"{term} {term} {term} brass")
    second = create(project, f"{term} lens focal length")
    other = create(other_project, f"{term} mount")
    create(project, "Late afternoon")

    def search(**overrides):
        return http.call(operation["name"], **({"project_id": project, "q": term} | overrides))

    matches = search()
    assert [row[identity] for row in matches] == [first, second]
    assert matches[0]["rank"] < matches[1]["rank"]
    assert all(f"[{term}]" in row["snippet"] for row in matches)
    assert search(limit=1) == matches[:1]
    assert search(limit=1, offset=1) == matches[1:]
    assert search(offset=2) == []
    assert [row[identity] for row in search(project_id=other_project)] == [other]

    arguments = {identity: first, **scope}
    http.call(remove, **arguments)
    assert [row[identity] for row in search()] == [second]
    if restore:
        http.call(restore, **arguments)
    with pytest.raises(HttpOperationError) as error:
        search(q='"')
    assert error.value.kind == "InvalidArgument"
    assert [row[identity] for row in search()] == ([first, second] if restore else [second])
