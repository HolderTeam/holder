"""Exercise subtree moves and breadcrumbs through the compiled Tree roles."""

import os
import subprocess
import time
from pathlib import Path

import pytest
import yaml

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


def create_card(api, project_id, title, parent=None):
    return api.call("create_card", project_id=project_id, card={
        "title": title, "parent_card_id": parent,
    })[TREE["move"]["resource_operation"]["identity"]]


def breadcrumbs(api, project_id, card_id):
    operation = TREE["breadcrumbs"]
    rows = api.call(operation["name"], project_id=project_id,
                    **{operation["resource_operation"]["identity"]: card_id})
    return [row["id"] for row in rows]


def test_tree_move_updates_descendant_breadcrumbs(transport):
    move, breadcrumb_operation = TREE["move"], TREE["breadcrumbs"]
    identity = move["resource_operation"]["identity"]
    assert breadcrumb_operation["resource_operation"]["identity"] == identity
    project = transport.create_project("Tree moves")
    other = transport.create_project("Other Tree project")

    def create(project_id, title, parent=None):
        return create_card(transport, project_id, title, parent)

    def path(card_id, project_id=project):
        return breadcrumbs(transport, project_id, card_id)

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


def test_tree_breadcrumbs_follow_trash_and_restore(transport):
    project = transport.create_project("Tree and Trash")
    root = create_card(transport, project, "Root")
    parent = create_card(transport, project, "Parent", root)
    child = create_card(transport, project, "Child", parent)
    leaf = create_card(transport, project, "Leaf", child)

    def path(card_id):
        return breadcrumbs(transport, project, card_id)

    def rejected(card_id):
        with pytest.raises(OperationError) as error:
            path(card_id)
        assert error.value.kind == "NotFound"

    assert path(leaf) == [project, root, parent, child, leaf]
    transport.call("trash_card", project_id=project, card_id=parent, children="promote")
    rejected(parent)
    assert path(child) == [project, root, child]
    assert path(leaf) == [project, root, child, leaf]

    transport.call("restore_card", project_id=project, card_id=parent)
    assert path(parent) == [project, root, parent]
    assert path(child) == [project, root, child]
    assert path(leaf) == [project, root, child, leaf]

    move = TREE["move"]
    transport.call(move["name"], project_id=project,
                   **{move["resource_operation"]["identity"]: child},
                   move={"intent": "into", "target_card_id": parent})
    assert path(leaf) == [project, root, parent, child, leaf]
    transport.call("trash_card", project_id=project, card_id=parent, children="trash_subtree")
    for card_id in (parent, child, leaf):
        rejected(card_id)
    assert path(root) == [project, root]

    # Restoring the deepest child first finds its nearest live ancestor.
    transport.call("restore_card", project_id=project, card_id=leaf)
    assert path(leaf) == [project, root, leaf]
    rejected(parent)
    rejected(child)
    transport.call("restore_card", project_id=project, card_id=child)
    assert path(child) == [project, root, child]
    assert path(leaf) == [project, root, leaf]
    transport.call("restore_card", project_id=project, card_id=parent)
    assert path(parent) == [project, root, parent]
    assert path(child) == [project, root, child]
    assert path(leaf) == [project, root, leaf]


def test_tree_breadcrumbs_reject_trashed_ancestors(transport):
    project = transport.create_project("Broken Tree ancestry")
    parent = create_card(transport, project, "Parent")
    child = create_card(transport, project, "Child", parent)
    leaf = create_card(transport, project, "Leaf", child)
    transport.call("trash_card", project_id=project, card_id=parent, children="promote")
    assert breadcrumbs(transport, project, leaf) == [project, child, leaf]

    # Model a saved/synced malformed hierarchy that ordinary mutations prevent.
    root = Path(transport.call("get_project", project_id=project)["root_path"])
    card = transport.call("get_card", project_id=project, card_id=child)
    path = root / card["rel_path"]
    raw = path.read_text(encoding="utf-8")
    assert raw.startswith("---\n")
    header, body = raw[4:].split("\n---\n", 1)
    metadata = yaml.safe_load(header)
    metadata["parent_card_id"] = parent
    path.write_text("---\n" + yaml.safe_dump(metadata, sort_keys=False) + "---\n" + body, encoding="utf-8")
    subprocess.run(["git", "add", "--", card["rel_path"]], cwd=root, check=True, capture_output=True)
    subprocess.run(["git", "-c", "user.name=Conformance", "-c", "user.email=conformance@example.test",
                    "commit", "--no-gpg-sign", "-m", "Seed malformed ancestry fixture"],
                   cwd=root, check=True, capture_output=True)
    transport.call("rebuild_project", request={"project_id": project})

    for card_id in (child, leaf):
        live = transport.call("get_card", project_id=project, card_id=card_id)
        assert live["deleted_at"] is None
        with pytest.raises(OperationError) as error:
            breadcrumbs(transport, project, card_id)
        assert error.value.kind == "HierarchyInvalid"
    with pytest.raises(OperationError) as trashed:
        breadcrumbs(transport, project, parent)
    assert trashed.value.kind == "NotFound"

    transport.call("restore_card", project_id=project, card_id=parent)
    assert breadcrumbs(transport, project, child) == [project, parent, child]
    assert breadcrumbs(transport, project, leaf) == [project, parent, child, leaf]


def test_card_neighbours_follow_sibling_and_edit_order(transport):
    project = transport.create_project("Card neighbours")
    a = create_card(transport, project, "A")
    b = create_card(transport, project, "B")
    c = create_card(transport, project, "C")
    child = create_card(transport, project, "Child", a)

    def around(card_id):
        result = transport.call("get_card_neighbours", project_id=project, card_id=card_id)
        return {key: value and value["card_id"] for key, value in result.items()}

    assert around(b)["previous_sibling"] == a
    assert around(b)["next_sibling"] == c
    assert around(child)["previous_sibling"] is None and around(child)["next_sibling"] is None

    # Edited a second later than the rest, A is the newest card and nothing is newer.
    time.sleep(1.1)
    transport.call("update_card", project_id=project, card_id=a, update={"title": "A, edited", "overwrite": True})
    assert around(a)["newer"] is None
    assert around(a)["older"] in {b, c, child}
    assert all(around(card)["newer"] is not None for card in (b, c, child))

    # Trashed cards are neither neighbours nor found.
    transport.call("trash_card", project_id=project, card_id=c, children="promote")
    assert around(b)["next_sibling"] is None
    with pytest.raises(OperationError) as missing:
        around(c)
    assert missing.value.kind == "NotFound"
