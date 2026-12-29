"""Reopen embedded workspaces repeatedly, keeping the raw files if SQLite reports a fault.

See https://github.com/HolderTeam/holder/issues/137. Do not add retries, sleeps or repairs here:
they would hide the intermittent failure that this test looks for.
"""

import ctypes
import hashlib
import json
import os
import platform
import shutil
import sys
import tempfile
import time
import traceback
from importlib.util import find_spec
from pathlib import Path

import pytest

from holder import open_workspace

CYCLES = 200
# Start no more cycles after this, so that a slow runner does not hold up CI.
TIME_LIMIT_SECONDS = 45
# A pass with fewer cycles than this says little about an intermittent failure.
FEW_CYCLES = 50


@pytest.fixture
def embedded(monkeypatch):
    spec = find_spec("holder._embedded._native")
    if spec is None:
        pytest.skip("Requires an embedded Holder build")
    # Core then prints SQLite's version, its error log with extended codes, and each close result.
    monkeypatch.setenv("HOLDER_SQLITE_TRACE", "1")
    return Path(spec.origin)


def loaded_windows_modules():
    from ctypes import wintypes

    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.GetCurrentProcess.restype = wintypes.HANDLE
    enumerate_modules = kernel.K32EnumProcessModules
    enumerate_modules.argtypes = [
        wintypes.HANDLE,
        ctypes.POINTER(wintypes.HMODULE),
        wintypes.DWORD,
        ctypes.POINTER(wintypes.DWORD),
    ]
    module_path = kernel.GetModuleFileNameW
    module_path.argtypes = [wintypes.HMODULE, wintypes.LPWSTR, wintypes.DWORD]

    modules = (wintypes.HMODULE * 4096)()
    needed = wintypes.DWORD()
    if not enumerate_modules(
        kernel.GetCurrentProcess(), modules, ctypes.sizeof(modules), ctypes.byref(needed)
    ):
        raise ctypes.WinError(ctypes.get_last_error())
    count = min(needed.value // ctypes.sizeof(wintypes.HMODULE), len(modules))
    buffer = ctypes.create_unicode_buffer(32768)
    result = []
    for module in modules[:count]:
        if not module_path(module, buffer, len(buffer)):
            result.append({"error": str(ctypes.WinError(ctypes.get_last_error()))})
            continue
        entry = {"path": buffer.value}
        try:
            with open(buffer.value, "rb") as stream:
                entry["sha256"] = hashlib.file_digest(stream, "sha256").hexdigest()
        except OSError as error:
            entry["error"] = str(error)
        result.append(entry)
    return result


def save_evidence(root, workspace, native, trace, details):
    """Copy the files as they are. Never open the database: SQLite could change it."""
    root.mkdir(parents=True, exist_ok=True)
    evidence = Path(tempfile.mkdtemp(prefix="reopen-", dir=root))
    (evidence / "traceback.txt").write_text(traceback.format_exc(), encoding="utf-8")
    (evidence / "sqlite-trace.txt").write_text(trace, encoding="utf-8")

    errors = []
    server = evidence / "server"
    server.mkdir()
    # Try every file, even if copying one fails.
    for name in ("holder.db", "holder.db-wal", "holder.db-shm"):
        try:
            shutil.copyfile(workspace / "server" / name, server / name)
        except OSError as error:
            errors.append(f"{name}: {error}")
    # Opening a corrupt database moves it to database-backups and rebuilds it.
    for source, target in (
        (workspace / "server" / "database-backups", server / "database-backups"),
        (workspace / "projects", evidence / "projects"),
    ):
        if source.exists():
            try:
                shutil.copytree(source, target)
            except OSError as error:
                errors.append(f"{source.name}: {error}")

    build = native.with_name("_core_build.json")
    if build.is_file():
        shutil.copyfile(build, evidence / build.name)
    identity = {
        **details,
        "source": os.environ.get("GITHUB_SHA"),
        "python": sys.version,
        "platform": platform.platform(),
        "machine": platform.machine(),
        "native": str(native),
        "core_build_found": build.is_file(),
        "copy_errors": errors,
    }
    if sys.platform == "win32":
        try:
            identity["loaded_modules"] = loaded_windows_modules()
        except OSError as error:
            identity["module_error"] = str(error)
    (evidence / "identity.json").write_text(json.dumps(identity, indent=2), encoding="utf-8")
    return evidence


def reopen_cycle(workspace, opened, before_restore=None):
    def reopen():
        session = open_workspace(workspace).__enter__()
        opened.append(session)
        # Core repairs a corrupt database on opening, which would otherwise hide the failure.
        assert not (workspace / "server" / "database-backups").exists(), (
            "Holder rebuilt the database when opening the workspace"
        )
        return session

    session = reopen()
    project = session.projects.create(name="Reopen")
    saved = project.cards.create(title="Saved", content="Retained body")
    other = project.cards.create(title="Other", content="Original body")
    saved.trash()
    session.close()

    session = reopen()
    project = session.projects.get(project.id)
    (item,) = project.trash
    assert item.id == saved.id
    if before_restore:
        before_restore()
    item.restore()
    project.cards.get(other.id).update(content="Changed body")
    session.close()

    session = reopen()
    project = session.projects.get(project.id)
    assert list(project.trash) == []
    assert project.cards.get(saved.id).content.splitlines()[0] == "Retained body"
    assert project.cards.get(other.id).content.splitlines()[0] == "Changed body"
    session.close()


def run_cycle(workspace, native, evidence_root, capfd, details, before_restore=None):
    opened = []
    try:
        reopen_cycle(workspace, opened, before_restore)
    except Exception:
        # The failing workspace is still open here: closing it would checkpoint and remove the WAL.
        output, trace = capfd.readouterr()
        try:
            evidence = save_evidence(evidence_root, workspace, native, trace, details)
            message = f"Saved SQLite evidence in {evidence}"
        except Exception:  # noqa: BLE001 - Report the original failure whatever happens here.
            message = f"Saving SQLite evidence failed:\n{traceback.format_exc()}"
        # Put the output back for pytest's own report.
        print(output, end="")
        print(trace + message, file=sys.stderr)
        raise
    finally:
        for session in opened:
            session.close()


def test_repeated_reopen_keeps_database_intact(embedded, tmp_path, capfd, request):
    evidence_root = Path(os.environ.get("HOLDER_SQLITE_EVIDENCE") or tmp_path / "evidence")
    started = time.monotonic()
    completed = 0
    while completed < CYCLES and time.monotonic() - started < TIME_LIMIT_SECONDS:
        details = {
            "test": request.node.nodeid,
            "test_order": [item.nodeid for item in request.session.items],
            "completed_cycles": completed,
        }
        run_cycle(tmp_path / str(completed), embedded, evidence_root, capfd, details)
        completed += 1
    summary = f"Completed {completed} reopen cycles in {time.monotonic() - started:.1f} s"
    with capfd.disabled():
        print(f"\n{summary}")
        if completed < FEW_CYCLES:
            prefix = "::warning::" if os.environ.get("GITHUB_ACTIONS") == "true" else "Warning: "
            print(f"{prefix}{summary}. This pass is weak evidence about issue 137.")


def test_failure_saves_evidence_before_closing(embedded, tmp_path, capfd):
    workspace = tmp_path / "workspace"
    database = workspace / "server" / "holder.db"

    def corrupt():
        # Import this only once core has loaded its own SQLite. An extension built without renamed
        # DLLs would otherwise use Python's sqlite3.dll.
        import sqlite3

        connection = sqlite3.connect(database)
        try:
            (version,) = connection.execute("PRAGMA schema_version").fetchone()
            connection.execute("PRAGMA writable_schema = ON")
            connection.execute("UPDATE sqlite_master SET rootpage = 999999 WHERE name = 'cards'")
            # Make Holder's open connection read the damaged schema.
            connection.execute(f"PRAGMA schema_version = {version + 1}")
            connection.commit()
        finally:
            connection.close()

    # Keep this deliberate failure out of HOLDER_SQLITE_EVIDENCE, which CI uploads.
    root = tmp_path / "evidence"
    with pytest.raises(Exception, match="malformed"):
        run_cycle(workspace, embedded, root, capfd, {"test": "deliberate"}, corrupt)

    (evidence,) = root.iterdir()
    assert "malformed" in (evidence / "traceback.txt").read_text(encoding="utf-8")
    trace = (evidence / "sqlite-trace.txt").read_text(encoding="utf-8")
    assert "Holder SQLite log: primary=11 extended=11" in trace
    assert " close=0 " in trace
    # A non-empty WAL shows that the copy was made while the workspace was open.
    for name in ("holder.db", "holder.db-wal", "holder.db-shm"):
        assert (evidence / "server" / name).stat().st_size > 0, name
    assert list((evidence / "projects").rglob("*.md"))
    identity = json.loads((evidence / "identity.json").read_text(encoding="utf-8"))
    assert identity["copy_errors"] == []
    assert identity["python"] == sys.version
    if embedded.with_name("_core_build.json").is_file():
        assert (evidence / "_core_build.json").is_file()
    if sys.platform == "win32":
        modules = {
            os.path.normcase(module["path"]): module.get("sha256")
            for module in identity["loaded_modules"]
            if "path" in module
        }
        assert modules[os.path.normcase(embedded)]
        assert any("sqlite3" in os.path.basename(path) for path in modules)
