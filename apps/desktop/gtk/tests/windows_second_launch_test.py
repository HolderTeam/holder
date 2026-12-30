"""Starts a packaged Holder twice on Windows. The second must pass the request to the first and close.

GLib does this through gdbus.exe, which it looks for beside its DLL. Without it, each start is a separate
Holder. Run it with the staged directory: windows_second_launch_test.py out/artifacts/windows-desktop
"""

import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

BIN = Path(sys.argv[1]).resolve() / "bin"
SYSTEM = Path(os.environ["SYSTEMROOT"]) / "System32"
# An empty Home, so that this never opens the notes of the person who runs it.
HOME = tempfile.TemporaryDirectory(prefix="holder-second-launch-", ignore_cleanup_errors=True)
FOLDERS = ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA",
           "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME")
# Only the package and Windows itself are on the path, so that MSYS2's own copy can't hide a missing file.
# The other name keeps this away from a Holder that is already open.
ENV = {**os.environ, **dict.fromkeys(FOLDERS, HOME.name), "PATH": f"{BIN};{SYSTEM}", "HOLDER_CTL": "",
       "GSETTINGS_BACKEND": "memory", "HOLDER_DESKTOP_APPLICATION_ID": "team.holder.SecondLaunchTest"}


def buses() -> list[str]:
    command = "Get-Process gdbus -ErrorAction SilentlyContinue | ForEach-Object Path"
    shell = SYSTEM / "WindowsPowerShell/v1.0/powershell.exe"
    return subprocess.run([shell, "-NoProfile", "-Command", command], capture_output=True, text=True).stdout.split("\n")[:-1]


def wait_for(condition, seconds: int) -> bool:
    end = time.monotonic() + seconds
    while not (met := condition()) and time.monotonic() < end:
        time.sleep(0.5)
    return bool(met)


def start() -> subprocess.Popen:
    return subprocess.Popen([BIN / "holder-desktop.exe"], env=ENV)


if not wait_for(lambda: not buses(), 30):
    sys.exit(f"Another program's bus is running: {buses()}")
first = start()
second = None
try:
    if not wait_for(buses, 60):
        sys.exit("Holder started no gdbus.exe")
    if [Path(bus) for bus in buses()] != [BIN / "gdbus.exe"]:
        sys.exit(f"Holder started a gdbus.exe from elsewhere: {buses()}")
    time.sleep(5)
    second = start()
    if not wait_for(lambda: second.poll() is not None, 60):
        sys.exit("The second Holder stayed open")
    if second.returncode != 0:
        sys.exit(f"The second Holder ended with {second.returncode}")
    if first.poll() is not None:
        sys.exit(f"The first Holder ended with {first.returncode}")
finally:
    for process in (first, second):
        if process and process.poll() is None:
            process.kill()
if not wait_for(lambda: not buses(), 30):
    sys.exit("gdbus.exe was left running, which would block an update of Holder")
print("The second Holder passed the request on and closed")
