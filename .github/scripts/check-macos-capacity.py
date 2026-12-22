#!/usr/bin/env python3
"""Recognize GitHub-hosted macOS jobs cancelled before a runner took them."""

import json
import os
import subprocess


RUNNER_UNAVAILABLE = 'The job was not acquired by Runner of type hosted even after multiple attempts'
MACOS_SDK_JOB = 'macos / SDK / sdk (macos)'


def api(repository, endpoint):
    response = subprocess.check_output(
        ['gh', 'api', '--paginate', '--slurp', f'repos/{repository}/{endpoint}'], timeout=30,
    )
    return json.loads(response)


def unavailable_job(jobs, name, annotations):
    matches = [job for job in jobs if job['name'] == name]
    if len(matches) != 1:
        return None
    job = matches[0]
    # GitHub gives unassigned jobs a started_at timestamp too. Runner and step fields
    # establish that nothing ran, and the annotation distinguishes capacity from a manual cancel.
    macos_runner = any(label == 'xcode-27' or label.startswith('macos-') for label in job['labels'])
    if (job['status'] != 'completed' or job['conclusion'] != 'cancelled'
            or job['runner_id'] not in (None, 0) or job['runner_name']
            or job['steps'] != [] or not macos_runner):
        return None
    check_id = job['check_run_url'].rsplit('/', 1)[-1]
    if check_id.isdecimal() and any(
        note['annotation_level'] == 'failure' and note['message'] == RUNNER_UNAVAILABLE
        for note in annotations(check_id)
    ):
        return job
    return None


def main():
    repository = os.environ['GITHUB_REPOSITORY']
    run_id = os.environ['GITHUB_RUN_ID']
    pages = api(repository, f'actions/runs/{run_id}/jobs?filter=latest&per_page=100')
    jobs = [job for page in pages for job in page['jobs']]

    def annotations(check_id):
        return [note for page in api(repository, f'check-runs/{check_id}/annotations?per_page=100') for note in page]

    candidates = {'macos': (os.environ['MACOS_RESULT'], os.environ['MACOS_JOB']),
                  'sdk': (os.environ.get('SDK_RESULT'), MACOS_SDK_JOB)}
    unavailable = {key: unavailable_job(jobs, name, annotations) for key, (result, name) in candidates.items()
                   if result in ('cancelled', 'abandoned')}
    with open(os.environ['GITHUB_OUTPUT'], 'a') as output, open(os.environ['GITHUB_STEP_SUMMARY'], 'a') as summary:
        for key, job in unavailable.items():
            if job is None:
                continue
            message = f"{job['name']} did not run. GitHub could not allocate a hosted macOS runner."
            print(f'::warning::{message}')
            summary.write(f"- [{job['name']}]({job['html_url']}) did not run. GitHub could not allocate "
                          'a hosted macOS runner. Native validation is still pending.\n')
            output.write(f'{key}=true\n')


if __name__ == '__main__':
    main()
