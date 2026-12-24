import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import urllib.error

import yaml


ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / '.github/actions/windows-packages/packages.py'
SPEC = importlib.util.spec_from_file_location('windows_packages', SCRIPT)
PACKAGES = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGES)
PUBLISH = ROOT / '.github/scripts/publish-windows-packages.sh'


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
        self.status = self.root / 'status'

    def build(self, *names, stale=()):
        """What vcpkg leaves behind: a zip for each package, and a list of those installed."""
        for name in (*names, *stale):
            path = self.cache / abi(name)[:2] / f'{abi(name)}.zip'
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
        self.status.write_bytes('\r\n\r\n'.join(
            f'Package: {name}\r\nVersion: 1\r\nAbi: {abi(name)}\r\nStatus: install ok installed\r\n\r\n'
            f'Package: {name}\r\nFeature: core\r\nStatus: install ok installed' for name in names).encode())

    def pack(self):
        return PACKAGES.pack(self.status, self.cache, self.record, self.output)

    def fetch(self, *responses):
        with patch.object(PACKAGES.urllib.request, 'urlopen', side_effect=responses) as opened, \
                patch.object(PACKAGES.time, 'sleep'):
            return PACKAGES.fetch('core', self.root / 'restored', self.record, 'token'), opened

    def release(self, *tags):
        refs = [{'ref': f'refs/tags/{tag}'} for tag in tags or ['windows-packages-core-5-1']]
        return [io.BytesIO(json.dumps(refs).encode()),
                io.BytesIO((self.output / PACKAGES.CHECKSUM).read_bytes()),
                io.BytesIO((self.output / PACKAGES.ARCHIVE).read_bytes())]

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

    def test_the_newest_run_is_chosen(self):
        refs = [{'ref': f'refs/tags/windows-packages-{end}'}
                for end in ('core-9-2', 'core-10-1', 'core-10-2', 'core-debug-99-1', 'core-11')]
        self.assertEqual(PACKAGES.newest_tag(refs, 'core'), 'windows-packages-core-10-2')
        self.assertIsNone(PACKAGES.newest_tag(refs, 'daemon'))

    def test_a_missing_or_unreachable_set_is_built_instead(self):
        self.assertFalse(self.fetch(io.BytesIO(b'[]'))[0])
        limited = [urllib.error.HTTPError('https://example.invalid', 429, 'Too many', {}, io.BytesIO())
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
            self.fetch(listing, checksum, io.BytesIO(archive.read() + b'more'))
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

    def test_publishing_replaces_a_failed_draft_and_prunes(self):
        self.build('zlib')
        self.pack()
        tools = self.root / 'bin'
        tools.mkdir()
        log = self.root / 'log'
        # A stand-in for gh: one unfinished draft exists until the new release is created.
        (tools / 'gh').write_text(
            '#!/usr/bin/env bash\necho "$*" | head -1 >> "$LOG"\n'
            'case "$*" in\n'
            '  *--paginate*draft\\ ==\\ false*) ;;\n'
            '  *--paginate*) if grep -q "^release create" "$LOG"; then echo 22; else echo 11; fi ;;\n'
            'esac\n')
        (tools / 'gh').chmod(0o755)
        env = {**os.environ, 'PATH': f'{tools}:{os.environ["PATH"]}', 'LOG': str(log), 'GH_TOKEN': 'x',
               'RUN_URL': 'https://example.invalid', 'GITHUB_RUN_ID': '7', 'GITHUB_RUN_ATTEMPT': '2'}
        subprocess.run([PUBLISH, self.output, 'core'], cwd=ROOT, env=env, check=True, capture_output=True)
        calls = log.read_text()
        order = [calls.index(text) for text in (
            '-X DELETE repos/HolderTeam/holder-sdk/releases/11',
            'release create windows-packages-core-7-2 --repo HolderTeam/holder-sdk --target main --draft',
            '-X PATCH repos/HolderTeam/holder-sdk/releases/22 -F draft=false',
            'startswith("windows-packages-core-"))) | "')]
        self.assertEqual(order, sorted(order))
        self.assertNotIn('DELETE repos/HolderTeam/holder-sdk/releases/22', calls)

    def test_only_main_packs_and_publishes(self):
        pack = yaml.safe_load((SCRIPT.parent / 'pack/action.yml').read_text())['runs']['steps']
        main = "github.event_name == 'push' && github.ref == 'refs/heads/main'"
        self.assertEqual(pack[0]['if'], main)
        self.assertEqual(pack[1]['if'], "steps.pack.outputs.changed == 'true'")
        jobs = yaml.safe_load((ROOT / '.github/workflows/shared-ci.yml').read_text())['jobs']
        for suite in ('core', 'daemon'):
            publisher = jobs[f'{suite}-publish-windows-packages']
            self.assertEqual(publisher['needs'], [f'{suite}-windows'])
            self.assertEqual(publisher['if'], f"{main} && needs.{suite}-windows.outputs.packages_changed == 'true'")
            self.assertEqual(publisher['environment'], 'holder-sdk-publish')


if __name__ == '__main__':
    unittest.main()
