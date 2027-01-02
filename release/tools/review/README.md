# Review tools

For reviewing open PRs on Linux or a Mac, one by one or several together. You run these by hand; no workflow uses them. New here? Start with [how to review](REVIEWING.md). **On Windows,** go on with [reviewing on Windows](WINDOWS.md), which has its own way to build and test.

**These scripts run the PR's code on your computer, as you.** It can read your files, your keys and your GitHub sign-in, and building it is enough for that. Read a PR from somebody you don't know first, all of it, or use a virtual machine without any of those. The empty home folders below only guard against accidents.

```sh
cd release/tools/review

# Read
./watch-prs.py                  # a line for each new PR, commit, comment, failed check or merge
./show.sh 1246                  # what it says, its commits and files, and what it clashes with
./show.sh 1246 diff             # everything it changes
./show.sh 1246 new              # later: only what changed since you last read it
./checks.py 1246                # GitHub's checks, and why the red ones failed
./read-report.py report.zip     # every failed test in one of GitHub's test reports
./check-merges.sh 8002ab93e     # is each merge since this commit just main and the PR?
./cancel-old-runs.py            # GitHub's runs that nobody needs any more

# Test
./join.sh 1240 1246             # main with these PRs on top, in a folder of its own
./join.sh all                   # every open PR, without those that clash
./test.sh                       # build it, and run the usual tests
./test.sh --help                # the other parts, such as Ubuntu 24.04, sanitizers and Android
./repeat.sh /app_views/window/add_device_preferences 60 20    # one desktop test, 60 times, 20 at once

# Try
./trial.py                      # a shell with a real Holder of its own, for holderctl
./trial.py --desktop            # the same with the desktop app
./example-two-devices.py        # two devices that share a project: copy it for your own trial
```

- **`watch-prs.py`** remembers what it has reported, so after a break it starts with what you missed. `--name Jane` leaves out comments that start with "AI Review Jane" or "Jane here". `--until-news` ends after the first news, for an agent that is told when a program in the background ends.
- **`show.sh`** leaves out generated files and names them: read what they're made from. Of a merge from `main` it shows only what was changed by hand. Your own branch and files stay as they are.
- **`checks.py`** counts only the newest run of each workflow. It starts nothing again, but tells you how.
- **`read-report.py --help`** shows how to get a report from GitHub. It also reads a folder, such as the results of Android tests you ran yourself.
- **`check-merges.sh`** joins each merged PR with `main` again and compares. `DIFFERS` means that somebody changed something while merging, such as solving a clash, which nobody may have reviewed.
- **`cancel-old-runs.py`** only lists them, unless you add `--cancel`. That needs write access, and frees GitHub's computers for the PRs that are waiting. Outdated are runs for an old version of a PR, for a merged PR, and for an older `main` once newer merges have changed each part that it tested. A run on `main` only tests what its own merge changed, and a change of Core starts neither the desktop's tests on a Mac or Windows, nor the Android emulators. One on `main` that is publishing packages stays.
- **`join.sh`** never touches your branch or your files. It stops when a PR clashes with `main` or with one before it. Run it again for newer commits: the next build then only compiles what changed.
- **`test.sh`** first says which commits it tests, then prints one line for each step, with the reason when one fails. Core's and the daemon's tests get an empty home folder, so they don't see your own data or Git settings. `api` checks what the contract promises, through the C library and through a real daemon. After a failed build it runs no tests, as those would be the old ones.
- **`repeat.sh`** (only on Linux) is for a desktop test that only sometimes fails. Build with `./test.sh desktop` first. Some only fail when the computer is busy, so try more at once too.
- **`trial.py`** uses what `test.sh` built. Projects, settings and keys go in a new folder, which is deleted at the end unless you say `--keep`.

To run only some tests of Core or the daemon, start the program yourself, with part of a test's name or its tag:

```sh
~/.cache/holder-review/tree/build-core/tests/holder_core_tests "[card]"
```

A comma in a name means "or", so write `\,` for one: `'Two syncs of one project take turns\, network included'`. Otherwise you get "No test cases matched".

## What you need

What [Holder's parts](../../../README.md) need to build, Git 2.38 or later, `rsync`, `xvfb-run` and the [GitHub CLI](https://cli.github.com/). `ccache` is used when it's there. Once:

```sh
git submodule update --init daemon/submodules/caste daemon/submodules/jwt-cpp
python3 -m pip install -r contract/requirements.txt    # for contract and api, in a virtual environment
```

On a Mac, `xvfb-run` isn't needed: the desktop tests open their windows on your screen, so leave it alone for a few minutes. The first time, `test.sh daemon` downloads the CTranslate2 that Holder's own builds use, as Homebrew has none. `clicks`, `ubuntu` and `trial.py --desktop` are for Linux.

Some parts of `test.sh` need more:

| Part | |
|---|---|
| `contract`, `contract-tests` | `clang-format-18`, exactly that version |
| `python` | `python3 -m pip install -e 'python[dev,pandas,graph]' -r python/requirements-generator.txt`, in another virtual environment |
| `clicks` | `behave`, `dogtail` and `python3-xlib`, from your distribution |
| `ubuntu` | `podman` |
| `android` | `ANDROID_HOME` with the SDK, and `VCPKG_ROOT` |

## Settings

| Variable | Default | |
|---|---|---|
| `HOLDER_REVIEW_DIR` | `~/.cache/holder-review` | Where everything goes. Delete it when you're done. A full build takes several GB; `/dev/shm/holder-review` keeps it in memory. |
| `HOLDER_REVIEW_JOBS` | all cores | How many files are compiled at once |
| `HOLDER_REVIEW_REMOTE` | `origin` | The Git remote that has the PRs |
| `HOLDER_REVIEW_REPOSITORY` | `HolderTeam/holder` | The repository to watch |

To work on two joined versions at once, give each its own `HOLDER_REVIEW_DIR`.

The scripts also keep the commits they fetched under `refs/review/` in your repository. To remove those:

```sh
git for-each-ref --format='delete %(refname)' refs/review | git update-ref --stdin
```

The container for `ubuntu` goes with `podman rmi holder-review-ubuntu`.

The scripts have tests of their own: `python3 -m unittest discover -s release/tests -p test_review_tools.py`.
