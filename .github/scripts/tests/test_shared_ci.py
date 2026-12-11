"""Exercise the real selection/result shell scripts and the compiled CI dependency graph."""
from fnmatch import fnmatchcase
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import yaml

ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location('shared_ci', ROOT / '.github/scripts/generate-shared-ci.py')
CI = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CI)
GRAPH = yaml.safe_load(CI.generate())
JOBS = GRAPH['jobs']


class SharedCITests(unittest.TestCase):
    def test_launchpad_only_builds_current_packages(self):
        workflow = yaml.safe_load((CI.WORKFLOWS / 'release-launchpad.yml').read_text())
        source = workflow[True]['workflow_dispatch']['inputs']['packages']
        self.assertEqual(source['default'], 'all')
        self.assertEqual(source['options'], ['all', 'core', 'daemon', 'desktop'])
        matrix = workflow['jobs']['upload']['strategy']['matrix']['package']
        self.assertTrue(matrix.endswith("|| '[\"core\", \"daemon\", \"desktop\"]') }}"))


    def selected(self, paths, event='pull_request', before='a' * 40):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            git = directory / 'git'
            git.write_text('#!/bin/bash\nprintf "%s\\n" "$CHANGED_PATHS"\n')
            git.chmod(0o755)
            selected = {}
            for suite in CI.SOURCES:
                output = directory / suite
                script = next(step['run'] for step in JOBS[f'{suite}-changes']['steps'] if step.get('id') == 'select')
                env = {**os.environ, 'PATH': str(directory) + os.pathsep + os.environ['PATH'],
                       'CHANGED_PATHS': '\n'.join(paths), 'GITHUB_OUTPUT': str(output),
                       'EVENT': event, 'BEFORE': before,
                       'SCOPED': 'true' if event in ('pull_request', 'push') else 'false'}
                subprocess.run(['bash', '-e', '-o', 'pipefail', '-c', script], env=env, check=True, capture_output=True)
                selected[suite] = output.read_text().strip().split('=')[1] == 'true'
            return {suite for suite, active in selected.items() if active}

    def result(self, suite, selected=True, overrides=None, skip_packages=False):
        job = JOBS[f'{suite}-result']
        results = {key: {'result': 'success' if selected else 'skipped'} for key in job['needs']}
        results[f'{suite}-changes']['result'] = 'success'
        if skip_packages:
            for key in results:
                if key.endswith(('ubuntu-packages', 'ubuntu-runtime')):
                    results[key]['result'] = 'skipped'
        for key, status in (overrides or {}).items():
            results[key]['result'] = status
        env = {**os.environ, 'RESULTS': json.dumps(results), 'SELECTED': str(selected).lower(),
               'SKIP_LAUNCHPAD': str(skip_packages).lower(), 'GITHUB_STEP_SUMMARY': os.devnull}
        return subprocess.run(['bash', '-e', '-o', 'pipefail', '-c', job['steps'][0]['run']],
                              env=env, capture_output=True, text=True)

    def test_generated_workflow_is_current(self):
        self.assertEqual((ROOT / '.github/workflows/shared-ci.yml').read_text(), CI.generate())

    def test_desktop_pdf_integration_selection_and_result(self):
        workflow = CI.read('desktop-ci')
        jobs = workflow['jobs']
        select = next(step['run'] for step in jobs['changes']['steps'] if step.get('id') == 'select')
        integration_jobs = {'linux-resolute', 'linux-daemon-resolute', 'linux-behave'}
        desktop_jobs = {'linux', 'macos', 'windows'}
        for job in integration_jobs:
            self.assertEqual(jobs[job]['if'], "needs.changes.outputs.linux_integration == 'true'")
        for job in desktop_jobs:
            self.assertEqual(jobs[job]['if'], "needs.changes.outputs.desktop == 'true'")
        cases = {
            'README.md': (False, False),
            'apps/desktop/gtk/meson.build': (True, True),
            'daemon/docs/pdf-demonstrations/locke-commonplace-books-1706.pdf': (False, True),
            'daemon/tests/fixtures/ocr/fiche-par-idee.pdf': (False, True),
            'daemon/src/extraction/PdfText.cpp': (False, True),
            'daemon/src/translation/NativeTranslation.cpp': (False, True),
            'daemon/packaging/stage-french-translation.cmake': (False, True),
            'core/src/index/FtsIndexer.cpp': (False, True),
        }
        push_paths = workflow[True]['push']['paths']
        for path, (_, integration) in cases.items():
            with self.subTest(push_path=path):
                self.assertEqual(any(fnmatchcase(path, pattern) for pattern in push_paths), integration)
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            git = directory / 'git'
            git.write_text('#!/bin/bash\nif [[ "$1" == diff ]]; then printf "%s\\n" "$CHANGED_PATH"; fi\n')
            git.chmod(0o755)
            output = directory / 'output'
            for event in ('pull_request', 'push'):
                for path, (desktop, integration) in cases.items():
                    with self.subTest(event=event, path=path):
                        output.write_text('')
                        env = {**os.environ, 'PATH': f'{directory}:{os.environ["PATH"]}',
                               'EVENT': event, 'BUILD_TYPE': '', 'BEFORE': 'base',
                               'CHANGED_PATH': path, 'GITHUB_OUTPUT': str(output)}
                        subprocess.run(['bash', '-e', '-o', 'pipefail', '-c', select],
                                       env=env, check=True, capture_output=True)
                        self.assertEqual(output.read_text().splitlines(),
                                         [f'desktop={str(desktop).lower()}',
                                          f'linux_integration={str(integration).lower()}'])

        results = {'changes': {'result': 'success'}}
        results.update({job: {'result': 'success'} for job in integration_jobs})
        results.update({job: {'result': 'skipped'} for job in desktop_jobs})
        check = ['bash', '-e', '-o', 'pipefail', '-c', jobs['result']['steps'][0]['run']]
        env = {**os.environ, 'DESKTOP': 'false', 'LINUX_INTEGRATION': 'true'}
        for status, passes in [('success', True), ('skipped', False), ('failure', False)]:
            with self.subTest(behave_result=status):
                results['linux-behave']['result'] = status
                run = subprocess.run(check, env={**env, 'RESULTS': json.dumps(results)}, capture_output=True)
                self.assertEqual(run.returncode == 0, passes, run.stderr)

    def test_path_selection_on_pull_requests_and_main_pushes(self):
        cases = [(['README.md'], set()), (['core/src/models/Card.cpp'], {'core', 'daemon', 'python'}),
                 (['core/tests/example.cpp'], {'core', 'python'}),
                 (['core/src/capi/holder.cpp'], {'core', 'python'}),
                 (['daemon/src/main.cpp'], {'daemon'}), (['python/README.md'], {'python'}),
                 (['.github/actions/test-portable-ocr/action.yml'], {'daemon'}),
                 (['python/src/holder/client.py'], {'python'}),
                 (['python/scripts/test-installed-wheel.py'], {'python'}),
                 (['python/src/holder/_embedded/__init__.py'], {'python'}),
                 (['python/native/module.c'], {'python'}),
                 (['python/wheel-tools/repair-linux-wheel.py'], {'python'}),
                 (['python/wheel-tools/licenses/microsoft-runtime.txt'], {'python'}),
                 (['.github/scripts/check-core-boundary.py'], {'daemon', 'python'}),
                 (['VERSION'], set(CI.SOURCES)),
                 (['.github/workflows/shared-ci.yml'], set(CI.SOURCES)),
                 (['.github/scripts/generate-shared-ci.py'], set(CI.SOURCES))]
        for event in ('pull_request', 'push'):
            for paths, expected in cases:
                with self.subTest(event=event, paths=paths):
                    self.assertEqual(self.selected(paths, event), expected)
        self.assertEqual(self.selected([], 'workflow_dispatch'), set(CI.SOURCES))
        self.assertEqual(self.selected(['VERSION'], 'push', '0' * 40), set(CI.SOURCES))

    def test_selected_skipped_failed_and_cancelled_results(self):
        for suite in CI.SOURCES:
            for selected in (True, False):
                with self.subTest(suite=suite, selected=selected):
                    result = self.result(suite, selected)
                    self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            for key in JOBS[f'{suite}-result']['needs']:
                for status in ('failure', 'cancelled'):
                    with self.subTest(suite=suite, key=key, status=status):
                        self.assertNotEqual(self.result(suite, overrides={key: status}).returncode, 0)
            for key in JOBS[f'{suite}-result']['needs']:
                if key != f'{suite}-changes':
                    self.assertNotEqual(self.result(suite, False, {key: 'success'}).returncode, 0)

    def test_labelled_package_skips(self):
        result = self.result('daemon', skip_packages=True)
        self.assertEqual(result.returncode, 0, result.stderr + result.stdout)

    def test_graph_is_acyclic_and_all_dependencies_exist(self):
        visited, visiting = set(), set()

        def visit(key):
            self.assertIn(key, JOBS)
            self.assertNotIn(key, visiting)
            if key in visited:
                return
            visiting.add(key)
            for parent in JOBS[key].get('needs', []):
                visit(parent)
            visiting.remove(key)
            visited.add(key)

        for key in JOBS:
            visit(key)

    def test_one_sdk_producer_per_platform_and_configuration(self):
        producers = {key: job for key, job in JOBS.items() if job.get('uses') == './.github/workflows/core-sdk.yml'}
        self.assertEqual(set(producers), {'sdk-linux', 'sdk-macos', 'sdk-windows'})
        for platform in ('linux', 'macos', 'windows'):
            self.assertEqual(json.loads(producers[f'sdk-{platform}']['with']['platforms']), [platform])
            self.assertFalse(producers[f'sdk-{platform}']['with']['aggregate'])
            self.assertIn("needs.python-changes.outputs.python == 'true'", producers[f'sdk-{platform}']['if'])
            if platform != 'linux':
                self.assertIn('sdk-linux', producers[f'sdk-{platform}']['needs'])
        self.assertNotIn('sdk-macos', JOBS['sdk-windows']['needs'])
        self.assertNotIn('sdk-windows', JOBS['sdk-macos']['needs'])

    def test_daemon_only_runs_keep_the_aggregate_staging_selection(self):
        self.assertIn("needs.daemon-changes.outputs.daemon == 'true'", JOBS['sdk-index']['if'])
        self.assertIn('sdk-index', JOBS['daemon-sdk-ready']['needs'])
        self.assertIn('core-sdk-ready', JOBS['core-result']['needs'])
        self.assertNotIn('sdk-index', JOBS['core-result']['needs'])

    def test_daemon_conformance_uses_the_linux_artifact_and_gates_publication(self):
        job = JOBS['daemon-conformance']
        self.assertEqual(set(job['needs']), {'daemon-resolve', 'daemon-linux'})
        self.assertEqual(job['steps'][0]['with']['ref'], '${{ needs.daemon-resolve.outputs.daemon_commit }}')
        downloads = [step for step in job['steps'] if 'download-artifact' in step.get('uses', '')]
        self.assertEqual(len(downloads), 1)
        self.assertEqual(downloads[0]['with']['name'],
                         "holder-daemon-linux-x86_64${{ env.BUILD_TYPE == 'Release' && '-release' || '' }}")
        self.assertIn('daemon-conformance', JOBS['daemon-result']['needs'])
        self.assertIn('daemon-conformance', JOBS['daemon-publish-linux-daemon']['needs'])
        conformance = next(i for i, step in enumerate(job['steps'])
                           if step.get('name') == "Run the contract's conformance tests over HTTP")
        cache = next(i for i, step in enumerate(job['steps']) if 'cache/save' in step.get('uses', ''))
        self.assertLess(conformance, cache)
        backend = CI.read('daemon-linux-backend')['jobs']['build']['steps']
        self.assertFalse(any(step.get('name') == "Run the contract's conformance tests over HTTP"
                             or 'cache/save' in step.get('uses', '') for step in backend))

    def test_platform_consumers_use_their_sdk_and_wait_for_linux_gates(self):
        for platform in ('linux', 'macos', 'windows'):
            needs = JOBS[f'daemon-{platform}']['needs']
            self.assertIn(f'sdk-{platform}', needs)
            for other in {'linux', 'macos', 'windows'} - {platform}:
                self.assertNotIn(f'sdk-{other}', needs)
        for platform in ('macos', 'windows'):
            self.assertIn('daemon-linux', JOBS[f'daemon-{platform}']['needs'])
        self.assertIn('sdk-linux', JOBS['python-live']['needs'])
        self.assertEqual(set(JOBS['python-sanitizers']['needs']), {'python-changes', 'sdk-linux'})
        self.assertIn('python-sanitizers', JOBS['python-result']['needs'])
        for platform in ('macos', 'windows'):
            self.assertEqual(set(JOBS[f'python-{platform}']['needs']),
                             {'python-changes', 'python-live', f'sdk-{platform}'})
            self.assertIn(f'python-{platform}', JOBS['python-result']['needs'])
            self.assertIn('core-linux', JOBS[f'core-{platform}']['needs'])
            self.assertIn('linux', CI.read('desktop-ci')['jobs'][platform]['needs'])
        self.assertNotIn('sdk-index', JOBS['python-sdk-ready']['needs'])
        for key in ('core-coverage', 'core-sanitizers', 'core-linux', 'core-macos', 'core-windows'):
            self.assertIn('sdk-linux', JOBS[key]['needs'])
            self.assertNotIn('sdk-macos', JOBS[key]['needs'])
            self.assertNotIn('sdk-windows', JOBS[key]['needs'])
        # Independent source/format/type checks still run if the Linux producer fails.
        for key in ('core-format', 'daemon-checks', 'python-check'):
            self.assertFalse(any(parent.startswith('sdk-') for parent in JOBS[key]['needs']))

    def test_platform_artifacts_and_tree_guard(self):
        action = yaml.safe_load((ROOT / '.github/actions/core-sdk/action.yml').read_text())
        downloads = [step for step in action['runs']['steps'] if 'download-artifact' in step.get('uses', '')]
        self.assertIn('core-selection-${{ runner.os', downloads[0]['with']['name'])
        producer = yaml.safe_load((CI.WORKFLOWS / 'core-sdk.yml').read_text())
        self.assertTrue(producer[True]['workflow_call']['inputs']['aggregate']['default'])
        self.assertEqual(producer['jobs']['sdk']['strategy']['fail-fast'], False)
        self.assertEqual(producer['jobs']['sdk']['needs'], 'sdk-linux')
        self.assertEqual(producer['jobs']['sdk']['strategy']['matrix']['exclude'], [{'platform': 'linux'}])
        self.assertEqual(producer['jobs']['sdk-linux']['strategy']['matrix']['platform'], ['linux'])
        self.assertEqual(set(producer['jobs']['index']['needs']), {'sdk-linux', 'sdk'})
        guard = next(step['run'] for step in action['runs']['steps'] if step.get('name') == "Verify the run selection's core tree")
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / 'out').mkdir()
            git = directory / 'git'
            git.write_text('#!/bin/bash\nprintf "%s\\n" "' + 'a' * 40 + '"\n')
            git.chmod(0o755)
            env = {**os.environ, 'PATH': str(directory) + os.pathsep + os.environ['PATH']}
            for tree, valid in [('a' * 40, True), ('b' * 40, False), (None, False)]:
                (directory / 'out/core-selection.json').write_text(json.dumps({'core_tree': tree}))
                result = subprocess.run(['bash', '-e', '-c', guard], cwd=directory, env=env, capture_output=True)
                self.assertEqual(result.returncode == 0, valid, result.stderr)

    def test_python_release_checks_linux_wheels_first(self):
        jobs = CI.read('release-holder-python-pypi')['jobs']
        linux = jobs['native-linux']
        other = jobs['native']
        self.assertEqual(linux['strategy']['matrix']['platform'], ['linux'])
        self.assertEqual(other['strategy']['matrix']['platform'], ['macos', 'windows'])
        self.assertEqual(linux['strategy']['matrix']['python'], other['strategy']['matrix']['python'])
        self.assertIn('native-linux', other['needs'])
        self.assertIn("needs.native-linux.result == 'success'", other['if'])
        self.assertEqual(set(jobs['distributions']['needs']), {'portable', 'native-linux', 'native'})

    def test_result_names_manual_release_and_android_paths(self):
        self.assertEqual({job.get('name') for key, job in JOBS.items() if key.endswith('-result')},
                         {'Core CI result', 'Daemon CI result', 'Python check result'})
        for name in CI.SOURCES.values():
            triggers = yaml.safe_load((CI.WORKFLOWS / f'{name}.yml').read_text())[True]
            self.assertIn('workflow_dispatch', triggers)
            self.assertNotIn('pull_request', triggers)
            self.assertNotIn('push', triggers)
        daemon = yaml.safe_load((CI.WORKFLOWS / 'daemon-ci.yml').read_text())
        self.assertEqual(daemon['jobs']['core-sdk']['with']['build_type'], "${{ inputs.core_build_type || 'RelWithDebInfo' }}")
        self.assertEqual(daemon['jobs']['linux']['with']['daemon_commit'], '${{ needs.resolve.outputs.daemon_commit }}')
        for platform in ('macos', 'windows'):
            self.assertIn('linux', daemon['jobs'][platform]['needs'])
        self.assertNotIn('android', ' '.join(JOBS))
        self.assertIn("github.event.pull_request.number || github.run_id", GRAPH['concurrency']['group'])
        self.assertEqual(GRAPH['concurrency']['cancel-in-progress'], "${{ github.event_name == 'pull_request' }}")


if __name__ == '__main__':
    unittest.main()
