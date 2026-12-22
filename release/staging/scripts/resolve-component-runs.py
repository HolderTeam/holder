#!/usr/bin/env python3
"""Select successful, unexpired component artifacts and their source revisions.

Development artifacts come from Shared / CI or the standalone component workflows.
Desktop source and the root product version must match the backend's commit.
Without a desktop run ID, select the newest matching artifact."""
import argparse
from functools import cache
import hashlib
from itertools import count
import json
import os
from pathlib import Path
import subprocess
import tempfile

DESKTOP_PATH = ("apps", "desktop")
ARTIFACTS = {
    "linux": ("holder-desktop-linux-x86_64", "holder-daemon-linux-x86_64"),
    "windows": ("holder-desktop-windows", "holder-daemon-windows-backend"),
    "macos": ("holder-desktop-macos", "holder-daemon-macos-backend"),
}


def api(path, **query):
    command = ["gh", "api", "--method", "GET", path]
    for name, value in query.items():
        command += ["-f", f"{name}={value}"]
    return json.loads(subprocess.check_output(command, text=True, encoding="utf-8"))


def candidate_runs(repository, workflow, branch, provided, request):
    if provided and not provided.isdecimal():
        raise ValueError("Provided run ID must be numeric")
    if provided:
        return [request(f"repos/{repository}/actions/runs/{provided}")]
    return request(f"repos/{repository}/actions/workflows/{workflow}/runs",
                   branch=branch, status="success", per_page="30")["workflow_runs"]


def run_passed(repository, run, request, *, desktop=False):
    if run["status"] != "completed":
        return False
    if not desktop or run["path"] != ".github/workflows/shared-ci.yml":
        return run["conclusion"] == "success"

    # A partial rerun can leave the desktop result in an earlier attempt.
    latest = None
    for page in count(1):
        jobs = request(f"repos/{repository}/actions/runs/{run['id']}/jobs",
                       filter="all", per_page="100", page=str(page))["jobs"]
        for job in jobs:
            if job["name"] == "Desktop CI result" and (
                    latest is None or job.get("run_attempt", 1) > latest.get("run_attempt", 1)):
                latest = job
        if len(jobs) < 100:
            break
    return latest is not None and latest["status"] == "completed" and latest["conclusion"] == "success"


def has_artifact(repository, run, artifact, request):
    artifacts = request(f"repos/{repository}/actions/runs/{run['id']}/artifacts")["artifacts"]
    return any(item["name"] == artifact and not item["expired"] for item in artifacts)


def resolve(repository, workflow, branch, artifact, provided="", request=api, accept=None, *, desktop=False):
    """Return (run ID, head commit) of the newest passing build with an accepted artifact."""
    for run in candidate_runs(repository, workflow, branch, provided, request):
        if (run_passed(repository, run, request, desktop=desktop)
                and has_artifact(repository, run, artifact, request)
                and (accept is None or accept(run["head_sha"]))):
            return str(run["id"]), run["head_sha"]
    if provided:
        raise ValueError(f"Run {repository}#{provided} is not a successful run with an unexpired {artifact} artifact"
                         + (" built from the backend's desktop source" if accept else ""))
    raise ValueError(f"No successful {workflow} run on {repository}@{branch} has an unexpired {artifact} artifact"
                     + (" built from the backend's desktop source" if accept else ""))


def resolve_desktop(repository, branch, artifact, provided, request, accept, build_type):
    if provided or build_type == "Release":
        return resolve(repository, "desktop-ci.yml", branch, artifact, provided, request, accept,
                       desktop=build_type != "Release")

    # Query by artifact name so intervening Shared CI runs without a desktop
    # build cannot push a usable artifact out of the search window.
    for page in count(1):
        candidates = request(f"repos/{repository}/actions/artifacts",
                             name=artifact, per_page="100", page=str(page))["artifacts"]
        for item in candidates:
            source = item.get("workflow_run") or {}
            if (item["name"] != artifact or item["expired"] or source.get("head_branch") != branch
                    or source["head_repository_id"] != source["repository_id"] or not accept(source["head_sha"])):
                continue
            run = request(f"repos/{repository}/actions/runs/{source['id']}")
            if (run["path"] in (".github/workflows/shared-ci.yml", ".github/workflows/desktop-ci.yml")
                    and accept(run["head_sha"]) and run_passed(repository, run, request, desktop=True)):
                return str(run["id"]), run["head_sha"]
        if len(candidates) < 100:
            break
    raise ValueError(f"No successful Shared CI or Desktop CI run on {repository}@{branch} has an "
                     f"unexpired {artifact} artifact built from the backend's desktop source")


def subtree(repository, commit, path, request=api):
    """The Git tree SHA of path (a tuple of names) at commit."""
    tree = request(f"repos/{repository}/commits/{commit}")["commit"]["tree"]["sha"]
    for name in path:
        entries = request(f"repos/{repository}/git/trees/{tree}")["tree"]
        tree = next((entry["sha"] for entry in entries if entry["path"] == name and entry["type"] == "tree"), None)
        if tree is None:
            raise ValueError(f"{repository}@{commit} has no {'/'.join(path)}")
    return tree


def backend_workflow(repository, build_type="RelWithDebInfo"):
    """Automatic development backends share CI; Release keeps its standalone producer."""
    if repository == "HolderTeam/holder-core":
        return "daemon-integration.yml"
    return "daemon-ci.yml" if build_type == "Release" else "shared-ci.yml"


def version_blob(repository, commit, request=api):
    tree = request(f"repos/{repository}/commits/{commit}")["commit"]["tree"]["sha"]
    entries = request(f"repos/{repository}/git/trees/{tree}")["tree"]
    version = next((entry['sha'] for entry in entries
                    if entry['path'] == 'VERSION' and entry['type'] == 'blob'), None)
    if version is None:
        raise ValueError(f'{repository}@{commit} has no root VERSION')
    return version


def select(platform, build_type, repository, branch, desktop_run="", backend_run="", request=api):
    suffix = "-release" if build_type == "Release" else ""
    desktop_artifact, backend_artifact = (name + suffix for name in ARTIFACTS[platform])
    backend_id, backend_sha = resolve(repository, backend_workflow(repository, build_type), branch, backend_artifact,
                                      backend_run, request)
    tree = subtree(repository, backend_sha, DESKTOP_PATH, request)
    version = version_blob(repository, backend_sha, request)
    @cache
    def matching_desktop(sha):
        return sha == backend_sha or (subtree(repository, sha, DESKTOP_PATH, request) == tree
                                      and version_blob(repository, sha, request) == version)

    desktop_id, desktop_sha = resolve_desktop(repository, branch, desktop_artifact, desktop_run, request,
                                              matching_desktop, build_type)
    return {"backend_run_id": backend_id, "backend_commit": backend_sha, "backend_artifact": backend_artifact,
            "desktop_run_id": desktop_id, "desktop_commit": desktop_sha, "desktop_artifact": desktop_artifact,
            "desktop_tree": tree}


def pin_available_artifacts(repository, selected, manifest=None, request=api):
    """Pin the artifacts a staging runner will download before scheduling that runner."""
    artifacts = (
        ("desktop", selected["desktop_run_id"], selected["desktop_artifact"],
         (manifest or {}).get("desktop", {}), "artifact"),
        ("backend", selected["backend_run_id"], selected["backend_artifact"],
         (manifest or {}).get("backend", {}), "artifact"),
        ("core_selection", selected["backend_run_id"], "core-selection",
         (manifest or {}).get("core", {}), "selection_artifact"),
    )
    for component, run, name, pin, prefix in artifacts:
        identifier = pin.get(prefix + "_id")
        expected = pin.get(prefix + "_sha256")
        items = request(f"repos/{repository}/actions/runs/{run}/artifacts", per_page="100")["artifacts"]
        matches = [item for item in items if item["name"] == name and not item["expired"] and
                   (not identifier or str(item["id"]) == str(identifier))]
        if len(matches) != 1:
            raise ValueError(f"{repository} run {run} needs one unexpired {name} artifact")
        artifact, = matches
        digest = artifact.get("digest")
        if expected:
            if not digest:
                # Some older GitHub artifact records lack a digest.
                with tempfile.TemporaryFile() as archive:
                    subprocess.run(["gh", "api", f"repos/{repository}/actions/artifacts/{artifact['id']}/zip"],
                                   stdout=archive, check=True)
                    archive.seek(0)
                    digest = "sha256:" + hashlib.file_digest(archive, "sha256").hexdigest()
            if digest != "sha256:" + expected:
                raise ValueError(f"{name} digest differs from the release manifest")
        selected[f"{component}_artifact_id"] = str(artifact["id"])
    return selected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--platform", choices=tuple(ARTIFACTS), required=True)
    parser.add_argument("--build-type", choices=("Release", "RelWithDebInfo"), default="RelWithDebInfo")
    parser.add_argument("--preflight", action="store_true", help="Verify artifact availability and pin artifact IDs")
    parser.add_argument("--release-manifest", type=Path)
    args = parser.parse_args()
    selected = select(args.platform, args.build_type, os.environ["BACKEND_REPOSITORY"],
                      os.environ.get("BACKEND_REF") or "main", os.environ.get("DESKTOP_RUN_ID_INPUT", ""),
                      os.environ.get("BACKEND_RUN_ID_INPUT", ""))
    if args.preflight:
        manifest = None
        if args.release_manifest:
            manifest = json.loads(args.release_manifest.read_text())
            if "platforms" in manifest:
                manifest = {**manifest["platforms"][args.platform], "core": manifest["core"]}
        pin_available_artifacts(os.environ["BACKEND_REPOSITORY"], selected, manifest)
    with open(os.environ["GITHUB_OUTPUT"], "a") as output:
        for key, value in selected.items():
            output.write(f"{key}={value}\n")
    repository = os.environ["BACKEND_REPOSITORY"]
    summary = (f"## Resolved component runs\n\n"
               f"- Backend: [{repository}#{selected['backend_run_id']}](https://github.com/{repository}/actions/runs/{selected['backend_run_id']}) at `{selected['backend_commit']}`\n"
               f"- Desktop: [{repository}#{selected['desktop_run_id']}](https://github.com/{repository}/actions/runs/{selected['desktop_run_id']}) at `{selected['desktop_commit']}` (apps/desktop tree `{selected['desktop_tree']}`)\n")
    print(summary)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as output:
            output.write(summary)


if __name__ == "__main__":
    main()
