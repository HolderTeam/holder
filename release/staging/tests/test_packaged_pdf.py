import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"


class PackagedPdfTests(unittest.TestCase):
    def test_missing_french_model_fails_the_smoke_test(self):
        with tempfile.TemporaryDirectory() as temporary:
            package = Path(temporary)
            daemon = package / "holderd"
            daemon.touch()
            for name in ("schema/schema.sql", "tessdata/eng.traineddata", "tessdata/fra.traineddata"):
                path = package / name
                path.parent.mkdir(exist_ok=True)
                path.touch()
            result = subprocess.run(
                [sys.executable, str(SCRIPTS / "check-packaged-pdf.py"),
                 "--daemon", str(daemon), "--data-directory", str(package)],
                capture_output=True, text=True,
            )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Missing packaged file", result.stderr)
        self.assertIn(".archive-sha256", result.stderr)

    @unittest.skipUnless(sys.platform == "linux" and shutil.which("gcc"), "requires Linux and GCC")
    def test_appimage_rejects_host_library_fallback(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            appdir = root / "extracted image"
            appdir.mkdir()
            host_dir = root / "host"
            host_dir.mkdir()
            host_glibc = host_dir / "libc.so.6"
            host_glibc.touch()
            bundled_ocr = appdir / "libtesseract.so.5"
            bundled_ocr.touch()
            host_ocr = host_dir / bundled_ocr.name
            host_ocr.touch()

            ldd = root / "ldd"
            ldd.write_text('#!/bin/sh\nprintf "%s\\n" "$HOLDER_TEST_LDD_OUTPUT"\n')
            ldd.chmod(0o755)
            command = [
                "bash", str(SCRIPTS / "linux-appimage/bundle-runtime.sh"),
                "--check", str(appdir), str(appdir / "holderd"),
            ]
            env = {**os.environ, "PATH": f"{root}{os.pathsep}{os.environ['PATH']}"}
            for resolved, expected_error in [
                (str(bundled_ocr), ""),
                (str(host_ocr), "resolves outside the AppImage"),
                ("not found", "Unresolved runtime dependency"),
            ]:
                with self.subTest(resolved=resolved):
                    output = (
                        "\tlinux-vdso.so.1 (0x1)\n"
                        f"\tlibc.so.6 => {host_glibc} (0x2)\n"
                        f"\t{bundled_ocr.name} => "
                        + (f"{resolved} (0x3)" if resolved != "not found" else resolved)
                    )
                    result = subprocess.run(
                        command, env={**env, "HOLDER_TEST_LDD_OUTPUT": output},
                        capture_output=True, text=True,
                    )
                    if expected_error:
                        self.assertNotEqual(result.returncode, 0)
                        self.assertIn(expected_error, result.stderr)
                    else:
                        self.assertEqual(result.returncode, 0, result.stderr)
