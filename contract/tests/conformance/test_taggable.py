"""Exercise tag edits and project counts selected by the compiled Taggable roles."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
TAGGABLE = {
    (role["resource"], role["role"]): operation["name"] for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None and role["trait"] == "taggable"
}


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP Taggable conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C Taggable conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def test_taggable_edits_and_project_counts(transport):
    project = transport.create_project("Tag edits")
    other_project = transport.create_project("Other tag project")

    def create(project_id, title, content):
        return transport.call("create_card", project_id=project_id, card={
            "title": title, "content": content,
        })["card_id"]

    def tag(role, card_id, value, *, project_id=project):
        return transport.call(TAGGABLE["Card", role], project_id=project_id, card_id=card_id, tag=value)

    def counts(project_id=project):
        rows = transport.call(TAGGABLE["Project", "tag_counts"], project_id=project_id)
        return {row["tag"]: row["card_count"] for row in rows}

    editable = create(project, "Editable", "Plain notes")
    prose = "This card mentions #study in prose.\n\n#study"
    protected = create(project, "Prose", prose)
    create(other_project, "Foreign", "#study")
    assert counts() == {"study": 1}

    tagged = tag("add_tag", editable, "STUDY")
    assert tagged["content"] == "Plain notes"
    assert tagged["tags"] == tagged["removable_tags"] == ["study"]
    assert tag("add_tag", editable, "study") == tagged
    assert counts() == {"study": 2}
    assert counts(other_project) == {"study": 1}

    with pytest.raises(OperationError) as conflict:
        tag("remove_tag", protected, "STUDY")
    assert conflict.value.kind == "Conflict"
    unchanged = transport.call("get_card", project_id=project, card_id=protected)
    assert unchanged["content"] == prose and unchanged["removable_tags"] == []
    with pytest.raises(OperationError) as wrong_project:
        tag("remove_tag", editable, "study", project_id=other_project)
    assert wrong_project.value.kind == "NotFound"
    assert counts() == {"study": 2}

    untagged = tag("remove_tag", editable, "StUdY")
    assert untagged["content"] == "Plain notes" and untagged["tags"] == []
    assert tag("remove_tag", editable, "study") == untagged
    assert counts() == {"study": 1}
    transport.call("trash_card", project_id=project, card_id=protected)
    with pytest.raises(OperationError) as trashed:
        tag("remove_tag", protected, "study")
    assert trashed.value.kind == "NotFound"
    assert counts() == {}
    assert counts(other_project) == {"study": 1}
