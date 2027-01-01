# Review tools

For trying open PRs on Linux or a Mac, one by one or several together. You run these by hand; no workflow uses them.

**These scripts run the PR's code on your computer, as you.** It can read your files, your keys and your GitHub sign-in, and building it is enough for that. Read a PR from somebody you don't know first, all of it, or use a virtual machine without any of those. The empty home folders below only guard against accidents.

```sh
cd release/tools/review
./join.sh 1240 1246          # main with these PRs on top, in a folder of its own
./test.sh                    # build it, and run all the tests
./test.sh contract daemon    # or only some: contract, core, daemon, desktop, api
./repeat.sh /app_views/window/add_device_preferences 60 20
./watch-prs.sh               # a line for each new PR, new commits, or merge
```

- **`join.sh`** never touches your branch or your files. It stops when a PR clashes with `main` or with one before it. Without a number you get `main` by itself. Run it again for newer commits: the next build then only compiles what changed.
- **`test.sh`** first says which commits it tests, then prints one line for each step, and ends with an error if one failed. Core's and the daemon's tests run in several parts at once, each with an empty home folder, so they don't see your own data or Git settings. `api` checks what the contract promises, through the C library and through a real daemon.
- **`repeat.sh`** (only on Linux) runs one test of the desktop's window program many times: here 60 times, 20 at once. Build with `./test.sh desktop` first. Some tests only fail when the computer is busy, so try more at once too.
- **`watch-prs.sh`** remembers what it has reported, so after a break it starts with what you missed.

## What you need

What [Holder's parts](../../../README.md) need to build, and also `rsync`, `xvfb-run` and, for `watch-prs.sh`, the [GitHub CLI](https://cli.github.com/). `ccache` is used when it's there. Once:

```sh
git submodule update --init daemon/submodules/caste daemon/submodules/jwt-cpp
python3 -m pip install -r contract/requirements.txt    # for contract and api
```

On a Mac, `xvfb-run` isn't needed: the desktop tests open their windows on your screen, so leave it alone for a few minutes. The first time, `test.sh daemon` downloads the CTranslate2 that Holder's own builds use, as Homebrew has none.

## Settings

| Variable | Default | |
|---|---|---|
| `HOLDER_REVIEW_DIR` | `~/.cache/holder-review` | Where everything goes. Delete it when you're done. A full build takes several GB; `/dev/shm/holder-review` keeps it in memory. |
| `HOLDER_REVIEW_JOBS` | all cores | How many files are compiled at once |
| `HOLDER_REVIEW_REMOTE` | `origin` | The Git remote that has the PRs |
| `HOLDER_REVIEW_REPOSITORY` | `HolderTeam/holder` | The repository to watch |

To work on two joined versions at once, give each its own `HOLDER_REVIEW_DIR`.

`join.sh` also keeps the commits it fetched under `refs/review/` in your repository. To remove those:

```sh
git for-each-ref --format='delete %(refname)' refs/review | git update-ref --stdin
```

## When something failed, or was merged

```sh
./read-report.py report.zip     # what failed in GitHub's test reports, and why
./check-merges.sh 8002ab93e     # is each merge since this commit just main and the PR?
```

- **`read-report.py --help`** shows how to get a report from GitHub. It also reads a folder, such as the results of Android tests you ran yourself.
- **`check-merges.sh`** joins each merged PR with `main` again and compares. `DIFFERS` means that somebody changed something while merging, such as solving a clash, which nobody may have reviewed.

## Before you blame a PR

- Run a failing test by itself, and then on `main`, several times each. Say how many of how many failed.
- Look at which commit you tested, in the first lines of `test.sh`. A PR may have moved while you were building.
- A clean run on Linux says nothing about a Mac, Windows or Android.

## Worth knowing

**What tends to go wrong in a PR:**

- When one changes a function that others call, join it with the other open PRs and build the tests too. Git may see no clash where the compiler does.
- When one adds an answer or a field to the API, GitHub's `API / Contract` compares it with `main`. `test.sh contract` doesn't.
- Something extra that a command looks up, such as a name, shouldn't make the whole command fail when it's missing. Try it with the record gone, as when it hasn't synced yet.
- After a menu entry or a tool was renamed, search the help pages and the README for its old name.
- Try what people really have: line breaks, other languages, a very long note, and an encrypted project as well as a plain one.

**Tests that sometimes fail on GitHub without the PR being at fault.** Look at the issue before you believe it:

| | |
|---|---|
| Android, full-screen PDF: "The viewer never got the focus" | #1111 |
| Android, French PDF translation: the model's download takes too long | #912 |
| Android 14 (API 34), PDF viewer: a crash that mentions Scudo | #901 |
| Windows, terminal tool: timeout | #438 |

**Comments on GitHub:** several reviewers may share one account, so start each comment with your name, and say what you tested, at which commit, and what you didn't. Look whether the PR has moved before you post.
