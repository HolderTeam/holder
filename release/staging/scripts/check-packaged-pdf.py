"""Exercise OCR, PDF search, and bundled translation in a packaged daemon."""

import argparse
import os
import subprocess
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--daemon", type=Path, required=True)
    parser.add_argument("--data-directory", type=Path, required=True)
    parser.add_argument(
        "--library-directory",
        type=Path,
        action="append",
        default=[],
        help="Linux runtime directory to pass to the daemon. Repeat for multiple directories.",
    )
    args = parser.parse_args()

    daemon = args.daemon.resolve()
    data = args.data_directory.resolve()
    for file in (
        daemon,
        data / "schema/schema.sql",
        data / "tessdata/eng.traineddata",
        data / "tessdata/fra.traineddata",
        data / "translation-models/fr-en/.archive-sha256",
    ):
        if not file.is_file():
            parser.error(f"Missing packaged file {file}")

    env = os.environ.copy()
    # Conformance can temporarily hide an OCR model, but a mounted package may be read-only.
    env.pop("HOLDER_TEST_BUNDLED_OCR_DATA", None)
    for name in (
        "TESSDATA_PREFIX",
        "HOLDER_TRANSLATION_MODEL_DIR",
        "HOLDER_DAEMON_LIBRARY_PATH",
        "HOLDER_LANGUAGE_FINGERPRINTS_DIR",
        "LD_AUDIT",
        "LD_LIBRARY_PATH",
        "LD_PRELOAD",
        "DYLD_LIBRARY_PATH",
        "DYLD_FALLBACK_LIBRARY_PATH",
    ):
        env.pop(name, None)
    for proxy in ("http_proxy", "https_proxy", "all_proxy"):
        env[proxy] = env[proxy.upper()] = "http://127.0.0.1:1"
    env["no_proxy"] = env["NO_PROXY"] = "127.0.0.1,localhost"
    env.update(
        HOLDER_DAEMON=str(daemon),
        HOLDER_DAEMON_CWD=str(data),
        HOLDER_TEST_FRENCH_OCR="1",
        HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION="1",
    )
    if args.library_directory:
        env["HOLDER_DAEMON_LIBRARY_PATH"] = os.pathsep.join(
            str(path.resolve()) for path in args.library_directory
        )

    selection = "(test_ocr_preserves and (english or french)) or (bundled_french_translation and installed)"
    if env.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") == "1":
        selection += " or packaged_french_scan_is_searchable_in_english"

    contract = Path(__file__).resolve().parents[3] / "contract"
    return subprocess.run(
        [
            sys.executable,
            "-m",
            "pytest",
            "tests/conformance/test_extractions.py",
            "-k",
            selection,
        ],
        cwd=contract,
        env=env,
        check=False,
    ).returncode


if __name__ == "__main__":
    sys.exit(main())
