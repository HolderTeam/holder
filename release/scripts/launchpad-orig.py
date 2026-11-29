#!/usr/bin/env python3
"""Provide the upstream tarball for a quilt source package uploaded to the Holder PPA.

Launchpad keeps one <source>_<version>.orig.tar.gz per source package and version, shared by every
series and Debian revision, and rejects an upload whose tarball differs from the one it has. So:

- If the PPA already has the tarball for this version (from the other series, or an earlier
  revision), download it, check that it holds exactly the files of the directory in this commit,
  and report "reused": the upload must then leave it out (debuild -sd).
- Otherwise build it with git archive, stamping files with the commit's time rather than the
  current time, so that every job builds the same file, and report "built".

    launchpad-orig.py --source holder-core --version 0.2.5 --directory core --output ../holder-core_0.2.5.orig.tar.gz
"""
import argparse
import gzip
import io
import json
import subprocess
import sys
import tarfile
import time
import urllib.error
import urllib.parse
import urllib.request

ARCHIVE = "https://api.launchpad.net/1.0/~holderteam/+archive/ubuntu/holder"


def fetch(url, timeout=60, attempts=5, wait=10, sleep=time.sleep):
    """Read a URL, retrying when Launchpad is briefly unavailable (5xx or a dropped connection)."""
    for attempt in range(1, attempts + 1):
        try:
            with urllib.request.urlopen(url, timeout=timeout) as response:
                return response.read()
        except (urllib.error.URLError, TimeoutError, ConnectionError) as error:
            transient = not isinstance(error, urllib.error.HTTPError) or error.code >= 500
            if not transient or attempt == attempts:
                raise
            print(f"Launchpad request failed ({error}); retrying in {wait * attempt}s", file=sys.stderr)
            sleep(wait * attempt)


def get_json(url):
    return json.loads(fetch(url))


def published_orig_url(source, version, request=get_json):
    """The URL of the PPA's tarball for this source and upstream version, or None."""
    name = f"{source}_{version}.orig.tar.gz"
    query = urllib.parse.urlencode({"ws.op": "getPublishedSources", "source_name": source,
                                    "exact_match": "true", "ws.size": "100"})
    for entry in request(f"{ARCHIVE}?{query}")["entries"]:
        if not entry["source_package_version"].startswith(version + "-"):
            continue
        for url in request(entry["self_link"] + "?ws.op=sourceFileUrls"):
            if urllib.parse.unquote(url).endswith("/" + name):
                return url
    return None


def git_archive(directory, prefix, mtime=None):
    command = ["git", "archive", "--format=tar"]
    if mtime:
        command.append(f"--mtime={mtime}")
    data = subprocess.run([*command, f"--prefix={prefix}", f"HEAD:{directory}"],
                          check=True, capture_output=True).stdout
    if directory not in ('core', 'python/kit', 'python/holder'):
        return data
    # Standalone source archives receive the root version and any shared build
    # helper from the same committed revision as their component source.
    generated = {'VERSION': subprocess.run(['git', 'show', 'HEAD:VERSION'], check=True, capture_output=True).stdout}
    if directory.startswith('python/'):
        generated['_build_support.py'] = subprocess.run(
            ['git', 'show', 'HEAD:python/_build_support.py'], check=True, capture_output=True).stdout
    result = io.BytesIO()
    with tarfile.open(fileobj=io.BytesIO(data)) as source, tarfile.open(fileobj=result, mode='w') as target:
        timestamp = 0
        for member in source:
            timestamp = member.mtime
            if member.name.rstrip('/') not in {prefix + name for name in generated}:
                target.addfile(member, source.extractfile(member) if member.isfile() else None)
        for name, content in generated.items():
            member = tarfile.TarInfo(prefix + name)
            member.size, member.mode, member.mtime = len(content), 0o644, timestamp
            target.addfile(member, io.BytesIO(content))
        if directory == 'python/kit':
            native = subprocess.run([*command, f'--prefix={prefix}native/', 'HEAD:python/native'],
                                    check=True, capture_output=True).stdout
            with tarfile.open(fileobj=io.BytesIO(native)) as archive:
                for member in archive:
                    target.addfile(member, archive.extractfile(member) if member.isfile() else None)
    return result.getvalue()


def contents(tar_bytes):
    """Each member's name, type, mode and data: what a tarball holds, ignoring timestamps."""
    found = {}
    with tarfile.open(fileobj=io.BytesIO(tar_bytes)) as archive:
        for member in archive.getmembers():
            data = archive.extractfile(member).read() if member.isfile() else member.linkname
            found[member.name.rstrip("/")] = (member.type, member.mode, data)
    return found


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--directory", required=True, help="the package's directory in the repository")
    parser.add_argument("--output", required=True)
    parser.add_argument('--local', action='store_true',
                        help='build an unpublished archive without querying Launchpad (PR checks)')
    args = parser.parse_args(argv)
    prefix = f"{args.source}-{args.version}/"
    url = None if args.local else published_orig_url(args.source, args.version)
    if url:
        published = fetch(url, timeout=300)
        expected = contents(git_archive(args.directory, prefix))
        if contents(gzip.decompress(published)) != expected:
            print(f"The PPA's {url.rsplit('/', 1)[-1]} does not match {args.directory}/ in this commit.", file=sys.stderr)
            print("A different upstream tree needs a new upstream version.", file=sys.stderr)
            return 1
        open(args.output, "wb").write(published)
        print(f"Reusing the PPA's tarball: {url}")
        print("reused")
        return 0
    commit_time = subprocess.run(["git", "log", "-1", "--format=%cI", "HEAD"], check=True,
                                 capture_output=True, text=True).stdout.strip()
    open(args.output, "wb").write(gzip.compress(git_archive(args.directory, prefix, commit_time), mtime=0))
    print(f"Built {args.output} from {args.directory}/, stamped {commit_time}")
    print("built")
    return 0


if __name__ == "__main__":
    sys.exit(main())
