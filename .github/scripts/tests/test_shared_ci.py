"""Exercise the real selection/result shell scripts and the compiled CI dependency graph."""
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
            for suite in CI.SDK_SUITES:
                output = directory / suite
                script = next(step['run'] for step in JOBS[f'{suite}-changes']['steps'] if step.get('id') == 'select')
                env = {**os.environ, 'PATH': str(directory) + os.pathsep + os.environ['PATH'],
                       'CHANGED_PATHS': '\n'.join(paths), 'GITHUB_OUTPUT': str(output),
                       'EVENT': event, 'BEFORE': before,
                       'SCOPED': 'true' if event in ('pull_request', 'push') else 'false'}
                subprocess.run(['bash', '-e', '-o', 'pipefail', '-c', script], env=env, check=True, capture_output=True)
                selected[suite] = output.read_text().strip().split('=')[1] == 'true'
            return {suite for suite, active in selected.items() if active}

    def result(self, suite, selected=True, overrides=None, skip_packages=False, reused=None, capacity=()):
        job = JOBS[f'{suite}-result']
        results = {key: {'result': 'success' if selected else 'skipped'} for key in job['needs']}
        results[f'{suite}-changes']['result'] = 'success'
        if skip_packages:
            for key in results:
                if key.endswith(('ubuntu-packages', 'ubuntu-runtime')):
                    results[key]['result'] = 'skipped'
        for key, status in (overrides or {}).items():
            results[key]['result'] = status
        if reused:
            results[reused + '-reuse'] = {'result': 'success', 'outputs': {'run_id': '123'}}
        env = {**os.environ, 'RESULTS': json.dumps(results), 'SELECTED': str(selected).lower(),
               'DESKTOP': str(selected).lower(), 'LINUX_INTEGRATION': str(selected).lower(),
               'SKIP_LAUNCHPAD': str(skip_packages).lower(), 'GITHUB_STEP_SUMMARY': os.devnull,
               'MACOS_CAPACITY': str('macos' in capacity).lower(),
               'MACOS_SDK_CAPACITY': str('sdk' in capacity).lower()}
        check = next(step['run'] for step in job['steps'] if step.get('name') == 'Check job results')
        return subprocess.run(['bash', '-e', '-o', 'pipefail', '-c', check],
                              env=env, capture_output=True, text=True)

    def test_generated_workflow_is_current(self):
        self.assertEqual((ROOT / '.github/workflows/shared-ci.yml').read_text(), CI.generate())

    def test_desktop_pdf_integration_selection_and_result(self):
        workflow = CI.read('desktop-ci')
        jobs = workflow['jobs']
        select = next(step['run'] for step in JOBS['desktop-changes']['steps'] if step.get('id') == 'select')
        integration_jobs = {'linux-resolute', 'linux-daemon-resolute', 'linux-behave'}
        desktop_jobs = {'linux', 'macos', 'windows'}
        for job in integration_jobs:
            self.assertEqual(jobs[job]['if'], "needs.changes.outputs.linux_integration == 'true'")
        for job in desktop_jobs:
            self.assertEqual(jobs[job]['if'], "needs.changes.outputs.desktop == 'true'")
        cases = {
            'README.md': (False, False),
            'apps/desktop/gtk/meson.build': (True, True),
            '.github/workflows/desktop-ci.yml': (True, True),
            '.github/workflows/shared-ci.yml': (True, True),
            '.github/scripts/generate-shared-ci.py': (True, True),
            '.github/scripts/check-macos-capacity.py': (True, True),
            'daemon/docs/pdf-demonstrations/locke-commonplace-books-1706.pdf': (False, True),
            'daemon/tests/fixtures/ocr/fiche-par-idee.pdf': (False, True),
            'daemon/src/extraction/PdfText.cpp': (False, True),
            'daemon/src/translation/NativeTranslation.cpp': (False, True),
            'daemon/packaging/stage-french-translation.cmake': (False, True),
            'core/src/index/FtsIndexer.cpp': (False, True),
        }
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
                 (['contract/tests/conformance/test_extractions.py'], {'daemon'}),
                 (['contract/tests/conformance/holder_http.py'], {'daemon'}),
                 (['contract/tests/conformance/test_capi_maps.py'], {'core'}),
                 (['contract/tests/conformance/test_searchable.py', 'contract/tests/conformance/test_capi_maps.py'],
                  {'core', 'daemon'}),
                 (['contract/tests/conformance/test_cards.py'], {'core', 'daemon'}),
                 (['contract/tests/conformance/holder_capi.py'], {'core', 'daemon'}),
                 (['contract/tests/conformance/conftest.py'], {'core', 'daemon'}),
                 (['contract/tests/conformance/test_future.py'], {'core', 'daemon'}),
                 (['contract/compiler/ir.py'], {'core', 'daemon'}),
                 (['.github/actions/test-portable-ocr/action.yml'], {'daemon'}),
                 (['python/src/holder/client.py'], {'python'}),
                 (['python/scripts/test-installed-wheel.py'], {'python'}),
                 (['python/src/holder/_embedded/__init__.py'], {'python'}),
                 (['python/native/module.c'], {'python'}),
                 (['python/wheel-tools/repair-linux-wheel.py'], {'python'}),
                 (['python/wheel-tools/licenses/microsoft-runtime.txt'], {'python'}),
                 (['.github/scripts/check-core-boundary.py'], {'daemon', 'python'}),
                 (['VERSION'], set(CI.SDK_SUITES)),
                 (['.github/workflows/shared-ci.yml'], set(CI.SDK_SUITES)),
                 (['.github/scripts/check-macos-capacity.py'], set(CI.SDK_SUITES)),
                 (['.github/scripts/generate-shared-ci.py'], set(CI.SDK_SUITES))]
        for event in ('pull_request', 'push'):
            for paths, expected in cases:
                with self.subTest(event=event, paths=paths):
                    self.assertEqual(self.selected(paths, event), expected)
        self.assertEqual(self.selected([], 'workflow_dispatch'), set(CI.SDK_SUITES))
        self.assertEqual(self.selected(['VERSION'], 'push', '0' * 40), set(CI.SDK_SUITES))

    def test_selected_skipped_failed_and_cancelled_results(self):
        for suite in CI.SDK_SUITES:
            for selected in (True, False):
                with self.subTest(suite=suite, selected=selected):
                    result = self.result(suite, selected)
                    self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            # The shared SDK producers may run for another suite. This suite's SDK-ready
            # job is the gate, and these extra dependencies explain a skipped gate.
            suite_needs = [key for key in JOBS[f'{suite}-result']['needs'] if not key.startswith('sdk-')]
            for key in suite_needs:
                for status in ('failure', 'cancelled'):
                    with self.subTest(suite=suite, key=key, status=status):
                        self.assertNotEqual(self.result(suite, overrides={key: status}).returncode, 0)
            for key in suite_needs:
                if key != f'{suite}-changes':
                    self.assertNotEqual(self.result(suite, False, {key: 'success'}).returncode, 0)

    def test_only_confirmed_macos_cancellations_and_abandonments_pass(self):
        for suite in CI.SOURCES:
            macos = f'{suite}-macos'
            with self.subTest(suite=suite):
                for status in ('cancelled', 'abandoned'):
                    self.assertNotEqual(self.result(suite, overrides={macos: status}).returncode, 0)
                    result = self.result(suite, overrides={macos: status}, capacity=('macos',))
                    self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                for key, status in [(macos, 'failure'), (f'{suite}-windows', 'cancelled'),
                                    (f'{suite}-windows', 'abandoned')]:
                    self.assertNotEqual(self.result(suite, overrides={key: status}, capacity=('macos',)).returncode, 0)
                checkout = JOBS[f'{suite}-result']['steps'][0]
                self.assertIn("github.event_name == 'pull_request'", checkout['if'])
                self.assertIn("!contains(github.event.pull_request.labels.*.name, 'ci:full-python-wheels')", checkout['if'])
                self.assertIn('!cancelled()', checkout['if'])
                self.assertIn(f'''contains(fromJSON('["cancelled", "abandoned"]'), needs.{macos}.result)''',
                              checkout['if'])

    def test_sdk_capacity_only_excuses_jobs_that_need_the_missing_macos_sdk(self):
        for suite in CI.SDK_SUITES:
            macos = f'{suite}-macos'
            overrides = {'sdk-macos': 'cancelled', f'{suite}-sdk-ready': 'skipped'}
            if suite != 'python':
                overrides['sdk-index'] = 'skipped'
            if suite != 'core':
                overrides[macos] = overrides[macos + '-reuse'] = 'skipped'
            with self.subTest(suite=suite):
                self.assertNotEqual(self.result(suite, overrides=overrides).returncode, 0)
                result = self.result(suite, overrides=overrides, capacity=('sdk',))
                self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                abandoned = {**overrides, 'sdk-macos': 'abandoned'}
                self.assertNotEqual(self.result(suite, overrides=abandoned).returncode, 0)
                result = self.result(suite, overrides=abandoned, capacity=('sdk',))
                self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
                failures = ['sdk-linux', 'sdk-macos', 'sdk-windows', macos, f'{suite}-sdk-ready']
                if suite != 'python':
                    failures.append('sdk-index')
                for key in failures:
                    result = self.result(suite, overrides={**overrides, key: 'failure'}, capacity=('sdk',))
                    self.assertNotEqual(result.returncode, 0, key)
                if suite == 'core':
                    result = self.result(suite, overrides={**overrides, macos: 'skipped'}, capacity=('sdk',))
                    self.assertNotEqual(result.returncode, 0)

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
        self.assertIn('sdk-index', JOBS['core-sdk-ready']['needs'])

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
        self.assertFalse(any('cache/save' in step.get('uses', '') for step in job['steps']))
        backend = CI.read('daemon-linux-backend')['jobs']['build']['steps']
        self.assertFalse(any(step.get('name') == "Run the contract's conformance tests over HTTP"
                             or 'cache/save' in step.get('uses', '') for step in backend))

    def test_core_ubuntu_package_publication_waits_only_for_linux_checks(self):
        publisher = JOBS['core-publish-ubuntu-packages']
        self.assertEqual(publisher['if'], "github.event_name == 'push' && github.ref == 'refs/heads/main'")
        self.assertEqual(publisher['environment'], 'holder-sdk-publish')
        self.assertEqual(set(publisher['needs']), {
            'core-linux', 'core-conformance', 'core-coverage', 'core-ubuntu-packages', 'core-sanitizers',
        })
        pending = list(publisher['needs'])
        while pending:
            key = pending.pop()
            self.assertNotRegex(key, r'macos|windows|sdk-index|sdk-ready')
            pending.extend(JOBS[key].get('needs', []))

    def test_shared_resolute_package_serves_both_suites(self):
        producers = [key for key, job in JOBS.items()
                     if job.get('uses') == './.github/workflows/daemon-ubuntu-packages.yml'
                     and job['with']['series'] == 'resolute']
        self.assertEqual(producers, ['ubuntu-packages-resolute'])
        self.assertIn('ubuntu-packages-resolute', JOBS['desktop-linux-behave']['needs'])
        self.assertIn('ubuntu-packages-resolute', JOBS['daemon-ubuntu-packages']['needs'])
        self.assertIn('daemon-ubuntu-packages', JOBS['daemon-publish-ubuntu-packages']['needs'])
        self.assertIn("needs.desktop-changes.outputs.linux_integration == 'true' ||",
                      JOBS['ubuntu-packages-resolute']['if'])
        self.assertEqual(JOBS['desktop-linux']['env']['HOLDER_TEST_REQUIRE_TIMEZONE'], '1')
        step = JOBS['daemon-ubuntu-packages']['steps'][0]
        for event, noble, resolute, success in (
            ('pull_request', 'skipped', 'success', True),
            ('push', 'success', 'success', True),
            ('push', 'skipped', 'success', False),
            ('pull_request', 'skipped', 'failure', False),
        ):
            with self.subTest(event=event, noble=noble, resolute=resolute):
                result = subprocess.run(['bash', '-e', '-c', step['run']],
                                        env={**os.environ, 'GITHUB_EVENT_NAME': event,
                                             'NOBLE': noble, 'RESOLUTE': resolute}, capture_output=True)
                self.assertEqual(result.returncode == 0, success)

        # Daemon-only changes can build the shared package without selecting desktop.
        desktop = JOBS['desktop-result']
        dependencies = {name: {'result': 'skipped'} for name in desktop['needs']}
        dependencies['desktop-changes']['result'] = 'success'
        dependencies['ubuntu-packages-resolute']['result'] = 'success'
        script = next(step['run'] for step in desktop['steps'] if step.get('name') == 'Check job results')
        result = subprocess.run(
            ['bash', '-e', '-c', script],
            env={**os.environ, 'DESKTOP': 'false', 'LINUX_INTEGRATION': 'false',
                 'RESULTS': json.dumps(dependencies)}, capture_output=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_windows_daemon_restores_its_own_vcpkg_cache_and_only_saves_changes(self):
        steps = CI.read('daemon-windows-backend')['jobs']['build']['steps']
        restore = next(step for step in steps if step.get('name') == 'Restore vcpkg binary package cache')
        self.assertEqual(restore['with']['restore-keys'].splitlines(),
                         ['${{ steps.vcpkg-key.outputs.prefix }}', '${{ steps.vcpkg-key.outputs.legacy }}'])
        save = next(step for step in steps if step.get('id') == 'save-vcpkg')
        self.assertEqual(save['with']['key'], '${{ steps.restore-vcpkg.outputs.cache-primary-key }}')
        self.assertIn('steps.vcpkg-after.outputs.count != steps.vcpkg-before.outputs.count', save['if'])
        prune = next(step for step in steps if step.get('name') == 'Remove older vcpkg binary package caches')
        self.assertEqual(prune['if'], "steps.save-vcpkg.outcome == 'success'")
        key_step = next(step for step in steps if step.get('id') == 'vcpkg-key')
        self.assertEqual(key_step['env']['PACKAGE_INPUTS'], "${{ hashFiles('daemon/packaging/windows/sdk-deps/**') }}")
        presets = json.loads((ROOT / 'daemon/CMakePresets.json').read_text())
        variables = next(preset['cacheVariables'] for preset in presets['configurePresets']
                         if preset['name'] == 'windows-sdk-tests')
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / 'daemon').mkdir()
            output = root / 'output'
            env = {**os.environ, 'RUNNER_OS': 'Windows', 'PACKAGE_INPUTS': 'ports-and-triplets',
                   'LEGACY_INPUTS': 'old-preset', 'GITHUB_OUTPUT': str(output)}

            def prefix():
                (root / 'daemon/CMakePresets.json').write_text(json.dumps(presets))
                output.write_text('')
                subprocess.run(['bash', '-e', '-c', key_step['run']], cwd=root, env=env, check=True)
                return output.read_text().splitlines()[0]

            original = prefix()
            variables['HOLDER_CORE_SOURCE_DIR'] = 'local-core'
            variables['VCPKG_INSTALLED_DIR'] = 'another-output-directory'
            self.assertEqual(prefix(), original)
            variables['VCPKG_TARGET_TRIPLET'] = 'another-triplet'
            self.assertNotEqual(prefix(), original)

    def test_python_live_reuses_daemon_artifact_and_retains_standalone_fallback(self):
        live = JOBS['python-live']
        self.assertIn('daemon-linux', live['needs'])
        unavailable = live['steps'][0]
        self.assertEqual(unavailable['if'],
                         "needs.daemon-changes.outputs.daemon == 'true' && needs.daemon-linux.result != 'success'")
        self.assertIn('GITHUB_STEP_SUMMARY', unavailable['run'])
        self.assertIn('exit 1', unavailable['run'])
        archive = next(step for step in live['steps'] if step.get('name') == 'Download the Linux backend')
        self.assertIn('holder-daemon-linux-x86_64', archive['with']['name'])
        verify = next(step for step in live['steps'] if step.get('name') == 'Verify and unpack the Linux backend')
        self.assertIn('sha256sum --check', verify['run'])
        self.assertIn('holder-daemon-commit.txt', verify['run'])
        for step in live['steps']:
            if step.get('id') in ('key', 'restore', 'shelf'):
                self.assertIn("env.USE_DAEMON_ARTIFACT != 'true'", step['if'])
        standalone = CI.read('python-check')['jobs']['live']
        self.assertFalse(any('download-artifact' in step.get('uses', '') for step in standalone['steps']))
        self.assertTrue(any('linux-daemon-build' in step.get('uses', '') for step in standalone['steps']))

    def test_platform_consumers_use_their_sdk_and_wait_for_linux_gates(self):
        for platform in ('linux', 'macos', 'windows'):
            needs = JOBS[f'daemon-{platform}']['needs']
            self.assertIn(f'sdk-{platform}', needs)
            for other in {'linux', 'macos', 'windows'} - {platform}:
                self.assertNotIn(f'sdk-{other}', needs)
        for platform in ('macos', 'windows'):
            self.assertIn('daemon-linux', JOBS[f'daemon-{platform}']['needs'])
        self.assertIn('daemon-conformance', JOBS['daemon-macos']['needs'])
        self.assertIn('conformance', CI.read('daemon-ci')['jobs']['macos']['needs'])
        self.assertIn('sdk-linux', JOBS['python-live']['needs'])
        self.assertEqual(set(JOBS['python-sanitizers']['needs']), {'python-changes', 'sdk-linux'})
        self.assertIn('python-sanitizers', JOBS['python-result']['needs'])
        for platform in ('macos', 'windows'):
            self.assertEqual(set(JOBS[f'python-{platform}']['needs']),
                             {'python-changes', 'python-live', f'sdk-{platform}', f'python-{platform}-reuse'})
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
        self.assertEqual(producer['jobs']['sdk-linux']['strategy']['matrix']['platform'], ['linux'])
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

    def test_published_macos_sdk_is_checked_before_requesting_a_mac(self):
        workflow = CI.read('core-sdk')
        jobs = workflow['jobs']
        lookup = jobs['sdk-macos-published']
        native = jobs['sdk-macos']
        self.assertEqual(lookup['runs-on'], 'ubuntu-24.04')
        self.assertIn("!inputs.measure_cache", lookup['if'])
        self.assertEqual(set(native['needs']), {'sdk-linux', 'sdk-macos-published'})
        self.assertIn("inputs.measure_cache || needs.sdk-macos-published.outputs.found == 'false'", native['if'])
        self.assertEqual(native['runs-on'], 'macos-15')
        self.assertEqual(set(jobs['sdk-windows']['needs']), {'sdk-linux', 'sdk-windows-published'})
        self.assertEqual(set(jobs['index']['needs']),
                         {'sdk-linux', 'sdk-macos-published', 'sdk-macos', 'sdk-windows-published', 'sdk-windows'})
        self.assertEqual(jobs['sdk-windows-published']['runs-on'], 'ubuntu-24.04')
        self.assertEqual(jobs['sdk-windows-published']['env'],
                         {'SDK_PLATFORM': 'windows', 'SDK_ARCHITECTURE': 'x86_64'})
        self.assertIn('jobs.sdk-macos-published.outputs.commit',
                      workflow[True]['workflow_call']['outputs']['commit']['value'])
        uploads = [step for step in lookup['steps'] if 'upload-artifact' in step.get('uses', '')]
        self.assertEqual([step['with']['name'] for step in uploads],
                         ['core-selection-${{ env.SDK_PLATFORM }}', 'core-sdk-${{ env.SDK_PLATFORM }}-${{ inputs.build_type }}'])
        self.assertTrue(all(step['if'] == "steps.shelf.outputs.found == 'true'" for step in uploads))
        command = next(step['run'] for step in lookup['steps'] if step.get('id') == 'shelf')
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / 'scripts').mkdir()
            (directory / 'scripts/core-sdk.py').write_text(
                'import os\n'
                'def shelf(tree, build_type, output, system, architecture, version=None):\n'
                '    assert (tree, build_type, system, architecture, version) == '
                '("tree", "Release", "macos", "arm64", "0.2.7")\n'
                '    if os.environ["SHELF_RESULT"] == "invalid":\n'
                '        raise ValueError("checksum mismatch")\n'
                '    return output / "macos-sdk.tar.gz" if os.environ["SHELF_RESULT"] == "hit" else None\n'
            )
            output = directory / 'output'
            env = {**os.environ, 'GITHUB_OUTPUT': str(output), 'TREE': 'tree', 'BUILD_TYPE': 'Release',
                   'VERSION': '0.2.7', 'SDK_PLATFORM': 'macos', 'SDK_ARCHITECTURE': 'arm64'}
            for shelf_result, found in [('hit', 'true'), ('miss', 'false'), ('invalid', None)]:
                output.write_text('')
                result = subprocess.run(['bash', '-e', '-c', command], cwd=directory,
                                        env={**env, 'SHELF_RESULT': shelf_result}, capture_output=True)
                self.assertEqual(result.returncode == 0, found is not None, result.stderr)
                self.assertEqual(output.read_text(), f'found={found}\n' if found else '')

    def test_main_reuse_skips_native_work_only_with_successful_lookup(self):
        for suite in CI.SOURCES:
            for platform in ('macos', 'windows'):
                key = f'{suite}-{platform}'
                reuse = key + '-reuse'
                with self.subTest(suite=suite, platform=platform):
                    self.assertEqual(set(JOBS[reuse]['needs']), set(JOBS[key]['needs']) - {reuse})
                    self.assertEqual(JOBS[reuse]['runs-on'], 'ubuntu-24.04')
                    self.assertIn("github.event_name == 'pull_request'", JOBS[reuse]['if'])
                    self.assertIn(f"needs.{reuse}.outputs.run_id == ''", JOBS[key]['if'])
                    self.assertNotEqual(self.result(suite, overrides={key: 'skipped'}).returncode, 0)
                    self.assertEqual(self.result(suite, overrides={key: 'skipped'}, reused=key).returncode, 0)
                    self.assertNotEqual(self.result(suite, overrides={key: 'failure'}, reused=key).returncode, 0)

    def test_reused_artifact_must_upload_before_native_job_is_skipped(self):
        for suite in ('daemon', 'desktop'):
            for platform in ('macos', 'windows'):
                with self.subTest(suite=suite, platform=platform):
                    key = f'{suite}-{platform}'
                    lookup = JOBS[key + '-reuse']
                    steps = {step.get('id'): step for step in lookup['steps']}
                    self.assertTrue(steps['upload']['continue-on-error'])
                    self.assertIn("steps.lookup.outcome == 'success'", steps['upload']['if'])
                    self.assertIn("steps.upload.outcome == 'success'", steps['accepted']['if'])
                    self.assertIn("steps.upload.outputs.artifact-id != ''", steps['accepted']['if'])
                    self.assertEqual(lookup['outputs']['run_id'], '${{ steps.accepted.outputs.run_id }}')
                    native = JOBS[key]
                    if suite == 'daemon':
                        native = CI.read(f'daemon-{platform}-backend')['jobs']['build']
                    upload = next(step for step in native['steps'] if 'upload-artifact' in step.get('uses', ''))
                    self.assertEqual(upload['with']['overwrite'], "${{ github.event_name == 'pull_request' }}")
                    self.assertEqual(self.result(suite, overrides={key + '-reuse': 'success'}).returncode, 0)

    def test_python_release_checks_linux_wheels_first(self):
        workflow = CI.read('release-holder-python-pypi')
        jobs = workflow['jobs']
        linux = jobs['native-linux']
        other = jobs['native']
        self.assertIn('labeled', workflow[True]['pull_request']['types'])
        self.assertIn("github.event.label.name == 'ci:full-python-wheels'", jobs['portable']['if'])
        self.assertIn("github.event_name == 'workflow_dispatch'", jobs['portable']['outputs']['full-rehearsal'])
        self.assertIn("contains(github.event.pull_request.labels.*.name, 'ci:full-python-wheels')",
                      jobs['portable']['outputs']['full-rehearsal'])
        self.assertEqual(json.loads(jobs['core-sdk']['with']['platforms']), ['linux'])
        self.assertFalse(jobs['core-sdk']['with']['aggregate'])
        self.assertEqual(json.loads(jobs['desktop-sdk']['with']['platforms']), ['macos', 'windows'])
        self.assertTrue(jobs['desktop-sdk']['with']['aggregate'])
        self.assertEqual(set(jobs['desktop-sdk']['needs']), {'portable', 'native-linux'})
        self.assertIn("needs.portable.outputs.full-rehearsal == 'true'", jobs['desktop-sdk']['if'])
        self.assertIn("inputs.release_manifest == ''", jobs['desktop-sdk']['if'])
        self.assertEqual(linux['strategy']['matrix']['platform'], ['linux'])
        self.assertEqual(other['strategy']['matrix']['platform'], ['macos', 'windows'])
        self.assertEqual(linux['strategy']['matrix']['python'], other['strategy']['matrix']['python'])
        self.assertIn('native-linux', other['needs'])
        self.assertIn("needs.native-linux.result == 'success'", other['if'])
        self.assertIn('desktop-sdk', other['needs'])
        self.assertIn("needs.portable.outputs.full-rehearsal == 'true'", other['if'])
        self.assertIn("needs.desktop-sdk.result == 'success'", other['if'])
        self.assertIn("needs.desktop-sdk.result == 'skipped' && inputs.release_manifest != ''", other['if'])
        self.assertEqual(set(jobs['distributions']['needs']), {'portable', 'native-linux', 'native'})

    def test_result_names_manual_release_and_android_paths(self):
        self.assertEqual({job.get('name') for key, job in JOBS.items() if key.endswith('-result')},
                         {'Core CI result', 'Daemon CI result', 'Python check result', 'Desktop CI result'})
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
