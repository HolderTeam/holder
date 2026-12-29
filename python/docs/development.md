# Developing Holder for Python

Please refer to this package as Holder for Python or the Holder Python library,
or just Holder when the Python context is clear. Its scope is Holder
functionality using Python, independent of the current transport.

## Set up a checkout

Requires Python 3.12 or newer. From `python/` in the Holder repository:

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -e '.[dev]' -r requirements-generator.txt
python -m pytest
python scripts/generate.py --check
python -m build
```

The HTTP backend uses the daemon's API. Its generated client comes from a fork of
[openapi-python-client](https://github.com/openapi-generators/openapi-python-client)
that reads OpenAPI 3.2 and generates streaming responses
([zeth/openapi-python-client](https://github.com/zeth/openapi-python-client),
branch `openapi-3.2`). PyPI rejects packages whose dependencies are Git URLs, so
the fork is pinned to a commit in `requirements-generator.txt` rather than in
the `dev` extra. Installed clients need only HTTPX, attrs, and
typing-extensions. Entity and recovery policy belongs in the daemon or
core, not in this library.

## Build the Linux wheel variants

The default build produces a universal HTTP wheel. To build a native wheel
with the same version, stage the [shared native extension](../native/)
against a core SDK built
from the same checkout. Run the following from the repository root with an
absolute SDK path in `HOLDER_CORE_SDK`:

```sh
work=$(mktemp -d)
cmake -S python/native -B "$work/native" -DCMAKE_INSTALL_PREFIX="$work/stage"
cmake --build "$work/native"
cmake --install "$work/native" --component holder_native
python -m build --wheel --outdir "$work/wheels" python
HOLDER_PYTHON_EMBEDDED_STAGE="$work/stage" \
  python -m build --wheel --outdir "$work/wheels" python
```

CMake and the wheel build must use the same CPython interpreter. Set
`-DPython_EXECUTABLE=/path/to/python` on the CMake command if needed. The
native build packages the staged extension, schema, and SDK metadata under `holder`.
A compatible Linux CPython prefers that wheel when both variants are offered
at the same version. Install the native wheel in your test environment to
exercise `open_workspace()` from a checkout. The editable install shown above
uses HTTP. For a redistributable Linux wheel, build on Ubuntu 24.04
with a matching core SDK and then bundle the runtime dependencies. This uses
`patchelf`, `wheel` and `auditwheel`:

```sh
python -m pip install wheel 'auditwheel==6.8.2'
python python/wheel-tools/repair-linux-wheel.py --output "$work/dist" \
  "$work/wheels/"*-linux_x86_64.whl
```

The repair checks the `manylinux_2_39_x86_64` ABI and records supplier
notices. The Python CI workflow builds and tests this wheel from a fresh
install. For a local smoke test on a newer Linux distribution, use
`--bundle-only` to bundle the libraries and keep the original Linux tag.
The [PyPI release workflow](publishing.md) builds the universal wheel and the
supported native wheels for Linux, macOS, and Windows.

The [Linux sanitizer job](../../.github/workflows/python-check.yml) builds
the native shim with AddressSanitizer and UndefinedBehaviorSanitizer. It runs
the installed-wheel smoke test and exercises how the native context releases
the workspace after closing and after a failed open. Core's own sanitizer
workflow covers the library behind the shim.

## Build a Windows wheel from source

Use 64-bit CPython and MSVC with a verified Windows core SDK. The
[Windows CI job](../../.github/workflows/python-check.yml) shows the build commands
and uses the vcpkg toolchain from the SDK. The `holder_native` CMake component
stages the extension, schema, SDK metadata, runtime DLLs, and dependency
licences. Set `HOLDER_PYTHON_EMBEDDED_STAGE` to that stage when building the
wheel. The CI job then moves the supplier notices into the wheel's licence
metadata and uses `delvewheel` to bundle and rename the dependent DLLs. The
installed-wheel check opens and reopens a private workspace in a fresh virtual
environment.

`tests/test_native_reopen.py` then repeats that many times, looking for the
intermittent SQLite failure in
[issue 137](https://github.com/HolderTeam/holder/issues/137). It sets
`HOLDER_SQLITE_TRACE`, which makes core print SQLite's version, its error log
with extended result codes, and the result of each close. On failure, it copies
the database, its WAL files and the projects before closing the workspace,
along with the traceback, trace, and loaded DLL hashes. The copy goes into
`HOLDER_SQLITE_EVIDENCE`, or pytest's temporary directory if that is unset. CI
uploads it as `holder-sqlite-evidence-windows-*`.

## Build a macOS wheel from source

The [macOS CI job](../../.github/workflows/python-check.yml) builds an ARM64 wheel
with the macOS core SDK and Homebrew dependencies. It targets macOS 15, includes
the suppliers' notices, and uses `delocate` to bundle the runtime dylibs before
installing the wheel and checking a private workspace.

## Layout and regeneration

```text
../api/openapi.yaml     Owning HTTP contract for generation
openapi/                 Generator config and contract/tool provenance
src/holder/generated/    Generated transport, endpoint modules, models and streams
src/holder/events.py     Change-feed cursor and acknowledgement over the generated stream
scripts/generate.py      Regeneration and comparison against checked-in code
tests/                   Mock HTTP transport and contract coverage checks
```

Do not hand-edit `src/holder/generated`. It is isolated so it can be replaced
if a different implementation is needed. Higher-level APIs live beside it.

Event streams (`text/event-stream`) and binary downloads are generated too:
each such endpoint has `stream()` and `astream()`, which read the response as
it arrives. Event data is decoded into the model the contract declares for
that event name. A stream that follows a GET reconnects after a dropped
connection, sending `Last-Event-ID`, and stops when the daemon answers 204.
A refused stream raises the generated `StreamError`, which the library maps to
its own errors in `src/holder/_streams.py`.

Fix contract errors in the daemon's declarations, which generate the canonical
[`api/openapi.yaml`](../../api/openapi.yaml) (see
[Changing the contract](../../api/README.md#changing-the-contract)), and test
them with the daemon before regenerating the client. The generator
finds that contract from its own location, regardless of the caller's working
directory.

```sh
# Regenerate from the owning contract.
python scripts/generate.py

# Compare the owning contract, provenance and generated output without changing files.
python scripts/generate.py --check
```

Ruff is pinned in `pyproject.toml` and the generator in
`requirements-generator.txt`; `scripts/generate.py` names both and refuses to
regenerate with anything else installed. Generation runs in a
temporary directory and fails on warnings before replacing the package. The
provenance file records the contract path, the generator's repository and
commit, and the Ruff version. Keeping the schema checksum out of this file
lets independent API changes merge without editing the same line.
`--check` regenerates the client and workspace adapters in a temporary directory
and compares them byte for byte with the checked-in files. A YAML comment that
leaves the output unchanged requires no Python update.

The config treats YAML download
responses as plain text so their bodies are retained, and a response of any
media type (`*/*`, the documentation's files) as binary. CI checks the owning
contract against the generated client and runs tests and builds on Python
3.12, 3.14, and 3.15. On 3.12, CI also checks collection overrides and both
implementations of the card operation protocol. Run that check locally with
`mypy src/holder/models tests/typecheck_card_operations.py` after installing
`.[typecheck]`. Installed packages include the generated code and can run
independently of the repository.

After changing a contract operation used by the workspace adapters, run
`make -C contract update` and then `python python/scripts/generate.py` from the
repository root. The compiler records the selected operations in
`python/openapi/workspace-adapters.json`. Python regeneration resolves their
endpoint and model imports with the same parser that generates the HTTP client.
