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
        threads = {
            project_id: http.call("post_ai_threads", request={
                "project_id": project_id, "title": "Search fixture",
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
