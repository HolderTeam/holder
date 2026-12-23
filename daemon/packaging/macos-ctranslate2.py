#!/usr/bin/env python3
"""Build, package or restore the pinned macOS CTranslate2 runtime for CI."""

import argparse
import hashlib
import http.client
import io
import json
from pathlib import Path
import platform
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.error
import urllib.request


PACKAGING = Path(__file__).resolve().parent
REPOSITORY = "HolderTeam/holder-sdk"
ARCHIVE = "ctranslate2-macos-arm64.tar.gz"
INDEX = "ctranslate2-index.json"
SCRIPTS = ("prepare-ctranslate2-source.sh", "build-ctranslate2.sh")
ARCHITECTURE = "arm64"
DEPLOYMENT_TARGET = "15.0"
BUILD_OPTIONS = (
    f"-DCMAKE_OSX_ARCHITECTURES={ARCHITECTURE}",
    f"-DCMAKE_OSX_DEPLOYMENT_TARGET={DEPLOYMENT_TARGET}",
)
REQUIRED_FILES = (
    "include/ctranslate2/translator.h",
    "lib/cmake/ctranslate2/ctranslate2Config.cmake",
    "lib/libctranslate2.4.dylib",
    "share/ctranslate2/licenses/CTranslate2.txt",
)


def recipe():
    return {
        "schema_version": 1,
        "architecture": ARCHITECTURE,
        "deployment_target": DEPLOYMENT_TARGET,
        "build_options": list(BUILD_OPTIONS),
        "scripts": {
            name: hashlib.sha256((PACKAGING / name).read_bytes()).hexdigest()
            for name in SCRIPTS
        },
    }


def release_tag(inputs):
    key = hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()
    return f"ctranslate2-macos-arm64-{key}"


def read_asset(url):
    try:
        with urllib.request.urlopen(url, timeout=30) as response:
            return response.read()
    except urllib.error.HTTPError as error:
        error.close()
        if error.code not in (404, 408, 429) and not 500 <= error.code < 600:
            raise
        if error.code != 404:
            print(f"holder-sdk temporarily unavailable: {error}", file=sys.stderr)
    except (urllib.error.URLError, TimeoutError, ConnectionError, http.client.IncompleteRead) as error:
        print(f"holder-sdk temporarily unavailable: {error}", file=sys.stderr)
    return None


def check_install(prefix):
    for name in REQUIRED_FILES:
        if not (prefix / name).is_file():
            raise ValueError(f"CTranslate2 install is missing {name}")


def restore(root, inputs):
    tag = release_tag(inputs)
    base = f"https://github.com/{REPOSITORY}/releases/download/{tag}/"
    index_data = read_asset(base + INDEX)
    if index_data is None:
        return False
    index = json.loads(index_data)
    if index["recipe"] != inputs or index["tag"] != tag or index["archive"] != ARCHIVE:
        raise ValueError("Published CTranslate2 index does not match the requested recipe")
    size = index["size"]
    if type(size) is not int or size <= 0 or not re.fullmatch(r"[0-9a-f]{64}", index["sha256"]):
        raise ValueError("Invalid size or checksum in published CTranslate2 index")
    data = read_asset(base + ARCHIVE)
    if data is None:
        return False
    if len(data) != size or hashlib.sha256(data).hexdigest() != index["sha256"]:
        raise ValueError("Published CTranslate2 archive has a different size or checksum")
    root.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as scratch:
        prefix = Path(scratch) / "install"
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
            archive.extractall(prefix, filter="data")
        check_install(prefix)
        prefix.rename(root / "install")
    return True


def build(root):
    if platform.system() != "Darwin" or platform.machine() != ARCHITECTURE:
        raise ValueError(f"This runtime must be built on macOS {ARCHITECTURE}")
    subprocess.run(["bash", PACKAGING / SCRIPTS[0], root / "source"], check=True)
    subprocess.run(
        ["bash", PACKAGING / SCRIPTS[1], root / "source", root / "build", root / "install", *BUILD_OPTIONS],
        check=True,
    )
    check_install(root / "install")


def pack(root, output, inputs):
    prefix = root / "install"
    check_install(prefix)
    output.mkdir(parents=True, exist_ok=True)
    archive_path = output / ARCHIVE
    with tarfile.open(archive_path, "w:gz") as archive:
        for child in sorted(prefix.iterdir()):
            archive.add(child, arcname=child.name)
    index = {
        "recipe": inputs,
        "tag": release_tag(inputs),
        "archive": ARCHIVE,
        "size": archive_path.stat().st_size,
        "sha256": hashlib.sha256(archive_path.read_bytes()).hexdigest(),
    }
    (output / INDEX).write_text(json.dumps(index, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("tag")
    for command in ("restore", "build", "pack"):
        subcommand = commands.add_parser(command)
        subcommand.add_argument("root", type=Path)
        if command == "pack":
            subcommand.add_argument("output", type=Path)
    args = parser.parse_args()
    inputs = recipe()
    if args.command == "tag":
        print(release_tag(inputs))
    elif args.command == "restore":
        print("true" if restore(args.root, inputs) else "false")
    elif args.command == "build":
        build(args.root)
    else:
        pack(args.root, args.output, inputs)


if __name__ == "__main__":
    main()
