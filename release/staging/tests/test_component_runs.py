import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    "component_runs", Path(__file__).parents[1] / "scripts/resolve-component-runs.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)

A, B, C = "a" * 40, "b" * 40, "c" * 40


class RunSelectionTests(unittest.TestCase):
    def request(self, path, **query):
        if path.endswith("/runs"):
            return {"workflow_runs": [self.make_run(2), self.make_run(1)]}
        if path.endswith("/artifacts"):
            return {"artifacts": [{"name": "backend", "expired": "/2/" in path}]}
        return self.make_run(2)

    @staticmethod
    def make_run(identifier, sha=A, conclusion="success"):
        return dict(id=identifier, status="completed", conclusion=conclusion, head_sha=sha)

    def test_auto_selection_skips_expired_artifacts(self):
        result = tool.resolve("owner/repo", "ci.yml", "main", "backend", request=self.request)
        self.assertEqual(result, ("1", A))

    def test_explicit_run_must_have_unexpired_artifact(self):
        with self.assertRaises(ValueError):
            tool.resolve("owner/repo", "ci.yml", "main", "backend", "2", self.request)

    def test_backend_workflow_follows_repository(self):
        self.assertEqual(tool.backend_workflow("HolderTeam/holder-core"), "daemon-integration.yml")
        self.assertEqual(tool.backend_workflow("HolderTeam/holder"), "shared-ci.yml")
        self.assertEqual(tool.backend_workflow("HolderTeam/holder", "Release"), "daemon-ci.yml")

    def test_explicit_failed_run_is_rejected(self):
        def request(path, **query):
            return {**self.make_run(1), "conclusion": "failure"}
        with self.assertRaises(ValueError):
            tool.resolve("owner/repo", "ci.yml", "main", "backend", "1", request)

    def test_staging_preflight_pins_unexpired_artifact_ids_and_checks_manifest_digests(self):
        desktop = {"id": 11, "name": "desktop", "expired": False, "digest": f"sha256:{A}"}
        backend = {"id": 22, "name": "backend", "expired": False, "digest": f"sha256:{B}"}
        selection = {"id": 33, "name": "core-selection", "expired": False, "digest": f"sha256:{C}"}
        selected = {"desktop_run_id": "1", "desktop_artifact": "desktop",
                    "backend_run_id": "2", "backend_artifact": "backend"}
        manifest = {"desktop": {"artifact_id": "11", "artifact_sha256": A},
                    "backend": {"artifact_id": "22", "artifact_sha256": B},
                    "core": {"selection_artifact_id": "33", "selection_artifact_sha256": C}}

        def request(path, **query):
            return {"artifacts": [desktop] if "/1/" in path else [backend, selection]}

        result = tool.pin_available_artifacts("owner/repo", selected.copy(), manifest, request)
        self.assertEqual([result[key] for key in ("desktop_artifact_id", "backend_artifact_id",
                                                  "core_selection_artifact_id")], ["11", "22", "33"])
        manifest["core"]["selection_artifact_sha256"] = A
        with self.assertRaisesRegex(ValueError, "digest differs"):
            tool.pin_available_artifacts("owner/repo", selected.copy(), manifest, request)
        backend["expired"] = True
        with self.assertRaisesRegex(ValueError, "one unexpired backend"):
            tool.pin_available_artifacts("owner/repo", selected.copy(), request=request)


class FakeRepository:
    """Daemon CI and Desktop / CI runs over commits whose apps/desktop trees are given."""

    def __init__(self, desktop_trees, daemon_runs, desktop_runs, versions=None, shared_desktop=(),
                 desktop_results=None):
        self.desktop_trees = desktop_trees
        self.versions = versions or {}
        self.runs = {"shared-ci.yml": daemon_runs, "daemon-ci.yml": daemon_runs, "desktop-ci.yml": desktop_runs}
        self.shared_desktop = set(shared_desktop)
        self.desktop_results = desktop_results or {}

    def __call__(self, path, **query):
        parts = path.split("/")
        if path.endswith("/runs") and "/workflows/" in path:
            runs = [RunSelectionTests.make_run(*run) for run in self.runs[parts[-2]]]
            return {"workflow_runs": [run for run in runs if run["conclusion"] == query["status"]]}
        if path.endswith("/actions/artifacts"):
            runs = self.runs["desktop-ci.yml"] + [run for run in self.runs["shared-ci.yml"]
                                                if run[0] in self.shared_desktop]
            return {"artifacts": [
                {"name": query["name"], "expired": False,
                 "workflow_run": {"id": run[0], "head_sha": run[1], "head_branch": "main",
                                  "repository_id": 1, "head_repository_id": 1}}
                for run in sorted(runs, reverse=True)
            ]}
        if path.endswith("/artifacts"):
            run = int(parts[-2])
            names = []
            if any(r[0] == run for r in self.runs["daemon-ci.yml"]):
                names.append("holder-daemon-linux-x86_64")
            if run in self.shared_desktop or any(r[0] == run for r in self.runs["desktop-ci.yml"]):
                names.append("holder-desktop-linux-x86_64")
            return {"artifacts": [{"name": name, "expired": False} for name in names]}
        if path.endswith("/jobs"):
            result = self.desktop_results.get(int(parts[-2]), "success")
            jobs = [{"name": "Core CI result", "status": "completed", "conclusion": "failure"}]
            if result is not None:
                jobs.append({"name": "Desktop CI result", "status": "completed", "conclusion": result})
            return {"jobs": jobs}
        if "/actions/runs/" in path:
            run = int(parts[-1])
            return next({**RunSelectionTests.make_run(*r), 'path': f'.github/workflows/{workflow}'}
                        for workflow, runs in self.runs.items() for r in runs if r[0] == run)
        if "/commits/" in path:
            return {"commit": {"tree": {"sha": "root-" + parts[-1]}}}
        tree = parts[-1]
        if tree.startswith("root-"):
            return {"tree": [{"path": "apps", "type": "tree", "sha": "apps-" + tree[5:]},
                             {"path": "VERSION", "type": "blob", "sha": self.versions.get(tree[5:], 'same-version')}]}
        if tree.startswith("apps-"):
            return {"tree": [{"path": "desktop", "type": "tree", "sha": self.desktop_trees[tree[5:]]}]}
        raise AssertionError(path)


class DesktopSelectionTests(unittest.TestCase):
    def test_same_desktop_tree_with_an_old_product_version_is_rejected(self):
        repo = FakeRepository({B: 't1', C: 't1'}, daemon_runs=[(10, B)],
                              desktop_runs=[(21, C)], versions={B: 'new', C: 'old'})
        with self.assertRaisesRegex(ValueError, 'No successful Shared CI or Desktop CI run'):
            tool.select('linux', 'RelWithDebInfo', 'HolderTeam/holder', 'main', request=repo)

    def test_newest_desktop_run_with_the_backends_desktop_tree(self):
        # The desktop changed in C after the backend's commit B; A has the same desktop as B.
        repo = FakeRepository({A: "t1", B: "t1", C: "t2"}, daemon_runs=[(10, B)], desktop_runs=[(21, C), (20, A)])
        selected = tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", request=repo)
        self.assertEqual((selected["backend_run_id"], selected["desktop_run_id"]), ("10", "20"))
        self.assertEqual((selected["desktop_commit"], selected["desktop_tree"]), (A, "t1"))

    def test_explicit_desktop_run_from_other_desktop_source_is_rejected(self):
        repo = FakeRepository({B: "t1", C: "t2"}, daemon_runs=[(10, B)], desktop_runs=[(21, C)])
        with self.assertRaisesRegex(ValueError, "desktop source"):
            tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", desktop_run="21", request=repo)

    def test_no_desktop_run_for_the_backends_desktop_source(self):
        repo = FakeRepository({B: "t1", C: "t2"}, daemon_runs=[(10, B)], desktop_runs=[(21, C)])
        with self.assertRaisesRegex(ValueError, "No successful Shared CI or Desktop CI run"):
            tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", request=repo)

    def test_same_commit_needs_no_tree_lookup_for_the_desktop(self):
        repo = FakeRepository({B: "t1"}, daemon_runs=[(10, B)], desktop_runs=[(20, B)])
        selected = tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", "20", "10", request=repo)
        self.assertEqual(selected["desktop_commit"], B)

    def test_auto_selection_can_take_both_artifacts_from_shared_ci(self):
        repo = FakeRepository({A: "t1", B: "t1"}, daemon_runs=[(30, B)],
                              desktop_runs=[(20, A)], shared_desktop=[30])
        selected = tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", request=repo)
        self.assertEqual((selected["backend_run_id"], selected["desktop_run_id"]), ("30", "30"))

    def test_shared_desktop_result_can_pass_in_a_failed_workflow(self):
        repo = FakeRepository({A: "t1", B: "t1"}, daemon_runs=[(31, B), (30, A, "failure")],
                              desktop_runs=[], shared_desktop=[30])
        for pin in ("", "30"):
            with self.subTest(pin=pin):
                selected = tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main",
                                       desktop_run=pin, request=repo)
                self.assertEqual((selected["backend_run_id"], selected["desktop_run_id"]), ("31", "30"))

    def test_shared_desktop_requires_a_successful_desktop_result(self):
        for conclusion in ("failure", "skipped", "cancelled", None):
            with self.subTest(conclusion=conclusion):
                repo = FakeRepository({A: "t1", B: "t1"}, daemon_runs=[(31, B), (30, A, "failure")],
                                      desktop_runs=[], shared_desktop=[30], desktop_results={30: conclusion})
                with self.assertRaisesRegex(ValueError, "unexpired holder-desktop"):
                    tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", request=repo)

    def test_latest_desktop_job_controls_retried_shared_run(self):
        repo = FakeRepository({A: "t1", B: "t1"}, daemon_runs=[(31, B), (30, A, "failure")],
                              desktop_runs=[], shared_desktop=[30])

        def request(path, **query):
            value = repo(path, **query)
            if path.endswith("/jobs"):
                value["jobs"].append({"name": "Desktop CI result", "status": "completed",
                                      "conclusion": "failure", "run_attempt": 2})
            return value

        with self.assertRaisesRegex(ValueError, "unexpired holder-desktop"):
            tool.select("linux", "RelWithDebInfo", "HolderTeam/holder", "main", request=request)

    def test_release_selection_still_uses_the_standalone_daemon_workflow(self):
        repo = FakeRepository({B: "t1"}, daemon_runs=[(10, B)], desktop_runs=[(20, B)])
        requested = []

        def request(path, **query):
            requested.append(path)
            value = repo(path, **query)
            if path.endswith('/artifacts'):
                for artifact in value['artifacts']:
                    artifact['name'] += '-release'
            return value

        selected = tool.select('linux', 'Release', 'HolderTeam/holder', 'main', request=request)
        self.assertEqual(selected['backend_artifact'], 'holder-daemon-linux-x86_64-release')
        self.assertTrue(any('/workflows/daemon-ci.yml/runs' in path for path in requested))
        self.assertFalse(any('/workflows/shared-ci.yml/runs' in path for path in requested))

    def test_release_artifact_names(self):
        self.assertEqual(tool.ARTIFACTS["windows"], ("holder-desktop-windows", "holder-daemon-windows-backend"))


if __name__ == "__main__":
    unittest.main()
