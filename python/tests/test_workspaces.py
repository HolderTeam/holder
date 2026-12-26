import json
import shlex
import shutil
import subprocess
import sys
from importlib.util import find_spec
from pathlib import Path
from uuid import UUID

import pytest

from holder import (
    _publication,
    clone_workspace,
    create_managed_workspace,
    open_workspace,
    reopen_workspace,
)
from holder.exceptions import APIError, ClosedError, DaemonRequiredError


@pytest.fixture
def embedded():
    if not find_spec("holder._embedded._native"):
        pytest.skip("Requires an embedded Holder build")
    if shutil.which("git") is None:
        pytest.skip("Requires Git")


def test_private_workspace_file_objects(embedded, tmp_path):
    source = tmp_path / "notes-資料.txt"
    source.write_text("Observation", encoding="utf-8")
    with open_workspace(tmp_path / "workspace") as holder:
        project = holder.projects.create(name="Offline files", id_scheme="uuid4")
        assert UUID(project.id).version == 4
        with pytest.raises(DaemonRequiredError, match="Encrypted projects"):
            holder.projects.create(name="Unsupported", privacy_mode="encrypted_git")
        with pytest.raises(DaemonRequiredError, match="Watching changes"):
            _ = project.changes
        location = project.storage_locations.create(name="Files", provider="local_directory")
        assert location.update(name="Research files").name == "Research files"
        card = project.cards.create(title="Notes")
        job = card.import_file(source).wait().refresh()
        assert job.status == "completed"
        assert job.resource_id == card.attachments[0].id
        asset = job.resource.assets[0]
        destination = asset.download_to(tmp_path / "copy.txt")
        assert destination.read_bytes() == source.read_bytes()

        resource = job.resource
        (revision,) = resource.history
        root = Path(project.root_path)
        manifest_path = next(root.glob(f"resources/*/*/{resource.id}.json"))
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        asset_record = manifest["assets"][0]
        placement = asset_record["placements"][0]
        location_id = placement.pop("location_id")
        # Fill one history batch with changes to the manifest's asset fields.
        for index in range(200):
            asset_record["original_filename"] = f"Updated asset name {index}.txt"
            manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
            git(
                root, "-c", "user.name=Holder Test", "-c", "user.email=test@example.invalid",
                "commit", "-qam", "Update asset filename",
            )
            if index == 0:
                malformed_revision = git(root, "rev-parse", "HEAD")
                placement["location_id"] = location_id

        first = holder.list_resource_history(project.id, resource.id)
        assert first["revisions"] == []
        assert first["next_cursor"] == malformed_revision
        second = holder.list_resource_history(project.id, resource.id, cursor=first["next_cursor"])
        assert second["revisions"] == [revision]
        assert second["next_cursor"] is None
        assert list(resource.history) == [revision]
        original = resource.history.version(revision["oid"])["snapshot"]
        assert original is not None
        assert resource.history.version(malformed_revision)["snapshot"] == original

        resource.update(type="text", label="Changed label", metadata={"topic": ["Notes"]})
        current_assets = json.loads(manifest_path.read_text(encoding="utf-8"))["assets"]
        current_links = list(resource.backlinks)
        current_created_at = resource.created_at
        unrelated = root / "unrelated.txt"
        unrelated.write_text("Keep this staged separately", encoding="utf-8")
        git(root, "add", unrelated.name)

        restored = resource.history.restore(malformed_revision)
        assert resource.history[0]["oid"] == restored["result_oid"]
        assert resource.refresh().created_at == current_created_at
        assert resource.metadata == original["metadata"]
        assert (resource.type, resource.label) == (original["type"], original["label"])
        assert list(resource.backlinks) == current_links
        assert json.loads(manifest_path.read_text(encoding="utf-8"))["assets"] == current_assets
        assert resource.assets[0].placements == asset.placements
        assert resource.assets[0].download_to(destination).read_bytes() == source.read_bytes()
        assert git(root, "diff", "--name-only", "HEAD^", "HEAD") == manifest_path.relative_to(root).as_posix()
        assert git(root, "diff", "--cached", "--name-only") == unrelated.name


def git(path, *args):
    return (
        subprocess.run(
            ["git", "-C", str(path), *args], check=True, capture_output=True, timeout=20
        )
        .stdout.decode()
        .strip()
    )


@pytest.fixture
def remote(embedded, tmp_path, monkeypatch):
    with create_managed_workspace("Research", workspace=tmp_path / "origin") as source:
        card = source.session.card_operations.create_card(
            source.project_id,
            {"title": "Evidence", "content": "Captured body #research"},
        )
        before = source.revision
        root = Path(source.project["root_path"])
        git(root, "branch", "review", before)
        source.session.card_operations.update_card(
            source.project_id, card["card_id"], {"content": "New upstream body", "overwrite": True}
        )
        project_id = source.project_id
        latest = source.revision

    bare = tmp_path / "research.git"
    git(tmp_path, "clone", "--bare", str(root), str(bare))
    # Exercise Git's SSH transport against a disposable local repository.
    ssh = tmp_path / "fixture-ssh.py"
    ssh.write_text(
        "import shlex, subprocess, sys\n"
        "command = shlex.split(sys.argv[-1])\n"
        "if len(command) != 2 or command[1] != '/research.git':\n"
        "    sys.exit(1)\n"
        "if command[0] not in ('git-upload-pack', 'git-receive-pack'):\n"
        "    sys.exit(1)\n"
        f"sys.exit(subprocess.call(['git', command[0].removeprefix('git-'), {str(bare)!r}]))\n",
        encoding="utf-8",
    )
    monkeypatch.setenv(
        "GIT_SSH_COMMAND",
        f"{shlex.quote(Path(sys.executable).as_posix())} {shlex.quote(ssh.as_posix())}",
    )
    return (
        "ssh://fixture@localhost/research.git",
        project_id,
        card["card_id"],
        before,
        latest,
        bare,
    )


def test_create_reopen_and_keep_edits(embedded, tmp_path):
    destination = tmp_path / "workspace"
    with (
        pytest.raises(RuntimeError, match="script stopped"),
        create_managed_workspace("Notebook", workspace=destination) as work,
    ):
        assert work.project["name"] == "Notebook"
        assert work.path == destination.resolve()
        assert work.source is None
        card = work.session.card_operations.create_card(
            work.project_id, {"title": "Notes", "content": "Keep this"}
        )
        revision = work.revision
        with (
            pytest.raises(APIError, match="workspace is in use"),
            reopen_workspace(destination),
        ):
            pass
        raise RuntimeError("script stopped")
    with pytest.raises(ClosedError):
        assert work.project

    with reopen_workspace(destination) as reopened:
        assert reopened.revision == revision
        assert reopened.project_id == work.project_id
        assert (
            reopened.session.card_operations.get_card(work.project_id, card["card_id"])
            == card
        )


def test_create_chooses_distinct_persistent_workspaces(embedded, tmp_path, monkeypatch):
    parent = tmp_path / "workspaces"
    monkeypatch.setenv("HOLDER_WORKSPACES", str(parent))
    with (
        create_managed_workspace("Research") as first,
        create_managed_workspace("Research") as second,
    ):
        assert first.path.parent == second.path.parent == parent.resolve()
        assert first.path != second.path

    with reopen_workspace(first.path) as reopened:
        assert reopened.project_id == first.project_id
    first.discard(confirm=True)
    assert not first.path.exists()
    assert second.path.is_dir()


@pytest.mark.parametrize("automatic", [False, True])
def test_clone_selected_branch_and_keep_private_edits(remote, tmp_path, monkeypatch, automatic):
    url, project_id, card_id, before, latest, bare = remote
    monkeypatch.setenv("HOLDER_WORKSPACES", str(tmp_path / "workspaces"))
    options = {} if automatic else {"workspace": tmp_path / "clone"}
    with clone_workspace(url, ref="review", **options) as work:
        expected_parent = tmp_path / "workspaces" if automatic else tmp_path
        assert work.path.parent == expected_parent.resolve()
        destination = work.path
        assert work.project_id == project_id
        assert work.source == url
        assert work.ref == "review"
        assert work.revision == before
        assert (
            git(Path(work.project["root_path"]), "rev-parse", "--abbrev-ref", "HEAD")
            == "HEAD"
        )
        cards = work.session.card_operations
        assert (
            cards.get_card(project_id, card_id)["content"] == "Captured body #research"
        )
        cards.update_card(project_id, card_id, {"content": "Private edit", "overwrite": True})
    assert git(bare, "rev-parse", "HEAD") == latest
    assert git(bare, "rev-parse", "review") == before

    with reopen_workspace(destination) as work:
        assert (
            work.session.card_operations.get_card(project_id, card_id)["content"]
            == "Private edit"
        )


def test_clone_failure_leaves_existing_paths_alone(remote, tmp_path, monkeypatch):
    url, *_ = remote
    destination = tmp_path / "failed"
    with (
        pytest.raises(RuntimeError, match="Git operation failed"),
        clone_workspace(url, workspace=destination, ref="missing"),
    ):
        pytest.fail("Opened a missing ref")
    assert not destination.exists()

    parent = tmp_path / "workspaces"
    monkeypatch.setenv("HOLDER_WORKSPACES", str(parent))
    with pytest.raises(RuntimeError, match="Git operation failed"), clone_workspace(url, ref="missing"):
        pytest.fail("Opened a missing ref")
    assert list(parent.iterdir()) == []

    destination.mkdir()
    sentinel = destination / "keep"
    sentinel.write_text("user data")
    with pytest.raises(FileExistsError), clone_workspace(url, workspace=destination):
        pass
    assert sentinel.read_text() == "user data"


def test_clone_checks_the_manifest_before_import(remote, tmp_path):
    url, *_, bare = remote
    scratch = tmp_path / "edit-remote"
    git(tmp_path, "clone", str(bare), str(scratch))
    git(scratch, "rm", ".holder/project.json")
    git(
        scratch,
        "-c",
        "user.name=Test",
        "-c",
        "user.email=test@example.org",
        "commit",
        "-m",
        "Remove the Holder manifest",
    )
    git(scratch, "push", str(bare), "HEAD:refs/heads/broken")
    destination = tmp_path / "clone"
    with (
        pytest.raises(ValueError, match="durable Holder project manifest"),
        clone_workspace(url, workspace=destination, ref="broken"),
    ):
        pass
    assert not destination.exists()


@pytest.mark.parametrize(
    "source",
    [
        "/tmp/project",
        "file:///tmp/project",
        "ext::helper",
        "https://user:password@example.org/project.git",
        "https://example.org/project.git?token=secret",
    ],
)
def test_clone_refuses_local_paths_and_embedded_credentials(tmp_path, source):
    path = tmp_path / "workspace"
    with pytest.raises(ValueError), clone_workspace(source, workspace=path):
        pass
    assert not path.exists()


def test_reopen_refuses_workspace_with_redirected_project(embedded, tmp_path):
    with create_managed_workspace("Notebook", workspace=tmp_path / "workspace") as work:
        path = work.path
    marker = path / ".holder-workspace.json"
    data = json.loads(marker.read_text(encoding="utf-8"))
    data["project_path"] = "data/projects/../outside"
    marker.write_text(json.dumps(data), encoding="utf-8")
    with pytest.raises(ValueError, match="project path"), reopen_workspace(path):
        pass


def test_publish_new_branch_then_fast_forward_after_reopening(remote, tmp_path):
    url, project_id, card_id, _, upstream, bare = remote
    destination = tmp_path / "publish"
    branch = "analysis/report"
    with clone_workspace(url, workspace=destination) as work:
        root = Path(work.project["root_path"])
        (root / "local-report.txt").write_text(
            "Leave in the checkout", encoding="utf-8"
        )
        preview = work.preview_push(branch=branch)
        assert preview.remote_url == url
        assert preview.revision == upstream
        assert preview.new_branch
        assert preview.has_uncommitted_changes
        assert branch not in git(bare, "branch", "--list")
        # The configured push rewrite applies to a raw URL. Holder uses the
        # inspected URL as an explicit pushurl, which Git must keep.
        git(
            root,
            "config",
            "url.ssh://fixture@localhost/unexpected.git.pushInsteadOf",
            url,
        )
        original_remotes = git(root, "remote", "-v")
        first = work.push(branch=branch, expected_revision=preview.revision)
        assert git(bare, "rev-parse", branch) == first.revision == preview.revision
        assert not git(bare, "ls-tree", branch, "local-report.txt")
        assert git(root, "remote", "-v") == original_remotes

    with reopen_workspace(destination) as work:
        work.session.card_operations.update_card(
            project_id, card_id, {"content": "Publish this", "overwrite": True}
        )
        preview = work.preview_push(branch=branch)
        assert not preview.new_branch
        with pytest.raises(ValueError, match="changed since"):
            work.push(branch=branch, expected_revision=first.revision)
        assert git(bare, "rev-parse", branch) == first.revision
        second = work.push(branch=branch, expected_revision=preview.revision)
        assert git(bare, "rev-parse", branch) == second.revision
        assert git(bare, "rev-parse", "HEAD") == upstream


def test_publish_refuses_default_existing_and_diverged_branches(remote, tmp_path):
    url, _, _, before, upstream, bare = remote
    with clone_workspace(url, workspace=tmp_path / "publish", ref="review") as work:
        default = git(bare, "symbolic-ref", "--short", "HEAD")
        with pytest.raises(ValueError, match="default branch"):
            work.push(branch=default)
        with pytest.raises(ValueError, match="requires a new remote branch"):
            work.push(branch="review")
        published = work.push(branch="analysis")
        assert published.revision == before
        git(bare, "update-ref", "refs/heads/analysis", upstream)
        with pytest.raises(ValueError, match="must be fast-forward"):
            work.push(branch="analysis")
        assert git(bare, "rev-parse", "analysis") == upstream


def test_publish_retries_an_interrupted_remote_success(remote, tmp_path, monkeypatch):
    url, *_, bare = remote
    original = _publication._on_remote

    def lose_push_response(*args, **kwargs):
        result = original(*args, **kwargs)
        if "push" in args:
            raise RuntimeError("Connection lost")
        return result

    destination = tmp_path / "publish"
    with clone_workspace(url, workspace=destination) as work:
        revision = work.revision
        with monkeypatch.context() as patch:
            patch.setattr(_publication, "_on_remote", lose_push_response)
            with pytest.raises(RuntimeError, match="outcome is unknown"):
                work.push(branch="analysis")
        assert git(bare, "rev-parse", "analysis") == revision

    with reopen_workspace(destination) as work:
        result = work.push(branch="analysis", expected_revision=revision)
        assert result.revision == revision
        assert work.preview_push(branch="analysis").new_branch is False


def test_publish_does_not_adopt_branch_created_during_push(
    remote, tmp_path, monkeypatch
):
    url, *_, upstream, bare = remote
    original = _publication._on_remote

    def concurrent_push(*args, **kwargs):
        if "push" in args:
            git(bare, "update-ref", "refs/heads/analysis", upstream)
        return original(*args, **kwargs)

    with clone_workspace(url, workspace=tmp_path / "publish") as work:
        with monkeypatch.context() as patch:
            patch.setattr(_publication, "_on_remote", concurrent_push)
            with pytest.raises(ValueError, match="created before publication"):
                work.push(branch="analysis")
        with pytest.raises(ValueError, match="requires a new remote branch"):
            work.push(branch="analysis")
        assert git(bare, "rev-parse", "analysis") == upstream


def test_discard_keeps_remote_and_reports_work_lost(remote, tmp_path):
    url, project_id, card_id, _, upstream, bare = remote
    path = tmp_path / "discard"
    sentinel = tmp_path / "outside"
    sentinel.write_text("retain", encoding="utf-8")
    with clone_workspace(url, workspace=path) as work:
        assert work.preview_discard().has_unpublished_commits
        published = work.push(branch="analysis")
        assert not work.preview_discard().has_unpublished_commits
        work.session.card_operations.update_card(
            project_id, card_id, {"content": "Local only", "overwrite": True}
        )
        (Path(work.project["root_path"]) / "draft.txt").touch()
        with pytest.raises(ValueError, match="confirm=True"):
            work.discard()
        assert path.is_dir()

    preview = work.preview_discard()
    assert preview.path == path
    assert preview.has_unpublished_commits
    assert preview.has_uncommitted_changes
    work.discard(confirm=True)
    assert not path.exists()
    assert sentinel.read_text(encoding="utf-8") == "retain"
    assert git(bare, "rev-parse", "analysis") == published.revision
    assert git(bare, "rev-parse", "HEAD") == upstream


def test_discard_refuses_stale_handle_and_workspace_in_use(remote, tmp_path):
    url, project_id, *_ = remote
    path = tmp_path / "reused"
    with clone_workspace(url, workspace=path) as first:
        assert first.project_id == project_id
    with reopen_workspace(path), pytest.raises(APIError, match="workspace is in use"):
        first.discard(confirm=True)
    first.discard(confirm=True)
    with clone_workspace(url, workspace=path) as second:
        assert second.project_id == project_id
        with pytest.raises(ValueError, match="was replaced"):
            first.discard(confirm=True)
        assert second.project["project_id"] == project_id


def test_discard_reports_partial_cleanup_and_closes_session(
    embedded, tmp_path, monkeypatch
):
    path = tmp_path / "discard"

    def fail(_path):
        raise PermissionError("simulated cleanup failure")

    with create_managed_workspace("Notebook", workspace=path) as work:
        monkeypatch.setattr(_publication, "_remove_tree", fail)
        with pytest.raises(RuntimeError, match="Incomplete workspace cleanup remains"):
            work.discard(confirm=True)
        with pytest.raises(ClosedError):
            work.session.get_project(work.project_id)
    (remaining,) = tmp_path.glob(".holder-discard-*")
    assert not path.exists()
    assert (remaining / "data").is_dir()


def test_reopen_adds_identity_to_an_earlier_managed_workspace(embedded, tmp_path):
    path = tmp_path / "legacy"
    with create_managed_workspace("Notebook", workspace=path):
        pass
    marker = path / ".holder-workspace.json"
    data = json.loads(marker.read_text(encoding="utf-8"))
    del data["workspace_id"]
    marker.write_text(json.dumps(data), encoding="utf-8")

    with reopen_workspace(path) as work:
        assert work.project["name"] == "Notebook"
        assert work.preview_discard().path == path
    assert json.loads(marker.read_text(encoding="utf-8"))["workspace_id"]
