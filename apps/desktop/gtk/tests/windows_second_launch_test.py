"""Starts a packaged Holder twice on Windows. The second must make the first show its window, and close.

Run it with the staged directory: windows_second_launch_test.py out/artifacts/windows-desktop
"""

import ctypes
import os
import shutil
import subprocess
import sys
import tempfile
import time
from ctypes import wintypes
from pathlib import Path

BIN = Path(sys.argv[1]).resolve() / "bin"
SYSTEM = Path(os.environ["SYSTEMROOT"]) / "System32"
# An empty Home, so that this never opens the notes of the person who runs it.
HOME = tempfile.TemporaryDirectory(prefix="holder-second-launch-", ignore_cleanup_errors=True)
FOLDERS = ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA",
           "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME")
# Only the package and Windows itself are on the path, so that MSYS2 can't hide a missing file.
# The other name keeps this away from a Holder that is already open.
ENV = {**os.environ, **dict.fromkeys(FOLDERS, HOME.name), "PATH": f"{BIN};{SYSTEM}", "HOLDER_CTL": "",
       "GSETTINGS_BACKEND": "memory", "HOLDER_DESKTOP_APPLICATION_ID": "team.holder.SecondLaunchTest"}


USER = ctypes.WinDLL("user32")
MINIMIZE = 6


def window(process: subprocess.Popen) -> int:
    """The process's visible window with a title, or 0."""
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def look(handle, _):
        owner = wintypes.DWORD()
        USER.GetWindowThreadProcessId(wintypes.HWND(handle), ctypes.byref(owner))
        if (owner.value == process.pid and USER.IsWindowVisible(wintypes.HWND(handle))
                and USER.GetWindowTextLengthW(wintypes.HWND(handle))):
            found.append(handle)
        return True

    USER.EnumWindows(look, 0)
    return found[0] if found else 0


def wait_for(condition, seconds: int) -> bool:
    end = time.monotonic() + seconds
    while not (met := condition()) and time.monotonic() < end:
        time.sleep(0.2)
    return bool(met)


def bus_running() -> bool:
    command = [SYSTEM / "tasklist.exe", "/FI", "IMAGENAME eq gdbus.exe", "/NH"]
    return "gdbus.exe" in subprocess.run(command, capture_output=True, text=True, errors="replace").stdout


def start() -> subprocess.Popen:
    return subprocess.Popen([BIN / "holder-desktop.exe"], env=ENV)


# Another program's D-Bus, started with a different home folder. GLib used to wait forever for it.
bus = None
if gdbus := shutil.which("gdbus"):
    # A bus stays for a few seconds after its last program, such as an earlier run of this test.
    if not wait_for(lambda: not bus_running(), 30):
        sys.exit("A gdbus.exe is already running, so this can't start one with a different home folder")
    other = Path(HOME.name) / "other"
    other.mkdir()
    bus = subprocess.Popen([gdbus, "monitor", "--session", "--dest", "org.freedesktop.DBus"],
                           env={**os.environ, "HOME": str(other), "USERPROFILE": str(other)},
                           stdout=subprocess.DEVNULL)
    time.sleep(5)
    if bus.poll() is not None:
        sys.exit("The other program's D-Bus didn't start")
else:
    print("No gdbus here, so another program's D-Bus isn't tested")
first = start()
second = third = None
try:
    if not wait_for(lambda: window(first), 60):
        sys.exit("Holder opened no window")
    handle = wintypes.HWND(window(first))
    for turn in range(2):  # The event has to work more than once.
        # A window that has only just opened can ignore this, so ask until it's done.
        if not wait_for(lambda: USER.ShowWindow(handle, MINIMIZE) and USER.IsIconic(handle), 10):
            sys.exit("Holder's window can't be minimised")
        second = start()
        if not wait_for(lambda: second.poll() is not None, 60):
            sys.exit("The second Holder stayed open")
        if second.returncode != 0:
            sys.exit(f"The second Holder ended with {second.returncode}")
        if not wait_for(lambda: not USER.IsIconic(handle), 10):
            sys.exit("The first Holder didn't show its window")
        if first.poll() is not None:
            sys.exit(f"The first Holder ended with {first.returncode}")
    first.kill()
    first.wait()
    third = start()
    if not wait_for(lambda: window(third), 60):
        sys.exit("Holder didn't open again after the first had gone")
finally:
    for process in (first, second, third, bus):
        if process and process.poll() is None:
            process.kill()
print("The second Holder showed the first one's window and closed")
