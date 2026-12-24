import hashlib
import http.server
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import threading
import unittest
from unittest.mock import patch
import urllib.error
import urllib.request

import yaml


ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / '.github/actions/windows-packages/packages.py'
SPEC = importlib.util.spec_from_file_location('windows_packages', SCRIPT)
PACKAGES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGES)


class Response(io.BytesIO):
    def __init__(self, data, length=None):
        super().__init__(data)
        self.headers = {'Content-Length': str(len(data) if length is None else length)}


def abi(text):
    return hashlib.sha256(text.encode()).hexdigest()


class WindowsPackagesTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.cache = self.root / 'cache'
        self.record = self.root / 'windows-packages.txt'
        self.output = self.root / 'output'
        self.installed = self.root / 'installed'

    def build(self, *names, stale=()):
        """What vcpkg leaves behind: a zip for each package, and a list of those installed."""
        for name in (*names, *stale):
            path = self.cache / abi(name)[:2] / f'{abi(name)}.zip'
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
        # A first run leaves one file for each install, and no merged list.
        updates = self.installed / 'vcpkg/updates'
        updates.mkdir(parents=True, exist_ok=True)
        for number, name in enumerate(names):
            (updates / f'{number:010}').write_bytes(
                f'Package: {name}\r\nVersion: 1\r\nAbi: {abi(name)}\r\nStatus: install ok installed\r\n'.encode())

    def pack(self):
        return PACKAGES.pack(self.installed, self.cache, self.record, self.output)

    def fetch(self, *responses):
        with patch.object(PACKAGES.urllib.request, 'urlopen', side_effect=responses) as opened, \
                patch.object(PACKAGES.time, 'sleep'):
            return PACKAGES.fetch('core', self.root / 'restored', self.record, 'token'), opened

    def listing(self, *tags):
        return Response(json.dumps([{'ref': f'refs/tags/{tag}'} for tag in tags]).encode())

    def assets(self):
        return [Response((self.output / name).read_bytes()) for name in (PACKAGES.CHECKSUM, PACKAGES.ARCHIVE)]

    def release(self):
        return [self.listing('windows-packages-core-5-1'), *self.assets()]

    def missing(self):
        return urllib.error.HTTPError('https://example.invalid', 404, 'Not found', {}, None)

    def test_a_published_set_is_restored_and_not_published_again(self):
        self.build('zlib', 'curl', stale=['old-zlib'])
        self.assertTrue(self.pack())
        subprocess.run(['sha256sum', '--check', PACKAGES.CHECKSUM], cwd=self.output, check=True, capture_output=True)
        found, opened = self.fetch(*self.release())
        self.assertTrue(found)
        restored = {path.stem: path.read_text() for path in (self.root / 'restored').rglob('*.zip')}
        self.assertEqual(restored, {abi('zlib'): 'zlib', abi('curl'): 'curl'})
        self.assertFalse(self.pack())
        # A build needing one more package publishes the whole set again.
        self.build('zlib', 'curl', 'icu')
        self.assertTrue(self.pack())
        with tarfile.open(self.output / PACKAGES.ARCHIVE) as archive:
            self.assertEqual({Path(name).stem for name in archive.getnames()}, {abi('zlib'), abi('curl'), abi('icu')})
        # Only the listing needs the token: release downloads redirect to another host.
        self.assertEqual([call.args[0].has_header('Authorization') for call in opened.call_args_list],
                         [True, False, False])

    def test_a_merged_list_of_installed_packages_is_read_too(self):
        self.build('zlib')
        (self.installed / 'vcpkg/status').write_text(f'Package: curl\nAbi: {abi("curl")}\n')
        self.assertEqual(PACKAGES.installed_hashes(self.installed), {abi('zlib'), abi('curl')})

    def test_both_kept_sets_are_used(self):
        self.build('old-compiler')
        self.pack()
        old = self.assets()
        (self.installed / 'vcpkg/updates/0000000000').unlink()
        self.build('new-compiler')
        self.pack()
        tags = self.listing('windows-packages-core-5-1', 'windows-packages-core-6-1')
        found, opened = self.fetch(tags, *self.assets(), *old)
        self.assertTrue(found)
        self.assertIn('core-6-1', opened.call_args_list[1].args[0].full_url)
        # So builds that alternate between two compilers don't keep replacing each other's packages.
        self.assertFalse(self.pack())
        self.build('old-compiler')
        self.assertFalse(self.pack())

    def test_an_older_set_is_used_when_the_newest_is_incomplete(self):
        self.build('zlib')
        self.pack()
        tags = self.listing('windows-packages-core-5-1', 'windows-packages-core-6-1')
        found, _ = self.fetch(tags, *(self.missing() for _ in range(3)), *self.assets())
        self.assertTrue(found)

    def test_a_download_cut_short_is_tried_again(self):
        self.build('zlib')
        self.pack()
        archive = (self.output / PACKAGES.ARCHIVE).read_bytes()

        class Server(http.server.BaseHTTPRequestHandler):
            requests = 0

            def do_GET(self):
                type(self).requests += 1
                self.send_response(200)
                self.send_header('Content-Length', str(len(archive)))
                self.end_headers()
                self.wfile.write(archive[:100] if type(self).requests == 1 else archive)

            def log_message(self, *args):
                pass

        with http.server.HTTPServer(('127.0.0.1', 0), Server) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            self.addCleanup(server.shutdown)
            real = urllib.request.urlopen
            url = f'http://127.0.0.1:{server.server_port}/'

            def served(request, timeout):
                if 'api.github.com' in request.full_url:
                    return self.listing('windows-packages-core-5-1')
                if request.full_url.endswith('.sha256'):
                    return Response((self.output / PACKAGES.CHECKSUM).read_bytes())
                return real(url, timeout=timeout)

            with patch.object(PACKAGES.urllib.request, 'urlopen', served), patch.object(PACKAGES.time, 'sleep'):
                self.assertTrue(PACKAGES.fetch('core', self.root / 'restored', self.record))
            server.shutdown()
        self.assertEqual(Server.requests, 2)

    def test_the_newest_two_runs_are_chosen(self):
        refs = [{'ref': f'refs/tags/windows-packages-{end}'}
                for end in ('core-9-2', 'core-10-1', 'core-10-2', 'core-debug-99-1', 'core-11')]
        self.assertEqual(PACKAGES.newest_tags(refs, 'core'), ['windows-packages-core-10-2', 'windows-packages-core-10-1'])
        self.assertEqual(PACKAGES.newest_tags(refs, 'daemon'), [])

    def test_a_missing_or_unreachable_set_is_built_instead(self):
        self.assertFalse(self.fetch(Response(b'[]'))[0])
        limited = [urllib.error.HTTPError('https://example.invalid', 429, 'Too many', {}, None)
                   for _ in range(2)]
        self.assertFalse(self.fetch(*limited, TimeoutError())[0])
        self.assertFalse(self.record.exists())

    def test_a_failed_download_is_tried_again(self):
        self.build('zlib')
        self.pack()
        self.assertTrue(self.fetch(ConnectionResetError(), *self.release())[0])

    def test_a_damaged_set_is_refused(self):
        self.build('zlib')
        self.pack()
        listing, checksum, archive = self.release()
        with self.assertRaisesRegex(ValueError, 'checksum'):
            self.fetch(listing, checksum, Response(archive.read() + b'more'))
        self.assertFalse((self.root / 'restored').exists())

    def test_only_packages_are_unpacked(self):
        self.output.mkdir()
        with tarfile.open(self.output / PACKAGES.ARCHIVE, 'w') as archive:
            archive.addfile(tarfile.TarInfo('../outside.zip'))
        digest = PACKAGES.digest(self.output / PACKAGES.ARCHIVE)
        (self.output / PACKAGES.CHECKSUM).write_text(f'{digest}  {PACKAGES.ARCHIVE}\n')
        with self.assertRaisesRegex(ValueError, 'Unexpected file'):
            self.fetch(*self.release())
        self.assertFalse((self.root / 'outside.zip').exists())

    def publish(self, script, *args, env=None, listed_after=3, published=()):
        """Run a publishing script against a stand-in for gh, which lists a new draft late.

        When it does, it still lists a deleted draft too, and refuses to change that one.
        """
        tools = self.root / 'bin'
        tools.mkdir(exist_ok=True)
        log = self.root / 'log'
        log.write_text('')
        (tools / 'gh').write_text(
            '#!/usr/bin/env bash\necho "$*" | head -1 >> "$LOG"\n'
            'case "$*" in\n'
            '  *"select(.draft and .tag_name"*)\n'
            f'    [[ $(grep -c "select(.draft and .tag_name" "$LOG") -lt {listed_after} ]] || printf "11\\n22\\n" ;;\n'
            '  *"PATCH"*releases/11*) exit 1 ;;\n'
            '  *"select(.draft and (.tag_name"*) echo 11 ;;\n'
            '  *"select(.draft == false"*\'"\\(.created_at)\'*) cat "$PUBLISHED" ;;\n'
            '  *"select(.draft == false"*contains*) jq -r "${@: -1}" "$PUBLISHED" ;;\n'
            'esac\n')
        (tools / 'gh').chmod(0o755)
        (self.root / 'published').write_text(''.join(f'{line}\n' for line in published))
        result = subprocess.run(
            [ROOT / '.github/scripts' / script, *map(str, args)], cwd=ROOT, capture_output=True, text=True,
            env={**os.environ, 'PATH': f'{tools}:{os.environ["PATH"]}', 'LOG': str(log), 'PUBLISHED': str(self.root / 'published'), 'GH_TOKEN': 'x',
                 'RUN_URL': 'https://example.invalid', 'GITHUB_RUN_ID': '7', 'GITHUB_RUN_ATTEMPT': '2',
                 'DRAFT_LOOKUP_DELAY': '0', **(env or {})})
        return result, log.read_text()

    def test_publishing_replaces_a_failed_draft_and_prunes(self):
        self.build('zlib')
        self.pack()
        result, calls = self.publish('publish-windows-packages.sh', self.output, 'core')
        self.assertEqual(result.returncode, 0, result.stderr)
        order = [calls.rindex(text) for text in (
            '-X DELETE repos/HolderTeam/holder-sdk/releases/11',
            'release create windows-packages-core-7-2 --repo HolderTeam/holder-sdk --target main --draft',
            '-X PATCH repos/HolderTeam/holder-sdk/releases/22 -F draft=false -f make_latest=false',
            'startswith("windows-packages-core-"))) | "')]
        self.assertEqual(order, sorted(order))
        self.assertNotIn('DELETE repos/HolderTeam/holder-sdk/releases/22', calls)

    def test_a_set_that_is_already_published_is_skipped(self):
        self.build('zlib')
        self.pack()
        names = f"{abi('zlib')[:2]}/{abi('zlib')}.zip\n"
        packages = f'Package set {hashlib.sha256(names.encode()).hexdigest()[:32]}'
        checksum, archive = ({'name': name, 'state': 'uploaded'} for name in (PACKAGES.CHECKSUM, PACKAGES.ARCHIVE))
        release = {'draft': False, 'tag_name': 'windows-packages-core-5-1', 'body': f'For CI. {packages}. More.',
                   'assets': [checksum, archive]}
        for change, skipped in (({}, True), ({'body': None}, False), ({'draft': True}, False),
                                ({'tag_name': 'windows-packages-daemon-5-1'}, False),
                                ({'assets': [checksum]}, False), ({'assets': [archive]}, False),
                                ({'assets': [checksum, {**archive, 'state': 'starter'}]}, False)):
            with self.subTest(change=change):
                published = [json.dumps([{**release, **change}])]
                result, calls = self.publish('publish-windows-packages.sh', self.output, 'core', published=published)
                self.assertEqual(result.returncode, 0, result.stderr)
                # Older sets go first: jobs don't fetch those, so they can't count as duplicates.
                self.assertLess(calls.index('\\(.created_at)'), calls.index('contains("Package set'))
                self.assertEqual('already has these packages' in result.stdout, skipped)
                self.assertEqual('release create' not in calls, skipped)

    def test_pruning_keeps_the_sets_that_are_fetched(self):
        # Run 101 published last. Releases of the same holder-sdk commit share a creation time.
        published = [f'2026-12-24T00:00:00Z {number} windows-packages-core-{run}'
                     for number, run in ((1, '99-1'), (2, '102-1'), (3, '103-1'), (4, '101-1'))]
        _, calls = self.publish('prune-sdk-releases.sh', 'windows-packages-core-', 2, 'by-run', published=published)
        deleted = [line.rsplit('/', 1)[1] for line in calls.splitlines() if 'DELETE' in line and '/releases/' in line]
        self.assertEqual(deleted, ['4', '1'])
        _, calls = self.publish('prune-sdk-releases.sh', 'windows-packages-core-', 2, published=published)
        deleted = [line.rsplit('/', 1)[1] for line in calls.splitlines() if 'DELETE' in line and '/releases/' in line]
        self.assertEqual(deleted, ['2', '1'])

    def test_every_publisher_waits_for_its_draft_to_be_listed(self):
        def checksum(folder, name, listing):
            folder.mkdir(exist_ok=True)
            (folder / name).write_text(name)
            (folder / listing).write_text(f'{hashlib.sha256(name.encode()).hexdigest()}  {name}\n')

        daemon, debs, core = (self.root / name for name in ('daemon', 'debs', 'core'))
        checksum(daemon, 'daemon.tar.gz', 'daemon.tar.gz.sha256')
        checksum(debs, 'daemon.deb', 'packages.sha256')
        checksum(core, 'noble.deb', 'libholder-noble.sha256')
        checksum(core, 'resolute.deb', 'libholder-resolute.sha256')
        sdk = self.root / 'sdk'
        sdk.mkdir()
        (sdk / 'sdk.tar.gz').write_text('sdk')
        selection = self.root / 'selection.json'
        selection.write_text(json.dumps({'version': '1.0.0', 'core_tree': 'abc', 'commit': 'def',
                                         'assets': [{'name': 'sdk.tar.gz'}]}))
        for script, args, env, latest in (
                ('publish-daemon-build.sh', (daemon, 'linux-daemon-ubuntu-24.04-abc'), {}, 'false'),
                ('publish-daemon-debs.sh', (debs, 'ubuntu-daemon-debs-noble-abc'), {}, 'false'),
                ('publish-core-debs.sh', (core,), {}, 'false'),
                ('publish-core-sdk.sh', (sdk, selection, 'abc'), {}, 'false'),
                ('publish-core-sdk.sh', (sdk, selection, 'abc'), {'SDK_RELEASE': 'holder-v1.0.0'}, 'true')):
            with self.subTest(script=script, latest=latest):
                (sdk / 'sdk-index.json').unlink(missing_ok=True)
                result, calls = self.publish(script, *args, env=env)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f'releases/22 -F draft=false -f make_latest={latest}', calls)

    def test_publishing_fails_when_the_draft_never_appears(self):
        result, calls = self.publish('publish-sdk-draft.sh', 'daemon-abc', listed_after=99)
        self.assertEqual(result.returncode, 1)
        self.assertNotIn('PATCH', calls)

    def test_only_main_uploads_and_publishes(self):
        pack = yaml.safe_load((SCRIPT.parent / 'pack/action.yml').read_text())['runs']['steps']
        main = "github.event_name == 'push' && github.ref == 'refs/heads/main'"
        self.assertEqual(pack[1]['if'], f"steps.pack.outputs.changed == 'true' && {main}")
        jobs = yaml.safe_load((ROOT / '.github/workflows/shared-ci.yml').read_text())['jobs']
        for suite in ('core', 'daemon'):
            publisher = jobs[f'{suite}-publish-windows-packages']
            self.assertEqual(publisher['needs'], [f'{suite}-windows'])
            self.assertEqual(publisher['if'], f"!cancelled() && {main}"
                                              f" && needs.{suite}-windows.outputs.packages_changed == 'true'")
            self.assertEqual(publisher['environment'], 'holder-sdk-publish')


if __name__ == '__main__':
    unittest.main()
