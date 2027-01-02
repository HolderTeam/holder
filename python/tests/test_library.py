"""Public synchronous API behaviour with a simulated daemon contract."""

import hashlib
import json
import subprocess
from contextlib import nullcontext
from dataclasses import FrozenInstanceError
from io import BytesIO
from unittest.mock import Mock
from zipfile import ZipFile

import httpx
import pytest

from holder import (
    Card,
    EmbeddedUnavailableError,
    Holder,
    Project,
    iter_card_batches,
    iter_card_records,
    open_session,
    open_workspace,
)
from holder.exceptions import (
    APIError,
    AuthenticationError,
    ClosedError,
    ConnectionError,
    DaemonUnavailableError,
    NotFoundError,
    ProtocolError,
)

SYNC_STATE = {
    "last_commit_at": None,
    "last_push_at": None,
    "last_pull_at": None,
    "uncommitted_changes_count": 0,
    "unpushed_commits_count": 0,
    "last_push_status": None,
    "last_pull_status": None,
    "last_sync_error": None,
    "last_sync_error_at": None,
    "retry_count": 0,
    "next_retry_at": None,
    "pull_retry_count": 0,
    "next_pull_retry_at": None,
    "updated_at": None,
    "last_pull_changes": None,
}


def project_payload(index=0):
    return {
        "project_id": f"p-{index}",
        "name": f"Project {index}",
        "root_path": f"/p/{index}",
        "git_remote_url": None,
        "git_provider": None,
        "privacy_mode": "plain",
        "project_key_id": None,
        "created_at": 1,
        "updated_at": 2,
        "is_home": False,
        "can_be_shared": True,
    }


def card_payload(index=0, project_id="p-0", content=False):
    result = {
        "card_id": f"c-{index:04}",
        "project_id": project_id,
        "title": f"Card {index}",
        "rel_path": f"c/{index}.md",
        "sort_key": 0,
        "created_at": 1,
        "updated_at": 2,
        "parent_card_id": None,
        "deleted_at": None,
        "card_type": None,
    }
    if content:
        # A fetched card, as GET /cards/{card_id} sends it.
        result["content"] = "current body"
        result["tags"] = []
        result["tag_occurrences"] = []
        result["removable_tags"] = []
        result["revision"] = "a" * 40
        result["prompted"] = None
        result["written_by_ai"] = False
    return result


def listed_card_payload(index=0, project_id="p-0"):
    """A card as a listing with content sends it: only an AI card has its prompt there."""
    result = card_payload(index, project_id, content=True)
    del result["prompted"]
    return result


def ok(data):
    return httpx.Response(200, json={"ok": True, "data": data})


def failure(status):
    return httpx.Response(
        status,
        json={"ok": False, "error": {"code": "failure", "message": "Request failed"}},
    )


def holder_for(handler):
    return Holder(
        url="http://holder.test",
        token="secret-token",
        transport=httpx.MockTransport(handler),
    )


def test_primary_translation_language_uses_device_settings():
    language = "en"
    supported = ["en", "fr"]

    def respond(request):
        nonlocal language
        assert request.url.path == "/translation/primary-language"
        assert request.headers["Authorization"] == "Bearer secret-token"
        if request.method == "PUT":
            body = json.loads(request.content)
            requested = body["language"]
            if requested not in supported:
                return httpx.Response(400, json={
                    "ok": False,
                    "error": {"code": "invalid_argument", "message": "Unsupported Primary translation language"},
                })
            if not body.get("seed_if_unset", False):
                language = requested
        else:
            assert request.method == "GET"
        return httpx.Response(200, json={"language": language, "supported_languages": supported,
                                         "project_languages": []})

    with holder_for(respond) as holder:
        assert holder.get_primary_translation_language() == {"language": "en", "supported_languages": supported,
                                                              "project_languages": []}
        assert holder.set_primary_translation_language("fr")["language"] == "fr"
        assert holder.set_primary_translation_language("en", seed_if_unset=True)["language"] == "fr"
        with pytest.raises(APIError) as error:
            holder.set_primary_translation_language("00")
        assert (error.value.status, error.value.code) == (400, "invalid_argument")
        assert holder.get_primary_translation_language()["language"] == "fr"


def test_copy_project_rejects_an_object_from_another_session(tmp_path):
    def unexpected_request(request):
        pytest.fail(f"Unexpected request to {request.url}")

    with (
        holder_for(lambda request: ok(project_payload())) as source,
        Holder(
            url="http://other-holder.test",
            token="other-token",
            transport=httpx.MockTransport(unexpected_request),
        ) as other,
    ):
        project = source.projects.get("p-0")
        workspace = open_workspace(tmp_path / "copy")
        with pytest.raises(TypeError, match="from this Holder session"):
            other.copy_project_to(project, workspace, name="Wrong source")


def test_copy_project_rejects_a_private_workspace_project(tmp_path, monkeypatch):
    workspace = open_workspace(tmp_path / "source")
    monkeypatch.setattr(workspace, "_active", lambda: None)
    monkeypatch.setattr(workspace, "get_project", lambda _: project_payload())
    project = workspace.projects.get("p-0")
    destination = open_workspace(tmp_path / "destination")
    with (
        holder_for(lambda request: pytest.fail(f"Unexpected request to {request.url}")) as holder,
        pytest.raises(TypeError, match="from this Holder session"),
    ):
        holder.copy_project_to(project, destination, name="Wrong source")


@pytest.mark.parametrize("project", [None, 123])
def test_copy_project_rejects_invalid_id_types(tmp_path, project):
    workspace = open_workspace(tmp_path / "copy")
    with (
        holder_for(lambda request: pytest.fail(f"Unexpected request to {request.url}")) as holder,
        pytest.raises(TypeError, match="project ID string"),
    ):
        holder.copy_project_to(project, workspace, name="Wrong source")


def test_project_copy_checks_restore_support_before_downloading(tmp_path, monkeypatch):
    workspace = open_workspace(tmp_path / "copy")
    monkeypatch.setattr(workspace, "_active", lambda: object())
    with (
        holder_for(lambda request: pytest.fail(f"Unexpected request to {request.url}")) as holder,
        pytest.raises(EmbeddedUnavailableError, match="restore_recovery_snapshot_file"),
    ):
        holder.copy_project_to("p-0", workspace, name="Copy")


def test_restore_reports_a_malformed_workspace_response(tmp_path, monkeypatch):
    class MalformedRecord:
        def keys(self):
            raise AttributeError("Missing fields")

    workspace = open_workspace(tmp_path / "copy")
    monkeypatch.setattr(workspace, "_call", lambda *args, **kwargs: MalformedRecord())
    with pytest.raises(ProtocolError, match="Invalid private workspace response"):
        workspace.restore_recovery_snapshot("snapshot", name="Copy")


def test_download_asset_streams_bytes_from_selected_placement():
    payload = b"asset\x00bytes"

    def respond(request):
        assert request.method == "GET"
        assert request.url.path == "/resources/resource/assets/asset/content"
        assert request.url.params["placement_id"] == "placement"
        return httpx.Response(200, content=payload)

    output = BytesIO()
    with holder_for(respond) as session:
        assert session.download_asset(
            "resource", "asset", output, placement_id="placement"
        ) == len(payload)
    assert output.getvalue() == payload


def test_download_asset_surfaces_daemon_error_without_writing():
    output = BytesIO()
    with holder_for(lambda request: failure(404)) as session, pytest.raises(NotFoundError):
        session.download_asset("resource", "asset", output)
    assert output.getvalue() == b""


@pytest.mark.parametrize(
    "bad_row",
    [
        {"version": 3, "identity": {"project_id": "project"}},
        {"version": 1, "card": {"project_id": "project", "resources": []}},
        {"version": 2, "claim": {"project_id": "other"}, "resources": []},
        {"version": 2, "identity": {"project_id": "project"}, "card": {}},
    ],
)
def test_recovery_bundle_rejects_incompatible_records(tmp_path, bad_row):
    header = {"format": "holder-recovery-snapshot"}
    person = {"version": 2, "identity": {"project_id": "project"}}
    snapshot = "\n".join(json.dumps(header | row) for row in (person, bad_row))

    def respond(request):
        return httpx.Response(
            200, content=snapshot, headers={"Content-Type": "application/octet-stream"}
        )

    output = tmp_path / "snapshot.zip"
    with holder_for(respond) as session, pytest.raises(ProtocolError):
        session.download_recovery_bundle("project", output)
    assert not output.exists()


@pytest.mark.parametrize("valid_asset", [True, False])
def test_download_recovery_bundle_verifies_assets_before_replacing_output(tmp_path, valid_asset):
    payload = b"asset data"
    digest = hashlib.sha256(payload).hexdigest()
    resources = [
        {
            "resource_id": "resource",
            "assets": [
                {
                    "asset_id": "asset",
                    "plaintext_sha256": digest,
                    "byte_size": len(payload),
                    "placements": [{"placement_id": "unavailable"}, {"placement_id": "ready"}],
                }
            ],
        }
    ]
    snapshot = "".join(
        json.dumps(
            {
                "format": "holder-recovery-snapshot",
                "version": 1,
                "card": {"project_id": "project", "card_id": card_id, "resources": resources},
            }
        )
        + "\n"
        for card_id in ("first", "second")
    )
    attempted = []

    def respond(request):
        if request.url.path == "/projects/project/recovery-snapshot":
            assert request.url.params["stream"] == "true"
            return httpx.Response(
                200, content=snapshot, headers={"Content-Type": "application/octet-stream"}
            )
        assert request.url.path == "/resources/resource/assets/asset/content"
        placement = request.url.params["placement_id"]
        attempted.append(placement)
        if placement == "unavailable":
            return failure(404)
        return httpx.Response(200, content=payload if valid_asset else b"other data")

    output = tmp_path / "snapshot.zip"
    output.write_bytes(b"existing output")
    with holder_for(respond) as session:
        if valid_asset:
            session.download_recovery_bundle("project", output)
        else:
            with pytest.raises(ProtocolError, match="captured bytes"):
                session.download_recovery_bundle("project", output)

    assert attempted == ["unavailable", "ready"]
    assert list(tmp_path.iterdir()) == [output]
    if valid_asset:
        with ZipFile(output) as bundle:
            assert bundle.namelist() == ["manifest.json", "snapshot.jsonl", f"assets/{digest}"]
            assert json.loads(bundle.read("manifest.json"))["version"] == 1
            assert bundle.read("snapshot.jsonl").decode() == snapshot
            assert bundle.read(f"assets/{digest}") == payload
    else:
        assert output.read_bytes() == b"existing output"


def created(data):
    return httpx.Response(201, json={"ok": True, "data": data})


def test_project_create_defaults_hydration_and_listing_cache():
    requests = []
    stored = project_payload()
    stored["name"] = "New project"

    def respond(request):
        requests.append(request)
        if request.method == "POST":
            assert json.loads(request.content) == {"name": "New project"}
            return created(stored)
        if request.url.path == "/projects/p-0":
            return ok(stored)
        return ok([stored] if any(r.method == "POST" for r in requests) else [])

    with holder_for(respond) as h:
        assert list(h.projects) == []
        project = h.projects.filter(name="Unrelated").create(name="New project")
        assert isinstance(project, Project)
        assert project.id == "p-0"
        assert project.root_path == "/p/0"
        assert project.created_at == 1
        assert list(h.projects) == []
        assert h.projects.refresh()[0].id == project.id
        # The created project comes back from the write; it is not fetched again.
        assert [r.method for r in requests] == ["GET", "POST", "GET"]


def test_project_create_explicit_options_and_rename(tmp_path):
    stored = project_payload()

    def respond(request):
        if request.method == "POST":
            assert json.loads(request.content) == {
                "name": "Research",
                "root_path": str(tmp_path),
                "privacy_mode": "plain",
                "id_scheme": "uuid4",
            }
            return created(stored)
        if request.method == "PATCH":
            body = json.loads(request.content)
            assert body == {"name": "Renamed"}
            stored.update(body)
            return ok(stored)
        return ok(stored)

    with holder_for(respond) as h:
        project = h.projects.create(
            name="Research", root_path=tmp_path, privacy_mode="plain", id_scheme="uuid4"
        )
        assert project.update(name="Renamed") is project
        assert project.name == "Renamed"


@pytest.mark.parametrize("scope", ["all", "roots", "children", "filtered_children"])
def test_card_create_hierarchy_defaults_and_content(scope):
    requests = []
    parent = "c-0000" if "children" in scope else None

    def respond(request):
        requests.append(request)
        if request.method == "POST":
            assert request.url.path == "/projects/p-0/cards"
            expected = {"title": "New card", "content": "", "written_by_ai": False, "card_type": "plain"}
            if parent is not None:
                expected["parent_card_id"] = parent
            assert json.loads(request.content) == expected
            # The created card, in full.
            data = card_payload(1, content=True)
            data.update(parent_card_id=parent, content="", sort_key=1024)
            return created(data)
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        assert request.url.path == "/projects/p-0/cards/c-0000"
        return ok(card_payload(content=True))

    with holder_for(respond) as h:
        project = h.projects.get("p-0")
        collection = project.cards
        if scope == "roots":
            collection = collection.roots()
        elif "children" in scope:
            collection = project.cards.get("c-0000").children
        if scope == "filtered_children":
            collection = collection.filter(tag="Research")
        card = collection.create(title="New card")
        assert isinstance(card, Card)
        assert card.id == "c-0001"
        assert card.content == ""
        assert card.parent_card_id == parent
        assert card.sort_key == 1024
        # The create's response is the card; nothing is fetched after it.
        assert requests[-1].method == "POST"


@pytest.mark.parametrize("operation", ["project_create", "card_create", "rename"])
@pytest.mark.parametrize("error", ["auth", "transport", "validation", "hydrate"])
def test_new_writes_are_never_retried(monkeypatch, operation, error):
    cli = mock_cli(monkeypatch)
    writes = []

    def respond(request):
        if request.method in ("POST", "PATCH"):
            writes.append(request)
            if error == "auth":
                return failure(401)
            if error == "transport":
                raise httpx.ReadError("Interrupted", request=request)
            if error == "validation":
                return failure(400)
            # A response that is not the record written, so reading it fails after the write.
            if operation == "project_create":
                return created({"project_id": "p-0"})
            if operation == "card_create":
                return created({"card_id": "c-0000"})
            return ok({"project_id": "p-0"})
        if writes:
            return failure(404)
        return ok(project_payload())

    exception = {
        "auth": AuthenticationError,
        "transport": ConnectionError,
        "validation": APIError,
        # Each write returns its record, so a bad response fails as a protocol error.
        "hydrate": ProtocolError,
    }[error]
    with Holder(transport=httpx.MockTransport(respond)) as h:
        with pytest.raises(exception):
            if operation == "project_create":
                h.projects.create(name="New project")
            elif operation == "card_create":
                h.projects.get("p-0").cards.create(title="New card")
            else:
                h.projects.get("p-0").update(name="New name")
        assert len(writes) == 1
        assert cli.call_count == 2


def test_create_and_rename_validate_arguments_without_writing():
    def respond(request):
        assert request.method == "GET"
        return ok(project_payload())

    with holder_for(respond) as h:
        project = h.projects.get("p-0")
        for kwargs in ({"name": None}, {"name": "P", "root_path": b"/p"}):
            with pytest.raises(TypeError):
                h.projects.create(**kwargs)
        with pytest.raises(ValueError):
            h.projects.create(name="P", privacy_mode="unknown")
        with pytest.raises(TypeError):
            project.update(name=None)
        for kwargs in ({"title": None}, {"title": "C", "content": None}):
            with pytest.raises(TypeError):
                project.cards.create(**kwargs)


def test_lazy_projects_pages_cache_queries_indexing_and_close():
    requests = []

    def respond(request):
        requests.append(request)
        assert request.headers["Authorization"] == "Bearer secret-token"
        if (
            request.url.path.startswith("/projects/")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload(7))
        offset = int(request.url.params["offset"])
        assert request.url.params["limit"] == "100"
        return ok([project_payload(i) for i in range(offset, min(offset + 100, 205))])

    h = holder_for(respond)
    with pytest.raises(ClosedError):
        next(iter(h))
    with h:
        assert requests == []
        filtered = h.projects.filter(name="Thing").filter(updated_after=10)
        assert requests == []
        assert h.projects[0].id == "p-0"
        assert len(requests) == 1
        assert len(list(h)) == 205
        assert len(requests) == 3
        assert len(list(h.projects)) == 205
        assert h.projects[204].id == "p-204"
        assert len(requests) == 3
        assert isinstance(h.projects.get("p-7"), Project)
        assert len(list(filtered)) == 205
        assert requests[-1].url.params["name"] == "Thing"
        assert requests[-1].url.params["updated_after"] == "10"
        assert len(list(filtered.all())) == 205
        h.projects.refresh()
        assert h.projects[0].id == "p-0"
        with pytest.raises(IndexError):
            h.projects[205]
        with pytest.raises(IndexError):
            h.projects[-1]
        with pytest.raises(TypeError):
            h.projects[:2]
        with pytest.raises(TypeError):
            h.projects.filter(unknown=True)
        assert not hasattr(h, "cards")
        assert [row["project_id"] for row in h.list_projects()] == [
            f"p-{i}" for i in range(205)
        ]
        start = len(requests)
        assert len(h.list_projects(
            name="Thing", updated_after=10, updated_before=20, order="name_asc"
        )) == 205
        pages = requests[start:]
        assert [page.url.params["offset"] for page in pages] == ["0", "100", "200"]
        for page in pages:
            assert page.url.params["name"] == "Thing"
            assert page.url.params["updated_after"] == "10"
            assert page.url.params["updated_before"] == "20"
            assert page.url.params["order"] == "name_asc"
        client = h._active().get_httpx_client()
    assert client.is_closed
    with pytest.raises(ClosedError):
        h.projects[0]
    with pytest.raises(ClosedError):
        h.__enter__()


def test_cards_paginate_and_metadata_does_not_fetch_content():
    requests = []

    def respond(request):
        requests.append(request)
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.url.path.startswith("/projects/p-0/cards/"):
            return ok(card_payload(content=True))
        assert request.url.path == "/projects/p-0/cards"
        after = request.url.params.get("cursor")
        start = 0 if after is None else int(after)
        stop = min(start + 200, 401)
        return ok(
            {
                "items": [card_payload(i) for i in range(start, stop)],
                "next_cursor": str(stop) if stop < 401 else None,
            }
        )

    with holder_for(respond) as h:
        project = h.projects.get("p-0")
        cards = list(project.cards)
        assert len(cards) == 401
        assert isinstance(cards[0], Card)
        assert [r.url.params.get("cursor") for r in requests[1:]] == [
            None,
            "200",
            "400",
        ]
        assert len(requests) == 4
        assert cards[0].content == "current body"
        assert cards[0].content == "current body"
        assert len(requests) == 5
        assert cards[0].title == "Card 0"
        with pytest.raises(FrozenInstanceError):
            cards[0].title = "implicit write"
        assert len(list(project.cards)) == 401
        assert len(requests) == 5


def test_scoped_navigation_queries_membership_and_refresh():
    requests = []

    def respond(request):
        requests.append(request)
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.url.path == "/projects/p-0/cards/foreign":
            # A card in another project is not found in this one.
            return failure(404)
        if request.url.path.startswith("/projects/p-0/cards/"):
            return ok(card_payload(content=True))
        return ok({"items": [card_payload()], "next_cursor": None})

    with holder_for(respond) as h:
        project = h.projects.get("p-0")
        tagged = project.cards.filter(tag="research").filter(tag="other")
        assert tagged[0].id == "c-0000"
        assert requests[-1].url.params["tag"] == "other"
        assert "cursor" not in requests[-1].url.params
        card = project.cards.roots()[0]
        assert requests[-1].url.params["parent"] == "roots"
        assert card.children[0].id == "c-0000"
        assert requests[-1].url.params["parent"] == card.id
        with pytest.raises(NotFoundError):
            project.cards.get("foreign")
        assert tagged.roots()[0].id == card.id
        assert requests[-1].url.params["tag"] == "other"
        assert requests[-1].url.params["parent"] == "roots"
        assert project.cards.roots().filter(tag="research")[0].id == card.id
        assert requests[-1].url.params["tag"] == "research"
        assert requests[-1].url.params["parent"] == "roots"
        project.refresh()
        card.refresh()
        assert card.content == "current body"


def test_update_sends_only_what_changes_and_refreshes_after_write():
    requests = []
    title = "Original"

    def respond(request):
        nonlocal title
        requests.append(request)
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.method == "PATCH":
            # The daemon keeps what is left out, so the content is not sent back.
            # The revision it was read at lets the daemon merge a change made since.
            assert json.loads(request.content) == {
                "title": "Better",
                "base_revision": "a" * 40,
                "overwrite": False,
            }
            title = "Better"
            return ok({**card_payload(content=True), "title": title})
        return ok({**card_payload(content=True), "title": title})

    with holder_for(respond) as h:
        card = h.projects.get("p-0").cards.get("c-0000")
        requests.clear()
        assert card.update(title="Better") is card
        assert [r.method for r in requests] == ["PATCH", "GET"]
        assert card.title == "Better"
        with pytest.raises(TypeError):
            card.update()
        with pytest.raises(TypeError):
            card.update(content=None)


def test_title_update_of_a_listed_card_refuses_a_title_changed_elsewhere():
    writes = []
    title = "Card 0"

    def respond(request):
        if "/cards" not in request.url.path:
            return ok(project_payload())
        if request.method == "PATCH":
            writes.append(json.loads(request.content))
        elif request.url.path.endswith("/cards"):
            return ok({"items": [card_payload()], "next_cursor": None})
        return ok({**card_payload(content=True), "title": title})

    with holder_for(respond) as h:
        card = next(iter(h.projects.get("p-0").cards))
        title = "Renamed elsewhere"
        with pytest.raises(APIError) as clash:
            card.update(title=card.title + "!")
        assert clash.value.status == 409
        assert writes == []
        # Read again, the new title is there to build on.
        card.refresh().update(title=card.title + "!")
        assert writes == [
            {
                "title": "Renamed elsewhere!",
                "base_revision": "a" * 40,
                "overwrite": False,
            }
        ]


def test_content_only_update_preserves_omitted_title():
    def respond(request):
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.method == "PATCH":
            assert json.loads(request.content)["content"] == "replacement"
            assert "title" not in json.loads(request.content)
            return ok(card_payload(content=True))
        return ok(card_payload(content=True))

    with holder_for(respond) as h:
        h.projects.get("p-0").cards.get("c-0000").update(content="replacement")


@pytest.mark.parametrize(
    "status,error",
    [
        (401, AuthenticationError),
        (404, NotFoundError),
        (400, APIError),
        (503, APIError),
    ],
)
def test_api_errors(status, error):
    with holder_for(lambda request: failure(status)) as h:
        with pytest.raises(error) as caught:
            h.projects.get("missing")
        assert caught.value.status == status
        assert caught.value.code == "failure"
        assert caught.value.message == "Request failed"


def test_protocol_empty_and_transport_errors():
    with holder_for(lambda request: ok([])) as h:
        assert list(h.projects) == []
        with pytest.raises(IndexError):
            h.projects[0]
    with (
        holder_for(lambda request: httpx.Response(200, text="not JSON")) as h,
        pytest.raises(ProtocolError),
    ):
        h.projects.get("p")

    def offline(request):
        raise httpx.ConnectError("token=secret-token", request=request)

    with holder_for(offline) as h:
        with pytest.raises(ConnectionError) as caught:
            h.projects.get("p")
        assert "secret-token" not in str(caught.value)


def mock_cli(monkeypatch, result=None):
    runner = Mock(
        side_effect=lambda command, **kwargs: subprocess.CompletedProcess(
            command,
            0,
            "credential\n"
            if command[1] == "token"
            else json.dumps(
                result or {"ok": True, "daemon": {"url": "http://holder.test"}}
            ),
        )
    )
    monkeypatch.setattr("holder.client.subprocess.run", runner)
    return runner


def test_local_discovery_and_read_credential_refresh(monkeypatch):
    cli = mock_cli(monkeypatch)
    requests = []

    def respond(request):
        requests.append(request)
        return failure(401) if len(requests) == 1 else ok(project_payload())

    with Holder(
        transport=httpx.MockTransport(respond), holderctl="/test/holderctl"
    ) as h:
        assert "credential" not in repr(h)
        assert h.projects.get("p-0").name == "Project 0"
        assert len(requests) == 2
        assert cli.call_count == 4
        assert cli.call_args_list[0].args[0] == [
            "/test/holderctl",
            "ensure",
            "--json",
            "--api-min",
            "0.1",
            "--api-max-exclusive",
            "1.0",
        ]


def test_asset_download_refreshes_local_credentials(monkeypatch, tmp_path):
    cli = mock_cli(monkeypatch)
    requests = []

    def respond(request):
        requests.append(request)
        return failure(401) if len(requests) == 1 else httpx.Response(200, content=b"asset")

    destination = tmp_path / "file.txt"
    with Holder(transport=httpx.MockTransport(respond)) as session:
        assert session.download_asset_to("resource", "asset", destination) == destination
    assert destination.read_bytes() == b"asset"
    assert len(requests) == 2
    assert cli.call_count == 4


def test_no_retry_of_write_or_explicit_credentials(monkeypatch):
    cli = mock_cli(monkeypatch)
    writes = []

    def respond(request):
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.method == "PATCH":
            writes.append(request)
            return failure(401)
        return ok(card_payload(content=True))

    with Holder(transport=httpx.MockTransport(respond)) as h:
        with pytest.raises(AuthenticationError):
            h.projects.get("p-0").cards.get("c-0000").update(title="Better")
        assert len(writes) == 1
        assert cli.call_count == 2
    cli.reset_mock()
    with holder_for(lambda request: failure(401)) as h:
        with pytest.raises(AuthenticationError):
            h.projects.get("p")
        cli.assert_not_called()


@pytest.mark.parametrize(
    "failure_mode", ["missing", "timeout", "exit", "json", "details", "empty_token"]
)
def test_discovery_errors_do_not_expose_credentials(monkeypatch, failure_mode):
    def run(command, **kwargs):
        if failure_mode == "missing":
            raise FileNotFoundError("secret-token")
        if failure_mode == "timeout":
            raise subprocess.TimeoutExpired(command, 65, output="secret-token")
        result = {"ok": True, "daemon": {"url": "http://holder.test"}}
        text = (
            "secret-token"
            if failure_mode == "json"
            else json.dumps({} if failure_mode == "details" else result)
        )
        return subprocess.CompletedProcess(
            command,
            1 if failure_mode == "exit" else 0,
            "" if command[1] == "token" else text,
            "secret-token",
        )

    monkeypatch.setattr("holder.client.subprocess.run", run)
    with pytest.raises(ConnectionError) as caught, Holder():
        pass
    assert "secret-token" not in str(caught.value)


def test_url_and_token_are_a_pair():
    with pytest.raises(ValueError):
        Holder(url="http://remote")
    with pytest.raises(ValueError):
        Holder(token="secret-token")


def test_independent_iterators_and_refresh_invalidates_active_iteration():
    requests = []

    def respond(request):
        requests.append(request)
        return ok([project_payload(0), project_payload(1)])

    with holder_for(respond) as h:
        first, second = iter(h), iter(h)
        assert next(first).id == "p-0"
        assert next(second).id == "p-0"
        assert next(first).id == "p-1"
        assert next(second).id == "p-1"
        assert len(requests) == 1
        h.projects.refresh()
        with pytest.raises(RuntimeError, match="refreshed"):
            next(first)
        assert h.projects[0].id == "p-0"
        assert len(requests) == 2


def test_foreign_card_listing_is_rejected_before_caching():
    def respond(request):
        return (
            ok(project_payload())
            if request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
            else ok(
                {"items": [card_payload(project_id="foreign")], "next_cursor": None}
            )
        )

    with (
        holder_for(respond) as h,
        pytest.raises(ProtocolError, match="another project"),
    ):
        h.projects.get("p-0").cards[0]


def test_update_names_the_cards_project_and_reports_a_missing_card():
    writes = []

    def respond(request):
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.method == "PATCH":
            writes.append(request)
            return failure(404)
        return ok(card_payload(content=True))

    with holder_for(respond) as h:
        card = h.projects.get("p-0").cards.get("c-0000")
        with pytest.raises(NotFoundError):
            card.update(title="Gone")
        assert [w.url.path for w in writes] == ["/projects/p-0/cards/c-0000"]


def test_title_update_preserves_body_changed_since_card_was_loaded():
    current_body = "old body"

    def respond(request):
        nonlocal current_body
        if (
            request.url.path.startswith("/projects")
            and "/cards" not in request.url.path
        ):
            return ok(project_payload())
        if request.method == "PATCH":
            # Only the title is sent, so a body changed elsewhere is not overwritten.
            assert "content" not in json.loads(request.content)
            return ok({**card_payload(content=True), "content": current_body})
        return ok({**card_payload(content=True), "content": current_body})

    with holder_for(respond) as h:
        card = h.projects.get("p-0").cards.get("c-0000")
        assert card.content == "old body"
        current_body = "new body"
        card.update(title="Better")
        assert card.content == "new body"


def test_local_restart_updates_origin_and_credentials_without_reopening_transport(
    monkeypatch,
):
    results = iter(
        [
            {"ok": True, "daemon": {"url": "http://old.test"}},
            "old-token",
            {"ok": True, "daemon": {"url": "http://new.test"}},
            "new-token",
        ]
    )

    def run(command, **kwargs):
        value = next(results)
        return subprocess.CompletedProcess(
            command, 0, value if isinstance(value, str) else json.dumps(value)
        )

    monkeypatch.setattr("holder.client.subprocess.run", run)

    class Transport(httpx.MockTransport):
        closed = False

        def close(self):
            self.closed = True

    def respond(request):
        assert not transport.closed
        if request.url.host == "old.test":
            assert request.headers["Authorization"] == "Bearer old-token"
            return failure(401)
        assert request.url.host == "new.test"
        assert request.headers["Authorization"] == "Bearer new-token"
        return ok(project_payload())

    transport = Transport(respond)
    with Holder(transport=transport) as h:
        assert h.projects.get("p-0").id == "p-0"
    assert transport.closed


@pytest.mark.parametrize("query_kind", ["tag", "roots", "children"])
def test_filtered_card_collections_follow_continuation(query_kind):
    requests = []

    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        if request.url.path == "/projects/p-0/cards/c-0000":
            return ok(card_payload(content=True))
        assert request.url.path == "/projects/p-0/cards"
        requests.append(request)
        assert request.url.params["tag"] == "research"
        assert request.url.params["order"] == (
            "card_id_asc" if query_kind == "tag" else "sort_key_asc"
        )
        if query_kind == "roots":
            assert request.url.params["parent"] == "roots"
        elif query_kind == "children":
            assert request.url.params["parent"] == "c-0000"
        cursor = request.url.params.get("cursor")
        return ok(
            {
                "items": [card_payload(0 if cursor is None else 1)],
                "next_cursor": "continuation" if cursor is None else None,
            }
        )

    with holder_for(respond) as h:
        project = h.projects.get("p-0")
        query = project.cards
        if query_kind == "roots":
            query = query.roots()
        elif query_kind == "children":
            query = query.get("c-0000").children
        assert [card.id for card in query.filter(tag="research")] == [
            "c-0000",
            "c-0001",
        ]
        assert len(requests) == 2
        assert requests[1].url.params["cursor"] == "continuation"


@pytest.mark.parametrize(
    "items,cursor", [([], "more"), ([card_payload()], ""), ([card_payload()], "same")]
)
def test_invalid_card_continuation_is_rejected(items, cursor):
    def respond(request):
        if request.url.path == "/projects/p-0":
            return ok(project_payload())
        return ok({"items": items, "next_cursor": cursor})

    with holder_for(respond) as h:
        collection = h.projects.get("p-0").cards
        if cursor == "same":
            collection._next = "same"
        with pytest.raises(ProtocolError, match="did not advance"):
            list(collection)


def test_card_record_export_follows_pages_lazily():
    cursors = []

    def respond(request):
        assert request.url.path == "/projects/p-0/cards"
        assert request.url.params["include_content"] == "true"
        assert request.url.params["order"] == "card_id_asc"
        cursor = request.url.params.get("cursor")
        cursors.append(cursor)
        return ok(
            {
                "items": [listed_card_payload(len(cursors))],
                "next_cursor": "page-two" if cursor is None else None,
            }
        )

    with holder_for(respond) as session:
        records = iter_card_records(session.card_operations, "p-0", include_content=True)
        assert cursors == []
        first = next(records)
        assert cursors == [None]
        (second,) = records

    assert cursors == [None, "page-two"]
    assert first["card_id"] != second["card_id"]
    assert first["content"] == second["content"] == "current body"


def test_card_record_export_rejects_repeated_cursor():
    def respond(request):
        assert request.url.params["include_content"] == "false"
        return ok({"items": [card_payload()], "next_cursor": "stuck"})

    with holder_for(respond) as session, pytest.raises(ProtocolError, match="did not advance"):
        list(iter_card_records(session.card_operations, "p-0"))


def test_card_export_batches_fill_across_pages_and_keep_filters():
    cursors = []

    def respond(request):
        query = request.url.params
        assert query["parent"] == "p-1"
        assert query["tag"] == "research"
        assert query["order"] == "sort_key_asc"
        assert query["limit"] == "2"
        assert query["include_content"] == "true"
        cursors.append(query.get("cursor"))
        index = len(cursors)
        return ok({
            "items": [listed_card_payload(index)],
            "next_cursor": f"page-{index + 1}" if index < 3 else None,
        })

    with holder_for(respond) as session:
        batches = iter_card_batches(
            session.card_operations, "p-0", batch_size=2, parent="p-1", tag="research",
            order="sort_key_asc", include_content=True,
        )
        assert cursors == []
        first = next(batches)
        assert cursors == [None, "page-2"]
        (last,) = batches

    assert cursors == [None, "page-2", "page-3"]
    assert [record["card_id"] for record in first + last] == [
        card_payload(index)["card_id"] for index in range(1, 4)
    ]
    assert all(record["content"] == "current body" for record in first + last)


@pytest.mark.parametrize(("size", "error"), [(0, ValueError), (-1, ValueError), (True, TypeError)])
def test_card_export_batches_reject_invalid_size(size, error):
    with (
        holder_for(lambda request: pytest.fail("Unexpected request")) as session,
        pytest.raises(error, match="batch_size must be a positive integer"),
    ):
        list(iter_card_batches(session.card_operations, "p-0", batch_size=size))


def test_card_export_batches_accept_a_large_size_without_preallocating():
    def respond(request):
        assert request.url.params["limit"] == "1000"
        return ok({"items": [card_payload()], "next_cursor": None})

    with holder_for(respond) as session:
        (batch,) = iter_card_batches(session.card_operations, "p-0", batch_size=2**64)

    assert isinstance(batch, list)
    assert len(batch) == 1


@pytest.mark.parametrize(
    ("failure", "message"),
    [
        (ModuleNotFoundError(name="holder._embedded._native"), "Install a compatible native wheel"),
        (ImportError("missing shared library"), "bundled Holder extension failed to load"),
    ],
)
def test_open_workspace_requires_the_bundled_extension(monkeypatch, tmp_path, failure, message):
    load = Mock(side_effect=failure)
    monkeypatch.setattr("holder.cards.import_module", load)
    path = tmp_path / "workspace"

    with pytest.raises(EmbeddedUnavailableError, match=message), open_workspace(path):
        pytest.fail("Workspace opened without a bundled extension")

    load.assert_called_once_with("holder._embedded._native")
    assert not path.exists()


def test_open_session_prefers_local_daemon(monkeypatch, tmp_path):
    cli = mock_cli(monkeypatch)
    fallback = tmp_path / "private"
    transport = httpx.MockTransport(lambda request: ok([project_payload(0)]))
    with open_session(fallback_workspace=fallback, transport=transport) as session:
        assert session.list_projects()[0]["project_id"] == "p-0"
    assert cli.call_count == 2
    assert not fallback.exists()


@pytest.mark.parametrize("xdg_data_home", ["absolute", "relative"])
def test_embedded_rejects_desktop_profile_without_daemon(monkeypatch, tmp_path, xdg_data_home):
    home = tmp_path / "home"
    monkeypatch.setenv("HOME", str(home))
    if xdg_data_home == "absolute":
        data_home = tmp_path / "xdg-data"
        monkeypatch.setenv("XDG_DATA_HOME", str(data_home))
    else:
        data_home = home / ".local" / "share"
        monkeypatch.setenv("XDG_DATA_HOME", "relative-data")

    profile = data_home / "holder"
    with pytest.raises(ValueError, match="desktop Holder profile"), open_workspace(profile):
        pass
    assert not profile.exists()


def test_embedded_rejects_symlink_to_desktop_profile(monkeypatch, tmp_path):
    monkeypatch.setenv("XDG_DATA_HOME", str(tmp_path))
    profile = tmp_path / "holder"
    profile.mkdir()
    alias = tmp_path / "alias"
    alias.symlink_to(profile, target_is_directory=True)

    with pytest.raises(ValueError, match="desktop Holder profile"), open_workspace(alias):
        pass
    assert not (profile / "server").exists()


def test_embedded_rejects_existing_daemon_profile_outside_current_data_home(monkeypatch, tmp_path):
    monkeypatch.setenv("XDG_DATA_HOME", str(tmp_path / "current"))
    profile = tmp_path / "previous" / "holder"
    server_dir = profile / "server"
    server_dir.mkdir(parents=True)
    (server_dir / "holder.json").write_text("{}")

    with pytest.raises(ValueError, match="desktop Holder profile"), open_workspace(profile):
        pass
    assert not (server_dir / "holder.db").exists()


@pytest.mark.parametrize("unavailable", [FileNotFoundError(), 14])
def test_open_session_uses_private_workspace_when_local_daemon_is_missing(
    monkeypatch, tmp_path, unavailable
):
    runner = Mock(
        side_effect=unavailable if isinstance(unavailable, OSError) else None,
        return_value=subprocess.CompletedProcess([], 14, ""),
    )
    monkeypatch.setattr("holder.client.subprocess.run", runner)
    workspace = object()
    open_private = Mock(return_value=nullcontext(workspace))
    monkeypatch.setattr("holder.client.open_workspace", open_private)
    with pytest.raises(DaemonUnavailableError), open_session():
        pass
    with open_session(fallback_workspace=tmp_path) as session:
        assert session is workspace
    open_private.assert_called_once_with(tmp_path)


@pytest.mark.parametrize("exit_code", [10, 12, 13])
def test_open_session_surfaces_daemon_discovery_failures(monkeypatch, tmp_path, exit_code):
    runner = Mock(return_value=subprocess.CompletedProcess([], exit_code, ""))
    monkeypatch.setattr("holder.client.subprocess.run", runner)
    fallback = tmp_path / "private"
    with pytest.raises(ConnectionError, match=f"exit {exit_code}"), open_session(
        fallback_workspace=fallback
    ):
        pass
    assert not fallback.exists()


def test_open_session_surfaces_explicit_http_failures(monkeypatch, tmp_path):
    cli = mock_cli(monkeypatch)
    fallback = tmp_path / "private"
    transport = httpx.MockTransport(lambda request: failure(401))
    with open_session(
        url="http://holder.test",
        token="credential",
        fallback_workspace=fallback,
        transport=transport,
    ) as session, pytest.raises(AuthenticationError):
        session.list_projects()
    cli.assert_not_called()
    assert not fallback.exists()


def test_open_session_does_not_switch_after_entering(monkeypatch, tmp_path):
    mock_cli(monkeypatch)
    fallback = tmp_path / "private"
    with pytest.raises(DaemonUnavailableError, match="operation failed"), open_session(
        fallback_workspace=fallback
    ):
        raise DaemonUnavailableError("operation failed")
    assert not fallback.exists()
