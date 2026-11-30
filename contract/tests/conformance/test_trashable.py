"""Exercise the trash and restore pair declared by each Trashable resource."""

import os
from pathlib import Path
from uuid import uuid4

import pytest

from holder_http import Http, HttpOperationError, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
TRASHABLE = {}
for operation in IR["operations"]:
    role = operation.get("resource_operation")
    if role and role["trait"] == "trashable":
        TRASHABLE.setdefault(role["resource"], {})[role["role"]] = operation


@pytest.mark.parametrize("resource", TRASHABLE)
def test_trashable_lifecycle(resource):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run Trashable conformance")
    operations = TRASHABLE[resource]
    identity = operations["trash"]["resource_operation"]["identity"]
    assert operations["restore"]["resource_operation"]["identity"] == identity
    trash = operations["trash"]["name"]
    restore = operations["restore"]["name"]
    legacy_bad_request = (trash, restore) if resource == "AiMessage" else ()
    http = Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary),
                legacy_bad_request_operations=legacy_bad_request)
    project = http.create_project(f"{resource} trash and restore")
    wrong_project = None

    if resource == "Card":
        item = http.call("create_card", project_id=project, card={"title": "Item"})[identity]
        scope = {"project_id": project}
        wrong_project = http.create_project("Other Trashable project")
        read = "get_card"
        list_items = "list_cards"
        list_scope = scope
        repeated_trash, repeated_restore = "NotFound", "Conflict"
    else:
        assert resource == "AiMessage"
        thread = http.call("post_ai_threads", request={"project_id": project, "title": "Thread"})["thread_id"]
        item = http.call("post_ai_messages", request={
            "thread_id": thread, "role": "user", "source": "manual", "content": "Item",
        })[identity]
        scope = {}
        read = "get_ai_message"
        list_items = "get_ai_messages"
        list_scope = {"thread_id": thread}
        repeated_trash = repeated_restore = "InvalidArgument"

    arguments = {identity: item, **scope}

    def rejects(operation, kind, *, code=None, **overrides):
        with pytest.raises(HttpOperationError) as error:
            http.call(operation, **(arguments | overrides))
        assert error.value.kind == kind
        if code is not None:
            assert error.value.code == code

    def visible_in_list():
        rows = http.call(list_items, **list_scope)
        if resource == "Card":
            rows = rows["items"]
        return item in {row[identity] for row in rows}

    def check_live():
        row = http.call(read, **arguments)
        assert row[identity] == item
        assert row.get("deleted_at") is None
        assert visible_in_list()

    missing = str(uuid4())
    rejects(trash, "NotFound", **{identity: missing})
    rejects(restore, "NotFound", **{identity: missing})
    if wrong_project is not None:
        rejects(trash, "NotFound", project_id=wrong_project)
    check_live()

    assert http.call(trash, **arguments)[identity] == item
    repeated_code = "bad_request" if legacy_bad_request else None
    rejects(trash, repeated_trash, code=repeated_code)
    if wrong_project is not None:
        rejects(restore, "NotFound", project_id=wrong_project)
    rejects(read, "NotFound")
    assert not visible_in_list()

    assert http.call(restore, **arguments)[identity] == item
    rejects(restore, repeated_restore, code=repeated_code)
    check_live()
