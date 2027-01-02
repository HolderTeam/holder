"""Exercise declared Trashable lifecycles and their persistence across reopen."""

import os
from pathlib import Path
from uuid import uuid4

import pytest

from holder_capi import Core, OperationError
from holder_http import Daemon, Http
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
TRASHABLE = {}
for operation in IR["operations"]:
    role = operation.get("resource_operation")
    if role and role["trait"] == "trashable":
        TRASHABLE.setdefault(role["resource"], {})[role["role"]] = operation


CASES = [
    pytest.param((resource, transport), id=f"{resource}-{transport}")
    for resource, operations in TRASHABLE.items()
    for transport in ("C", "HTTP")
    if transport == "HTTP" or all(not op["daemon_only"] for op in operations.values())
]


@pytest.fixture(params=CASES)
def trashable(request, tmp_path):
    resource, transport = request.param
    if transport == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP Trashable conformance")
        daemon = Daemon(binary)
        legacy = tuple(op["name"] for op in TRASHABLE[resource].values()) if resource == "AiMessage" else ()
        api = Http(IR, load_contract(CONTRACT, "interface"), daemon, legacy_bad_request_operations=legacy)

        def reopen():
            daemon.restart()
            return api

        try:
            yield resource, api, reopen
        finally:
            daemon.close()
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C Trashable conformance")
        api = Core(IR, library, tmp_path)

        def reopen():
            nonlocal api
            api.close()
            api = None
            api = Core(IR, library, tmp_path)
            return api

        try:
            yield resource, api, reopen
        finally:
            if api is not None:
                api.close()


def test_trashable_lifecycle(trashable):
    resource, api, reopen = trashable
    operations = TRASHABLE[resource]
    identity = operations["trash"]["resource_operation"]["identity"]
    assert operations["restore"]["resource_operation"]["identity"] == identity
    trash = operations["trash"]["name"]
    restore = operations["restore"]["name"]
    project = api.create_project(f"{resource} trash and restore")
    wrong_project = None

    if resource == "Card":
        item = api.call("create_card", project_id=project, card={"title": "Item", "content": "Saved body"})[identity]
        scope = {"project_id": project}
        wrong_project = api.create_project("Other Trashable project")
        read = "get_card"
        list_items = "list_cards"
        list_scope = scope
        repeated_trash, repeated_restore = "NotFound", "Conflict"
    else:
        assert resource == "AiMessage"
        # Only a capture still starts a thread that takes these messages.
        thread = api.call("post_ai_messages_capture", request={
            "project_id": project, "prompt": "Thread", "response": "Reply",
        })["thread_id"]
        item = api.call("post_ai_messages", request={
            "thread_id": thread, "role": "user", "source": "manual", "content": "Saved body",
        })[identity]
        scope = {}
        read = "get_ai_message"
        list_items = "get_ai_messages"
        list_scope = {"thread_id": thread}
        repeated_trash = repeated_restore = "InvalidArgument"

    arguments = {identity: item, **scope}
    kind = "card" if resource == "Card" else "ai_message"
    purge_arguments = {"project_id": project, "type": kind, "id": item}

    def in_trash():
        return api.call("list_trash", project_id=project, type=kind)

    def rejects(operation, kind, *, code=None, **overrides):
        with pytest.raises(OperationError) as error:
            api.call(operation, **(arguments | overrides))
        assert error.value.kind == kind
        if code is not None:
            assert error.value.code == code

    def visible_in_list():
        rows = api.call(list_items, **list_scope)
        if resource == "Card":
            rows = rows["items"]
        return item in {row[identity] for row in rows}

    def check_live():
        row = api.call(read, **arguments)
        assert row[identity] == item
        assert row["content"] == "Saved body"
        assert row.get("deleted_at") is None
        assert visible_in_list()

    missing = str(uuid4())
    rejects(trash, "NotFound", **{identity: missing})
    rejects(restore, "NotFound", **{identity: missing})
    if wrong_project is not None:
        rejects(trash, "NotFound", project_id=wrong_project)
    check_live()

    assert api.call(trash, **arguments)[identity] == item
    repeated_code = "bad_request" if resource == "AiMessage" else None
    rejects(trash, repeated_trash, code=repeated_code)
    if wrong_project is not None:
        rejects(restore, "NotFound", project_id=wrong_project)
    rejects(read, "NotFound")
    assert not visible_in_list()
    [trashed] = in_trash()
    assert trashed[identity] == item

    api = reopen()
    rejects(read, "NotFound")
    rejects(trash, repeated_trash, code=repeated_code)
    assert not visible_in_list()
    assert in_trash() == [trashed]

    assert api.call(restore, **arguments)[identity] == item
    rejects(restore, repeated_restore, code=repeated_code)
    check_live()
    assert in_trash() == []

    api = reopen()
    check_live()
    rejects(restore, repeated_restore, code=repeated_code)
    assert in_trash() == []

    with pytest.raises(OperationError) as live:
        api.call("delete_project_trash_item", **purge_arguments)
    assert live.value.kind == "NotTrashed"

    if resource == "Card":
        oid = api.call("list_card_history", **arguments)["entries"][0]["last_oid"]
        saved = api.call("get_card_history_snapshot", **arguments, oid=oid)
        assert saved["snapshot"]["exists"]
        assert saved["snapshot"]["body"] == "Saved body"

    assert api.call(trash, **arguments)[identity] == item
    [trashed] = in_trash()
    assert trashed[identity] == item
    foreign_project = wrong_project or api.create_project("Other Trashable project")
    with pytest.raises(OperationError) as foreign:
        api.call("delete_project_trash_item", **(purge_arguments | {"project_id": foreign_project}))
    assert foreign.value.kind == "NotFound"
    assert in_trash() == [trashed]

    assert api.call("delete_project_trash_item", **purge_arguments)[identity] == item
    assert in_trash() == []
    rejects(read, "NotFound")

    api = reopen()
    assert in_trash() == []
    rejects(read, "NotFound")
    with pytest.raises(OperationError) as repeated_purge:
        api.call("delete_project_trash_item", **purge_arguments)
    assert repeated_purge.value.kind == "NotFound"
    rejects(restore, "NotFound")
    assert not visible_in_list()
    if resource == "Card":
        assert api.call("get_card_history_snapshot", **arguments, oid=oid) == saved
