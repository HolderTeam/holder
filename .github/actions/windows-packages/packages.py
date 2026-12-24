#!/usr/bin/env python3
"""Keep the third-party packages vcpkg builds for Windows in HolderTeam/holder-sdk.

vcpkg names each built package <ABI hash>.zip, after everything that went into it: the port, the
compiler, the triplet and its dependencies. So any set of packages is safe to start from: vcpkg takes
those that still match and builds the rest. Each release holds one set, and jobs take the newest.
"""

import argparse
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.request


REPOSITORY = "HolderTeam/holder-sdk"
ARCHIVE = "windows-packages.tar"
CHECKSUM = f"{ARCHIVE}.sha256"
MEMBER = re.compile(r"([0-9a-f]{2})/(\1[0-9a-f]{62})\.zip")
UNAVAILABLE = (urllib.error.URLError, TimeoutError, ConnectionError, http.client.HTTPException)


def request(url, token=None):
    headers = {"User-Agent": "holder-ci"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    return urllib.request.Request(url, headers=headers)


def newest_tag(refs, name):
    pattern = re.compile(rf"refs/tags/(windows-packages-{re.escape(name)}-([0-9]+)-([0-9]+))")
    matches = [match for ref in refs if (match := pattern.fullmatch(ref["ref"]))]
    return max(matches, key=lambda match: (int(match[2]), int(match[3])))[1] if matches else None


def download(name, folder, token):
    """Download the newest set and its checksum. Returns its tag, or None if there isn't one."""
    # Only published releases have tags, so an unfinished draft is never found.
    listing = f"https://api.github.com/repos/{REPOSITORY}/git/matching-refs/tags/windows-packages-{name}-"
    with urllib.request.urlopen(request(listing, token), timeout=30) as response:
        tag = newest_tag(json.load(response), name)
    if tag:
        for asset in (CHECKSUM, ARCHIVE):
            url = f"https://github.com/{REPOSITORY}/releases/download/{tag}/{asset}"
            with urllib.request.urlopen(request(url), timeout=60) as response, open(folder / asset, "wb") as file:
                shutil.copyfileobj(response, file, 1 << 20)
    return tag


def digest(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def unpack(folder, cache):
    """Check a downloaded set and add it to vcpkg's binary cache. Returns the packages' hashes."""
    expected = (folder / CHECKSUM).read_text(encoding="ascii").split()
    if expected != [digest(folder / ARCHIVE), ARCHIVE]:
        raise ValueError("The Windows packages don't match their checksum")
    hashes = []
    with tarfile.open(folder / ARCHIVE, "r:") as archive:
        for member in archive:
            match = MEMBER.fullmatch(member.name)
            if not match or not member.isfile():
                raise ValueError(f"Unexpected file among the Windows packages: {member.name}")
            target = cache / match[1] / f"{match[2]}.zip"
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile(member) as source, open(target, "wb") as file:
                shutil.copyfileobj(source, file, 1 << 20)
            hashes.append(match[2])
    return hashes


def fetch(name, cache, record, token=None, attempts=3):
    """Take the newest set. Without one, or if holder-sdk can't be reached, vcpkg builds them all."""
    for attempt in range(1, attempts + 1):
        with tempfile.TemporaryDirectory(dir=record.parent) as folder:
            try:
                tag = download(name, Path(folder), token)
            except UNAVAILABLE as error:
                print(f"Could not download the Windows packages: {error}", file=sys.stderr)
                if attempt < attempts:
                    time.sleep(5 * attempt)
                continue
            if not tag:
                print(f"holder-sdk has no Windows packages for {name} yet")
                return False
            hashes = unpack(Path(folder), cache)
            record.write_text("".join(f"{value}\n" for value in hashes), encoding="ascii")
            print(f"Took {len(hashes)} Windows packages from {tag}")
            return True
    return False


def installed_hashes(status):
    """The ABI hashes of the packages a build installed, from vcpkg's own list of them."""
    return set(re.findall(r"^Abi: ([0-9a-f]{64})\r?$", status.read_text(encoding="utf-8"), re.MULTILINE))


def pack(status, cache, record, output):
    """Pack what this build used, if holder-sdk's set lacked any of it. Returns whether it did."""
    used = {value for value in installed_hashes(status) if (cache / value[:2] / f"{value}.zip").is_file()}
    if not used:
        raise ValueError("vcpkg saved none of the packages this build installed")
    fetched = set(record.read_text(encoding="ascii").split()) if record.is_file() else set()
    print(f"{len(used)} Windows packages used, {len(used - fetched)} of them not from holder-sdk")
    if used <= fetched:
        return False
    output.mkdir(parents=True, exist_ok=True)
    # The packages are compressed already.
    with tarfile.open(output / ARCHIVE, "w") as archive:
        for value in sorted(used):
            member = f"{value[:2]}/{value}.zip"
            archive.add(cache / member, arcname=member)
    # newline: Windows would otherwise write CRLF, which sha256sum doesn't accept.
    with open(output / CHECKSUM, "w", encoding="ascii", newline="\n") as file:
        file.write(f"{digest(output / ARCHIVE)}  {ARCHIVE}\n")
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    fetching = commands.add_parser("fetch")
    fetching.add_argument("name")
    packing = commands.add_parser("pack")
    packing.add_argument("status", type=Path)
    packing.add_argument("output", type=Path)
    args = parser.parse_args()
    cache = Path(os.environ["VCPKG_DEFAULT_BINARY_CACHE"])
    record = Path(os.environ["RUNNER_TEMP"]) / "windows-packages.txt"
    if args.command == "fetch":
        record.unlink(missing_ok=True)
        result = f"found={str(fetch(args.name, cache, record, os.environ.get('GH_TOKEN'))).lower()}"
    else:
        result = f"changed={str(pack(args.status, cache, record, args.output)).lower()}"
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as file:
        file.write(result + "\n")


if __name__ == "__main__":
    main()
