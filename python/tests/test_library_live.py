"""Opt-in integration against an isolated, disposable holderd process.

Set HOLDER_TEST_DAEMON to a built holderd executable. This never uses the user's
normal daemon, database, or projects.
"""

import hashlib
import json
import os
import subprocess
import sys
import tempfile
import time
from datetime import UTC, date, datetime, timedelta, timezone
from importlib import import_module
from importlib.resources import files
from importlib.util import find_spec
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile

import httpx
import pytest

from holder import (
    Holder,
    LinkKindLabels,
    MilestoneDate,
    MilestonePerson,
    Project,
    ProjectRecord,
    iter_card_batches,
    iter_card_records,
    iter_project_records,
    open_session,
    open_workspace,
    to_dataframes,
    to_networkx,
)
from holder.cards import Card, CardListItem, CardMetadata, Link, Milestone, SearchCard
from holder.exceptions import APIError, ClosedError, ConnectionError, NotFoundError

DAEMON = os.environ.get("HOLDER_TEST_DAEMON")


@pytest.fixture
def daemon(tmp_path, monkeypatch):
    if not DAEMON:
        pytest.skip("Set HOLDER_TEST_DAEMON for live integration")
    binary = Path(DAEMON).resolve()
    for variable, directory in (
        ("XDG_DATA_HOME", "data"),
        ("XDG_CONFIG_HOME", "config"),
        ("XDG_CACHE_HOME", "cache"),
        ("HOLDER_PROJECTS_ROOT", "projects"),
        ("HOLDER_TEST_KEYSTORE_DIR", "keystore"),
    ):
        monkeypatch.setenv(variable, str(tmp_path / directory))
    # An explicit cwd supplies schema/catalog resources in source-development builds.
    cwd = os.environ.get("HOLDER_TEST_DAEMON_CWD", str(binary.parent.parent))
    with (tmp_path / "daemon.log").open("w") as log:
        process = subprocess.Popen(
            [str(binary), "--bind", "127.0.0.1", "--port", "0"],
            cwd=cwd,
            stdout=log,
            stderr=log,
        )
        try:
            info_path = tmp_path / "data/holder/server/holder.json"
            deadline = time.monotonic() + 15
            while True:
                if process.poll() is not None:
                    pytest.fail("Disposable daemon exited during startup")
                try:
                    info = json.loads(info_path.read_text())
                    url = f"http://127.0.0.1:{info['port']}"
                    token = info["auth_token"]
                    with httpx.Client(
                        base_url=url,
                        headers={"Authorization": f"Bearer {token}"},
                        timeout=2,
                    ) as probe:
                        if probe.get("/health").status_code == 200:
                            break
                except (OSError, ValueError, KeyError, httpx.TransportError):
                    pass
                if time.monotonic() >= deadline:
                    pytest.fail("Disposable daemon did not become healthy")
                time.sleep(0.05)
            with httpx.Client(
                base_url=url, headers={"Authorization": f"Bearer {token}"}, timeout=10
            ) as raw:
                yield url, token, raw, binary.parent / "holderctl"
        finally:
            if process.poll() is None:
                process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)


def create_project(raw, name):
    response = raw.post("/projects", json={"name": name, "privacy_mode": "plain"})
    assert response.status_code == 201
    return response.json()["data"]["project_id"]


def create_card(raw, project_id, index, parent=None):
    response = raw.post(
        f"/projects/{project_id}/cards",
        json={
            "title": f"Card {index}",
            "content": f"body {index}\n#research",
            "parent_card_id": parent,
        },
    )
    assert response.status_code == 201
    return response.json()["data"]["card_id"]


def test_create_read_edit_workflow_against_daemon(daemon):
    url, token, _, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python workflow", privacy_mode="plain")
        assert project.id
        assert project.root_path
        assert project.created_at > 0
        assert h.projects.get(project.id).name == "Python workflow"
        assert list(project.cards) == []
        card = project.cards.create(title="Research", content="Notes\n#research")
        child = card.children.create(title="Follow-up")
        sibling = project.cards.roots().create(title="Another root")
        assert card.parent_card_id is None
        assert child.parent_card_id == card.id
        assert child.content == ""
        assert sibling.sort_key > card.sort_key
        assert list(project.cards) == []
        assert {c.id for c in project.cards.refresh()} == {
            card.id,
            child.id,
            sibling.id,
        }
        assert {c.id for c in project.cards.roots()} == {card.id, sibling.id}
        assert [c.id for c in card.children] == [child.id]
        assert [c.id for c in project.cards.filter(tag="Research")] == [card.id]
        assert child.update(title="Next step", content="More notes") is child
        assert project.cards.get(child.id).content == "More notes"
        assert child.title == "Next step"
        assert project.update(name="Renamed Python workflow") is project
        assert h.projects.get(project.id).name == "Renamed Python workflow"
        project.refresh()
        assert len(list(project.cards.all())) == 3
        assert len(list(project.cards.roots())) == 2


def test_tag_collections_and_body_mentions_against_daemon(daemon):
    url, token, _, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python tags", privacy_mode="plain")
        other = h.projects.create(name="Other tags", privacy_mode="plain")
        card = project.cards.create(title="Tagged card", content="An inline #body mention.")
        card.tags.add("Draft")
        sibling = project.cards.create(title="Related", content="Related notes")
        foreign = other.cards.create(title="Foreign", content="Foreign notes")
        assert {t.name for t in card.tags} == {"body", "draft"}
        assert {t.name for t in project.tags} == {"body", "draft"}
        cached_project_tags = project.tags
        card.tags.add("Research")
        sibling.tags.add("RESEARCH")
        foreign.tags.add("research")
        assert {t.name for t in card.tags} == {"body", "draft", "research"}
        assert card.content == "An inline #body mention."
        assert {t.name for t in cached_project_tags} == {"body", "draft"}
        tag = project.tags.get("research")
        assert tag.card_count == 2
        assert tag.project_id == project.id
        assert {c.id for c in tag.cards} == {card.id, sibling.id}
        assert project.tags.refresh()[0].name == "research"
        assert {c.id for c in card.tags.get("research").cards} == {card.id, sibling.id}
        before = card.content
        card.tags.add("research")
        assert card.content == before
        card.tags.remove("DRAFT")
        assert {t.name for t in card.tags} == {"body", "research"}
        card.tags.remove("missing")
        before = card.content
        # Prose is never rewritten, so a tag that would stay in it is a conflict.
        with pytest.raises(APIError) as prose:
            card.tags.remove("body")
        assert prose.value.status == 409
        assert card.refresh().content == before
        assert {t.name for t in card.tags} == {"body", "research"}
        card.tags.remove("research")
        assert [t.name for t in card.tags] == ["body"]
        assert tag.refresh().card_count == 1
        assert {c.id for c in tag.cards.refresh()} == {sibling.id}
        card.update(content="The user removed the inline mention.")
        assert list(card.tags) == []


def test_qualified_card_links_and_available_backlinks_against_daemon(daemon):
    url, token, _, _ = daemon
    with Holder(url=url, token=token) as h:
        first = h.projects.create(name="Link source", privacy_mode="plain")
        second = h.projects.create(name="Link peer", privacy_mode="plain")
        source = first.cards.create(title="Source")
        target = first.cards.create(title="Target")
        peer = second.cards.create(title="Peer")

        local = source.links.add(target.id, label="Local")
        same_uuid_other_project = source.links.add(
            target.id, target_project_id=second.id, label="External fork"
        )
        unknown = source.links.add(
            "not-present", target_project_id="unregistered-project", label="Unresolved"
        )
        assert local.target_project_id == first.id
        assert same_uuid_other_project.target_project_id == second.id
        assert unknown.target_project_id == "unregistered-project"
        assert {row.target_project_id for row in source.links} == {
            first.id,
            second.id,
            "unregistered-project",
        }
        with pytest.raises(NotFoundError):
            h.projects.get("unregistered-project")

        peer.links.add(target.id, target_project_id=first.id, label="Backlink")
        assert {row.source_project_id for row in target.backlinks} == {first.id}
        external = target.backlinks.filter(scope="external")
        assert {row.source_project_id for row in external} == {second.id}
        assert all(row.source_type == "card" for row in external)
        both = target.backlinks.filter(scope="all_available")
        assert {row.source_project_id for row in both} == {first.id, second.id}

        # The same UUID in two qualified target identities must delete separately.
        source.links.remove(target.id, target_project_id=second.id)
        assert any(row.target_project_id == first.id for row in source.links)
        assert not any(row.target_project_id == second.id for row in source.links)
        assert len(list(target.backlinks)) == 1  # Cached until explicit refresh.

        source.links.add(target.id, target_project_id=second.id)

        root = Path(second.root_path)
        unavailable_root = root.with_name(root.name + "-unavailable")
        root.rename(unavailable_root)
        try:
            assert list(external.refresh()) == []
            assert any(
                row.target_project_id == "unregistered-project"
                for row in source.links.refresh()
            )
            assert any(row.target_project_id == second.id for row in source.links)
        finally:
            unavailable_root.rename(root)


def test_full_card_milestones_against_daemon(daemon):
    url, token, raw, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python milestones", privacy_mode="plain")
        card = project.cards.create(title="Dates")
        milestones = card.milestones
        assert list(milestones) == []
        undated = milestones.create(kind="task", description="Track this")
        assert undated.dates == ()
        assert {item.id for item in milestones} == {undated.id}

        occurred = datetime(
            2026, 6, 2, 0, 30, tzinfo=timezone(timedelta(hours=2, minutes=30))
        )
        dated = milestones.create(
            dates=[
                MilestoneDate("deadline", date(2026, 6, 2)),
                MilestoneDate("deadline", date(2026, 6, 3)),
                MilestoneDate("occurred", occurred),
            ],
            description="A dated event",
        )
        assert dated.dates[0].value == date(2026, 6, 2)
        assert dated.dates[1].value == date(2026, 6, 3)
        assert dated.dates[2].value == occurred
        assert {item.id for item in milestones} == {undated.id, dated.id}

        # The calendar day stays June 2; the offset instant is June 1 in UTC.
        days = project.milestones.between(
            date(2026, 6, 2), date(2026, 6, 2), role="deadline"
        )
        assert [item.id for item in days] == [dated.id]
        utc = datetime(2026, 6, 1, 22, 0, tzinfo=UTC)
        instants = project.milestones.between(utc, utc)
        assert [item.id for item in instants] == [dated.id]
        def on_calendar(day: str, zone: str) -> list[str]:
            calendar = raw.get(
                f"/projects/{project.id}/calendar",
                params={"first_day": day, "last_day": day, "time_zone": zone},
            )
            assert calendar.status_code == 200
            return [
                item["milestone_id"] for item in calendar.json()["data"]["milestones"]
            ]

        # A day is the same wherever the caller is.
        assert on_calendar("2026-06-03", "Asia/Tokyo") == [dated.id]
        # The instant, 22:00 UTC on June 1, is June 1 in UTC but already June 2 in Tokyo.
        assert on_calendar("2026-06-01", "UTC") == [dated.id]
        assert on_calendar("2026-06-01", "Asia/Tokyo") == []

        assert dated.update(description=None) is dated
        assert dated.description is None
        assert dated.dates[2].value == occurred
        assert dated.update(dates=[]) is dated
        assert dated.dates == ()
        assert milestones.get(dated.id).dates == ()
        assert undated.remove() is None
        assert {item.id for item in milestones} == {dated.id}


def test_card_moves_against_daemon(daemon):
    url, token, raw, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python moves", privacy_mode="plain")
        other = h.projects.create(name="Other moves", privacy_mode="plain")
        parent = project.cards.create(title="Parent")
        target = parent.children.create(title="Target")
        root = project.cards.create(title="Root")
        card = project.cards.create(title="Moving", content="Keep this body\n#research")
        child = card.children.create(title="Child")
        foreign = other.cards.create(title="Foreign")
        assert [c.id for c in parent.children] == [target.id]
        assert card.move(parent=parent) is card
        assert card.parent_card_id == parent.id
        assert card.sort_key > target.sort_key
        assert card.content == "Keep this body\n#research"
        assert child.refresh().parent_card_id == card.id
        # Evaluated listings retain their cache until explicitly refreshed.
        assert [c.id for c in parent.children] == [target.id]
        assert {c.id for c in parent.children.refresh()} == {target.id, card.id}
        card.move(before=target)
        assert card.parent_card_id == parent.id
        assert card.sort_key < target.sort_key
        card.move(after=target)
        assert card.sort_key > target.sort_key
        # Relative moves can change hierarchy, including to an existing root's level.
        card.move(before=root)
        assert card.parent_card_id is None
        assert card.sort_key < root.sort_key
        assert child.refresh().parent_card_id == card.id
        assert [c.id for c in parent.children.refresh()] == [target.id]
        # parent=None detaches a nested card, with its subtree, to the end of the top level.
        nested = target.children.create(title="Nested", content="Nested body\n#keep")
        grandchild = nested.children.create(title="Grandchild")
        assert nested.move(parent=None) is nested
        assert nested.parent_card_id is None
        assert nested.sort_key > root.sort_key
        assert nested.content == "Nested body\n#keep"
        assert [t.name for t in nested.tags] == ["keep"]
        assert grandchild.refresh().parent_card_id == nested.id
        assert list(target.children.refresh()) == []
        # An existing root moves to the end of the top level.
        root.move(parent=None)
        assert root.parent_card_id is None
        assert root.sort_key > nested.sort_key
        with pytest.raises(APIError) as cycle:
            card.move(parent=child)
        assert cycle.value.status == 422
        for kwargs in ({"parent": foreign}, {"before": foreign}, {"after": foreign}):
            with pytest.raises(NotFoundError):
                card.move(**kwargs)
        assert card.refresh().parent_card_id is None
        assert (
            raw.delete(f"/projects/{target.project_id}/cards/{target.id}").status_code
            == 200
        )
        with pytest.raises(NotFoundError):
            card.move(after=target)
        assert (
            raw.delete(f"/projects/{card.project_id}/cards/{card.id}").status_code
            == 200
        )
        with pytest.raises(NotFoundError):
            card.move(parent=parent)


def test_card_lifecycle_against_daemon(daemon):
    url, token, _, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python lifecycle", privacy_mode="plain")
        parent = project.cards.create(title="Parent")
        child = parent.children.create(title="Child", content="Child body\n#keep")
        # Promotion: the child takes its trashed parent's place.
        assert parent.trash() is None
        assert child.refresh().parent_card_id is None
        assert child.content == "Child body\n#keep"
        with pytest.raises(NotFoundError):
            parent.refresh()
        # Restore is single-card: the promoted child stays where it is.
        assert parent.restore() is parent
        assert parent.parent_card_id is None
        assert child.refresh().parent_card_id is None

        top = project.cards.create(title="Top")
        middle = top.children.create(title="Middle")
        bottom = middle.children.create(title="Bottom")
        top.trash(children="trash_subtree")
        for card in (top, middle, bottom):
            with pytest.raises(NotFoundError):
                card.refresh()
        middle.restore()
        assert middle.parent_card_id is None
        with pytest.raises(NotFoundError):
            bottom.refresh()

        with pytest.raises(ValueError):
            child.trash(children="everything")
        # A healthy project has nothing to repair.
        repair = project.repair_hierarchy(apply=True)
        assert repair.applied is False
        assert repair.moved == []
        assert repair.cycle_card_ids == []


def test_card_search_against_daemon(daemon):
    url, token, raw, _ = daemon
    with Holder(url=url, token=token) as h:
        project = h.projects.create(name="Python search", privacy_mode="plain")
        other = h.projects.create(name="Other search", privacy_mode="plain")
        cards = [
            project.cards.create(
                title=f"Search card {i}",
                content=f"research notes number {i}" + (" café" if i == 0 else ""),
            )
            for i in range(101)
        ]
        child = cards[0].children.create(
            title="Child", content="research notes for a child"
        )
        other.cards.create(
            title="Foreign", content="research notes from another project"
        )
        project.cards.create(title="Unrelated", content="Nothing matching here")
        assert (
            raw.delete(f"/projects/{project.id}/cards/{cards[1].id}").status_code == 200
        )
        results = project.cards.search('"research notes"')
        rows = list(results)
        expected = {c.id for c in cards} - {cards[1].id}
        expected.add(child.id)
        assert len(rows) == 101
        assert {r.card_id for r in rows} == expected
        assert project.cards.search("café")[0].card_id == cards[0].id
        assert [r.rank for r in rows] == sorted(r.rank for r in rows)
        assert all("research" in r.snippet for r in rows)
        first = rows[0]
        assert first.card.project_id == project.id
        assert "research notes" in first.card.content
        assert list(project.cards.search("quartzunfindable")) == []
        with pytest.raises(APIError) as malformed:
            list(project.cards.search('"'))
        assert malformed.value.status == 400
        first.card.update(content="Changed to unrelated content")
        assert (
            raw.delete(f"/projects/{project.id}/cards/{rows[1].card_id}").status_code
            == 200
        )
        with pytest.raises(NotFoundError):
            _ = rows[1].card
        assert len(list(results)) == 101  # Already evaluated search stays cached.
        assert {r.card_id for r in results.refresh()} == expected - {
            first.card_id,
            rows[1].card_id,
        }


def test_daemon_card_pages(daemon):
    _, _, raw, _ = daemon
    project = create_project(raw, "Pages")
    ids = sorted(create_card(raw, project, i) for i in range(3))
    response = raw.get(f"/projects/{project}/cards", params={"limit": 2})
    assert response.status_code == 200
    page = response.json()["data"]
    assert [card["card_id"] for card in page["items"]] == ids[:2]
    response = raw.get(
        f"/projects/{project}/cards", params={"limit": 2, "cursor": page["next_cursor"]}
    )
    assert [card["card_id"] for card in response.json()["data"]["items"]] == ids[2:]
    assert response.json()["data"]["next_cursor"] is None


def test_project_scoped_collections_against_daemon(daemon):
    url, token, raw, cli = daemon
    project_id = create_project(raw, "Collection integration")
    other_project = create_project(raw, "Other")
    ids = [create_card(raw, project_id, i) for i in range(205)]
    child = create_card(raw, project_id, 205, ids[0])
    foreign = create_card(raw, other_project, 1)
    assert raw.delete(f"/projects/{project_id}/cards/{ids[1]}").status_code == 200
    with Holder(url=url, token=token) as h:
        project = h.projects.filter(name="Collection integration")[0]
        assert project.id == project_id
        cards = list(project.cards)
        assert len(cards) == 205
        assert {card.id for card in cards} == (set(ids) - {ids[1]}) | {child}
        assert len(list(project.cards.roots())) == 204
        assert project.cards.get(ids[0]).children[0].id == child
        assert len(list(project.cards.filter(tag="Research"))) == 205
        assert len(list(project.cards.roots().filter(tag="RESEARCH"))) == 204
        assert project.cards.get(ids[0]).children.filter(tag="ReSeArCh")[0].id == child
        with pytest.raises(NotFoundError):
            project.cards.get(foreign)
        card = project.cards.get(ids[0])
        assert card.content == "body 0\n#research"
        card.update(title="Updated through Python")
        assert card.title == "Updated through Python"
        assert card.content == "body 0\n#research"
    # Exercise the zero-argument discovery path against the same isolated env.
    with Holder(holderctl=str(cli)) as h:
        assert h.projects.get(project_id).name == "Collection integration"


def test_embedded_profile_ownership(daemon, tmp_path):
    package = "holder._embedded"
    if not find_spec(f"{package}._native"):
        pytest.skip("Requires a native Holder wheel")

    profile = tmp_path / "data" / "holder"
    with pytest.raises(ValueError, match="desktop Holder profile"), open_workspace(profile):
        pass

    # Bypass the Python policy so this also verifies daemon/native lock compatibility.
    native = import_module(f"{package}._native")
    schema = files(package).joinpath("_schema.sql").read_text(encoding="utf-8")
    with pytest.raises(native.HolderError, match="workspace is in use") as busy:
        native.Context(str(profile), schema)
    assert busy.value.native_status == 4090

    private = tmp_path / "private"
    probe = """
from importlib import import_module
from importlib.resources import files
import sys
import tempfile

package, workspace = sys.argv[1:]
native = import_module(f"{package}._native")
schema = files(package).joinpath("_schema.sql").read_text(encoding="utf-8")
try:
    with native.Context(workspace, schema):
        pass
except native.HolderError as error:
    if error.native_status != 4090:
        raise
    sys.exit(42)
"""

    def other_process_status():
        result = subprocess.run(
            [sys.executable, "-c", probe, package, str(private)],
            capture_output=True,
            text=True,
            timeout=15,
            check=False,
        )
        assert result.returncode in (0, 42), result.stderr
        return result.returncode

    with native.Context(str(private), schema):
        with open_workspace(private) as workspace:
            project = workspace.create_plain_project(name="Private project")
            with pytest.raises(APIError, match="workspace is in use"), open_workspace(private):
                pass
            assert workspace.get_project(project["project_id"]) == project
            assert other_process_status() == 42
        assert other_process_status() == 42

    assert other_process_status() == 0
    with open_workspace(private) as workspace:
        assert workspace.get_project(project["project_id"]) == project


def test_daemon_recovery_snapshot_download(daemon):
    url, token, raw, _ = daemon
    project_id = create_project(raw, "Snapshot download")
    route = f"/projects/{project_id}/recovery-snapshot"
    assert raw.get(route, headers={"Authorization": ""}).status_code == 401
    assert raw.get(route).headers["cache-control"] == "no-store"

    with Holder(url=url, token=token) as session:
        assert session.download_recovery_snapshot(project_id) == ""
        with pytest.raises(NotFoundError):
            session.download_recovery_snapshot("missing")
        original = session.card_operations.create_card(
            project_id, {"title": "Original", "content": "Research notes ☃"}
        )
        lines = session.download_recovery_snapshot(project_id).splitlines()
        for index in range(3):
            session.card_operations.create_card(
                project_id, {"title": f"Large card {index}", "content": "x" * (720 * 1024)}
            )
        with pytest.raises(APIError) as too_large:
            session.download_recovery_snapshot(project_id)

    assert len(lines) == 1
    row = json.loads(lines[0])
    assert row["format"] == "holder-recovery-snapshot"
    assert row["card"]["card_id"] == original["card_id"]
    assert row["card"]["content"] == original["content"]
    assert too_large.value.status == 413
    assert too_large.value.code == "snapshot_too_large"


@pytest.mark.parametrize("trashed_source", [False, True], ids=["live", "trashed"])
def test_recovery_copies_people_and_evidence_to_the_private_project(
    daemon, tmp_path, trashed_source
):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    source = create_project(raw, "Correspondence")
    card = create_card(raw, source, 1)
    evidence = create_card(raw, source, 2) if trashed_source else card

    def post(path, data=None):
        result = raw.post(f"/projects/{source}/{path}", json=data)
        result.raise_for_status()
        return result.json()["data"]

    author = post("identities")["identity_id"]
    unlinked = post("identities")["identity_id"]
    post(
        f"cards/{card}/links",
        {
            "target_type": "identity",
            "target_id": author,
            "kind": "authored_by",
        },
    )
    citation = post(
        "claims",
        {
            "subject": {"object_type": "identity", "object_id": author},
            "property": "known_as",
            "value": {"kind": "text", "text": "Alice"},
            "source": {"object_type": "card", "object_id": evidence},
        },
    )
    archive = tmp_path / "correspondence.zip"
    with (
        Holder(url=url, token=token) as session,
        open_workspace(tmp_path / "private") as workspace,
    ):
        if trashed_source:
            session.card_operations.trash_card(source, evidence)
        snapshot = session.download_recovery_snapshot(source)
        rows = [json.loads(line) for line in snapshot.splitlines()]
        assert len(rows) == 4 and all(row["version"] == 2 for row in rows)
        session.download_recovery_bundle(source, archive)
        with ZipFile(archive) as bundle:
            assert bundle.read("snapshot.jsonl").decode() == snapshot
        copies = (
            workspace.restore_recovery_snapshot(snapshot, name="Memory"),
            session.copy_project_to(source, workspace, name="Stream"),
            workspace.restore_recovery_bundle(archive, name="Bundle"),
        )
        for copy in copies:
            assert copy.id != source
            root = Path(copy.root_path)
            people = [
                json.loads(p.read_text()) for p in (root / "identities").rglob("*.json")
            ]
            assert len(people) == 2
            ids = {p["identity_id"] for p in people}
            assert ids.isdisjoint({author, unlinked})
            assert {p["project_id"] for p in people} == {copy.id}
            (claim_file,) = (root / "claims").rglob("*.json")
            claim = json.loads(claim_file.read_text())
            assert claim["claim_id"] != citation["claim_id"]
            assert claim["project_id"] == copy.id
            (letter,) = workspace.card_operations.list_cards(copy.id)["items"]
            new_card = letter["card_id"]
            assert new_card != card
            if trashed_source:
                assert claim["source"]["object_id"] not in {evidence, card, new_card}
            else:
                assert claim["source"]["object_id"] == new_card
            (link,) = workspace.card_operations.list_card_links(copy.id, new_card)
            assert link["target_type"] == "identity" and link["kind"] == "authored_by"
            assert link["target_id"] == claim["subject"]["object_id"] in ids
            assert link["target_project_id"] == copy.id
            workspace.card_operations.remove_card_link(
                copy.id, new_card, "identity", link["target_id"], kind="authored_by"
            )
            assert not workspace.card_operations.list_card_links(copy.id, new_card)
            workspace.card_operations.add_card_link(
                copy.id,
                new_card,
                {
                    "target_type": "identity",
                    "target_id": link["target_id"],
                    "kind": "about",
                },
            )


def test_person_briefing_in_a_private_copy(daemon, tmp_path):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    project_id = create_project(raw, "Before the meeting")
    card = create_card(raw, project_id, 1)

    def post(path, data=None):
        response = raw.post(f"/projects/{project_id}/{path}", json=data)
        response.raise_for_status()
        return response.json()["data"]

    alice = post("identities")["identity_id"]
    bob = post("identities")["identity_id"]
    post(
        f"cards/{card}/links",
        {"target_type": "identity", "target_id": alice, "kind": "mentions"},
    )
    post(
        f"cards/{card}/links",
        {"target_type": "identity", "target_id": alice, "kind": "about"},
    )
    bounds = {
        "since": datetime(2000, 1, 1, tzinfo=UTC),
        "as_of": datetime(2099, 1, 1, tzinfo=UTC),
        "until": datetime(2099, 2, 1, tzinfo=UTC),
    }
    with (
        Holder(url=url, token=token) as session,
        open_workspace(tmp_path / "private") as workspace,
    ):
        project = session.projects.get(project_id)
        paper = session.create_resource(
            project_id, {"type": "paper", "label": "Catalogue", "metadata": {}}
        )
        post(
            "claims",
            {
                "subject": {
                    "object_type": "resource",
                    "object_id": paper["resource_id"],
                },
                "property": "sender",
                "value": {
                    "kind": "reference",
                    "target": {"object_type": "identity", "object_id": alice},
                },
            },
        )
        milestones = project.cards.get(card).milestones
        milestones.create(
            description="Send the draft",
            people=[
                MilestonePerson(bob, "responsible"),
                MilestonePerson(alice, "promised_to"),
            ],
        )
        participants = [MilestonePerson(who, "participant") for who in (alice, bob)]
        milestones.create(
            kind="meeting",
            description="Conference",
            dates=[MilestoneDate("start", date(2026, 5, 30))],
            people=participants,
        )
        milestones.create(
            kind="meeting",
            description="Lunch",
            dates=[MilestoneDate("start", datetime(2026, 5, 31, 13, tzinfo=UTC))],
            people=participants,
        )
        online = project.briefing(alice, viewer_id=bob, limit=1, **bounds)
        assert online.unconfirmed_days[0].description == "Conference"
        assert online.unconfirmed_instants[0].description == "Lunch"
        assert online.more == ["recent_cards"]
        assert online.recent_cards[0].role == "about"
        assert online.promised_to[0].description == "Send the draft"
        assert online.recent_resources[0].resource_id == paper["resource_id"]
        assert project.briefing(alice, **bounds).viewer_id is None

        copy = session.copy_project_to(project_id, workspace, name="Offline")
        (local_card,) = workspace.card_operations.list_cards(copy.id)["items"]
        local_id = local_card["card_id"]
        local = workspace.card_operations.list_card_milestones(copy.id, local_id)
        (promise,) = [m for m in local if m["description"] == "Send the draft"]
        local_bob, local_alice = (p["identity_id"] for p in promise["people"])
        offline = workspace.projects.get(copy.id).briefing(
            local_alice, viewer_id=local_bob, limit=1, **bounds
        )
        assert offline.project_id == copy.id and offline.identity_id == local_alice
        assert offline.viewer_id == local_bob
        assert (
            offline.recent_cards[0].card_id
            == offline.promised_to[0].card_id
            == local_id
        )
        assert offline.promised_to[0].milestone_id == promise["milestone_id"]
        resource = offline.recent_resources[0]
        assert (
            workspace.get_resource(copy.id, resource.resource_id)["label"]
            == "Catalogue"
        )
        assert resource.claim_id != online.recent_resources[0].claim_id

        def meetings(items):
            return [(m.description, m.dates, [p.role for p in m.people]) for m in items]

        def evidence(report):
            # Recovery allocates fresh IDs for each project and its sources.
            return (
                [(c.title, c.role) for c in report.recent_cards],
                [(r.label, r.role) for r in report.recent_resources],
                [
                    (m.description, m.dates, m.resolution, [p.role for p in m.people])
                    for m in report.promised_to
                ],
                report.responsible,
                report.upcoming_days,
                report.upcoming_instants,
                report.recorded_days,
                report.recorded_instants,
                meetings(report.unconfirmed_days),
                meetings(report.unconfirmed_instants),
                report.more,
            )

        assert evidence(offline) == evidence(online)


def test_milestone_people_in_a_private_copy(daemon, tmp_path):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    project_id = create_project(raw, "Promises")
    card_id = create_card(raw, project_id, 1)
    alice = raw.post(f"/projects/{project_id}/identities").json()["data"]["identity_id"]
    archive = tmp_path / "promises.zip"
    with (
        Holder(url=url, token=token) as session,
        open_workspace(tmp_path / "private") as workspace,
    ):
        milestones = session.projects.get(project_id).cards.get(card_id).milestones
        recipient = MilestonePerson(alice, "promised_to")
        shared = milestones.create(people=[recipient], outcome="skipped")
        assert shared.people == (recipient,) and shared.outcome == "skipped"
        assert shared.update(outcome="completed").outcome == "completed"
        search = session.projects.get(project_id).milestones
        (found,) = search.for_person(alice, role="promised_to", outcome="completed")
        assert (found.id, found.card_id, found.dates) == (shared.id, card_id, ())
        session.download_recovery_bundle(project_id, archive)
        copy = workspace.restore_recovery_bundle(archive, name="Offline")
        cards = workspace.card_operations
        (card,) = cards.list_cards(copy.id)["items"]
        local = card["card_id"]
        (promise,) = cards.list_card_milestones(copy.id, local)
        assert promise["resolution"] == {"outcome": "completed"}
        (person,) = promise["people"]
        assert person["identity_id"] != alice and person["role"] == "promised_to"
        search = workspace.projects.get(copy.id).milestones
        (found,) = search.for_person(
            person["identity_id"], role="promised_to", outcome="completed"
        )
        assert (found.id, found.card_id) == (promise["milestone_id"], local)
        revised = {**person, "role": "responsible"}
        updated = cards.update_card_milestone(
            copy.id, local, promise["milestone_id"], {"people": [revised]}
        )
        assert updated["people"] == [revised] and updated["dates"] == []
        assert updated["resolution"] == promise["resolution"]
        reopened = cards.update_card_milestone(
            copy.id,
            local,
            promise["milestone_id"],
            {"resolution": {"outcome": "outstanding"}},
        )
        assert reopened["resolution"]["outcome"] == "outstanding"
        assert reopened["people"] == [revised]
        (found,) = search.for_person(
            person["identity_id"], role="responsible", outcome="outstanding"
        )
        assert found.id == promise["milestone_id"]
        assert not list(search.for_person(person["identity_id"], role="promised_to"))
        meeting = cards.add_card_milestone(
            copy.id,
            local,
            {
                "kind": "meeting",
                "dates": [{"role": "start", "datetime": "1970-01-01T01:00:00+01:00"}],
                "people": [{**person, "role": "participant"}],
                "resolution": {"outcome": "cancelled"},
            },
        )
        assert meeting["people"] == [{**person, "role": "participant"}]
        assert meeting["resolution"] == {"outcome": "cancelled"}
        epoch = datetime(1970, 1, 1, tzinfo=UTC)
        (scheduled,) = search.for_person(
            person["identity_id"], role="participant", outcome="cancelled",
            kind="meeting", date_role="start", start=epoch, end=epoch,
        )
        assert scheduled.id == meeting["milestone_id"]
        assert not list(search.for_person(person["identity_id"], date_role="occurred", end=epoch))
        cleared = cards.update_card_milestone(
            copy.id, local, meeting["milestone_id"], {"people": []}
        )
        assert cleared["people"] == []


def test_recovery_snapshot_round_trip(daemon, tmp_path):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, _, _ = daemon
    with Holder(url=url, token=token) as session:
        source_id = session.create_plain_project(name="Snapshot source")["project_id"]
        source = session.card_operations.create_card(
            source_id, {"title": "Original", "content": "Live body"}
        )
        snapshot = session.download_recovery_snapshot(source_id)
        with open_workspace(tmp_path / "private-copy") as workspace:
            copy_id = workspace.restore_recovery_snapshot(snapshot, name="Offline copy").id
            (copied,) = workspace.card_operations.list_cards(copy_id)["items"]
            assert copied["card_id"] != source["card_id"]
            changed = workspace.card_operations.update_card(
                copy_id, copied["card_id"], {"content": "Edited offline", "overwrite": True}
            )
            assert changed["content"] == "Edited offline"
        assert session.card_operations.get_card(source_id, source["card_id"])["content"] == "Live body"


@pytest.mark.parametrize("use_project_object", [True, False], ids=["object", "id"])
def test_copy_large_live_project_uses_captured_snapshot(
    daemon, tmp_path, monkeypatch, use_project_object
):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    source_id = create_project(raw, "Large snapshot")
    body = "x" * (750 * 1024)
    with (
        Holder(url=url, token=token) as session,
        open_workspace(tmp_path / "private-copy") as workspace,
    ):
        cards = session.card_operations
        root = cards.create_card(source_id, {"title": "Root", "content": body})
        for index in range(2):
            cards.create_card(
                source_id,
                {
                    "title": f"Child {index}",
                    "content": body,
                    "parent_card_id": root["card_id"],
                },
            )

        def edit_after_capture(response):
            if response.request.url.path.endswith("/recovery-snapshot"):
                assert response.request.url.params["stream"] == "true"
                assert int(response.headers["content-length"]) > 2 * 1024 * 1024
                assert response.headers["cache-control"] == "no-store"
                changed = raw.patch(
                    f"/projects/{source_id}/cards/{root['card_id']}",
                    json={"content": "New live body", "overwrite": True},
                )
                assert changed.status_code == 200
                create_card(raw, source_id, "added after capture")

        session._active().get_httpx_client().event_hooks["response"].append(
            edit_after_capture
        )
        monkeypatch.setattr(
            workspace, "get_project", lambda _: pytest.fail("Copy looked up the restored project")
        )
        source = session.projects.get(source_id) if use_project_object else source_id
        project = session.copy_project_to(source, workspace, name="Offline copy")
        assert isinstance(project, Project)
        assert project.id != source_id
        assert project.name == "Offline copy"
        copied = {card.title: card for card in project.cards}
        assert set(copied) == {"Root", "Child 0", "Child 1"}
        assert all(card.content == body for card in copied.values())
        assert copied["Root"].id != root["card_id"]
        assert copied["Child 0"].parent_card_id == copied["Root"].id
        assert cards.get_card(source_id, root["card_id"])["content"] == "New live body"


@pytest.mark.parametrize("interrupted", [True, False])
def test_project_copy_cleans_up_failed_transfer_or_restore(
    tmp_path, monkeypatch, interrupted
):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    class BadSnapshot(httpx.SyncByteStream):
        def __iter__(self):
            yield b"x" * (64 * 1024)
            if interrupted:
                raise httpx.ReadError("connection closed")

    def respond(request):
        assert request.url.params["stream"] == "true"
        return httpx.Response(
            200,
            headers={"content-type": "application/octet-stream"},
            stream=BadSnapshot(),
        )

    temporary = tmp_path / "spools"
    temporary.mkdir()
    monkeypatch.setattr(tempfile, "tempdir", str(temporary))
    with (
        Holder(
            url="http://test.invalid",
            token="test",
            transport=httpx.MockTransport(respond),
        ) as session,
        open_workspace(tmp_path / "private-copy") as workspace,
    ):
        with pytest.raises(ConnectionError if interrupted else APIError):
            session.copy_project_to("original", workspace, name="Failed copy")
        assert workspace.list_projects() == []
        assert list(temporary.iterdir()) == []


def assert_card_attachment_changes(session, project_id, card_id, resource):
    resource_id = resource["resource_id"]
    assert session.list_card_resources(project_id, card_id) == []
    with pytest.raises(NotFoundError):
        session.attach_card_resource(project_id, card_id, "missing-resource")
    assert session.attach_card_resource(project_id, card_id, resource_id) == [resource]
    assert session.attach_card_resource(project_id, card_id, resource_id) == [resource]
    assert session.list_card_resources(project_id, card_id) == [resource]
    assert session.detach_card_resource(project_id, card_id, resource_id) == []
    assert session.detach_card_resource(project_id, card_id, resource_id) == []
    assert session.list_card_resources(project_id, card_id) == []
    assert session.get_resource(project_id, resource_id) == resource


def local_asset_location(raw, project_id, tmp_path):
    location = raw.post(
        "/locations",
        json={
            "project_id": project_id,
            "name": "Test assets",
            "provider": "local_directory",
            "configuration": {},
        },
    )
    assert location.status_code == 201, location.text
    location_id = location.json()["data"]["location_id"]
    bound = raw.put(
        f"/locations/{location_id}/binding",
        json={
            "values": {"root_path": str(tmp_path / "source-assets")},
            "preview": str(tmp_path / "source-assets"),
        },
    )
    assert bound.status_code == 200, bound.text
    return location_id


def test_recovery_bundle_includes_evidence_without_an_attachment(daemon, tmp_path):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    project_id = create_project(raw, "Evidence")
    card_id = create_card(raw, project_id, 1)
    location = local_asset_location(raw, project_id, tmp_path)
    source = tmp_path / "register.txt"
    payload = b"Register of births"
    source.write_bytes(payload)
    archive = tmp_path / "evidence.zip"
    with Holder(url=url, token=token) as session:
        imported = session.import_asset_file(project_id, card_id, source, location_id=location)
        resource_id = imported["resource_id"]
        assert session.detach_card_resource(project_id, card_id, resource_id) == []
        for spelling in ("Ann", "Anne"):
            response = raw.post(
                f"/projects/{project_id}/claims",
                json={
                    "subject": {"object_type": "card", "object_id": card_id},
                    "property": "transcription",
                    "value": {"kind": "text", "text": spelling},
                    "source": {"object_type": "resource", "object_id": resource_id},
                },
            )
            response.raise_for_status()
        session.download_recovery_bundle(project_id, archive)
    with ZipFile(archive) as bundle:
        assert [p for p in bundle.namelist() if p.startswith("assets/")] == [
            f"assets/{hashlib.sha256(payload).hexdigest()}"
        ]
    with open_workspace(tmp_path / "private") as workspace:
        copy = workspace.restore_recovery_bundle(archive, name="Sources")
        (evidence,) = workspace.list_resources(copy.id)
        assert evidence["resource_id"] != resource_id
        claims = (Path(copy.root_path) / "claims").rglob("*.json")
        sources = [json.loads(p.read_text())["source"]["object_id"] for p in claims]
        assert sources == [evidence["resource_id"]] * 2
        (asset,) = evidence["assets"]
        output = BytesIO()
        workspace.download_asset(evidence["resource_id"], asset["asset_id"], output)
        assert output.getvalue() == payload


def test_large_recovery_bundle_keeps_verified_attachments(daemon, tmp_path):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    url, token, raw, _ = daemon
    project_id = create_project(raw, "Large project with attachments")
    payload = b"Notebook attachment\n" * 4096
    digest = hashlib.sha256(payload).hexdigest()
    source = tmp_path / "attachment.txt"
    source.write_bytes(payload)
    location_id = local_asset_location(raw, project_id, tmp_path)
    archive_path = tmp_path / "project.zip"
    body = "x" * (750 * 1024)
    with Holder(url=url, token=token) as session:
        cards = session.card_operations
        card_ids = [
            cards.create_card(
                project_id, {"title": f"Notes {index}", "content": body}
            )["card_id"]
            for index in range(3)
        ]
        imported = session.import_asset_file(
            project_id, card_ids[-1], source, location_id=location_id
        )
        assert imported["link_created"]
        assert not imported["duplicate_reused"]
        repeated = session.import_asset_file(
            project_id, card_ids[-1], source, location_id=location_id
        )
        assert repeated == {**imported, "link_created": False, "duplicate_reused": True}
        metadata = {"author": ["Ada", "Grace"], "subject": ["Notebook"]}
        updated = session.update_resource(
            project_id, imported["resource_id"], {"metadata": metadata}
        )
        resource = session.get_resource(project_id, imported["resource_id"])
        assert resource == updated
        assert resource["metadata"] == metadata
        assert session.list_resources(project_id) == [resource]
        assert session.list_card_resources(project_id, card_ids[-1]) == [resource]
        assert_card_attachment_changes(session, project_id, card_ids[0], resource)
        output = BytesIO()
        assert session.download_asset(
            resource["resource_id"], imported["asset_id"], output
        ) == len(payload)
        assert output.getvalue() == payload
        session.download_recovery_bundle(project_id, archive_path)

    with ZipFile(archive_path) as archive:
        assert archive.getinfo("snapshot.jsonl").file_size > 2 * 1024 * 1024
        assert archive.read(f"assets/{digest}") == payload

    private = tmp_path / "private-bundle"
    with open_workspace(private) as workspace:
        copied = workspace.restore_recovery_bundle(
            archive_path, name="Offline attachments"
        )
        assert isinstance(copied, Project)
        assert copied.name == "Offline attachments"
        copy_id = copied.id
        assert copy_id != project_id
        records = workspace.export_project_records(
            copy_id, include_content=True, include_resources=True
        )
        assert len(records["cards"]) == 3
        assert all(item["content"] == body for item in records["cards"])
        (link,) = records["links"]
        assert link["target_type"] == "resource"
        assert link["target_id"] != imported["resource_id"]
        offline_resource = workspace.get_resource(copy_id, link["target_id"])
        assert records["resources"] == [offline_resource]
        assert workspace.list_resources(copy_id) == [offline_resource]
        assert workspace.list_card_resources(copy_id, link["source_id"]) == [
            offline_resource
        ]
        unattached = next(
            item for item in records["cards"] if item["card_id"] != link["source_id"]
        )
        assert_card_attachment_changes(
            workspace, copy_id, unattached["card_id"], offline_resource
        )
        assert offline_resource["label"] == resource["label"]
        assert offline_resource["type"] == resource["type"]
        assert offline_resource["metadata"] == metadata
        (asset,) = offline_resource["assets"]
        assert asset["original_filename"] == source.name
        assert asset["byte_size"] == len(payload)
        assert asset["plaintext_sha256"] == digest
        (placement,) = asset["placements"]
        assert placement["encoding"] == "plain"
        assert placement["stored_byte_size"] == len(payload)
        with pytest.raises(NotFoundError):
            workspace.get_resource(copy_id, imported["resource_id"])

        for placement_id in (None, placement["placement_id"]):
            output = BytesIO()
            assert workspace.download_asset(
                link["target_id"], asset["asset_id"], output, placement_id=placement_id
            ) == len(payload)
            assert output.getvalue() == payload

        output = BytesIO(b"keep this")
        with pytest.raises(NotFoundError):
            workspace.download_asset(
                link["target_id"], asset["asset_id"], output, placement_id="missing"
            )
        assert output.getvalue() == b"keep this"

        stored_asset = private / "resource-store" / copy_id / digest
        assert stored_asset.read_bytes() == payload
        stored_asset.write_bytes(b"x" * len(payload))
        with pytest.raises(APIError) as error:
            workspace.download_asset(link["target_id"], asset["asset_id"], output)
        assert error.value.code == "data_corrupted"
        assert output.getvalue() == b"keep this"
        export = tmp_path / "offline-export"
        export.mkdir()
        destination = export / "attachment.txt"
        destination.write_bytes(b"keep this")
        with pytest.raises(APIError) as error:
            workspace.download_asset_to(link["target_id"], asset["asset_id"], destination)
        assert error.value.code == "data_corrupted"
        assert destination.read_bytes() == b"keep this"
        assert list(export.iterdir()) == [destination]
        stored_asset.write_bytes(payload)

        corrupt = tmp_path / "corrupt.zip"
        with ZipFile(archive_path) as original, ZipFile(corrupt, "w") as damaged:
            for entry in ("manifest.json", "snapshot.jsonl"):
                damaged.writestr(entry, original.read(entry))
            damaged.writestr(f"assets/{digest}", b"x" * len(payload))
        with pytest.raises(APIError) as error:
            workspace.restore_recovery_bundle(corrupt, name="Corrupt attachment")
        assert error.value.code == "data_corrupted"
        assert [project["project_id"] for project in workspace.list_projects()] == [
            copy_id
        ]
        assert list((private / "resource-store").iterdir()) == [
            private / "resource-store" / copy_id
        ]
        assert workspace.delete_resource(copy_id, link["target_id"]) == offline_resource
        assert workspace.list_card_resources(copy_id, link["source_id"]) == []
        assert stored_asset.read_bytes() == payload

        new_source = tmp_path / "more-notes.txt"
        new_source.write_bytes(b"Created offline")
        offline_import = workspace.import_asset_file(
            copy_id, link["source_id"], new_source, location_id=placement["location_id"]
        )
        assert offline_import["link_created"]
        assert not offline_import["duplicate_reused"]
        assert workspace.import_asset_file(
            copy_id, link["source_id"], new_source, location_id=placement["location_id"]
        ) == {**offline_import, "link_created": False, "duplicate_reused": True}
        output = BytesIO()
        workspace.download_asset(
            offline_import["resource_id"], offline_import["asset_id"], output
        )
        assert output.getvalue() == b"Created offline"


@pytest.mark.parametrize("archive", [False, True], ids=["lines", "archive"])
def test_embedded_recovery_snapshot_restore(tmp_path, monkeypatch, archive):
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires a native Holder wheel")

    def line(card_id, title, parent=None):
        return json.dumps(
            {
                "format": "holder-recovery-snapshot",
                "version": 1,
                "card": {
                    "card_id": card_id,
                    "project_id": "source-project",
                    "project_name": "Source project",
                    "privacy_mode": "plain",
                    "title": title,
                    "content": "Snapshot text",
                    "tags": ["kept"],
                    "parent_card_id": parent,
                    "sort_key": 1,
                    "created_at": 1700000000,
                    "updated_at": 1700000001,
                    "links": [],
                    "milestones": [],
                    "resources": [],
                    "locations": [],
                },
            }
        )

    snapshot = "\n".join((line("child", "Child", "parent"), line("parent", "Parent")))
    with open_workspace(tmp_path / "private") as workspace:
        monkeypatch.setattr(
            workspace, "get_project", lambda _: pytest.fail("Restore looked up the restored project")
        )
        with pytest.raises(APIError):
            workspace.restore_recovery_snapshot("invalid snapshot", name="Invalid")
        assert workspace.list_projects() == []

        if archive:
            path = tmp_path / "snapshot.zip"
            with ZipFile(path, "w") as bundle:
                bundle.writestr(
                    "manifest.json",
                    json.dumps({
                        "format": "holder-recovery-bundle",
                        "version": 1,
                        "project_id": "source-project",
                    }),
                )
                bundle.writestr("snapshot.jsonl", snapshot)
            project = workspace.restore_recovery_bundle(path, name="Offline copy")
            with ZipFile(path, "a") as bundle:
                bundle.writestr("../unexpected", "unexpected")
            with pytest.raises(ValueError, match="asset entries"):
                workspace.restore_recovery_bundle(path, name="Invalid archive")
            assert [row["project_id"] for row in workspace.list_projects()] == [project.id]
        else:
            project = workspace.restore_recovery_snapshot(snapshot, name="Offline copy")
        assert isinstance(project, Project)
        assert project.id != "source-project"
        assert project.name == "Offline copy"
        assert project.privacy_mode == "plain"
        assert {card.title for card in project.cards} == {"Child", "Parent"}
        cards = workspace.card_operations.list_cards(
            project.id, include_content=True
        )["items"]
        by_title = {card["title"]: card for card in cards}
        assert by_title["Parent"]["card_id"] != "parent"
        assert by_title["Child"]["parent_card_id"] == by_title["Parent"]["card_id"]
        assert by_title["Child"]["content"] == "Snapshot text"


@pytest.fixture(params=["daemon", "embedded"])
def shared_card_session(request, tmp_path):
    backend = request.param
    if backend == "daemon":
        url, token, _, cli = request.getfixturevalue("daemon")
        session = (
            open_session(holderctl=str(cli), fallback_workspace=tmp_path / "unused")
            if cli.is_file()
            else open_session(url=url, token=token)
        )
    else:
        if not find_spec("holder._embedded._native"):
            pytest.skip("Requires a native Holder wheel")
        data_dir = tmp_path / "workspace"
        session = open_session(
            fallback_workspace=data_dir, holderctl=str(tmp_path / "missing-holderctl")
        )

    return session


def test_project_and_card_objects_work_after_backend_selection(shared_card_session):
    with shared_card_session as holder:
        project = holder.projects.create(name="Object workflow", privacy_mode="plain")
        parent = project.cards.create(title="Evidence", content="Field notes")
        child = parent.children.create(title="Observation", content="Fresh fruit")
        assert child.update(title="Findings") is child
        assert child.content == "Fresh fruit"
        content = "Fresh fruit and pears, see #orchard."
        assert child.update(title=None, content=content) is child
        child.update(content="Milk\n\nFlour\n\nEggs\n")
        first, second = project.cards.get(child.id), project.cards.get(child.id)
        listed = next(iter(project.cards.with_content()))
        assert listed._revision == project.cards.get(listed.id)._revision
        first.update(content="Milk\n\nFlour\n\nEggs and butter\n")
        second.update(content="Oat milk\n\nFlour\n\nEggs\n")
        assert second.content == "Oat milk\n\nFlour\n\nEggs and butter\n"
        first.refresh().update(content="Rice milk\n\nFlour\n")
        with pytest.raises(APIError) as clash:
            second.update(content="Soya milk\n\nFlour\n")
        assert clash.value.status == 409
        assert project.cards.get(child.id).content == "Rice milk\n\nFlour\n"
        child.refresh().update(content=content)
        fetched = project.cards.get(child.id)
        assert (fetched.title, fetched.content, fetched.parent_card_id) == (
            "Findings", content, parent.id,
        )
        assert child.tags.add("Draft/Ideas") is child.tags
        assert {tag.name for tag in child.tags} == {"orchard", "draft/ideas"}
        assert child.tags.remove("draft/ideas") is child.tags
        assert [tag.name for tag in child.tags] == ["orchard"]
        before = child.content
        assert content in before
        with pytest.raises(APIError) as inline:
            child.tags.remove("orchard")
        assert inline.value.status == 409
        assert child.refresh().content == before
        child.tags.add("research")

        loaded = holder.projects.filter(name="Object workflow").with_card_counts()[0]
        assert loaded.id == project.id
        assert (loaded.card_count, loaded.root_card_count) == (2, 1)
        assert loaded.cards.resolve("Findings").id == child.id
        assert loaded.cards.search("fruit")[0].card.id == child.id
        assert [card.id for card in loaded.cards.filter(tag="research")] == [child.id]
        (root,) = loaded.cards.roots().with_content().with_child_counts()
        assert (root.id, root.content, root.child_count) == (parent.id, "Field notes", 1)
        assert [card.id for card in loaded.cards.get(parent.id).children] == [child.id]
        assert child.parent.id == parent.id
        assert parent.parent is None
        assert [step.id for step in child.breadcrumbs] == [project.id, parent.id, child.id]

        child.links.add(parent.id)
        assert parent.backlinks[0].source_id == child.id
        alternative = child.links.add(parent.id, kind="depends_on", label="Parent notes")
        revised_link = child.links.add(parent.id, kind="depends_on", label="Revised")
        assert (revised_link.label, revised_link.created_at) == ("Revised", alternative.created_at)
        assert child.links.remove(parent.id, kind="depends_on") is child.links
        assert child.links.remove(parent.id, kind="depends_on") is child.links
        assert [(link.target_id, link.kind) for link in child.links] == [(parent.id, "ref")]
        milestone = child.milestones.create(description="Review")
        assert child.milestones.get(milestone.id).description == "Review"
        assert milestone.update(description=None) is milestone
        assert child.milestones.get(milestone.id).description is None
        milestone.remove()
        assert list(child.milestones) == []
        resource = project.resources.create(
            type="book", label="Field guide", metadata={"author": ["Anaïs"], "edition": ["First"]}
        )
        assert resource.update(metadata={"edition": []}) is resource
        assert project.resources.get(resource.id).metadata == {"author": ["Anaïs"]}
        assert [entry.id for entry in project.resources] == [resource.id]
        child.attach(resource)
        assert child.attachments[0].id == resource.id
        resource.delete()
        assert list(project.resources.refresh()) == []
        assert list(child.attachments.refresh()) == []
        assert child.history[0].version().title == child.title

        child.move(parent=None)
        assert child.parent is None
        assert child.move(parent=parent) is child
        assert [step.id for step in child.breadcrumbs] == [project.id, parent.id, child.id]
        child.trash()
        assert project.trash.cards()[0].restore().id == child.id
        child.trash()
        project.trash.cards().empty()
        assert list(project.trash.cards()) == []
        project.update(name="Reviewed")
        assert project.refresh().name == "Reviewed"

    with pytest.raises(ClosedError):
        list(holder.projects)
    with pytest.raises(ClosedError):
        _ = parent.parent


def test_card_history_names_changed_tags_on_both_backends(shared_card_session):
    with shared_card_session as holder:
        project = holder.projects.create(name="Tag history", privacy_mode="plain")
        card = project.cards.create(title="Heap", content="Turned today")
        card.tags.add("worms")
        added = card.history[0]
        change = holder.card_operations.compare_card_history(project.id, card.id, added.revision, mode="change")
        assert change["summary"] == "Added #worms"
        assert (change["added_tags"], change["removed_tags"]) == (["worms"], [])
        card.tags.remove("worms")
        head = holder.card_operations.list_card_history(project.id, card.id)["head_oid"]
        removed = holder.card_operations.compare_card_history(project.id, card.id, head, from_oid=added.revision)
        assert (removed["added_tags"], removed["removed_tags"]) == ([], ["worms"])


def test_resource_metadata_history_on_both_backends(shared_card_session):
    with shared_card_session as holder:
        project = holder.projects.create(name="Reading resource history", privacy_mode="plain")
        resource = project.resources.create(
            type="book", label="Field guide", metadata={"author": ["A", "B"]},
        )
        original = resource.history[0]["oid"]
        resource.update(label="Revised guide", metadata={"topic": ["Birds"]})
        latest, first = resource.history
        assert first["oid"] == original
        assert first["author"]["attribution"]["state"] == "unknown"
        assert isinstance(first["authored_at"], int)
        assert latest["oid"] == holder.list_resource_history(project.id, resource.id)["head_oid"]
        assert resource.history.version(original)["snapshot"] == {
            "type": "book", "label": "Field guide", "metadata": {"author": ["A", "B"]},
        }
        history = resource.history
        assert history[0] == latest
        restored = history.restore(original[:12])
        assert restored["restored_from_oid"] == original
        assert history[0]["oid"] == restored["result_oid"]
        assert resource.refresh().label == "Field guide"
        assert resource.metadata == {"author": ["A", "B"]}
        undone = holder.restore_resource_history_snapshot(project.id, resource.id, latest["oid"])
        assert undone["result_oid"] != restored["result_oid"]
        assert resource.refresh().label == "Revised guide"
        assert resource.metadata == {"author": ["A", "B"], "topic": ["Birds"]}
        resource.delete()
        history = project.resources.history(resource.id)
        assert history.version(history[0]["oid"])["snapshot"] is None
        assert history.version(original) == holder.get_resource_history_snapshot(project.id, resource.id, original)


def test_shared_local_storage_import(shared_card_session, tmp_path):
    source_directory = tmp_path / "資料"
    source_directory.mkdir()
    source = source_directory / "café-観察.txt"
    source.write_bytes(b"Field notes")
    with shared_card_session as session:
        project_id = session.create_plain_project(name="Import from scratch")["project_id"]
        card_id = session.card_operations.create_card(project_id, {"title": "Notes"})[
            "card_id"
        ]
        assert session.list_storage_locations(project_id) == []
        with pytest.raises(ValueError, match="Set up a storage location"):
            session.import_asset_file(project_id, card_id, source)
        location = session.create_local_storage_location(project_id, name="Local files")
        location_id = location["location_id"]
        assert location["project_id"] == project_id
        assert location["name"] == "Local files"
        assert location["provider"] == "local_directory"
        assert location["configuration"] == {}
        assert not location["bound"]
        assert location["binding_preview"] is None
        assert session.list_storage_locations(project_id) == [location]
        assert session.get_storage_location(project_id, location_id) == location
        other_id = session.create_plain_project(name="Other locations")["project_id"]
        with pytest.raises(NotFoundError):
            session.get_storage_location(other_id, location_id)
        with pytest.raises(NotFoundError):
            session.rename_storage_location(other_id, location_id, name="Wrong project")
        with pytest.raises(NotFoundError):
            session.delete_storage_location(other_id, location_id)

        if isinstance(session, Holder):
            with pytest.raises(ValueError, match="Set up a storage location"):
                session.import_asset_file(project_id, card_id, source)
            root_path = tmp_path / "asset-store-資料"
            with pytest.raises(NotFoundError):
                session.bind_local_storage_location(other_id, location_id, root_path)
            assert session.get_storage_location(project_id, location_id) == location
            bound = session.bind_local_storage_location(
                project_id, location_id, root_path, preview="Test folder"
            )
            assert bound == {**location, "bound": True, "binding_preview": "Test folder"}
            assert session.list_storage_locations(project_id) == [bound]

        renamed = session.rename_storage_location(project_id, location_id, name="Field files")
        assert renamed["name"] == "Field files"
        assert renamed["location_id"] == location_id
        assert renamed["configuration"] == location["configuration"]
        assert renamed["bound"] == isinstance(session, Holder)
        assert renamed["binding_preview"] == (
            "Test folder" if isinstance(session, Holder) else None
        )
        assert session.get_storage_location(project_id, location_id) == renamed

        unused_id = session.create_local_storage_location(project_id, name="Unused")["location_id"]
        assert session.delete_storage_location(project_id, unused_id) == unused_id
        assert session.list_storage_locations(project_id) == [renamed]
        locations = session.projects.get(project_id).storage_locations
        spare = locations.create(name="Spare", provider="local_directory")
        assert spare.update(name="Spare folder") is spare
        assert locations.get(spare.id).name == "Spare folder"
        spare.delete()
        assert [item.id for item in locations] == [location_id]
        assert locations.preferred_id is None

        imported = session.import_asset_file(project_id, card_id, source)
        with pytest.raises(APIError) as in_use:
            session.delete_storage_location(project_id, location_id)
        assert in_use.value.code == "conflict"
        assert session.get_storage_location(project_id, location_id) == renamed
        (resource,) = session.list_card_resources(project_id, card_id)
        assert resource["resource_id"] == imported["resource_id"]
        assert resource["label"] == source.name
        assert resource["assets"][0]["original_filename"] == source.name
        assert resource["assets"][0]["media_type"] == "text/plain"
        (backlink,) = session.list_resource_backlinks(project_id, resource["resource_id"])
        assert backlink["label"] == source.name
        assert resource["assets"][0]["placements"][0]["location_id"] == location_id
        if isinstance(session, Holder):
            assert root_path.is_dir()
        output = BytesIO()
        session.download_asset(imported["resource_id"], imported["asset_id"], output)
        assert output.getvalue() == b"Field notes"
        destination = tmp_path / "saved-notes.txt"
        destination.write_bytes(b"previous")
        assert session.download_asset_to(
            imported["resource_id"], imported["asset_id"], destination
        ) == destination
        assert destination.read_bytes() == b"Field notes"

        second_id = session.create_local_storage_location(project_id, name="Second folder")[
            "location_id"
        ]
        if isinstance(session, Holder):
            store = tmp_path / "second-store"
            session.bind_local_storage_location(project_id, second_id, store)
            assert locations.get(second_id).test() is True
            assert not any(path.is_file() for path in (store / ".holder-probes").glob("*"))
            assert not list((tmp_path / "cache").rglob("*.probe"))
        second_source = tmp_path / "second-notes.txt"
        second_source.write_bytes(b"Notes for the second folder")
        with pytest.raises(ValueError, match="Supply location_id"):
            session.import_asset_file(project_id, card_id, second_source)
        assert session.list_card_resources(project_id, card_id) == [resource]

        if isinstance(session, Holder):
            locations.get(second_id).make_preferred()
            assert locations.preferred_id == second_id
            second_import = session.import_asset_file(project_id, card_id, second_source)
        else:
            second_import = session.import_asset_file(
                project_id, card_id, second_source, location_id=second_id
            )
        second_resource = session.get_resource(project_id, second_import["resource_id"])
        assert second_resource["assets"][0]["placements"][0]["location_id"] == second_id
        if isinstance(session, Holder):
            assert not locations.get(location_id).unbind().bound
            assert locations.preferred_id == second_id
            assert not locations.get(second_id).unbind().bound
            assert locations.preferred_id is None
            with pytest.raises(APIError) as unbound:
                locations.get(second_id).test()
            assert (unbound.value.status, unbound.value.code) == (409, "storage_binding_required")


def test_shared_project_filters(shared_card_session):
    with shared_card_session as session:
        second = session.create_plain_project(name="Review B")
        session.create_plain_project(name="Unrelated")
        first = session.create_plain_project(name="Review A")

        assert session.list_projects(name="Review", order="name_asc") == [first, second]
        assert session.list_projects(name="Review", order="name_desc") == [second, first]
        assert session.list_projects(
            name="Review A", updated_after=first["updated_at"], updated_before=first["updated_at"]
        ) == [first]
        assert session.list_projects(name="Review A", updated_after=first["updated_at"] + 1) == []
        assert session.list_projects(name="Review A", updated_before=first["updated_at"] - 1) == []


def test_shared_project_settings(shared_card_session):
    with shared_card_session as session:
        original = session.create_plain_project(name="Project settings")
        project_id = original["project_id"]
        initial_head = session.list_project_history(project_id)["head_oid"]
        assert initial_head is not None
        with pytest.raises(NotFoundError):
            session.update_project("missing-project", {"name": "New name"})

        url = "https://example.invalid/team/research.git"
        configured = session.update_project(
            project_id, {"git_remote_url": url, "git_provider": "github"}
        )
        assert configured["git_remote_url"] == url
        assert configured["git_provider"] == "github"
        assert configured["name"] == original["name"]
        assert session.list_project_history(project_id)["head_oid"] != initial_head

        renamed = session.update_project(project_id, {"name": "Research notes"})
        assert renamed["name"] == "Research notes"
        assert renamed["root_path"] == original["root_path"]
        assert renamed["git_remote_url"] == url
        assert renamed["git_provider"] == "github"
        renamed_head = session.list_project_history(project_id)["head_oid"]
        assert session.update_project(project_id, {}) == renamed
        assert session.list_project_history(project_id)["head_oid"] == renamed_head

        detached = session.update_project(project_id, {"git_remote_url": None})
        assert detached["git_remote_url"] is None
        assert detached["git_provider"] == "github"
        cleared = session.update_project(project_id, {"git_provider": None})
        assert cleared["git_provider"] is None
        assert cleared["git_remote_url"] is None
        assert cleared["name"] == "Research notes"
        assert session.get_project(project_id) == cleared


def test_shared_project_history(shared_card_session):
    with shared_card_session as session:
        project_id = session.create_plain_project(name="Project history")["project_id"]
        cards = session.card_operations
        card_id = cards.create_card(project_id, {"title": "Before edit"})["card_id"]
        session.create_resource(project_id, {"type": "book", "label": "Field guide"})
        cards.update_card(project_id, card_id, {"title": "After edit", "overwrite": True})

        latest = session.list_project_history(project_id, limit=1)
        (activity,) = latest["activities"]
        assert activity["oid"] == latest["head_oid"]
        assert activity["author"]["name"]
        assert activity["author"]["attribution"] == {"state": "unknown", "identity_id": None, "display_name": None}
        assert activity["message"] == "Update card After edit"
        assert not activity["is_merge"]
        assert not latest["scan_limited"]
        (affected,) = activity["affected_objects"]
        assert affected["kind"] == "card"
        (item,) = affected["items"]
        assert item == {"path": affected["paths"][0], "title": "After edit"}

        assert latest["next_cursor"] is not None
        previous = session.list_project_history(project_id, limit=1, cursor=latest["next_cursor"])
        (resource_activity,) = previous["activities"]
        assert activity["parent_oids"] == [resource_activity["oid"]]
        resources = session.list_project_history(project_id, kind="resource")
        assert resources["activities"] == [resource_activity]
        assert resource_activity["affected_objects"][0]["items"][0]["title"] == "Field guide"

        card_page = session.list_project_history(project_id, limit=1, kind="card")
        assert card_page["activities"] == [activity]
        assert card_page["next_cursor"] is not None
        older_cards = session.list_project_history(
            project_id, limit=1, cursor=card_page["next_cursor"], kind="card"
        )
        (creation,) = older_cards["activities"]
        assert creation["affected_objects"][0]["items"][0]["title"] == "Before edit"
        assert session.list_project_history(project_id, kind="ai_data")["activities"] == []
        with pytest.raises(NotFoundError):
            session.list_project_history("missing-project")


def test_shared_card_history(shared_card_session):
    with shared_card_session as session:
        project_id = session.create_plain_project(name="Saved history")["project_id"]
        cards = session.card_operations
        preceding = cards.create_card(project_id, {"title": "Preceding card"})
        before_creation = cards.list_card_history(project_id, preceding["card_id"])["head_oid"]
        assert before_creation is not None
        card = cards.create_card(project_id, {"title": "First title", "content": "Original body"})
        card_id = card["card_id"]
        cards.update_card(project_id, card_id, {"title": "Second title", "content": "Edited body", "overwrite": True})

        first = cards.list_card_history(project_id, card_id, limit=1)
        (edited,) = first["entries"]
        assert edited["last_oid"] == first["head_oid"]
        assert edited["saves"][-1]["oid"] == edited["last_oid"]
        assert edited["saves"][-1]["parent_oids"] == edited["parent_oids"]
        assert edited["author"]["name"]
        assert edited["author"]["attribution"]["state"] == "unknown"
        assert edited["saves"][-1]["attribution"] == edited["author"]["attribution"]
        assert edited["commit_count"] == 1
        assert not edited["is_merge"]
        assert not first["scan_limited"]
        cursor = first["next_cursor"]
        assert cursor is not None

        second = cards.list_card_history(project_id, card_id, limit=1, cursor=cursor)
        (created,) = second["entries"]
        assert created["last_oid"] != edited["last_oid"]
        assert created["parent_oids"] == [before_creation]
        assert second["head_oid"] == first["head_oid"]
        assert second["next_cursor"] is None

        original = cards.get_card_history_snapshot(project_id, card_id, created["last_oid"][:8])
        assert original == {
            "card_id": card_id,
            "snapshot": {
                "exists": True,
                "oid": created["last_oid"],
                "title": "First title",
                "body": "Original body",
            },
        }
        absent = cards.get_card_history_snapshot(project_id, card_id, before_creation)["snapshot"]
        assert absent == {"exists": False, "oid": before_creation, "title": "", "body": ""}
        project = session.projects.get(project_id)
        history = project.cards.get(card_id).history
        assert [change.revision for change in history] == [edited["last_oid"], created["last_oid"]]
        version = history.version(created["last_oid"][:8])
        assert (version.revision, version.exists, version.title, version.content) == (
            created["last_oid"], True, "First title", "Original body"
        )
        assert not history.version(before_creation).exists
        assert not project.cards.history("missing-card").version(created["last_oid"]).exists
        with pytest.raises(NotFoundError):
            history.version("0" * 40)
        assert cards.get_card(project_id, card_id)["content"] == "Edited body"
        with pytest.raises(NotFoundError):
            cards.list_card_history("missing-project", card_id)

        comparison = cards.compare_card_history(
            project_id, card_id, edited["last_oid"], from_oid=created["last_oid"]
        )
        object_comparison = history.compare(created["last_oid"], edited["last_oid"])
        assert object_comparison.before == version
        assert object_comparison.after.content == "Edited body"
        with pytest.raises(NotFoundError):
            history.compare(created["last_oid"], "0" * 40)
        with pytest.raises(APIError) as missing_from_oid:
            cards.compare_card_history(project_id, card_id, edited["last_oid"])
        assert (missing_from_oid.value.status, missing_from_oid.value.code) == (400, "invalid_argument")
        assert comparison["before"] == original["snapshot"]
        assert comparison["after"]["body"] == "Edited body"
        assert not comparison["truncated"]
        lines = {line["text"]: line for line in comparison["lines"]}
        assert lines["Original body"] == {
            "origin": "-", "text": "Original body", "old_line": 2, "new_line": None,
        }
        assert lines["Edited body"] == {
            "origin": "+", "text": "Edited body", "old_line": None, "new_line": 2,
        }

        change = cards.compare_card_history(project_id, card_id, created["last_oid"], mode="change")
        assert change["before"] == absent
        assert change["after"] == original["snapshot"]
        assert cards.compare_card_history(
            project_id, card_id, created["last_oid"], from_oid="0" * 40, mode="change"
        ) == change

        restored = cards.restore_card_history_snapshot(project_id, card_id, created["last_oid"][:8])
        assert restored["card_id"] == card_id
        assert restored["restored_from_oid"] == created["last_oid"]
        assert restored["result_oid"] not in {created["last_oid"], edited["last_oid"]}
        assert restored["title"] == "First title"
        assert restored["deleted_at"] is None
        assert cards.get_card(project_id, card_id)["content"] == "Original body"
        assert cards.list_card_history(project_id, card_id)["head_oid"] == restored["result_oid"]
        assert cards.get_card_history_snapshot(project_id, card_id, edited["last_oid"])[
            "snapshot"
        ] == comparison["after"]
        object_restore = history.restore_version(object_comparison.after)
        assert object_restore.card_id == card_id
        assert object_restore.restored_from_revision == edited["last_oid"]
        assert object_restore.result_revision != restored["result_oid"]
        assert object_restore.title == "Second title"
        assert cards.get_card(project_id, card_id)["content"] == "Edited body"
        assert cards.list_card_history(project_id, card_id)["head_oid"] == object_restore.result_revision


def test_resource_search_on_both_backends(shared_card_session):
    with shared_card_session as holder:
        project = holder.projects.create(name="Resource search", privacy_mode="plain")
        other = holder.projects.create(name="Other search", privacy_mode="plain")
        resources = [
            project.resources.create(
                type="book", label=f"Field guide {index}",
                metadata={"subject": ["Telescope observations"]},
            )
            for index in range(101)
        ]
        foreign = other.resources.create(type="book", label="Telescope plans")

        results = project.resources.search("telescope")
        rows = list(results)
        assert len(rows) == 101
        assert {row.resource_id for row in rows} == {resource.id for resource in resources}
        assert [row.rank for row in rows] == sorted(row.rank for row in rows)
        assert all("[Telescope]" in row.snippet for row in rows)
        assert other.resources.search("telescope")[0].resource.id == foreign.id
        assert holder.search_resources(project.id, "telescope", limit=1, offset=100) == [
            {"resource_id": rows[-1].resource_id, "label": rows[-1].label,
             "snippet": rows[-1].snippet, "rank": rows[-1].rank},
        ]

        first = rows[0]
        current = project.resources.get(first.resource_id)
        current.update(label="Updated guide", metadata={"subject": []})
        assert first.label != current.label
        assert first.resource.label == current.label
        assert len(list(results)) == 101
        assert len(list(results.refresh())) == 100
        assert [row.resource_id for row in project.resources.search("Updated")] == [current.id]
        with pytest.raises(APIError) as invalid:
            list(project.resources.search('"'))
        assert invalid.value.code == "invalid_argument"


def test_pdf_search_returns_page_on_both_backends(shared_card_session, tmp_path):
    source = Path(__file__).resolve().parents[2] / (
        "daemon/docs/pdf-demonstrations/langlois-seignobos-historical-method-1899.pdf"
    )
    with shared_card_session as session:
        project = session.create_plain_project(name="PDF search")["project_id"]
        card = session.card_operations.create_card(project, {"title": "Historical methods"})
        location_id = session.create_local_storage_location(project, name="Books")["location_id"]
        if isinstance(session, Holder):
            session.bind_local_storage_location(project, location_id, tmp_path / "books")
        imported = session.import_asset_file(project, card["card_id"], source, location_id=location_id)
        extraction = session.create_resource(project, {
            "type": "extraction",
            "label": "Saved extraction",
            "metadata": {
                "extraction.source.resource_id": [imported["resource_id"]],
                "extraction.source.asset_id": [imported["asset_id"]],
                "extraction.source.plaintext_sha256": [hashlib.sha256(source.read_bytes()).hexdigest()],
                "extraction.operation": ["pdf_embedded_text"],
                "extraction.processor": ["poppler-cpp"],
                "extraction.processor_version": ["1"],
                "extraction.text_layout": ["reading_order"],
                "extraction.pages": ["", "Sapphire passage"],
            },
        })

        (hit,) = session.search_pdf_pages(project, "sapphire")
        assert hit["resource_id"] == imported["resource_id"]
        assert hit["extraction_id"] == extraction["resource_id"]
        assert hit["page_text_sha256"] == hashlib.sha256(b"Sapphire passage").hexdigest()
        assert hit["snippet"] == "Sapphire passage"
        assert hit["snippet_ranges"] == [{"start_byte": 0, "end_byte": len("Sapphire")}]
        assert hit["page_match_ranges"] == hit["snippet_ranges"]
        assert hit["pdf_page"] == {
            "asset_id": imported["asset_id"], "filename": source.name, "page_number": 2,
        }


def test_shared_resource_lifecycle(shared_card_session):
    with shared_card_session as session:
        project_id = session.create_plain_project(name="Resource writes")["project_id"]
        other_id = session.create_plain_project(name="Other resources")["project_id"]
        card_id = session.card_operations.create_card(project_id, {"title": "Notes"})[
            "card_id"
        ]
        resource = session.create_resource(
            project_id,
            {
                "resource_id": "field-guide",
                "type": "book",
                "label": "Field guide",
                "metadata": {
                    "author": ["Anaïs", "Grace"],
                    "subject": ["Plants"],
                    "edition": ["First"],
                    "unused": [],
                },
                "created_at": 0,
                "updated_at": 100,
            },
        )
        assert resource["resource_id"] == "field-guide"
        assert resource["created_at"] == 0
        assert resource["updated_at"] == 100
        assert resource["metadata"] == {
            "author": ["Anaïs", "Grace"],
            "subject": ["Plants"],
            "edition": ["First"],
        }
        assert resource["assets"] == []
        assert session.attach_card_resource(project_id, card_id, "field-guide") == [
            resource
        ]

        attachments = session.projects.get(project_id).cards.get(card_id).attachments
        assert [item.id for item in attachments] == ["field-guide"]
        attachments.detach("field-guide")
        assert list(attachments) == []
        assert session.get_resource(project_id, "field-guide") == resource
        attachments.attach("field-guide")
        assert [item.id for item in attachments] == ["field-guide"]

        with pytest.raises(APIError) as conflict:
            session.create_resource(
                other_id,
                {"resource_id": "field-guide", "type": "book", "label": "Duplicate"},
            )
        assert conflict.value.code == "conflict"
        with pytest.raises(NotFoundError):
            session.update_resource(other_id, "field-guide", {"label": "Wrong project"})

        updated = session.update_resource(
            project_id,
            "field-guide",
            {
                "label": "Field guide, revised",
                "metadata": {"author": ["Grace", "Anaïs"], "edition": []},
                "updated_at": 200,
            },
        )
        assert updated == {
            **resource,
            "label": "Field guide, revised",
            "metadata": {"author": ["Grace", "Anaïs"], "subject": ["Plants"]},
            "updated_at": 200,
        }
        assert session.update_resource(project_id, "field-guide", {}) == updated
        assert session.get_resource(project_id, "field-guide") == updated
        assert session.list_card_resources(project_id, card_id) == [updated]

        generated = session.create_resource(
            project_id, {"type": "website", "label": "Field notes"}
        )
        assert generated["resource_id"] != "field-guide"
        assert generated["metadata"] == {}

        cards = session.card_operations
        reference_card_id = cards.create_card(project_id, {"title": "Reference"})["card_id"]
        reference = cards.add_card_link(
            project_id, reference_card_id, {"target_type": "resource", "target_id": "field-guide"}
        )
        backlinks = session.list_resource_backlinks(project_id, "field-guide")
        assert {link["kind"] for link in backlinks} == {"attachment", "ref"}
        assert reference in backlinks
        resource_links = session.projects.get(project_id).resources.get("field-guide").backlinks
        assert {link.source_id for link in resource_links} == {card_id, reference_card_id}
        cards.trash_card(project_id, reference_card_id)
        (attachment,) = session.list_resource_backlinks(project_id, "field-guide")
        assert attachment["source_id"] == card_id
        assert attachment["kind"] == "attachment"
        assert reference in session.list_resource_backlinks(
            project_id, "field-guide", include_deleted=True
        )
        assert {link.source_id for link in resource_links.including_deleted()} == {
            card_id, reference_card_id,
        }
        assert {link.source_id for link in resource_links.refresh()} == {card_id}
        with pytest.raises(NotFoundError):
            session.list_resource_backlinks(other_id, "field-guide")
        with pytest.raises(NotFoundError):
            session.delete_resource(other_id, "field-guide")

        assert session.delete_resource(project_id, "field-guide") == updated
        assert session.list_resources(project_id) == [generated]
        assert session.list_card_resources(project_id, card_id) == []
        assert cards.list_card_links(project_id, card_id) == []
        with pytest.raises(NotFoundError):
            session.get_resource(project_id, "field-guide")


def test_shared_card_operations(shared_card_session):
    with shared_card_session as active:
        created_project = active.create_plain_project(name="Shared Card API")
        project_id = created_project["project_id"]
        assert created_project["privacy_mode"] == "plain"

        projects = active.list_projects()
        project = next(row for row in projects if row["name"] == "Shared Card API")
        assert project.keys() == ProjectRecord.__required_keys__
        assert project["project_id"] == project_id
        assert active.get_project(project_id) == project == created_project
        with pytest.raises(NotFoundError):
            active.get_project("missing")

        project_id = project["project_id"]
        cards = active.card_operations
        parent = cards.create_card(project_id, {"title": "Card 1"})
        parent_id = parent["card_id"]
        assert parent["content"] == ""
        assert parent["parent_card_id"] is None
        new_child = cards.create_card(
            project_id,
            {
                "title": "Card 2",
                "content": "body 2\n#research",
                "parent_card_id": parent_id,
                "sort_key": 12.5,
                "created_at": 1_700_000_000,
                "updated_at": 1_700_000_001,
            },
        )
        child_id = new_child["card_id"]
        assert new_child["sort_key"] == 12.5
        assert new_child["created_at"] == 1_700_000_000
        assert new_child["updated_at"] == 1_700_000_001
        with pytest.raises(NotFoundError):
            cards.create_card(project_id, {"title": "Orphan", "parent_card_id": "missing"})

        roots = cards.list_cards(project_id, parent="roots", include_child_count=True)
        assert roots["next_cursor"] is None
        assert [item["card_id"] for item in roots["items"]] == [parent_id]
        assert roots["items"][0]["child_count"] == 1
        assert roots["items"][0].keys() == CardListItem.__required_keys__ | {"child_count"}
        assert [row["card_id"] for row in iter_card_records(cards, project_id, parent="roots")] == [
            parent_id
        ]
        (matched,) = iter_card_batches(
            cards, project_id, batch_size=1, parent=parent_id, tag="research", order="updated_desc"
        )
        assert [row["card_id"] for row in matched] == [child_id]
        assert "content" not in matched[0]

        parent_page = cards.list_cards(project_id, limit=1, include_content=True)
        assert len(parent_page["items"]) == 1
        assert "content" in parent_page["items"][0]
        cursor = parent_page["next_cursor"]
        assert cursor is not None
        next_page = cards.list_cards(project_id, limit=1, include_content=True, cursor=cursor)
        assert next_page["next_cursor"] is None
        assert {item["card_id"] for item in parent_page["items"] + next_page["items"]} == {
            parent_id,
            child_id,
        }

        child = cards.get_card(project_id, child_id)
        assert child == new_child
        assert child.keys() == Card.__required_keys__
        metadata = cards.get_card_metadata(project_id, child_id)
        assert metadata == {key: child[key] for key in CardMetadata.__required_keys__}
        assert cards.get_card_breadcrumbs(project_id, child_id) == [
            {"kind": "project", "id": project_id, "title": "Shared Card API"},
            {"kind": "card", "id": parent_id, "title": "Card 1"},
            {"kind": "card", "id": child_id, "title": "Card 2"},
        ]
        child_object = active.projects.get(project_id).cards.get(child_id)
        assert [step.id for step in child_object.breadcrumbs] == [project_id, parent_id, child_id]
        with pytest.raises(NotFoundError):
            cards.get_card_metadata("missing", child_id)
        with pytest.raises(NotFoundError):
            cards.get_card_breadcrumbs("missing", child_id)
        assert child["parent_card_id"] == parent_id
        assert child["tags"] == ["research"]
        assert child["tag_occurrences"][0]["tag"] == "research"
        assert child["removable_tags"] == []
        assert cards.update_card(project_id, child_id, {}) == child
        edited = cards.update_card(project_id, child_id, {"title": "Edited", "overwrite": True})
        assert edited["parent_card_id"] == parent_id
        assert edited["content"] == child["content"]
        detached = cards.update_card(project_id, child_id, {"parent_card_id": None})
        assert detached["parent_card_id"] is None
        assert detached["title"] == "Edited"
        assert cards.get_card_breadcrumbs(project_id, child_id) == [
            {"kind": "project", "id": project_id, "title": "Shared Card API"},
            {"kind": "card", "id": child_id, "title": "Edited"},
        ]
        assert [(step.id, step.title) for step in child_object.breadcrumbs] == [
            (project_id, "Shared Card API"), (child_id, "Edited"),
        ]
        assert cards.get_card(project_id, child_id) == detached

        with pytest.raises(NotFoundError) as error:
            cards.get_card(project_id, "missing")
        assert (error.value.status, error.value.code) == (404, "not_found")

        with pytest.raises(APIError) as error:
            cards.update_card(project_id, child_id, {"parent_card_id": child_id})
        assert (error.value.status, error.value.code) == (422, "invalid_move")

        assert active.list_trash(project_id) == []
        trashed = cards.trash_card(project_id, child_id)
        assert trashed.keys() == Card.__required_keys__
        assert trashed["deleted_at"] is not None
        assert trashed["content"] == detached["content"]
        assert trashed["tags"] == detached["tags"]
        with pytest.raises(NotFoundError):
            cards.get_card_metadata(project_id, child_id)
        with pytest.raises(NotFoundError):
            cards.get_card_breadcrumbs(project_id, child_id)
        with pytest.raises(NotFoundError):
            _ = child_object.breadcrumbs
        with pytest.raises(NotFoundError):
            cards.get_card(project_id, child_id)
        with pytest.raises(NotFoundError):
            cards.trash_card(project_id, child_id)
        expected_trash = {
            "type": "card",
            "project_id": project_id,
            "card_id": child_id,
            "message_id": None,
            "thread_id": None,
            "title": trashed["title"],
            "role": None,
            "deleted_at": trashed["deleted_at"],
            "created_at": None,
            "rel_path": trashed["rel_path"],
        }
        assert active.list_trash(project_id) == [expected_trash]
        assert active.list_trash(project_id, type="all") == [expected_trash]
        assert active.list_trash(project_id, type="ai_message") == []
        assert active.list_trash(project_id, type="unknown") == []
        assert active.list_trash("missing") == []

        [entry] = active.list_trash(project_id, type="card")
        assert entry == expected_trash
        restore_id = entry["card_id"]
        assert restore_id is not None
        restored = cards.restore_card(project_id, restore_id)
        assert restored["deleted_at"] is None
        assert active.list_trash(project_id) == []
        assert cards.get_card(project_id, child_id) == restored
        with pytest.raises(APIError) as error:
            cards.restore_card(project_id, child_id)
        assert (error.value.status, error.value.code) == (409, "conflict")

        cards.update_card(project_id, child_id, {"parent_card_id": parent_id})
        cards.trash_card(project_id, parent_id)
        assert cards.get_card(project_id, child_id)["parent_card_id"] is None
        cards.restore_card(project_id, parent_id)
        assert cards.get_card(project_id, child_id)["parent_card_id"] is None

        cards.update_card(project_id, child_id, {"parent_card_id": parent_id})
        parent_object = active.projects.get(project_id).cards.get(parent_id)
        parent_object.trash(children="trash_subtree")
        assert parent_object.restore() is parent_object
        with pytest.raises(NotFoundError):
            cards.get_card(project_id, child_id)
        assert cards.restore_card(project_id, child_id)["parent_card_id"] == parent_id

        extra_id = cards.create_card(project_id, {"title": "Another root"})["card_id"]
        # A supplied null parent means the root group. Omitting the parent
        # on subsequent reorders keeps the card in its current group.
        moved = cards.move_card(
            project_id, child_id, {"intent": "to_start", "parent_card_id": None}
        )
        assert moved["parent_card_id"] is None
        assert moved == cards.get_card(project_id, child_id)

        def roots_in_order():
            return [
                item["card_id"]
                for item in cards.list_cards(project_id, parent="roots", order="sort_key_asc")["items"]
            ]

        assert roots_in_order() == [child_id, parent_id, extra_id]
        cards.move_card(project_id, child_id, {"intent": "right"})
        assert roots_in_order() == [parent_id, child_id, extra_id]
        cards.move_card(project_id, child_id, {"intent": "to_end"})
        assert roots_in_order() == [parent_id, extra_id, child_id]
        cards.move_card(project_id, child_id, {"intent": "left"})
        assert roots_in_order() == [parent_id, child_id, extra_id]
        cards.move_card(project_id, child_id, {"intent": "before", "target_card_id": parent_id})
        assert roots_in_order() == [child_id, parent_id, extra_id]
        cards.move_card(project_id, child_id, {"intent": "after", "target_card_id": extra_id})
        assert roots_in_order() == [parent_id, extra_id, child_id]
        cards.move_card(project_id, extra_id, {"intent": "into", "target_card_id": parent_id})
        moved = cards.move_card(project_id, child_id, {"intent": "into", "target_card_id": extra_id})
        assert moved["parent_card_id"] == extra_id
        assert cards.move_card(project_id, child_id, {"intent": "up_level"})["parent_card_id"] == parent_id
        with pytest.raises(NotFoundError):
            cards.move_card(project_id, child_id, {"intent": "into", "target_card_id": "missing"})
        with pytest.raises(APIError) as error:
            cards.move_card(project_id, child_id, {"intent": "into", "target_card_id": child_id})
        assert (error.value.status, error.value.code) == (422, "invalid_move")

        tagged = cards.add_card_tag(project_id, parent_id, "Research")
        assert tagged["tags"] == tagged["removable_tags"] == ["research"]
        assert tagged == cards.add_card_tag(project_id, parent_id, "research")
        tagged = cards.add_card_tag(project_id, parent_id, "Draft/Ideas")
        assert tagged == cards.get_card(project_id, parent_id)
        assert active.list_project_tags(project_id) == [
            {"tag": "research", "card_count": 2},
            {"tag": "draft/ideas", "card_count": 1},
        ]
        matching = cards.list_cards(project_id, tag="draft/ideas")["items"]
        assert [card["card_id"] for card in matching] == [parent_id]
        untagged = cards.remove_card_tag(project_id, parent_id, "Draft/Ideas")
        assert untagged == cards.remove_card_tag(project_id, parent_id, "draft/ideas")
        assert untagged["tags"] == ["research"]
        assert active.list_project_tags(project_id) == [{"tag": "research", "card_count": 2}]
        with pytest.raises(NotFoundError):
            active.list_project_tags("missing")
        with pytest.raises(NotFoundError):
            cards.add_card_tag(project_id, "missing", "research")

        prose = cards.update_card(project_id, child_id, {"content": "Keep #research in this sentence.", "overwrite": True})
        with pytest.raises(APIError) as error:
            cards.remove_card_tag(project_id, child_id, "research")
        assert (error.value.status, error.value.code) == (409, "conflict")
        assert cards.get_card(project_id, child_id) == prose

        def lookup(reference, scope="live"):
            return cards.resolve_card_reference(
                {"project_id": project_id, "reference": reference, "scope": scope}
            )

        expected = {"card_id": child_id, "title": prose["title"], "deleted_at": None}
        assert lookup(child_id) == {"status": "resolved", "match_kind": "full_id", "card": expected}
        assert lookup(child_id[:-4].upper()) == {
            "status": "resolved", "match_kind": "id_prefix", "card": expected
        }
        assert lookup(prose["title"]) == {
            "status": "resolved", "match_kind": "exact_title", "card": expected
        }
        assert lookup(child_id, "trashed") == {"status": "not_found"}
        assert lookup("no such title") == {"status": "not_found"}

        cards.update_card(project_id, extra_id, {"title": prose["title"], "overwrite": True})
        ambiguous = lookup(prose["title"])
        assert set(ambiguous) == {"status", "match_kind", "candidates"}
        assert ambiguous["status"] == "ambiguous"
        assert ambiguous["match_kind"] == "exact_title"
        assert {item["card_id"] for item in ambiguous["candidates"]} == {child_id, extra_id}
        trashed = cards.trash_card(project_id, child_id)
        assert lookup(child_id) == {"status": "not_found"}
        trashed_match = lookup(child_id, "trashed")
        assert trashed_match["card"] == {**expected, "deleted_at": trashed["deleted_at"]}
        assert lookup(child_id, "either") == trashed_match
        assert lookup(prose["title"])["card"]["card_id"] == extra_id
        cards.restore_card(project_id, child_id)

        query = '"café notes"'
        first_id = cards.create_card(project_id, {"title": "First café notes"})["card_id"]
        second_id = cards.create_card(
            project_id, {"title": "Second result", "content": "More café notes"}
        )["card_id"]
        other_project = active.create_plain_project(name="Other search project")
        other_id = cards.create_card(
            other_project["project_id"], {"title": "Other café notes"}
        )["card_id"]

        results = cards.search_cards(project_id, query)
        assert {row["card_id"] for row in results} == {first_id, second_id}
        assert [row["rank"] for row in results] == sorted(row["rank"] for row in results)
        assert all(row.keys() == SearchCard.__required_keys__ for row in results)
        assert "café" in next(row["snippet"] for row in results if row["card_id"] == second_id)
        assert cards.search_cards(project_id, query, limit=1) == results[:1]
        assert cards.search_cards(project_id, query, limit=1, offset=1) == results[1:]
        assert [row["card_id"] for row in cards.search_cards(other_project["project_id"], query)] == [other_id]
        search = active.projects.get(project_id).cards.search
        assert [row.card_id for row in search(query)] == [row["card_id"] for row in results]
        other_search = active.projects.get(other_project["project_id"]).cards.search
        assert [row.card_id for row in other_search(query)] == [other_id]
        assert cards.search_cards(project_id, "quartzunfindable") == []
        with pytest.raises(APIError) as error:
            cards.search_cards(project_id, '"')
        assert (error.value.status, error.value.code) == (400, "invalid_argument")
        with pytest.raises(APIError) as error:
            list(search('"'))
        assert (error.value.status, error.value.code) == (400, "invalid_argument")
        cards.trash_card(project_id, first_id)
        assert [row["card_id"] for row in cards.search_cards(project_id, query)] == [second_id]

        other_project_id = other_project["project_id"]
        kinds = active.list_link_kinds()
        assert all(row.keys() == LinkKindLabels.__required_keys__ for row in kinds)
        kinds_by_name = {row["kind"]: row for row in kinds}
        assert len(kinds_by_name) == len(kinds)
        assert kinds_by_name["depends_on"] == {
            "kind": "depends_on",
            "forward_label": "Depends on",
            "reverse_label": "Required by",
        }

        original = cards.add_card_link(
            project_id,
            second_id,
            {"target_type": "card", "target_id": child_id, "created_at": 1_700_000_000},
        )
        assert original["kind"] == "ref"
        assert original["label"] is None
        assert original["created_at"] == 1_700_000_000
        updated = cards.add_card_link(
            project_id,
            second_id,
            {"target_type": "card", "target_id": child_id, "label": "Local", "created_at": 1_700_000_001},
        )
        assert updated == {**original, "label": "Local"}
        kept = cards.add_card_link(
            project_id,
            second_id,
            {"target_type": "card", "target_id": child_id, "label": "Other", "if_absent": True},
        )
        assert kept == updated
        foreign = cards.add_card_link(
            other_project_id,
            other_id,
            {"target_type": "card", "target_id": child_id, "target_project_id": project_id},
        )

        [local] = cards.list_card_links(project_id, second_id)
        [external] = cards.list_card_links(other_project_id, other_id)
        outgoing = active.projects.get(project_id).cards.get(second_id).links
        assert [(link.target_id, link.label) for link in outgoing] == [(child_id, "Local")]
        assert local == updated
        assert external == foreign
        assert local.keys() == external.keys() == Link.__required_keys__
        assert (local["source_project_id"], local["source_id"], local["label"]) == (
            project_id, second_id, "Local"
        )
        assert (external["source_project_id"], external["source_id"], external["label"]) == (
            other_project_id, other_id, None
        )
        assert all(
            (link["target_project_id"], link["target_id"], link["target_type"])
            == (project_id, child_id, "card")
            for link in (local, external)
        )
        assert cards.list_card_backlinks(project_id, child_id) == [local]
        assert cards.list_card_backlinks(project_id, child_id, scope="external") == [external]
        all_links = cards.list_card_backlinks(project_id, child_id, scope="all_available")
        assert {link["source_id"] for link in all_links} == {second_id, other_id}
        card_links = active.projects.get(project_id).cards.get(child_id).backlinks
        assert {link.source_id for link in card_links} == {second_id}
        assert {link.source_id for link in card_links.filter(scope="external")} == {other_id}

        cards.trash_card(project_id, second_id)
        assert cards.list_card_backlinks(project_id, child_id) == []
        assert cards.list_card_backlinks(project_id, child_id, include_deleted=True) == [local]
        with pytest.raises(NotFoundError):
            cards.list_card_links(project_id, second_id)
        cards.restore_card(project_id, second_id)

        cards.trash_card(project_id, child_id)
        assert cards.list_card_links(project_id, second_id) == []
        assert cards.list_card_links(project_id, second_id, include_deleted=True) == [local]
        assert list(outgoing.refresh()) == []
        assert [link.target_id for link in outgoing.including_deleted()] == [child_id]
        assert cards.list_card_links(other_project_id, other_id) == [external]
        with pytest.raises(NotFoundError):
            cards.list_card_backlinks(project_id, child_id, include_deleted=True)

        cards.restore_card(project_id, child_id)
        sibling_link = cards.add_card_link(
            project_id, second_id, {"target_type": "card", "target_id": child_id, "kind": "related"}
        )
        assert sibling_link["kind"] == "related"
        assert sibling_link["kind"] not in kinds_by_name
        assert cards.remove_card_link(project_id, second_id, "card", child_id) == [sibling_link]
        assert cards.remove_card_link(project_id, second_id, "card", child_id) == [sibling_link]
        assert cards.remove_card_link(
            other_project_id, other_id, "card", child_id, target_project_id=project_id
        ) == []
        assert cards.list_card_backlinks(project_id, child_id, scope="all_available") == [sibling_link]
        with pytest.raises(NotFoundError):
            cards.add_card_link(project_id, second_id, {"target_type": "resource", "target_id": "missing"})

        assert cards.list_card_milestones(project_id, child_id) == []
        dated = cards.add_card_milestone(
            project_id,
            child_id,
            {
                "dates": [
                    {"role": "review", "date": "2026-11-30"},
                    {"role": "review", "date": "2026-12-01"},
                    {"role": "review", "datetime": "2026-11-30T09:30:00+01:00"},
                ],
                "kind": "plan",
                "description": "Check the draft",
            },
        )
        assert dated.keys() == Milestone.__required_keys__
        assert dated["dates"] == [
            {"role": "review", "date": "2026-11-30"},
            {"role": "review", "date": "2026-12-01"},
            {"role": "review", "datetime": "2026-11-30T09:30:00+01:00"},
        ]
        first_day, last_day = "2026-11-30", "2026-12-01"
        instant = int(datetime.fromisoformat("2026-11-30T09:30:00+01:00").timestamp())
        assert active.list_milestones_by_day(project_id, first_day, last_day) == [dated]
        assert active.list_milestones_by_day(project_id, first_day, first_day, role="review") == [dated]
        assert active.list_milestones_by_day(project_id, first_day, last_day, role="due") == []
        assert active.list_milestones_by_day(project_id, last_day, first_day) == []
        assert active.list_milestones_by_instant(project_id, instant, instant, role="review") == [dated]
        assert active.list_milestones_by_instant(project_id, instant + 1, instant + 1) == []
        assert active.list_milestones_by_instant(project_id, instant, instant, role="due") == []
        assert active.list_milestones_by_instant(project_id, instant + 1, instant) == []
        milestones = active.projects.get(project_id).milestones
        days = milestones.between(date.fromisoformat(first_day), date.fromisoformat(last_day))
        when = datetime.fromtimestamp(instant, tz=UTC)
        instants = milestones.between(when, when, role="review")
        assert [milestone.id for milestone in days] == [dated["milestone_id"]]
        assert [milestone.id for milestone in instants] == [dated["milestone_id"]]
        with pytest.raises(NotFoundError):
            active.list_milestones_by_day("missing", first_day, last_day)
        with pytest.raises(NotFoundError):
            active.list_milestones_by_instant("missing", instant, instant)
        cards.trash_card(project_id, child_id)
        assert active.list_milestones_by_day(project_id, first_day, last_day) == []
        assert active.list_milestones_by_instant(project_id, instant, instant) == []
        cards.restore_card(project_id, child_id)
        undated = cards.add_card_milestone(project_id, child_id, {"dates": []})
        assert (undated["dates"], undated["kind"], undated["description"]) == ([], None, None)
        milestone_id = dated["milestone_id"]
        assert cards.update_card_milestone(project_id, child_id, milestone_id, {}) == dated
        revised = cards.update_card_milestone(
            project_id, child_id, milestone_id, {"kind": None, "dates": []}
        )
        assert (revised["kind"], revised["dates"], revised["description"]) == (
            None, [], "Check the draft"
        )
        assert {row["milestone_id"] for row in cards.list_card_milestones(project_id, child_id)} == {
            milestone_id, undated["milestone_id"]
        }
        with pytest.raises(APIError) as error:
            cards.add_card_milestone(
                project_id, child_id, {"dates": [{"role": "due", "date": "2026-02-30"}]}
            )
        assert error.value.status == 400
        with pytest.raises(NotFoundError):
            cards.update_card_milestone(project_id, parent_id, milestone_id, {"description": None})
        assert cards.remove_card_milestone(project_id, child_id, milestone_id) == [undated]
        assert cards.remove_card_milestone(project_id, child_id, milestone_id) == [undated]
        cards.trash_card(project_id, child_id)
        with pytest.raises(NotFoundError):
            cards.list_card_milestones(project_id, child_id)
        cards.restore_card(project_id, child_id)
        assert cards.list_card_milestones(project_id, child_id) == [undated]

        day = "2026-03-29"  # The spring clock change makes this a 23-hour day in London.
        last_second = int(datetime.fromisoformat("2026-03-29T22:59:59+00:00").timestamp())
        created = cards.create_card(
            project_id, {"title": "Calendar creation", "created_at": last_second}
        )
        updated = cards.create_card(
            project_id,
            {
                "title": "Calendar update",
                "created_at": last_second - 86400,
                "updated_at": last_second,
            },
        )
        cards.create_card(
            project_id, {"title": "Next day in London", "created_at": last_second + 1}
        )
        inside = cards.add_card_milestone(
            project_id, created["card_id"],
            {"dates": [
                {"role": "due", "date": day},
                {"role": "review", "datetime": "2026-03-29T22:59:59Z"},
            ], "resolution": {"outcome": "completed"}},
        )
        outside = cards.add_card_milestone(
            project_id, updated["card_id"],
            {"dates": [{"role": "due", "datetime": "2026-03-29T23:00:00Z"}]},
        )

        updated = cards.update_card(
            project_id, updated["card_id"], {"content": "Revised", "updated_at": last_second, "overwrite": True}
        )
        assert updated["updated_at"] == last_second

        calendar = active.get_calendar(project_id, day, day, time_zone="Europe/London")
        assert calendar == {
            "milestones": [{**inside, "card_title": created["title"]}],
            "created_cards": [cards.get_card_metadata(project_id, created["card_id"])],
            "updated_cards": [cards.get_card_metadata(project_id, updated["card_id"])],
        }
        utc = active.get_calendar(project_id, day, day, time_zone="UTC")
        assert {row["milestone_id"] for row in utc["milestones"]} == {
            inside["milestone_id"], outside["milestone_id"]
        }
        assert active.get_calendar(project_id, day, "2026-03-28", time_zone="Europe/London") == {
            "milestones": [], "created_cards": [], "updated_cards": []
        }
        with pytest.raises(APIError) as error:
            active.get_calendar(project_id, day, day, time_zone="Invalid/Zone")
        assert error.value.status == 400
        with pytest.raises(NotFoundError):
            active.get_calendar("missing", day, day, time_zone="Europe/London")

    with pytest.raises(ClosedError):
        cards.get_card(project_id, child_id)
    with pytest.raises(ClosedError):
        active.list_projects()



def test_shared_card_operations_delete_trash_item(shared_card_session):
    with shared_card_session as active:
        project_id = active.create_plain_project(name="Disposable Trash")["project_id"]
        other_id = active.create_plain_project(name="Other project")["project_id"]
        cards = active.card_operations
        card_id = cards.create_card(project_id, {"title": "Discarded"})["card_id"]

        with pytest.raises(APIError) as live:
            active.delete_trash_item(project_id, card_id, type="card")
        assert (live.value.status, live.value.code) == (409, "not_trashed")
        cards.trash_card(project_id, card_id)

        with pytest.raises(NotFoundError):
            active.delete_trash_item(other_id, card_id, type="card")
        with pytest.raises(NotFoundError):
            active.delete_trash_item(project_id, card_id, type="ai_message")
        assert [item["card_id"] for item in active.list_trash(project_id)] == [card_id]

        assert active.delete_trash_item(project_id, card_id, type="card") == {
            "card_id": card_id,
            "message_id": None,
        }
        assert active.list_trash(project_id) == []
        with pytest.raises(NotFoundError):
            cards.restore_card(project_id, card_id)
        with pytest.raises(NotFoundError):
            active.delete_trash_item(project_id, card_id, type="card")


def test_shared_card_operations_project_export(shared_card_session):
    with shared_card_session as active:
        project = active.create_plain_project(name="Export source")
        project_id = project["project_id"]
        assert active.export_project_records(project_id) == {
            "project": project,
            "cards": [],
            "links": [],
            "tag_memberships": [],
            "milestones": [],
        }
        with pytest.raises(NotFoundError):
            active.export_project_records("missing")

        cards = active.card_operations
        source = cards.create_card(
            project_id, {"title": "Source", "content": "Notes about #observations"}
        )
        target = cards.create_card(project_id, {"title": "Target", "content": "#observations"})
        removed = cards.create_card(project_id, {"title": "Removed", "content": "#discarded"})
        external_project = active.create_plain_project(name="Other export project")
        external = cards.create_card(
            external_project["project_id"], {"title": "External", "content": "#observations"}
        )
        source_id = source["card_id"]
        target_id = target["card_id"]
        removed_id = removed["card_id"]
        local_link = cards.add_card_link(
            project_id, source_id, {"target_type": "card", "target_id": target_id}
        )
        external_link = cards.add_card_link(
            project_id,
            source_id,
            {
                "target_type": "card",
                "target_id": external["card_id"],
                "target_project_id": external_project["project_id"],
            },
        )
        cards.add_card_link(
            project_id, source_id, {"target_type": "card", "target_id": removed_id}
        )
        milestone = cards.add_card_milestone(
            project_id, target_id, {"dates": [{"role": "due", "date": "2026-11-30"}]}
        )
        cards.add_card_milestone(project_id, removed_id, {"dates": []})
        cards.trash_card(project_id, removed_id)

        records = active.export_project_records(project_id)
        with_content = active.export_project_records(project_id, include_content=True)

    assert json.loads(json.dumps(records)) == records
    assert records["project"]["project_id"] == project_id
    assert {card["card_id"] for card in records["cards"]} == {source_id, target_id}
    assert all("content" not in card for card in records["cards"])
    assert {card["card_id"]: card["content"] for card in with_content["cards"]} == {
        source_id: source["content"],
        target_id: target["content"],
    }
    assert {link["target_id"] for link in records["links"]} == {
        target_id,
        external["card_id"],
    }
    assert local_link in records["links"]
    assert external_link in records["links"]
    assert records["milestones"] == [milestone]
    assert records["tag_memberships"] == [
        {"project_id": project_id, "card_id": card_id, "tag": "observations"}
        for card_id in sorted((source_id, target_id))
    ]
    assert all(
        with_content[name] == records[name]
        for name in ("project", "links", "tag_memberships", "milestones")
    )


def test_shared_card_operations_analysis_adapters(shared_card_session):
    pytest.importorskip("pandas")
    pytest.importorskip("networkx")
    with shared_card_session as active:
        project = active.create_plain_project(name="Notebook")
        project_id = project["project_id"]
        cards = active.card_operations
        first = cards.create_card(
            project_id, {"title": "Observation", "content": "A note\n#research"}
        )
        second = cards.create_card(project_id, {"title": "Hypothesis", "content": "A theory"})
        link = cards.add_card_link(
            project_id,
            first["card_id"],
            {"target_type": "card", "target_id": second["card_id"], "kind": "tests"},
        )
        resource = active.create_resource(
            project_id,
            {"type": "book", "label": "Field guide", "metadata": {"author": ["Grace"]}},
        )
        active.attach_card_resource(project_id, first["card_id"], resource["resource_id"])
        unattached = active.create_resource(project_id, {"type": "book", "label": "Other guide"})
        assert "resources" not in active.export_project_records(project_id)
        (records,) = iter_project_records(
            active, project_ids=[project_id], include_content=True, include_resources=True
        )

    assert {row["resource_id"] for row in records["resources"]} == {
        resource["resource_id"], unattached["resource_id"],
    }
    assert any(row["target_id"] == resource["resource_id"] for row in records["links"])

    tables = to_dataframes(records)
    by_id = tables["cards"].set_index("card_id")
    assert by_id.loc[first["card_id"], "content"] == first["content"]
    assert str(by_id["updated_at"].dt.tz) == "UTC"
    assert tables["tag_memberships"]["tag"].tolist() == ["research"]
    by_resource = tables["resources"].set_index("resource_id")
    assert by_resource.at[resource["resource_id"], "label"] == "Field guide"
    assert str(by_resource["updated_at"].dt.tz) == "UTC"
    metadata = by_resource.at[resource["resource_id"], "metadata"]
    assert metadata == {"author": ["Grace"]}
    metadata["author"].append("Ada")
    exported = next(row for row in records["resources"] if row["resource_id"] == resource["resource_id"])
    assert exported["metadata"] == {"author": ["Grace"]}
    assert by_resource.at[resource["resource_id"], "assets"] == []
    graph = to_networkx(records)
    source = (project_id, first["card_id"])
    target = (project_id, second["card_id"])
    assert graph.nodes[source]["title"] == first["title"]
    assert graph[source][target]["tests"] == link
    by_resource_graph = to_networkx(records, include_resources=True)
    resource_node = ("resource", project_id, resource["resource_id"])
    assert resource_node not in graph
    assert by_resource_graph.nodes[resource_node]["label"] == "Field guide"
    assert by_resource_graph.nodes[resource_node]["exported"] is True
    assert by_resource_graph[source][resource_node]["attachment"]["target_id"] == resource["resource_id"]
    assert ("resource", project_id, unattached["resource_id"]) in by_resource_graph


def test_shared_card_operations_export_selected_projects(shared_card_session):
    with shared_card_session as active:
        first_id = active.create_plain_project(name="First export")["project_id"]
        second_id = active.create_plain_project(name="Second export")["project_id"]
        cards = active.card_operations
        cards.create_card(first_id, {"title": "First card", "content": "First #research"})
        cards.create_card(second_id, {"title": "Second card", "content": "Second #research"})

        assert list(iter_project_records(active, project_ids=[])) == []
        assert {
            export["project"]["project_id"] for export in iter_project_records(active)
        } == {project["project_id"] for project in active.list_projects()}
        records = list(iter_project_records(
            active, project_ids=(second_id, first_id, second_id), include_content=True
        ))

    assert [record["project"]["project_id"] for record in records] == [second_id, first_id]
    pytest.importorskip("pandas")
    tables = to_dataframes(iter(records))
    assert tables["projects"]["project_id"].tolist() == [second_id, first_id]
    assert tables["cards"]["content"].tolist() == ["Second #research", "First #research"]
    assert tables["tag_memberships"]["project_id"].tolist() == [second_id, first_id]
