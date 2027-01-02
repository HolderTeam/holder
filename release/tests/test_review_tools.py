"""The scripts in release/tools/review, with a made-up GitHub and a small repository."""

from __future__ import annotations

import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPOSITORY = Path(__file__).resolve().parents[2]
TOOLS = REPOSITORY / "release" / "tools" / "review"
sys.path.insert(0, str(TOOLS))
import review  # noqa: E402


def load(script: str):
    spec = importlib.util.spec_from_file_location(script.replace("-", "_"), TOOLS / f"{script}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


watch = load("watch-prs")
old_runs = load("cancel-old-runs")


def check(name: str, conclusion: str, run: int = 1, status: str = "COMPLETED") -> dict:
    return {"name": name, "workflowName": "Shared / CI", "status": status, "conclusion": conclusion,
            "startedAt": f"2027-01-01T00:00:0{run}Z",
            "detailsUrl": f"https://github.com/o/r/actions/runs/{run}/job/{run}"}


def pr(number: int, head: str = "a" * 40, checks: list = (), reviews: list = ()) -> dict:
    return {"number": number, "headRefOid": head, "isDraft": False, "title": f"PR {number}",
            "statusCheckRollup": list(checks), "reviews": list(reviews)}


class WatchTest(unittest.TestCase):
    def setUp(self) -> None:
        self.prs: list[dict] = []
        self.comments: list[dict] = []
        self.states: dict[str, str] = {}
        self.seen = None
        for name, value in {
            "gh_json": lambda *_: self.prs,
            "comments_since": lambda since: [c for c in self.comments if c["created_at"] >= since],
            "state_of": lambda number: self.states.get(number),
        }.items():
            patch = mock.patch.object(watch, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def news(self, now: str = "2027-01-01T00:00:00Z", name: str | None = None) -> list[str]:
        lines, self.seen = watch.news(self.seen, now, name)
        return lines

    def comment(self, number: int, body: str, identity: int) -> None:
        self.comments.append({"id": identity, "created_at": "2027-01-01T01:00:00Z", "body": body,
                              "html_url": f"https://github.com/o/r/pull/{number}#c{identity}", "login": "x"})

    def test_starts_quietly_and_reports_each_thing_once(self) -> None:
        self.prs = [pr(1)]
        self.assertEqual(self.news(), [])
        self.prs = [pr(1, "b" * 40, [check("core", "FAILURE"), check("old", "CANCELLED")]), pr(2)]
        self.comment(1, "AI Review Ian\n\n**Approved.**\nMore", 7)
        lines = self.news()
        self.assertEqual(lines[0], "NEW COMMITS on #1: aaaaaaaaa -> bbbbbbbbb: PR 1")
        self.assertEqual(lines[1], "FAILED on #1 at bbbbbbbbb: core")
        self.assertEqual(lines[2], "NEW PR #2 at aaaaaaaaa: PR 2")
        self.assertTrue(lines[3].startswith("COMMENT on #1: AI Review Ian | Approved.  https://"))
        self.assertEqual(len(lines), 4)
        self.assertEqual(self.news(), [])

    def test_the_same_check_failing_on_a_newer_commit_is_news(self) -> None:
        self.prs = [pr(1, checks=[check("core", "FAILURE")])]
        self.news()
        self.prs = [pr(1, "b" * 40, [check("core", "FAILURE")])]
        self.assertEqual(len(self.news()), 2)

    def test_closed_only_when_github_says_so(self) -> None:
        self.prs = [pr(1), pr(2)]
        self.news()
        self.prs = [pr(1)]
        self.assertEqual(self.news(), [])
        self.states["2"] = "OPEN"
        self.assertEqual(self.news(), [])
        self.states["2"] = "MERGED"
        self.assertEqual(self.news(), ["MERGED #2: PR 2"])
        self.assertEqual(self.news(), [])

    def test_leaves_out_your_own_comments_but_not_those_to_you(self) -> None:
        self.prs = [pr(1)]
        self.news()
        self.comment(1, "**AI Review Jane**\n\nFine.", 1)
        self.comment(1, "Jane here. Done.", 2)
        self.comment(1, "Jane, could you look again?", 3)
        lines = self.news(name="Jane")
        self.assertEqual(len(lines), 1)
        self.assertIn("could you look again?", lines[0])


class OldRunsTest(unittest.TestCase):
    def run_of(self, branch: str, commit: str, event: str = "pull_request", name: str = "Shared / CI") -> dict:
        return {"id": 1, "name": name, "event": event, "head_branch": branch, "head_sha": commit}

    def test_only_old_versions_and_merged_prs_are_outdated(self) -> None:
        prs = [{"headRefName": "a", "headRefOid": "a2", "state": "OPEN"},
               {"headRefName": "a", "headRefOid": "a0", "state": "MERGED"},  # The name was used before.
               {"headRefName": "b", "headRefOid": "b1", "state": "MERGED"},
               {"headRefName": "c", "headRefOid": "c1", "state": "CLOSED"}]
        runs = [self.run_of(*run) for run in (("a", "a1"), ("a", "a2"), ("b", "b1"), ("c", "c1"), ("d", "d1"))]
        runs.append(self.run_of("b", "b1", "push"))
        self.assertEqual([(run["head_sha"], why) for run, why in old_runs.outdated_prs(runs, prs)],
                         [("a1", "an old version"), ("b1", "merged")])

    def outdated(self, runs: list[dict], *changes: tuple[str, set[str], bool]) -> list[str]:
        return [run["head_sha"] for run, _ in old_runs.outdated_main(runs, list(changes))]

    def test_main_goes_when_newer_merges_changed_all_it_tested(self) -> None:
        runs = [self.run_of("main", commit, "push") for commit in ("m5", "m4", "m3", "m2", "m1", "unknown")]
        runs.append(self.run_of("main", "m3", "push", "Release / Website"))
        runs.append(self.run_of("main", "m3", "workflow_dispatch"))
        core, desktop = {"core"}, {"desktop"}
        # Only m5 tests the desktop again, and nothing does so for Android.
        self.assertEqual(self.outdated(runs, ("m5", desktop, False), ("m4", core, False), ("m3", core, False),
                                       ("m2", core | desktop, False), ("m1", {"android"}, False)), ["m3", "m2"])
        # A change of Core alone doesn't test the desktop again.
        self.assertEqual(self.outdated(runs, ("m5", core, False), ("m4", desktop, False)), [])
        # One that tested everything needs all of it again. Something else, such as the daemon, needs Core.
        self.assertEqual(self.outdated(runs, ("m5", core | desktop, False), ("m4", set(), True),
                                       ("m3", set(), False)), ["m3"])


class ReviewTest(unittest.TestCase):
    def test_checks_of_a_replaced_run_do_not_count(self) -> None:
        found = review.latest_checks([
            check("desktop", "CANCELLED", run=1), check("core", "FAILURE", run=1), check("core", "SUCCESS", run=2),
        ])
        self.assertEqual([(c["name"], c["conclusion"]) for c in found], [("core", "SUCCESS")])

    def test_reasons_start_with_the_cause(self) -> None:
        log = (
            "2027-01-01T00:00:00.1234567Z [2027-01-01 00:00:00.123] [error] made on purpose by a test\n"
            "2027-01-01T00:00:01.1234567Z \x1b[31m/w/core/a.cpp:3: FAILED:\x1b[0m\n"
            "2027-01-01T00:00:01.1234567Z   CHECK( one == two )\n"
            "2027-01-01T00:00:02.1234567Z 1 test failed\n"
            "2027-01-01T00:00:03.1234567Z ##[error]Process completed with exit code 1.\n"
        )
        self.assertEqual(review.reasons(log)[:2], ["/w/core/a.cpp:3: FAILED:", "  CHECK( one == two )"])
        self.assertNotIn("on purpose", "\n".join(review.reasons(log)))
        # Without a known kind of failure, whatever sounds like one is better than nothing.
        self.assertEqual(review.reasons("fine\nIt timed out\nfine"), ["It timed out"])
        self.assertEqual(review.reasons("one\ntwo", most=1), ["two"])


# On Windows, bash is Git's own. The one in System32 belongs to Linux, and can't run these.
BASH = [] if os.name == "posix" else [
    str(folder / "bin" / "bash.exe") for folder in Path(shutil.which("git") or "/").parents
    if (folder / "bin" / "bash.exe").exists()
][:1]


@unittest.skipUnless(BASH or os.name == "posix", "the scripts need bash")
class RepositoryTest(unittest.TestCase):
    """show.sh and join.sh, with PRs that are branches of a repository on this computer."""

    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.top = Path(folder.name)
        self.work = self.top / "work"
        tools = self.work / "release" / "tools" / "review"
        tools.mkdir(parents=True)
        for script in ("show.sh", "join.sh"):
            (tools / script).write_bytes((TOOLS / script).read_bytes())
            (tools / script).chmod(0o755)
        for submodule in ("caste", "jwt-cpp"):
            (self.work / "daemon" / "submodules" / submodule).mkdir(parents=True)
            (self.work / "daemon" / "submodules" / submodule / "file").touch()
        programs = self.top / "programs"
        programs.mkdir()
        (programs / "gh").write_text('#!/bin/sh\ncase "$*" in *"pr list"*) printf "1\\n2\\n3\\n";; *) echo about;; esac\n')
        (programs / "gh").chmod(0o755)
        self.environment = {
            **{k: v for k, v in os.environ.items() if not k.startswith(("GIT_", "HOLDER_"))},
            "PATH": f"{programs}{os.pathsep}{os.environ['PATH']}", "HOME": str(self.top),
            "HOLDER_REVIEW_DIR": str(self.top / "review"), "GIT_CONFIG_GLOBAL": os.devnull,
            "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@example.invalid",
            "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@example.invalid",
        }
        self.git("init", "--quiet", "--initial-branch=main")
        self.git("remote", "add", "origin", str(self.work))
        self.commit("main", {"text": "one\n", "made": "// Generated by compiler. Do not edit.\n" + "x\n" * 90000})
        for number, files in {1: {"text": "first\n"}, 2: {"other": "second\n"}, 3: {"text": "third\n"}}.items():
            self.git("checkout", "--quiet", "--detach", "main")
            self.commit(f"PR {number}", files)
            self.git("update-ref", f"refs/pull/{number}/head", "HEAD")
        self.git("checkout", "--quiet", "main")

    def git(self, *arguments: str) -> str:
        return subprocess.run(["git", *arguments], cwd=self.work, env=self.environment, check=True,
                              capture_output=True, text=True).stdout.strip()

    def commit(self, message: str, files: dict[str, str]) -> None:
        for name, text in files.items():
            (self.work / name).write_text(text)
        self.git("add", "--all")
        self.git("commit", "--quiet", "--message", message)

    def run_tool(self, *command: str) -> subprocess.CompletedProcess:
        return subprocess.run([*BASH, str(self.work / "release/tools/review" / command[0]), *command[1:]],
                              env=self.environment, capture_output=True, text=True)

    def push_to(self, number: int, message: str, files: dict[str, str], onto: str | None = None) -> None:
        self.git("checkout", "--quiet", "--detach", onto or f"refs/pull/{number}/head")
        self.commit(message, files)
        self.git("update-ref", f"refs/pull/{number}/head", "HEAD")
        self.git("checkout", "--quiet", "main")

    def test_finds_what_each_merge_changed(self) -> None:
        for branch, name in ("one", "core/src/a"), ("two", "core/tests/a"), ("three", "apps/desktop/a"), ("four", "VERSION"):
            self.git("checkout", "--quiet", "-b", branch, "main")
            (self.work / name).parent.mkdir(parents=True, exist_ok=True)
            self.commit(branch, {name: branch})
            self.git("checkout", "--quiet", "main")
            self.git("merge", "--quiet", "--no-ff", "--message", f"Merge {branch}", branch)
        place = str(self.work / "release/tools/review/cancel-old-runs.py")
        with mock.patch.object(old_runs, "__file__", place), mock.patch.dict(os.environ, self.environment, clear=True):
            commits = old_runs.commits_of_main()
        self.assertEqual([found[1:] for found in commits],
                         [(set(), True), ({"desktop"}, False), (set(), False), ({"core"}, False), (set(), False)])
        self.assertEqual(commits[0][0], self.git("rev-parse", "main"))

    def test_shows_what_a_pr_clashes_with(self) -> None:
        shown = self.run_tool("show.sh", "1").stdout
        self.assertIn("Clashes with #3 in: text", shown)
        self.assertNotIn("#2", shown)

    def test_shows_only_what_is_new(self) -> None:
        self.assertIn("First run", self.run_tool("show.sh", "1", "new").stderr)
        self.assertIn("+first", self.run_tool("show.sh", "1", "diff").stdout)
        self.assertIn("Nothing new.", self.run_tool("show.sh", "1", "new").stdout)
        self.push_to(1, "Answer the review", {"text": "better\n", "made": "// Generated by compiler.\ny\n"})
        new = self.run_tool("show.sh", "1", "new")
        self.assertIn("+better", new.stdout, new.stderr)
        # A long generated file as well: it is named, and not shown.
        self.assertIn("left out below:\n  made\n", new.stdout)
        self.assertNotIn("+y", new.stdout)
        self.push_to(1, "Start again", {"text": "rewritten\n"}, onto="main")
        self.assertIn("rebased or rewritten", self.run_tool("show.sh", "1", "new").stdout)

    @unittest.skipUnless(BASH or shutil.which("rsync"), "join.sh needs rsync")
    def test_joins_all_but_those_that_clash(self) -> None:
        before = self.git("rev-parse", "HEAD"), self.git("status", "--porcelain")
        joined = self.run_tool("join.sh", "all")
        self.assertEqual(joined.returncode, 0, joined.stderr)
        self.assertIn("#3  left out", joined.stderr)
        tree = self.top / "review" / "tree"
        self.assertEqual((tree / "text").read_text(), "first\n")
        self.assertEqual((tree / "other").read_text(), "second\n")
        self.assertNotIn("#3", (self.top / "review" / "joined.txt").read_text())
        # The next one keeps what was built, and nothing else that isn't in main or a PR.
        for made in "build-core/program", "daemon/schema/schema.sql", "daemon/old":
            (tree / made).parent.mkdir(parents=True, exist_ok=True)
            (tree / made).touch()
        self.assertEqual(self.run_tool("join.sh", "2").returncode, 0)
        self.assertEqual((tree / "text").read_text(), "one\n")
        self.assertTrue((tree / "build-core/program").exists() and (tree / "daemon/schema/schema.sql").exists())
        self.assertFalse((tree / "daemon/old").exists())
        self.assertEqual(self.run_tool("join.sh", "1", "3").returncode, 1)
        self.assertEqual((self.git("rev-parse", "HEAD"), self.git("status", "--porcelain")), before)


if __name__ == "__main__":
    unittest.main()
