"""Exercise subtree moves and breadcrumbs through the compiled Tree roles."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")
TREE = {
    role["role"]: operation for operation in IR["operations"]
    if (role := operation.get("resource_operation")) is not None
    and (role["trait"], role["resource"]) == ("tree", "Card")
}


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP Tree conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C Tree conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def test_tree_move_updates_descendant_breadcrumbs(transport):
    move, breadcrumbs = TREE["move"], TREE["breadcrumbs"]
    identity = move["resource_operation"]["identity"]
    assert breadcrumbs["resource_operation"]["identity"] == identity
    project = transport.create_project("Tree moves")
    other = transport.create_project("Other Tree project")

    def create(project_id, title, parent=None):
        return transport.call("create_card", project_id=project_id, card={
            "title": title, "parent_card_id": parent,
        })[identity]

    def path(card_id, project_id=project):
        rows = transport.call(breadcrumbs["name"], project_id=project_id, **{identity: card_id})
        return [row["id"] for row in rows]

    def move_into(card_id, target):
        return transport.call(move["name"], project_id=project, **{identity: card_id}, move={
            "intent": "into", "target_card_id": target,
        })

    def children(card_id):
        page = transport.call("list_cards", project_id=project, parent=card_id)
        return [row[identity] for row in page["items"]]

    old_parent = create(project, "Original parent")
    new_parent = create(project, "Destination")
    branch = create(project, "Branch", parent=old_parent)
    leaf = create(project, "Leaf", parent=branch)
    foreign = create(other, "Other project card")
    assert path(branch) == [project, old_parent, branch]
    assert path(leaf) == [project, old_parent, branch, leaf]
    assert children(old_parent) == [branch]

    with pytest.raises(OperationError) as wrong_project:
        move_into(branch, foreign)
    assert wrong_project.value.kind == "NotFound"
    with pytest.raises(OperationError) as wrong_project:
        path(leaf, project_id=other)
    assert wrong_project.value.kind == "NotFound"
    assert path(leaf) == [project, old_parent, branch, leaf]

    assert move_into(branch, new_parent)["parent_card_id"] == new_parent
    assert children(old_parent) == []
    assert children(new_parent) == [branch]

    with pytest.raises(OperationError) as cycle:
        move_into(new_parent, leaf)
    assert cycle.value.kind == "InvalidMove"
    assert path(branch) == [project, new_parent, branch]
    assert path(leaf) == [project, new_parent, branch, leaf]
