#!/usr/bin/env python3
"""Print what failed in JUnit test reports: a ZIP from GitHub, or a folder."""

import sys
import zipfile
from pathlib import Path
from xml.etree import ElementTree

USAGE = """Usage: read-report.py ZIP_OR_FOLDER

For a red check on GitHub, where RUN is the number in its address:
  gh api repos/HolderTeam/holder/actions/runs/RUN/artifacts --jq '.artifacts[] | "\\(.id) \\(.name)"'
  gh api repos/HolderTeam/holder/actions/artifacts/ID/zip > report.zip
For Android tests you ran yourself:
  read-report.py apps/mobile/android/app/build/outputs/androidTest-results"""
LARGEST = 20_000_000


def reports(source):
    if source.is_dir():
        for path in sorted(source.rglob("*.xml")):
            if path.stat().st_size < LARGEST:
                yield str(path.relative_to(source)), path.read_bytes()
        return
    # Read in place: nothing from the ZIP is written to your disk.
    with zipfile.ZipFile(source) as archive:
        for entry in archive.infolist():
            if entry.filename.endswith(".xml") and entry.file_size < LARGEST:
                yield entry.filename, archive.read(entry)


def main():
    if len(sys.argv) != 2 or sys.argv[1] == "--help":
        print(USAGE)
        return 0 if sys.argv[1:] == ["--help"] else 2
    found = failed = 0
    for name, data in reports(Path(sys.argv[1])):
        # A report has no need for entities, which can make a small file huge.
        if b"<!DOCTYPE" in data or b"<!ENTITY" in data:
            continue
        try:
            root = ElementTree.fromstring(data)
        except ElementTree.ParseError as error:
            print(f"{name}: can't be read: {error}")
            continue
        cases = list(root.iter("testcase"))
        if not cases:
            continue
        found += len(cases)
        skipped = sum(case.find("skipped") is not None for case in cases)
        print(f"{name}: {len(cases)} tests, {skipped} skipped")
        for case in cases:
            for problem in [*case.findall("failure"), *case.findall("error")]:
                failed += 1
                print(f"\nFAILED {case.get('classname')} {case.get('name')}")
                print((problem.text or problem.get("message") or "").strip()[:2500])
    print(f"\n{found} tests, {failed} failures")
    return 1 if failed or not found else 0


if __name__ == "__main__":
    sys.exit(main())
