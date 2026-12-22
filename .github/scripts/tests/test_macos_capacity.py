"""Verify that a Mac cancellation needs both runner metadata and an Actions annotation."""

from contextlib import redirect_stdout
import importlib.util
from io import StringIO
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch


SPEC = importlib.util.spec_from_file_location(
    'macos_capacity', Path(__file__).resolve().parents[1] / 'check-macos-capacity.py',
)
CAPACITY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CAPACITY)


class MacOSCapacityTests(unittest.TestCase):
    job = {
        'name': 'daemon-macos / build', 'status': 'completed', 'conclusion': 'cancelled',
        'runner_id': 0, 'runner_name': '', 'steps': [], 'labels': ['macos-15'],
        'check_run_url': 'https://api.github.com/repos/HolderTeam/holder/check-runs/157561045193',
    }
    evidence = {'annotation_level': 'failure', 'message': CAPACITY.RUNNER_UNAVAILABLE}

    def test_requires_a_unique_unassigned_cancelled_macos_job(self):
        annotations = Mock(return_value=[self.evidence])
        self.assertEqual(CAPACITY.unavailable_job([self.job], self.job['name'], annotations), self.job)
        annotations.assert_called_once_with('157561045193')
        annotations.reset_mock()
        for key, value in [('status', 'in_progress'), ('conclusion', 'failure'), ('runner_id', 99),
                           ('runner_name', 'GitHub Actions 99'), ('steps', [{'name': 'Set up job'}]),
                           ('labels', ['ubuntu-24.04']), ('name', 'different job')]:
            with self.subTest(key=key):
                self.assertIsNone(CAPACITY.unavailable_job([{**self.job, key: value}], self.job['name'], annotations))
        self.assertIsNone(CAPACITY.unavailable_job([self.job, self.job], self.job['name'], annotations))
        annotations.assert_not_called()

    def test_xcode_27_uses_the_same_capacity_evidence(self):
        job = {**self.job, 'labels': ['xcode-27']}
        self.assertIsNone(CAPACITY.unavailable_job([job], job['name'], Mock(return_value=[])))
        self.assertEqual(CAPACITY.unavailable_job([job], job['name'], Mock(return_value=[self.evidence])), job)

    def test_queue_notice_alone_does_not_confirm_why_a_job_was_cancelled(self):
        queue_notice = {'annotation_level': 'notice',
                        'message': 'Due to capacity constraints, jobs targeting macOS arm64 runners may experience longer queue times.'}
        for notes in ([], [queue_notice], [{'annotation_level': 'failure', 'message': 'The operation was canceled.'}]):
            with self.subTest(notes=notes):
                self.assertIsNone(CAPACITY.unavailable_job([self.job], self.job['name'], Mock(return_value=notes)))

    def test_abandoned_dependency_uses_the_jobs_apis_cancelled_conclusion(self):
        job = {**self.job, 'html_url': 'https://github.com/HolderTeam/holder/actions/runs/1/job/157561045193'}
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'output'
            summary = Path(directory) / 'summary'
            env = {'GITHUB_REPOSITORY': 'HolderTeam/holder', 'GITHUB_RUN_ID': '1', 'MACOS_JOB': job['name'],
                   'MACOS_RESULT': 'abandoned', 'GITHUB_OUTPUT': str(output), 'GITHUB_STEP_SUMMARY': str(summary)}
            job_pages = [{'jobs': [job]}]
            annotation_pages = [[self.evidence]]
            with (patch.dict(os.environ, env),
                  patch.object(CAPACITY, 'api', side_effect=[job_pages, annotation_pages]),
                  redirect_stdout(StringIO()) as log):
                CAPACITY.main()
            self.assertIn('::warning::daemon-macos / build did not run.', log.getvalue())
            self.assertEqual(output.read_text(), 'macos=true\n')
            self.assertIn(job['html_url'], summary.read_text())
