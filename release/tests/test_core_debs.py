"""Verify Core package release selection and fallback without a network."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[2] / '.github/scripts/fetch-core-debs.sh'
TREE = 'a' * 40
VERSION = '1.2.3'
MANIFEST = 'libholder-noble.sha256'
RUNTIME = 'libholder0_1.2.3_amd64.deb'
DEV = 'libholder-dev_1.2.3_amd64.deb'


class VersionedPackageShelfTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.dest = self.root / 'download'
        self.result = self.root / 'result'
        self.sdk = self.root / f'core-{TREE}-{VERSION}'
        self.dedicated = self.root / f'ubuntu-core-debs-{TREE}-{VERSION}'
        fakebin = self.root / 'bin'
        fakebin.mkdir()
        curl = fakebin / 'curl'
        curl.write_text('''#!/usr/bin/env python3
import os
from pathlib import Path
import shutil
import sys

args = sys.argv[1:]
tag, name = args[-1].rsplit('/', 2)[-2:]
source = Path(os.environ['TEST_SHELF']) / tag / name
destination = Path(args[args.index('-o') + 1])
if tag == os.environ.get('TEST_503_TAG') and name == os.environ.get('TEST_503_ASSET'):
    destination.write_bytes(b'incomplete download')
    print('curl: (22) The requested URL returned error: 503', file=sys.stderr)
    sys.exit(22)
if not source.is_file():
    sys.exit(22)
shutil.copyfile(source, destination)
''')
        curl.chmod(0o755)
        self.env = {**os.environ, 'TEST_SHELF': str(self.root), 'GITHUB_OUTPUT': str(self.result),
                    'PATH': str(fakebin) + os.pathsep + os.environ['PATH']}

    def write_bundle(self, shelf, runtime, dev=b'headers'):
        shelf.mkdir()
        manifest = []
        for name, contents in ((RUNTIME, runtime), (DEV, dev)):
            (shelf / name).write_bytes(contents)
            manifest.append(f'{hashlib.sha256(contents).hexdigest()}  {name}\n')
        (shelf / MANIFEST).write_text(''.join(manifest))

    def fetch(self, version=VERSION):
        return subprocess.run(['bash', str(SCRIPT), TREE, 'noble', str(self.dest), version],
                              env=self.env, capture_output=True, text=True)

    def test_prefers_package_release(self):
        self.write_bundle(self.sdk, b'older SDK release')
        self.write_bundle(self.dedicated, b'package-only release')
        result = self.fetch()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(self.dedicated.name, result.stdout)
        self.assertEqual(self.result.read_text(), 'found=true\n')
        self.assertEqual((self.dest / RUNTIME).read_bytes(), b'package-only release')

    def test_version_only_change_uses_a_distinct_package_shelf(self):
        self.write_bundle(self.sdk, b'older SDK release')
        result = self.fetch('1.2.4')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.result.read_text(), 'found=false\n')
        self.assertEqual(list(self.dest.iterdir()), [])

    def test_package_download_failure_tries_older_sdk_release(self):
        self.write_bundle(self.sdk, b'older SDK release', b'older SDK headers')
        self.write_bundle(self.dedicated, b'package-only release', b'package-only headers')
        self.env['TEST_503_ASSET'] = DEV
        self.env['TEST_503_TAG'] = self.dedicated.name
        result = self.fetch()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('503', result.stderr)
        self.assertIn(self.sdk.name, result.stdout)
        self.assertEqual(self.result.read_text(), 'found=true\n')
        self.assertEqual((self.dest / RUNTIME).read_bytes(), b'older SDK release')
        self.assertEqual((self.dest / DEV).read_bytes(), b'older SDK headers')
        self.assertEqual({path.name for path in self.dest.iterdir()}, {RUNTIME, DEV, MANIFEST})

    def test_package_download_failure_without_fallback_leaves_no_partial_bundle(self):
        self.write_bundle(self.dedicated, b'package-only release')
        self.env['TEST_503_ASSET'] = DEV
        self.env['TEST_503_TAG'] = self.dedicated.name
        result = self.fetch()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('503', result.stderr)
        self.assertEqual(self.result.read_text(), 'found=false\n')
        self.assertEqual(list(self.dest.iterdir()), [])

    def test_checksum_mismatch_fails_without_fallback(self):
        self.write_bundle(self.sdk, b'older SDK release')
        self.write_bundle(self.dedicated, b'package-only release')
        (self.dedicated / RUNTIME).write_bytes(b'bad checksum')
        result = self.fetch()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('FAILED', result.stdout)
        self.assertFalse(self.result.exists())
        self.assertEqual(list(self.dest.iterdir()), [])
