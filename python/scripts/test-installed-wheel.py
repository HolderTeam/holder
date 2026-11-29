"""Check an installed Holder Python release distribution in isolation."""

import argparse
import importlib.util
import json
import pickle
import sys
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, HTTPServer
from importlib.metadata import distribution
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread
from urllib.parse import urlsplit


def check_portable_http() -> None:
    """Verify the installed client makes an authenticated loopback request."""
    from holder import open_session

    token = "installed-wheel-smoke"
    project = {
        "project_id": "portable-smoke",
        "name": "Portable wheel",
        "root_path": "/portable-smoke",
        "git_remote_url": None,
        "git_provider": None,
        "privacy_mode": "plain",
        "project_key_id": None,
        "created_at": 1,
        "updated_at": 1,
    }
    payload = json.dumps({"ok": True, "data": [project]}).encode()

    class ProjectHandler(BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            if urlsplit(self.path).path != "/projects":
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            if self.headers.get("Authorization") != f"Bearer {token}":
                self.send_error(HTTPStatus.UNAUTHORIZED)
                return
            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

    with HTTPServer(("127.0.0.1", 0), ProjectHandler) as server:
        server.timeout = 5
        worker = Thread(target=server.handle_request, daemon=True)
        worker.start()
        try:
            url = f"http://127.0.0.1:{server.server_port}"
            with open_session(url=url, token=token, timeout=5) as session:
                assert session.list_projects() == [project]
        finally:
            worker.join(timeout=5)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--embedded", action="store_true")
    parser.add_argument("--core-build-type", default="Release")
    parser.add_argument("--repaired-windows", action="store_true")
    args = parser.parse_args()
    assert not args.repaired_windows or (args.embedded and sys.platform == "win32")

    from holder import Holder, open_workspace
    from holder.generated.api.default import get_projects

    installed = distribution("holder-python")
    assert installed.version == args.version, installed.version
    assert installed.metadata["Name"] == "holder-python"
    assert installed.metadata["License-Expression"] == "GPL-3.0-only"
    assert Holder is not None and get_projects is not None
    assert installed.locate_file("holder/py.typed").is_file()
    assert importlib.util.find_spec("holderkit") is None
    assert not {"pandas", "networkx"}.intersection(sys.modules)

    embedded = "holder._embedded._native"
    assert (importlib.util.find_spec(embedded) is not None) == args.embedded
    if args.embedded:
        from holder._embedded import _native

        assert _native.__name__ == embedded
        assert _native.Context.__module__ == _native.HolderError.__module__ == embedded
        error = pickle.loads(pickle.dumps(_native.HolderError("native error")))
        assert type(error) is _native.HolderError and str(error) == "native error"
        assert "holderkit" not in sys.modules
        assert _native.WORKSPACE_BRIDGE_VERSION == 1
        manifest = installed.locate_file("holder/_embedded/_core_build.json")
        core = json.loads(manifest.read_text(encoding="utf-8"))
        assert core["version"] == args.version.split(".post", 1)[0], core
        platform = {"linux": "linux", "darwin": "macos", "win32": "windows"}[sys.platform]
        assert core["platform"] == platform and core["build_type"] == args.core_build_type, core
        if platform == "windows":
            if args.repaired_windows:
                metadata = f"holder_python-{args.version}.dist-info"
                assert installed.locate_file(f"{metadata}/DELVEWHEEL").is_file()
                assert not installed.locate_file("holder/_embedded/.libs").exists()
                libraries = installed.locate_file("holder_python.libs")
                licenses = installed.locate_file(f"{metadata}/licenses/third-party")
                assert (licenses / "microsoft-runtime.txt").is_file()
                licenses /= "vcpkg"
            else:
                libraries = installed.locate_file("holder/_embedded/.libs")
                licenses = installed.locate_file("holder/_embedded/_licenses")
            assert any(libraries.glob("*.dll"))
            assert any(path.is_file() for path in licenses.rglob("*"))
        elif platform == "macos":
            files = installed.files or []
            assert any(path.suffix == ".dylib" for path in files)
            assert any("third-party" in path.parts for path in files)
        with TemporaryDirectory(prefix="holder-installed-wheel-") as temporary:
            directory = Path(temporary)
            private = directory / "private"
            source = directory / "notes-資料.txt"
            payload = b"Attachment from the installed wheel\n"
            source.write_bytes(payload)
            with open_workspace(private) as workspace:
                project = workspace.create_plain_project(name="Installed wheel")
                project_id = project["project_id"]
                card = workspace.card_operations.create_card(
                    project_id, {"title": "Release check", "content": "Saved body"}
                )
                card_id = card["card_id"]
                location = workspace.create_local_storage_location(project_id, name="Local files")
                imported = workspace.import_asset_file(project_id, card_id, source)
                assert imported["link_created"] and not imported["duplicate_reused"]
                current_card = workspace.card_operations.get_card(project_id, card_id)
            with open_workspace(private) as reopened:
                assert reopened.get_project(project_id) == project
                assert reopened.card_operations.get_card(project_id, card_id) == current_card
                assert reopened.list_storage_locations(project_id) == [location]
                (resource,) = reopened.list_card_resources(project_id, card_id)
                assert resource["resource_id"] == imported["resource_id"]
                (asset,) = resource["assets"]
                assert asset["original_filename"] == source.name
                assert asset["asset_id"] == imported["asset_id"]
                destination = directory / "download.txt"
                assert reopened.download_asset_to(
                    resource["resource_id"], asset["asset_id"], destination
                ) == destination
                assert destination.read_bytes() == payload
    else:
        check_portable_http()
    print(f"Installed holder-python {args.version} passed (embedded={args.embedded})")


if __name__ == "__main__":
    main()
