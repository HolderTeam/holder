# Publishing Holder for Python

The distribution is `holder-python`, and users import `holder`. The release
workflow builds embedded wheels for CPython 3.11 through 3.15 on x86-64 Linux
with glibc 2.39 or newer, macOS 15 or newer on ARM64, and Windows on x86-64.
On other supported platforms pip selects the universal HTTP wheel. The source
archive also builds the HTTP package by default. All files share the
repository's root `VERSION`.

[`Release / Holder Python to PyPI`](../../../.github/workflows/release-holder-python-pypi.yml)
builds the distribution set, checks its metadata, and verifies that pip
prefers the native wheel on matching runners and selects the universal wheel
for an unsupported native target. The universal wheel and source installation
both run an authenticated HTTP request against a disposable loopback server.
Each native wheel must create and reopen a private workspace, import an
attachment with a Unicode filename, and save the verified bytes after
reopening. Linux runs the test in a clean Debian container. macOS and Windows
run it in fresh virtual environments on their own runners. The workflow records
the verified Release core SDKs alongside the file hashes.
Candidate preparation uses the SDKs pinned by the release coordinator.
The workflow saves the files as the `holder-python-distributions` artifact. A
pull request or a manual run with `destination=none` only builds. Publishing
uses Trusted Publishing. PyPI requires a manual run from the
`holder-v<version>` tag matching root `VERSION`. Package metadata derives its
version from that file; source archives retain the generated version for rebuilding.
The initial package-only `0.2.5` release also accepts
`holder-python-v0.2.5-r2`; this tag does not start a Holder-wide release.

## One-time setup for each package index

PyPI and TestPyPI are separate services. Sign in to each one where you want to
publish and configure a **GitHub Actions Trusted Publisher** for the project
`holder-python`. If that project has not yet been created, use your account's
**Publishing** page to add a *pending publisher*. If it already belongs to you,
open the project's **Manage → Publishing** page and add a publisher there.
Use these values on both sites:

| Field | Value |
| --- | --- |
| PyPI project name (pending publisher only) | `holder-python` |
| GitHub owner | `HolderTeam` |
| GitHub repository | `holder` |
| Workflow filename | `release-holder-python-pypi.yml` |
| Environment name | `pypi` on PyPI; `testpypi` on TestPyPI |

The repository's GitHub environments must have those exact names. If they use
deployment branch or tag rules, allow `main`, `holder-v*`, and, for the
backfill, `holder-python-v0.2.5-r2`; add required reviewers if desired. The Kit
release workflow already uses these environment names, but **each PyPI project
needs its own Trusted Publisher entry**. No PyPI API token or GitHub secret is
needed. A pending publisher does not reserve the
project name until the first successful upload.

## TestPyPI previews

TestPyPI already has `holder-python 0.2.5` from the original README. Uploaded
files cannot be replaced, even after deleting the project. Keep that project
and use a new preview number for each revised build:

1. Merge the changes to `main`. In GitHub Actions, run **Release / Holder
   Python to PyPI** on `main` with `destination=testpypi` and
   `preview_number=1`. The build derives `<root-version>.post1` using
   `HOLDER_PYTHON_PREVIEW_NUMBER`; root `VERSION` stays unchanged. All wheels
   and the source archive retain that preview version.
2. Wait for the TestPyPI upload and both published-wheel checks to pass.
   The workflow compares the downloaded files with the build artifacts,
   runs the native workspace smoke test on Linux, and runs the HTTP smoke
   test on the universal wheel selected for Windows ARM64. Review the
   resulting preview page on TestPyPI.
3. If the description needs another edit, merge that edit and repeat from
   `main` with `preview_number=2`, then `3`, and so on. Each number creates
   new wheel and source filenames. A preview number can only publish to
   TestPyPI from `main`.

## First `0.2.5` PyPI release

After accepting a preview, create `holder-python-v0.2.5-r2` on its reviewed
`main` commit. The original `holder-python-v0.2.5` tag points to the old README
and must not be moved. Run **Release / Holder Python to PyPI** from the new tag
with `destination=pypi` and `preview_number=0`. This publishes version `0.2.5`
with the corrected README to real PyPI, which has not received that version.
Confirm the project page and install it in a fresh environment with
`python -m pip install holder-python==0.2.5`.

## Later releases

Update the unified version with `release/scripts/version.py <new-version>`, then
publish `holder-python` from the matching `holder-v<version>` tag as part of
the normal Holder release. The package-specific tag is accepted only for
`0.2.5`.

The workflow resolves README links to URLs at the build commit, so the project
description links back to that exact source. A failed upload does not make an
existing file replaceable: inspect the index before retrying, and choose a new
preview number if its files were already published.

## Standalone Kit retirement

New release candidates prepare `holder-python` as the Python distribution.
The [Kit workflow guide](../../kit/docs/migration.md) maps the old examples to `holder`,
including private workspace creation and cloning, publication and discard,
and detached exports for pandas and NetworkX. Track the rollout in
[#291](https://github.com/HolderTeam/holder/issues/291).

Both wheel builds use the [shared native extension](../../native/) and
[wheel repair tools](../../wheel-tools/). The
[Python CI workflow](../../../.github/workflows/python-check.yml) checks
installed native wheels on Linux, macOS and Windows and runs Linux shim
sanitizers. Kit builds its own wheels and bundles the shared extension
sources in its standalone source archives.

1. Run the TestPyPI preview from `main` and confirm both the native and
   universal wheel checks pass.
2. Confirm the installed native wheel checks and standalone Kit source archive
   checks pass in CI with the shared build.
3. Verify the first unified release on PyPI. The native install should open a
   private workspace. The universal install should connect over HTTP.
4. Retire routine standalone Kit CI. Keep the release workflows available for
   earlier saved candidates that name the Kit PyPI distribution or the
   `python3-holder-kit` Ubuntu package. See the
   [release instructions](../../../release/README.md#holder-for-python-on-pypi).
