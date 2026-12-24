import base64
from copy import deepcopy
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import yaml


ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location('native_ci', ROOT / '.github/scripts/reuse-native-ci.py')
CI = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CI)


class NativeReuseTests(unittest.TestCase):
    def test_fallback_overwrite_does_not_change_the_native_recipe(self):
        upload = {'uses': 'actions/upload-artifact@v7', 'with': {'name': 'desktop', 'path': 'out'}}
        overwrite = {**upload, 'with': {**upload['with'], 'overwrite': "${{ github.event_name == 'pull_request' }}"}}
        self.assertEqual(CI.recipe({'steps': [upload]}), CI.recipe({'steps': [overwrite]}))
        self.assertNotEqual(CI.recipe({'steps': [upload]}),
                            CI.recipe({'steps': [{**upload, 'with': {**upload['with'], 'path': 'different'}}]}))

    def test_the_msvc_and_package_setup_are_inputs_on_windows_only(self):
        for suite in ('core', 'daemon', 'python'):
            with self.subTest(suite=suite):
                for action in ('.github/actions/msvc-env', '.github/actions/windows-packages'):
                    self.assertIn(action, CI.source_inputs(suite, 'windows'))
                    self.assertNotIn(action, CI.source_inputs(suite, 'macos'))
                self.assertIn('.github/actions/core-sdk', CI.source_inputs(suite, 'macos'))

    def test_reuse_requires_matching_inputs_and_a_successful_native_job_from_main(self):
        current = yaml.safe_load((ROOT / CI.WORKFLOW).read_text())['jobs']['core-macos']
        prior = {**current, 'if': 'different scheduling', 'needs': ['old-gate']}
        source = {'id': 12, 'head_sha': 'a' * 40, 'head_branch': 'main', 'event': 'push',
                  'head_repository': {'full_name': CI.REPOSITORY}, 'path': CI.WORKFLOW,
                  'conclusion': 'cancelled'}
        native = {'name': 'core-macos', 'status': 'completed', 'conclusion': 'success',
                  'runner_name': 'GitHub Actions'}

        def api(endpoint, **params):
            if endpoint == 'actions/workflows/shared-ci.yml/runs':
                self.assertEqual(params['branch'], 'main')
                self.assertEqual(params['event'], 'push')
                return {'workflow_runs': [source]}
            if endpoint == 'git/blobs/workflow':
                return {'content': base64.b64encode(yaml.safe_dump({'jobs': {'core-macos': prior}}).encode())}
            self.assertEqual(endpoint, 'actions/runs/12/jobs')
            return {'jobs': [native]}

        with patch.object(CI, 'api', api), patch.object(CI, 'WORKFLOW', str(ROOT / CI.WORKFLOW)):
            source['path'] = CI.WORKFLOW
            for change, expected in [('none', True), ('input', False), ('recipe', False),
                                     ('job', False), ('repository', False)]:
                with self.subTest(change=change):
                    prior['runs-on'] = 'macos-other' if change == 'recipe' else current['runs-on']
                    native['conclusion'] = 'failure' if change == 'job' else 'success'
                    source['head_repository']['full_name'] = 'someone/fork' if change == 'repository' else CI.REPOSITORY

                    def object_at(commit, path):
                        if path == CI.WORKFLOW:
                            return 'workflow'
                        return 'different' if change == 'input' and path == 'core' else 'same'

                    with patch.object(CI, 'object_at', object_at), patch.object(CI, 'local_object', return_value='same'):
                        hit = CI.find_reuse('core', 'macos', Path('unused'), None)
                    self.assertEqual(hit, (12, source['head_sha']) if expected else None)

    def test_daemon_artifact_keeps_original_commit_and_requires_matching_sdk(self):
        commit = 'a' * 40
        sdk = {'commit': 'b' * 40, 'platform': 'macos', 'architecture': 'arm64', 'build_type': 'RelWithDebInfo'}
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            archive = root / 'backend.zip'
            with zipfile.ZipFile(archive, 'w') as package:
                package.writestr('release/holder-daemon-commit.txt', commit + '\n')
                package.writestr('core-build.json', json.dumps(sdk))
            CI.stage_artifact(archive, root / 'good', 'daemon', commit, sdk)
            self.assertEqual((root / 'good/release/holder-daemon-commit.txt').read_text().strip(), commit)
            with self.assertRaisesRegex(ValueError, 'does not match'):
                CI.stage_artifact(archive, root / 'bad', 'daemon', commit, {**sdk, 'commit': 'c' * 40})

    def test_daemon_candidates_compare_the_reusable_workflow_without_upload_overwrite(self):
        shared_path = ROOT / CI.WORKFLOW
        shared = yaml.safe_load(shared_path.read_text())
        source = {'id': 12, 'head_sha': 'a' * 40, 'head_branch': 'main', 'event': 'push',
                  'head_repository': {'full_name': CI.REPOSITORY}, 'path': str(shared_path)}
        for platform in ('macos', 'windows'):
            backend_path = f'.github/workflows/daemon-{platform}-backend.yml'
            current = yaml.safe_load((ROOT / backend_path).read_text())
            previous = deepcopy(current)
            upload = next(step for step in previous['jobs']['build']['steps']
                          if step.get('uses', '').startswith('actions/upload-artifact@'))
            upload['with'].pop('overwrite')
            changed = deepcopy(previous)
            changed['jobs']['build']['if'] = 'false'

            def object_at(commit, path):
                if path == str(shared_path):
                    return 'shared'
                if path == backend_path:
                    return 'previous-backend'
                return 'same'

            for workflow, matches in ((previous, True), (changed, False)):
                workflows = {'shared': shared, 'previous-backend': workflow}
                with (
                    self.subTest(platform=platform, matches=matches),
                    patch.object(CI, 'WORKFLOW', str(shared_path)),
                    patch.object(CI, 'local_object', return_value='same'),
                    patch.object(CI, 'object_at', side_effect=object_at),
                    patch.object(CI, 'workflow_at', side_effect=workflows.__getitem__),
                    patch.object(CI, 'api', side_effect=[{'workflow_runs': [source]}, {'jobs': []}]) as api,
                ):
                    CI.find_reuse('daemon', platform, Path('unused'), None)
                    self.assertEqual(api.call_count, 2 if matches else 1)

    def test_artifact_selection_requires_current_digest_and_rejects_duplicates(self):
        artifact = {'name': 'desktop', 'id': 12, 'expired': False, 'digest': 'sha256:' + '1' * 64}
        self.assertEqual(CI.find_artifact([artifact], 'desktop'), artifact)
        self.assertIsNone(CI.find_artifact([{**artifact, 'expired': True}], 'desktop'))
        self.assertIsNone(CI.find_artifact([{**artifact, 'digest': None}], 'desktop'))
        self.assertIsNone(CI.find_artifact([artifact, {**artifact, 'id': 13}], 'desktop'))
