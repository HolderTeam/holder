"""Exercise source visibility through each Linkable backlinks operation."""

import os
from pathlib import Path

import pytest

from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
BACKLINKS = [
    operation for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["trait"], role["role"]) == ("linkable", "backlinks")
]


@pytest.mark.parametrize("operation", BACKLINKS, ids=lambda op: op["name"])
def test_linkable_backlinks_filter_trashed_sources(operation):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run Linkable conformance")
    http = Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    role = operation["resource_operation"]
    resource = role["resource"]
    project = http.create_project(f"{resource} backlink visibility")

    def card(project_id, title):
        return http.call("create_card", project_id=project_id, card={"title": title})["card_id"]

    arguments = {"project_id": project}
    if resource == "Card":
        target_type = "card"
        target = card(project, "Target")
    elif resource == "Identity":
        target_type = "identity"
        target = http.call("create_identity", project_id=project)["identity_id"]
    elif resource == "Resource":
        target_type = "resource"
        target = "visibility-target"
        http.call("create_resource", project_id=project, resource={
            "resource_id": target, "type": "book", "label": "Target",
        })
    else:
        assert resource == "AiMessage"
        target_type = "ai_message"
        arguments = {}
        # Only a capture still starts a thread that takes these messages.
        thread = http.call("post_ai_messages_capture", request={
            "project_id": project, "prompt": "Thread", "response": "Reply",
        })["thread_id"]
        target = http.call("post_ai_messages", request={
            "thread_id": thread, "role": "user", "source": "manual", "content": "Target",
        })["message_id"]
    arguments[role["identity"]] = target
    live, trashed = card(project, "Live source"), card(project, "Trashed source")
    for source in (live, trashed):
        http.call("add_card_link", project_id=project, card_id=source, link={
            "target_type": target_type, "target_id": target,
        })
    http.call("trash_card", project_id=project, card_id=trashed)

    def sources(**query):
        field = "from_card_id" if resource == "AiMessage" else "source_id"
        return {row[field] for row in http.call(operation["name"], **arguments, **query)}

    assert sources() == {live}
    assert sources(include_deleted=1 if resource == "AiMessage" else True) == {live, trashed}
    if resource == "Card":
        other = http.create_project("External backlink source")
        external = card(other, "External source")
        http.call("add_card_link", project_id=other, card_id=external, link={
            "target_type": target_type, "target_id": target, "target_project_id": project,
        })
        assert sources(scope="all_available") == {live, external}
        assert sources(scope="external", include_deleted=True) == {external}
        assert sources() == {live}
