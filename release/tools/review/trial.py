#!/usr/bin/env python3
"""Run a command or a shell with a real Holder of its own, for trying things by hand.

Its projects, settings and keys are in a new folder, so your own Holder isn't touched. That folder is
deleted at the end, unless you say --keep. Build what join.sh put together with test.sh first.

  trial.py                          a shell, in which holderctl works
  trial.py holderctl projects       one command
  trial.py --desktop                the desktop app

For curl, $HOLDER_URL and $HOLDER_TOKEN are set. For a script, or for two devices that share a
project, use Device below, as example-two-devices.py does.
"""

import argparse
import contextlib
import json
import os
import shutil
import signal
import stat
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

from review import BASE

TREE = BASE / "tree"
DAEMON = Path(os.environ.get("HOLDER_TRIAL_BUILD", TREE / "build-daemon"))
WINDOWS = os.name == "nt"
KEEP = bool(os.environ.get("HOLDER_TRIAL_KEEP"))


class Refused(Exception):
    """The daemon answered with an error."""

    def __init__(self, status: int, answer: str):
        super().__init__(f"{status} {answer}")
        self.status = status


class Device:
    """A computer of its own, as far as Holder can tell. Two of them can share a project."""

    def __init__(self, name: str = "device"):
        self.name = name
        self.process: subprocess.Popen | None = None
        self.url = self.token = ""

    def __enter__(self) -> "Device":
        if not shutil.which("holderd", path=str(DAEMON)):
            sys.exit(f"No daemon in {DAEMON}. Build it with test.sh or test-windows.ps1 first.")
        self.folder = Path(tempfile.mkdtemp(prefix=f"holder-trial-{self.name}-"))
        # A setting of yours, such as where your projects are, must not reach this one.
        self.environment = {
            name: value for name, value in os.environ.items()
            if not name.startswith(("HOLDER_", "XDG_")) or name == "XDG_SESSION_TYPE"
        }
        for variable, place in {
            "HOME": "home", "XDG_DATA_HOME": "data", "XDG_CONFIG_HOME": "config",
            "XDG_STATE_HOME": "state", "XDG_CACHE_HOME": "cache",
            "XDG_RUNTIME_DIR": "run", "HOLDER_PROJECTS_ROOT": "projects", "HOLDER_TEST_KEYSTORE_DIR": "keys",
        }.items():
            (self.folder / place).mkdir(mode=0o700)
            self.environment[variable] = str(self.folder / place)
        if WINDOWS:  # Git looks in all of these for your settings.
            home = self.folder / "home"
            self.environment |= {"USERPROFILE": str(home), "HOMEDRIVE": home.drive, "HOMEPATH": str(home)[2:]}
        # Your screen is found by its full name, as it isn't in this device's runtime folder.
        if (screen := os.environ.get("WAYLAND_DISPLAY")) and "XDG_RUNTIME_DIR" in os.environ:
            self.environment["WAYLAND_DISPLAY"] = str(Path(os.environ["XDG_RUNTIME_DIR"]) / screen)
        self.environment["PATH"] = f"{DAEMON}{os.pathsep}{os.environ['PATH']}"
        self.environment["GSETTINGS_BACKEND"] = "memory"
        try:
            self.start()
        except BaseException:
            self.__exit__()
            raise
        return self

    def __exit__(self, *_) -> None:
        self.stop()
        if KEEP:
            print(f"Kept {self.name}: {self.folder}", file=sys.stderr)
        else:
            if WINDOWS:  # It doesn't delete files that are read-only, as Git's are.
                for file in self.folder.rglob("*"):
                    with contextlib.suppress(OSError):
                        file.chmod(stat.S_IWRITE)
            shutil.rmtree(self.folder, ignore_errors=True)

    @property
    def log(self) -> Path:
        return self.folder / "holderd.log"

    def start(self) -> None:
        info = self.folder / "data/holder/server/holder.json"
        info.unlink(missing_ok=True)
        with self.log.open("a") as log:
            self.process = subprocess.Popen(
                [DAEMON / "holderd", "--bind", "127.0.0.1", "--port", "0"],
                env=self.environment, cwd=TREE / "daemon" if (TREE / "daemon").exists() else DAEMON,
                stdout=log, stderr=log, start_new_session=True,
                creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if WINDOWS else 0,
            )
        until = time.monotonic() + 30
        while time.monotonic() < until and self.process.poll() is None:
            try:
                server = json.loads(info.read_text())
                self.url = f"http://127.0.0.1:{server['port']}"
                self.token = server["auth_token"]
                self.api("GET", "/health")
                break
            except (OSError, ValueError, KeyError):
                time.sleep(0.05)
        else:
            raise RuntimeError(f"{self.name} didn't start:\n{self.log.read_text(errors='replace')[-2000:]}")
        self.environment |= {"HOLDER_URL": self.url, "HOLDER_TOKEN": self.token}

    def stop(self) -> None:
        if self.process and self.process.poll() is None:
            if WINDOWS:  # There, terminate() would kill it.
                self.process.send_signal(signal.CTRL_BREAK_EVENT)
            else:
                self.process.terminate()
            try:
                self.process.wait(timeout=30)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
                print(f"{self.name} didn't stop within 30 seconds, so it was killed.", file=sys.stderr)
        self.process = None

    def lose_database(self) -> None:
        """Start again without the database. The files are what counts, so everything must come back."""
        self.stop()
        for file in (self.folder / "data/holder/server").glob("holder.db*"):
            file.unlink()
        self.start()

    def api(self, method: str, path: str, body=None):
        """What the daemon answers to a request, without the envelope around it."""
        request = urllib.request.Request(
            self.url + path, method=method, data=None if body is None else json.dumps(body).encode(),
            headers={"Authorization": f"Bearer {self.token}", "Content-Type": "application/json"},
        )
        try:
            with urllib.request.urlopen(request, timeout=120) as answer:
                found = json.loads(answer.read() or b"null")
        except urllib.error.HTTPError as error:
            raise Refused(error.code, error.read().decode(errors="replace")[:1000]) from None
        return found["data"] if isinstance(found, dict) and "data" in found else found

    def run(self, *command: str, answers: str = "") -> subprocess.CompletedProcess:
        """Run a command on this device, such as holderctl. `answers` is what you would type."""
        return subprocess.run(
            self.found(command), env=self.environment, input=answers, capture_output=True, encoding="utf-8",
            timeout=300, check=False,
        )

    def found(self, command) -> list[str]:
        """The command with its program's full name: Windows would look for it on your own PATH."""
        program, *rest = command
        return [shutil.which(program, path=self.environment["PATH"]) or program, *rest]

    def project_folder(self, project_id: str) -> Path:
        """Where the project's files are, for looking at them or damaging one."""
        return Path(self.api("GET", f"/projects/{project_id}")["root_path"])

    def server(self, name: str = "server") -> str:
        """An empty Git repository on this computer, in the place of GitHub."""
        folder = self.folder / f"{name}.git"
        subprocess.run(["git", "init", "--quiet", "--bare", str(folder)], check=True)
        return str(folder)


def main() -> int:
    options = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    options.add_argument("--keep", action="store_true", help="keep the folder, and say where it is")
    options.add_argument("--desktop", action="store_true", help="run the desktop app")
    options.add_argument("command", nargs=argparse.REMAINDER)
    chosen = options.parse_args()
    global KEEP
    KEEP = KEEP or chosen.keep

    with Device("trial") as device:
        command = chosen.command
        if chosen.desktop:
            app = TREE / ("apps/desktop/gtk/build-win/holder-desktop.exe" if WINDOWS else "build-desktop/holder-desktop")
            if not app.exists():
                print("Build it with test.sh or test-windows.ps1 first.", file=sys.stderr)
                return 1
            # A session bus of its own: otherwise your own running Holder would come to the front.
            command = ["dbus-run-session", "--", str(app), *command]
            if WINDOWS:
                command = command[2:]
                msys = os.environ.get("HOLDER_REVIEW_MSYS2", "C:/msys64")
                # First, as the daemon's folder has other libraries with the same names.
                path = f"{Path(msys) / 'ucrt64/bin'}{os.pathsep}{device.environment['PATH']}"
                device.environment |= {
                    "HOLDER_DESKTOP_APPLICATION_ID": "team.holder.Holder.Trial",
                    "DBUS_SESSION_BUS_ADDRESS": "disabled:", "HOLDER_CTL": str(DAEMON / "holderctl.exe"),
                    "PATH": path,
                }
            device.environment["GSETTINGS_SCHEMA_DIR"] = str(app.parent / "data")
        elif not command:
            command = ["powershell", "-NoProfile"] if WINDOWS else [os.environ.get("SHELL", "/bin/sh")]
            print(f"holderctl works here, and has its own Holder. Its files: {device.folder}\n"
                  "Leave with exit.")
        return subprocess.run(device.found(command), env=device.environment, check=False).returncode


if __name__ == "__main__":
    sys.exit(main())
