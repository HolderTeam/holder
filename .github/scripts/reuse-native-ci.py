#!/usr/bin/env python3
"""Find a recent native job on main with the same build and test inputs."""
import argparse
import base64
from datetime import datetime, timedelta, timezone
from functools import cache
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import subprocess
import tempfile
import zipfile

import yaml


REPOSITORY = 'HolderTeam/holder'
WORKFLOW = '.github/workflows/shared-ci.yml'
SDK_INPUTS = ('core', '.github/actions/core-sdk')
SOURCE_INPUTS = {
    'core': SDK_INPUTS,
    'daemon': (*SDK_INPUTS, 'daemon', 'api', 'common', 'cli', 'contract', '.gitmodules',
               '.github/actions/test-portable-ocr'),
    'desktop': ('apps/desktop', 'daemon/docs/pdf-demonstrations/langlois-seignobos-historical-method-1899.pdf',
                'release/staging/scripts/build-macos-accessible-gtk.sh'),
    'python': (*SDK_INPUTS, 'python'),
}


# Inputs that only one platform's jobs use, such as the MSVC setup on Windows.
PLATFORM_INPUTS = {'windows': ('.github/actions/msvc-env', '.github/actions/windows-packages')}


def source_inputs(suite, platform):
    return ('VERSION', *SOURCE_INPUTS[suite], *PLATFORM_INPUTS.get(platform, ()))


def artifact_name(suite, platform):
    if suite == 'daemon':
        return f'holder-daemon-{platform}-backend'
    if suite == 'desktop':
        return f'holder-desktop-{platform}'
    return None


def api(endpoint, **params):
    args = ['gh', 'api', '--method', 'GET', f'repos/{REPOSITORY}/{endpoint}']
    for key, value in params.items():
        args.extend(['-f', f'{key}={value}'])
    return json.loads(subprocess.check_output(args, timeout=20))


@cache
def git_tree(tree):
    return {entry['path']: entry['sha'] for entry in api(f'git/trees/{tree}')['tree']}


def object_at(commit, path):
    tree = commit
    for part in PurePosixPath(path).parts:
        tree = git_tree(tree).get(part)
        if tree is None:
            return None
    return tree


def local_object(path):
    return subprocess.check_output(['git', 'rev-parse', '--verify', f'HEAD:{path}'], text=True).strip()


def without_upload_overwrite(job):
    if 'steps' not in job:
        return job
    # Replacing a same-run artifact on a PR changes publication, not the build or its tests.
    return {
        **job,
        'steps': [
            {**step, 'with': {key: value for key, value in step['with'].items() if key != 'overwrite'}}
            if step.get('uses', '').startswith('actions/upload-artifact@') and 'overwrite' in step.get('with', {})
            else step for step in job['steps']
        ],
    }


def recipe(job):
    # Scheduling can change independently of what the native runner builds and tests.
    return without_upload_overwrite({key: value for key, value in job.items() if key not in ('if', 'needs')})


def reusable_recipe(workflow):
    return {**workflow, 'jobs': {name: without_upload_overwrite(job) for name, job in workflow['jobs'].items()}}


def workflow_at(blob):
    return yaml.safe_load(base64.b64decode(api(f'git/blobs/{blob}')['content']))


def sdk_asset(selection, platform):
    architecture = 'arm64' if platform == 'macos' else 'x86_64'
    matches = [asset for asset in selection['assets'] if
               (asset['platform'], asset['architecture'], asset['build_type']) ==
               (platform, architecture, 'RelWithDebInfo')]
    if len(matches) != 1:
        raise ValueError('Expected one SDK asset for this platform')
    return matches[0]


def find_artifact(artifacts, name):
    matches = [item for item in artifacts if item['name'] == name and not item['expired']
               and re.fullmatch(r'sha256:[0-9a-f]{64}', item.get('digest') or '')]
    return matches[0] if len(matches) == 1 else None


def download(artifact, directory):
    path = directory / f"{artifact['id']}.zip"
    with path.open('wb') as output:
        subprocess.run(['gh', 'api', f"repos/{REPOSITORY}/actions/artifacts/{artifact['id']}/zip"],
                       stdout=output, check=True, timeout=90)
    with path.open('rb') as source:
        digest = hashlib.file_digest(source, 'sha256').hexdigest()
    if artifact['digest'] != 'sha256:' + digest:
        raise ValueError(f"Artifact {artifact['id']} ZIP checksum mismatch")
    return path


def stage_artifact(archive_path, destination, suite, commit, asset):
    with zipfile.ZipFile(archive_path) as archive:
        if suite == 'daemon':
            recorded_commit = archive.read('release/holder-daemon-commit.txt').decode().strip()
            recorded_sdk = json.loads(archive.read('core-build.json'))
            if recorded_commit != commit or any(recorded_sdk[key] != asset[key] for key in
                                                 ('commit', 'platform', 'architecture', 'build_type')):
                raise ValueError('Backend does not match the source run and SDK selection')
        for item in archive.infolist():
            path = PurePosixPath(item.filename)
            mode = stat.S_IFMT(item.external_attr >> 16)
            if (path.is_absolute() or '..' in path.parts or '\\' in item.filename or
                    mode not in (0, stat.S_IFREG, stat.S_IFDIR)):
                raise ValueError('Unsafe native CI artifact ZIP entry')
        archive.extractall(destination)


def find_reuse(suite, platform, output, selection_path):
    job_id = f'{suite}-{platform}'
    job = yaml.safe_load(Path(WORKFLOW).read_text())['jobs'][job_id]
    source_recipe = recipe(job)
    name = job.get('name', job_id) + (' / build' if suite == 'daemon' else '')
    expected = {path: local_object(path) for path in source_inputs(suite, platform)}
    backend_path = f'.github/workflows/daemon-{platform}-backend.yml' if suite == 'daemon' else None
    if backend_path:
        backend_blob = local_object(backend_path)
        backend_file = Path(WORKFLOW).with_name(f'daemon-{platform}-backend.yml')
        backend_recipe = reusable_recipe(yaml.safe_load(backend_file.read_text()))
    current_sdk = sdk_asset(json.loads(selection_path.read_text()), platform) if selection_path else None
    week_ago = (datetime.now(timezone.utc) - timedelta(days=7)).strftime('%Y-%m-%dT%H:%M:%SZ')
    runs = api('actions/workflows/shared-ci.yml/runs', branch='main', event='push', status='completed',
               created=f'>={week_ago}', per_page=12)['workflow_runs']
    for run in runs:
        if (run['head_repository']['full_name'] != REPOSITORY or run['head_branch'] != 'main'
                or run['event'] != 'push' or run['path'] != WORKFLOW):
            continue
        commit = run['head_sha']
        if any(object_at(commit, path) != identity for path, identity in expected.items()):
            continue
        workflow_blob = object_at(commit, WORKFLOW)
        previous = workflow_at(workflow_blob)
        if recipe(previous['jobs'].get(job_id, {})) != source_recipe:
            continue
        if backend_path:
            prior_backend_blob = object_at(commit, backend_path)
            if not prior_backend_blob or (
                prior_backend_blob != backend_blob and reusable_recipe(workflow_at(prior_backend_blob)) != backend_recipe
            ):
                continue
        jobs = api(f"actions/runs/{run['id']}/jobs", per_page=100)['jobs']
        if not any(item['name'] == name and item['status'] == 'completed' and
                   item['conclusion'] == 'success' and item.get('runner_name') for item in jobs):
            continue
        artifact = artifact_name(suite, platform)
        if artifact or current_sdk:
            artifacts = api(f"actions/runs/{run['id']}/artifacts", per_page=100)['artifacts']
            artifact = find_artifact(artifacts, artifact) if artifact else None
            prior_sdk = find_artifact(artifacts, f'core-selection-{platform}') if current_sdk else None
            if (artifact_name(suite, platform) and not artifact) or (current_sdk and not prior_sdk):
                continue
            with tempfile.TemporaryDirectory() as temporary:
                directory = Path(temporary)
                if prior_sdk:
                    with zipfile.ZipFile(download(prior_sdk, directory)) as archive:
                        previous_sdk = sdk_asset(json.loads(archive.read('core-selection.json')), platform)
                    if current_sdk != previous_sdk:
                        continue
                if artifact:
                    stage_artifact(download(artifact, directory), output, suite, commit, current_sdk)
        return run['id'], commit
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', choices=SOURCE_INPUTS)
    parser.add_argument('platform', choices=('macos', 'windows'))
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--sdk-selection', type=Path)
    args = parser.parse_args()
    hit = find_reuse(args.suite, args.platform, args.output, args.sdk_selection)
    if hit is None:
        print('No recent main job matched the native inputs')
        return
    run_id, commit = hit
    with open(os.environ['GITHUB_OUTPUT'], 'a') as output:
        output.write(f'run_id={run_id}\ncommit={commit}\n')


if __name__ == '__main__':
    main()
