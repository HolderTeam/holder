"""Exercise a project locked by Git's own lock files, over C and HTTP."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP lock conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C lock conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def test_a_locked_project_refuses_changes_until_its_locks_are_cleared(transport):
    project = transport.create_project("Locked project")
    card = transport.call("create_card", project_id=project, card={"title": "Card", "content": "Before"})["card_id"]
    lock = Path(transport.call("get_project", project_id=project)["root_path"]) / ".git" / "index.lock"
    lock.touch()

    with pytest.raises(OperationError) as locked:
        transport.call("update_card", project_id=project, card_id=card, update={"content": "After", "overwrite": True})
    assert locked.value.kind == "RepositoryLocked"
    assert "Before" in transport.call("get_card", project_id=project, card_id=card)["content"]

    assert transport.call("clear_git_locks", project_id=project) == {"removed": ["index.lock"]}
    assert not lock.exists()
    transport.call("update_card", project_id=project, card_id=card, update={"content": "After", "overwrite": True})
    assert "After" in transport.call("get_card", project_id=project, card_id=card)["content"]
    assert transport.call("clear_git_locks", project_id=project) == {"removed": []}


def test_locked_assistant_writes_can_be_retried_with_the_same_ids():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run Assistant lock conformance")
    api = Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    project = api.create_project("Locked conversation")
    lock = Path(api.call("get_project", project_id=project)["root_path"]) / ".git" / "index.lock"
    thread = {"project_id": project, "thread_id": f"thread-{project}", "title": "Question"}
    message = {"thread_id": thread["thread_id"], "message_id": f"message-{project}",
               "role": "user", "source": "manual", "content": "Hello"}

    for operation, request in (("post_ai_threads", thread), ("post_ai_messages", message)):
        lock.touch()
        with pytest.raises(OperationError) as locked:
            api.call(operation, request=request)
        assert locked.value.kind == "RepositoryLocked"
        if operation == "post_ai_threads":
            assert api.call("get_ai_threads", project_id=project) == []
        else:
            assert api.call("get_ai_messages", thread_id=thread["thread_id"]) == []
        assert api.call("clear_git_locks", project_id=project) == {"removed": ["index.lock"]}
        api.call(operation, request=request)

    assert len(api.call("get_ai_threads", project_id=project)) == 1
    assert len(api.call("get_ai_messages", thread_id=thread["thread_id"])) == 1
