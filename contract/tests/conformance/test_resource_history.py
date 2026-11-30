"""Read the same Resource metadata history through the C and HTTP contracts."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
READS = {
    role["role"]: operation["name"] for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["trait"], role["resource"]) == ("versioned", "Resource")
}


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
    assert READS.keys() == {"list", "snapshot"}
    api, privacy_mode = transport
    project = api.call("create_project", project={
        "name": f"Resource history ({privacy_mode})", "privacy_mode": privacy_mode,
    })["project_id"]
    other = api.create_project(f"Other history project ({privacy_mode})")
    resource = "field-guide"
    key = {"project_id": project, "resource_id": resource}

    def history(**query):
        return api.call(READS["list"], **key, **query)

    def snapshot(oid):
        response = api.call(READS["snapshot"], **key, oid=oid)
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

    assert api.call(READS["list"], project_id=other, resource_id=resource)["revisions"] == []
    with pytest.raises(OperationError) as wrong_project:
        api.call(READS["snapshot"], project_id=other, resource_id=resource, oid=update_oid)
    assert wrong_project.value.kind == "NotFound"
    with pytest.raises(OperationError) as invalid_cursor:
        history(cursor="not-an-oid")
    assert invalid_cursor.value.kind == "InvalidArgument"

    api.call("delete_resource", **key)
    deleted = history()
    assert [row["oid"] for row in deleted["revisions"]] == [deleted["head_oid"], update_oid, create_oid]
    assert snapshot(deleted["head_oid"]) is None
    assert snapshot(create_oid) == original
