"""Exercise Resource metadata history through the C and HTTP contracts."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
HISTORY = {
    role["role"]: operation["name"] for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["trait"], role["resource"]) == ("versioned", "Resource")
}
SEARCH = next(
    operation["name"] for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["resource"], role["trait"], role["role"]) == ("Resource", "searchable", "search")
)


@pytest.fixture(params=["C", "HTTP", "HTTP-encrypted"])
def transport(request, tmp_path):
    if request.param.startswith("HTTP"):
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
        mode = "encrypted_git" if request.param == "HTTP-encrypted" else "plain"
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary)), mode
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core, "plain"
        finally:
            core.close()


def test_resource_history_reads_saved_metadata(transport):
    assert HISTORY.keys() == {"list", "snapshot", "restore"}
    api, privacy_mode = transport
    project = api.call("create_project", project={
        "name": f"Resource history ({privacy_mode})", "privacy_mode": privacy_mode,
    })["project_id"]
    other = api.create_project(f"Other history project ({privacy_mode})")
    resource = "field-guide"
    key = {"project_id": project, "resource_id": resource}

    def history(**query):
        return api.call(HISTORY["list"], **key, **query)

    def snapshot(oid):
        response = api.call(HISTORY["snapshot"], **key, oid=oid)
        assert response["resource_id"] == resource
        assert response["oid"].startswith(oid)
        return response["snapshot"]

    empty = history()
    assert empty["revisions"] == []
    assert empty["next_cursor"] is None
    assert snapshot(empty["head_oid"]) is None
    original = {"type": "book", "label": "Field guide", "metadata": {"author": ["A", "B"]}}
    api.call("create_resource", project_id=project, resource={"resource_id": resource, **original})
    create_oid = history()["revisions"][0]["oid"]
    api.call("update_resource", **key, update={"type": "article", "metadata": {"author": [], "topic": ["Birds"]}})
    update_oid = history()["revisions"][0]["oid"]
    api.call("update_resource", **key, update={"updated_at": 100})
    first = history(limit=1)
    assert [row["oid"] for row in first["revisions"]] == [update_oid]
    second = history(cursor=first["next_cursor"], limit=1)
    assert [row["oid"] for row in second["revisions"]] == [create_oid]
    assert second["next_cursor"] is None
    assert snapshot(create_oid[:12]) == original
    assert snapshot(update_oid) == {**original, "type": "article", "metadata": {"topic": ["Birds"]}}

    assert api.call(HISTORY["list"], project_id=other, resource_id=resource)["revisions"] == []
    with pytest.raises(OperationError) as wrong_project:
        api.call(HISTORY["snapshot"], project_id=other, resource_id=resource, oid=update_oid)
    assert wrong_project.value.kind == "NotFound"
    with pytest.raises(OperationError) as invalid_cursor:
        history(cursor="not-an-oid")
    assert invalid_cursor.value.kind == "InvalidArgument"

    api.call("delete_resource", **key)
    deleted = history()
    assert [row["oid"] for row in deleted["revisions"]] == [deleted["head_oid"], update_oid, create_oid]
    assert snapshot(deleted["head_oid"]) is None
    assert snapshot(create_oid) == original


def test_resource_history_restore_is_a_new_metadata_revision(transport):
    api, privacy_mode = transport
    project = api.call("create_project", project={
        "name": f"Resource restore ({privacy_mode})", "privacy_mode": privacy_mode,
    })["project_id"]
    other = api.create_project(f"Other restore project ({privacy_mode})")
    resource = "undo-guide"
    key = {"project_id": project, "resource_id": resource}

    def history():
        return api.call(HISTORY["list"], **key)

    def live_metadata():
        record = api.call("get_resource", **key)
        return {name: record[name] for name in ("type", "label", "metadata")}

    def restore(oid):
        return api.call(HISTORY["restore"], **key, oid=oid)

    def search(query, project_id=project):
        return [row["resource_id"] for row in api.call(SEARCH, project_id=project_id, q=query)]

    absent_oid = history()["head_oid"]
    original = {"type": "book", "label": "Field guide", "metadata": {"author": ["A", "B"]}}
    api.call("create_resource", project_id=project, resource={"resource_id": resource, **original})
    original_oid = history()["head_oid"]
    assert search("Field") == [resource]
    assert search("book") == [resource]
    assert search("Field", other) == []
    api.call("update_resource", **key, update={
        "type": "article", "label": "Revised guide", "metadata": {"author": [], "topic": ["Birds"]},
    })
    revised_oid = history()["head_oid"]
    assert search("Field") == []
    assert search("Birds") == [resource]
    revised = live_metadata()
    card_id = api.call("create_card", project_id=project, card={"title": "Notes"})["card_id"]
    api.call("attach_card_resource", card_id=card_id, **key)
    links = api.call("list_resource_backlinks", **key)
    assert [link["source_id"] for link in links] == [card_id]
    before = history()

    with pytest.raises(OperationError) as absent:
        restore(absent_oid)
    assert absent.value.kind == "NotFound"
    with pytest.raises(OperationError) as wrong_project:
        api.call(HISTORY["restore"], project_id=other, resource_id=resource, oid=original_oid)
    assert wrong_project.value.kind == "NotFound"
    assert history() == before

    restored = restore(original_oid[:12])
    assert restored["resource_id"] == resource
    assert restored["restored_from_oid"] == original_oid
    assert restored["result_oid"] != before["head_oid"]
    assert live_metadata() == original
    assert search("Field") == [resource]
    assert search("Birds") == []
    api.call("rebuild_project", request={"project_id": project})
    assert search("Field") == [resource]
    assert search("Birds") == []
    api.call("reindex_search")
    assert search("Field") == [resource]
    assert search("Birds") == []
    assert api.call("list_resource_backlinks", **key) == links
    assert api.call(HISTORY["snapshot"], **key, oid=revised_oid)["snapshot"] == revised

    undone = restore(revised_oid)
    assert live_metadata() == revised
    assert api.call("list_resource_backlinks", **key) == links
    repeated = restore(undone["result_oid"])
    assert repeated["result_oid"] != undone["result_oid"]
    page = history()
    assert [row["oid"] for row in page["revisions"]] == [
        repeated["result_oid"], undone["result_oid"], restored["result_oid"], revised_oid, original_oid,
    ]
    assert page["head_oid"] == repeated["result_oid"]

    api.call("delete_resource", **key)
    assert search("Revised") == []
    deleted = history()
    with pytest.raises(OperationError) as missing:
        restore(original_oid)
    assert missing.value.kind == "NotFound"
    assert history() == deleted
