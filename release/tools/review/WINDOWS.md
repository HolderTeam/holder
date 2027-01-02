# Reviewing on Windows

For a reviewer with a Windows computer. Read [how to review](REVIEWING.md) first: this only has what's different here, and it was all learnt by running into it.

GitHub builds and tests each PR on Windows too. What a real computer adds: a debug build, a Git with somebody's settings, a screen with other windows on it, and the other open PRs joined in.

## Once

1. Install the tools for [Core and the daemon](https://www.holder.team/develop/windows/daemon/) (Visual Studio) and the [desktop app](https://www.holder.team/develop/windows/desktop/) (MSYS2), [Python](https://www.python.org/downloads/windows/) and the [GitHub CLI](https://cli.github.com/).
2. In Git Bash: `git submodule update --init daemon/submodules/caste daemon/submodules/jwt-cpp`

Everything goes in `.cache\holder-review` in your user folder, unless `HOLDER_REVIEW_DIR` names another place. Keep that short, and allow 30 GB. The first build also compiles the libraries, which took 35 minutes for the daemon's on a computer with 14 cores. After that, `blds` and `pkgs` in `tree\.vcpkg-holder-daemon\vcpkg` can go, which frees 13 GB; the finished libraries are beside them. If MSYS2 isn't in `C:\msys64`, set `HOLDER_REVIEW_MSYS2`.

## The round

```sh
# In Git Bash. The Python scripts need "python" in front.
python watch-prs.py
./show.sh 1246 diff
./join.sh all
```

```powershell
# In PowerShell. If it refuses to run scripts: powershell -ExecutionPolicy Bypass -File test-windows.ps1
./test-windows.ps1                    # core daemon desktop
./test-windows.ps1 desktop package    # also pack the app and start it, as GitHub does
./watch-windows.ps1 -Name holder      # which programs and windows come and go while you try something
python trial.py --desktop             # a Holder of its own; "python trial.py" for a shell with holderctl
```

- `test.sh` and `repeat.sh` are for Linux and a Mac. `test-windows.ps1` does the same for these parts: an empty home folder, one line for each step, and it keeps the computer awake.
- **The desktop tests open their windows on the screen,** for about three minutes. Tell whoever is using the computer before you start, and when it's over.
- **Skipped as usual:** 5 tests in Core and 6 in the daemon. More than that means something is missing.
- To repeat one desktop test, in an MSYS2 UCRT64 shell (`C:\msys64\ucrt64.exe`):

  ```sh
  cd "$(cygpath -u "$USERPROFILE")/.cache/holder-review/tree/apps/desktop/gtk/build-win"
  export MSYS2_ARG_CONV_EXCL='*' GTK_A11Y=none GDK_DEBUG=no-portals GSETTINGS_BACKEND=memory GSETTINGS_SCHEMA_DIR="$PWD/data"
  for i in $(seq 40); do ./holder-gtk-app-views-tests.exe -p /app_views/window/recovery_key >/dev/null 2>&1; echo $?; done | sort | uniq -c
  ```

## What tends to break only on Windows

Look for these when you read a PR. Each has happened in Holder.

| In the PR | What goes wrong |
|---|---|
| A long name in a folder's name, or a deep temporary folder | A path has 260 characters at most, and Git needs some for itself: `path too long`. A test can pass or fail by the number of digits in its process ID, so count the characters rather than run it again. |
| A file's own hash compared with Git's | Git for Windows writes `\r\n` to disk and stores `\n`, so an untouched card looks changed. |
| A test that compares a program's output with `\n` | The output has `\r\n`. |
| A test that compares a card of several lines after a sync | The same, as Git checks files out with `\r\n` when `core.autocrlf` is on, as on GitHub's Windows computers. [Try it on any computer](#windows-line-endings-on-any-computer). |
| Replacing, renaming or deleting a file that something else may have open, such as another thread, Git or a virus scanner | `Access is denied`, now and then. It needs a few more tries for a moment, and the temporary file has to go if it still fails. |
| The daemon starts a program | The daemon has no console, so Windows opens a black window for one, and somebody will close it. It needs `CREATE_NO_WINDOW`. |
| Something must end together with Holder | Ending a program leaves those it started running. That takes a job object. Try both closing Holder and killing it. |
| Looking for words in Git's errors | A missing repository is called something else here: `could not find repository at`. |
| A new test | It may be inside `#ifndef _WIN32`, and then your clean run says nothing about it. Say so. |
| A large generated file, or a test that includes one | `C1128`, only in a debug build, so GitHub may be green. That file needs `/bigobj`. |
| `const Json& body = Json::object()` as a default in a lambda | MSVC refuses it (`C2062`); GCC and Clang don't. |
| A window that must come to the front | Windows decides who may do that. Tests can't tell: somebody has to look, with another window covering it, maximised, and once with Holder minimised. |

### Windows line endings on any computer

On Linux or a Mac, after `./test.sh core`:

```sh
mkdir -p /tmp/crlf && printf '[core]\n\tautocrlf = true\n' > /tmp/crlf/.gitconfig
HOME=/tmp/crlf ~/.cache/holder-review/tree/build-core/tests/holder_core_tests "[restored-home]"
```

## When a test fails here

- **Did the computer go to sleep?** Then tests time out for no reason. `test-windows.ps1` says so at the end. It can't stop somebody from choosing Sleep.
- **Is it your own Git?** Changing `HOME` and `USERPROFILE` isn't enough to hide its settings. Git also looks in `HOMEDRIVE` with `HOMEPATH`, and in `XDG_CONFIG_HOME`.
- **The linker can't write an `.exe`, or a folder won't go?** A program from that folder is still running, or a shell is in it.
- **A GTK program hangs as it starts?** GLib programs share a `gdbus.exe`, and one with another home folder waits for it forever. Set `DBUS_SESSION_BUS_ADDRESS=disabled:`, as the tests do. It ends by itself some seconds after the last of them, so don't kill it: it may be somebody else's.
- **A hang you can't explain:** `winget install Microsoft.WinDbg` has a debugger for the command line. `cdbX64 -pv -p PID -c "~*k; qd"` shows what each thread is doing, and leaves the program running.
- **A program ends at once with `-1073741511` (`0xC0000139`)?** It found another build's library with the same name. Put its own folder first on `PATH`: `C:\msys64\ucrt64\bin` for the desktop app.

## Traps in the shell

- **Git Bash rewrites what looks like a path.** `git show main:core/README.md` needs `MSYS_NO_PATHCONV=1`, and a pattern such as `--exclude=/build-*` needs `MSYS2_ARG_CONV_EXCL='--exclude='`. Nothing warns you.
- `python3` may only be a link to the Microsoft Store. Use `python`.
- `bash` in PowerShell may be the one for Linux (WSL). MSYS2's is `C:\msys64\usr\bin\bash.exe`. With `-lc` it needs `MSYSTEM=UCRT64`, and `CHERE_INVOKING=1` to stay in the folder.
- `Stop-Process` and Python's `terminate()` kill at once. To test a proper end, use Ctrl+Break, as `trial.py` does, or let the daemon end by itself: `holderctl ensure --idle-exit 20`.

## Trying it with somebody at the computer

Some things only a person can judge, such as which window is in front, or whether something flashed.

- Put a copy of the app in a folder of its own, with a `.cmd` that starts it with a home folder of its own, so that their notes can't be touched.
- Ask for a few numbered steps with one question each, and say what you expect. "1 yes, 2 no" is then a complete answer.
- Never close a Holder, `holderd` or Ollama that you didn't start. Compare its full path, not only its name.
- Ask for the other case too: with the old version, does it really go wrong? Otherwise you can't tell that the PR helped.
