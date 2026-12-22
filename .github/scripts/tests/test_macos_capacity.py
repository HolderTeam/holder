"""Verify that a Mac cancellation needs both runner metadata and an Actions annotation."""

import importlib.util
from pathlib import Path
import unittest
from unittest.mock import Mock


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

    def test_queue_notice_alone_does_not_confirm_why_a_job_was_cancelled(self):
        queue_notice = {'annotation_level': 'notice',
                        'message': 'Due to capacity constraints, jobs targeting macOS arm64 runners may experience longer queue times.'}
        for notes in ([], [queue_notice], [{'annotation_level': 'failure', 'message': 'The operation was canceled.'}]):
            with self.subTest(notes=notes):
                self.assertIsNone(CAPACITY.unavailable_job([self.job], self.job['name'], Mock(return_value=notes)))
