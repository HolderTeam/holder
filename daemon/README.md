# Holder Local Daemon

Holderd is a local-first card server, primarily used as a backend for card applications.

## What You Need

- CMake 3.22+
- Ninja
- C++20 compiler (GCC/Clang/MSVC)
- Git
- Python 3 (for automatic core SDK selection)

Runtime/build dependencies used by this repo:

- Boost 1.83+ (Asio/Beast headers, Filesystem, and Process)
- OpenSSL
- SQLite3
- nlohmann-json
- spdlog
- yaml-cpp
- libgit2
- md4c
- utf8proc
- libsodium
- platform keyring support: libsecret on Linux, Keychain on macOS, Credential Manager on Windows
- Catch2 (for the default test-enabled build)

`./make.sh` also handles the `caste` dependency:

- Git clone: initializes submodule automatically.
- ZIP download: fetches pinned `caste` archive (requires `curl` or `wget`).

Coverage tooling (optional):

- lcov (`lcov`, `genhtml`)

## Building

`./make.sh` builds, runs the tests, then starts `holderd`.
It first updates core in its own `../core/build` directory and installs it locally,
then builds the daemon against that installed package. Both builds are incremental,
so a core change is picked up on the next invocation without compiling core inside
the daemon build.

```sh
./make.sh build               # Build without starting the daemon
./make.sh test                # Build and run the tests
```

See [core build options](docs/core-builds.md) for managing the two steps yourself,
using a core SDK or system package, and for how CI and releases build against core.
See [daemon development](docs/development.md) for code ownership, concurrency and
HTTP route changes.

Model catalog config lives at `config/models.yaml` and is served by the API at `/models.yaml`.

## Text recognition

The daemon uses Tesseract for PNG and JPEG attachments and for PDF pages with
no embedded text. A recognized image is saved as a single page. PDF
extractions keep their original page numbers and embedded text.

The Ubuntu daemon package recommends English and French Tesseract data,
which standard APT installs include. The Windows, macOS, and Linux AppImage
bundles include pinned English and French Tesseract data and its Apache-2.0
license. The daemon locates the bundled data relative to its executable.
Automatic recognition defaults to `eng`. Set `HOLDER_OCR_LANGUAGE` to
an installed language such as `fra` or a Tesseract language combination
such as `eng+fra`. Set `TESSDATA_PREFIX` to use a specific directory
of `.traineddata` files in place of bundled OCR data. Attachment import and
PDF embedded-text extraction continue if any requested language data is
unavailable. The daemon retries those skipped PDF pages at startup and
with backoff. It fills in deferred pages that are still blank and preserves
the other saved text.

The daemon's Linux HTTP conformance job exercises English, French, and German
scans. To include the extra cases locally, install their Tesseract data and
set `HOLDER_TEST_FRENCH_OCR=1` and `HOLDER_TEST_SYSTEM_GERMAN_OCR=1`.

The daemon can install the German recognition model on demand. If the daemon
can already use German OCR from its Tesseract data path, the pack catalog
reports it as installed and the install command skips the download.

```sh
holderctl ocr packs list
holderctl ocr packs install deu
```

The daemon verifies the pinned model and stores it in its local data
directory. Choose `deu` for a reviewed preview to use it immediately.
Set `HOLDER_TEST_INSTALL_OCR_PACK=1` when running the extraction HTTP
conformance tests to exercise the real download.

An existing saved PDF extraction can pick up OCR through a reviewed rerun.
The extraction preview API accepts an optional `ocr_language` query
parameter with one installed language code such as `deu`. It applies to
that preview and leaves automatic OCR on the daemon's configured language.
If recognition is needed and the selected language data is unavailable,
the preview returns an error. Accept a preview to save its recognized text.
After saving, `GET /projects/{project_id}/extractions/{resource_id}/ocr`
reports the Tesseract version, languages actually loaded, and pages with
recognized text.

## Local translation previews

The experimental native engine translates saved extraction pages through the
existing preview API. It runs on the daemon's translation worker. Holder
keeps page numbers and blank pages, pins the source revision, and saves the
translation and engine provenance once accepted.

For both background translation and reviewed previews, Holder prepares a
working copy of each page before splitting it into sentences. For example,
if a German PDF wraps “falls Sie Hilfe benötigen” after “Hilfe”, translating
the final word separately can leave a stray “needed.” in English. Holder
joins likely prose continuations on the same page. A soft hyphen at a join
disappears. Ordinary hyphens stay intact.

Saved extractions contain plain text, so a line break alone cannot tell us
what the author intended. The heuristic looks for a line at least 45 characters
wide with several words followed by a lowercase continuation. It also handles
some capitalized German nouns in running prose. It leaves short lines, blank
lines, indented text and common list and table layouts alone. If a join pushes
a sentence past the native model's 150-token limit, Holder retries that page
with the original breaks. The saved extraction, its search index and existing
translations stay unchanged.

Linux release builds enable local source-language detection. The AppImage
ships the fingerprint catalogue, and the Debian package uses the
`libexttextcat-data` dependency. For a local build, install `libexttextcat-dev`
and `libexttextcat-data` and configure with `-DHOLDER_ENABLE_LANGUAGE_DETECTION=ON`.
Set `HOLDER_LANGUAGE_FINGERPRINTS_DIR` to use another catalogue.
On a native translation preview request, omit `source_language` to try
detection on the saved text. Short or ambiguous samples and samples that
disagree require an explicit source language. If the source appears to be
in the target language, the preview stops before invoking the translator.
The translation engine still needs a model for the resolved pair.

Enable `HOLDER_ENABLE_NATIVE_TRANSLATION` at CMake configure time with a
CPU build of CTranslate2 4.9 and the development packages for SentencePiece,
Abseil, ICU, libcurl and libarchive. On Ubuntu these include
`libsentencepiece-dev`, `libabsl-dev`, `libicu-dev`, `libcurl4-openssl-dev`,
and `libarchive-dev`. The normal daemon build leaves this option off.

On Linux, use an isolated shared build of CTranslate2. Its bundled spdlog and
fmt must stay private to the library so they can coexist with the daemon's
logging libraries. The daemon build checks the library's exports. From the
Holder repository root, build upstream CTranslate2 v4.9.1 with its submodules
initialised and point Holder's CMake configuration at the resulting prefix.

```sh
cmake -S "$ct2_source" -B "$ct2_build" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_INSTALL_PREFIX="$ct2_prefix" \
  -DBUILD_SHARED_LIBS=ON -DBUILD_CLI=OFF -DWITH_MKL=OFF -DWITH_RUY=ON \
  -DRUY_MINIMAL_BUILD=ON -DOPENMP_RUNTIME=NONE \
  "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,--version-script=$PWD/daemon/cmake/ctranslate2-elf.map"
cmake --build "$ct2_build" --parallel
cmake --install "$ct2_build"
cmake -S daemon -B daemon/build -DHOLDER_ENABLE_NATIVE_TRANSLATION=ON \
  -DCMAKE_PREFIX_PATH="$ct2_prefix"
```

### Adding languages

The desktop and `holderctl` use the same daemon catalogue. In **Intelligence →
Languages → Add languages**, search for a language and check the download size
before confirming. German includes scan recognition when the system doesn't
already provide it. Other translation downloads work with saved text independently
of OCR language availability.

Holder supports all 49 English-bound archives in the
[pinned Argos index](https://github.com/argosopentech/argospm-index/blob/ff90de60728f7c1338ff6b75974e4c89b2442d22/index.json)
through **48 models**. French ships with release builds. The two Portuguese
archives have identical inference files, so `pt-en` serves both `pt-PT` and
`pt-BR`. An explicit regional source tag stays in the saved provenance.
Simplified and Traditional Chinese use distinct models (`zh-en` and `zt-en`)
with source tags `zh` and `zh-Hant`.

Czech, Danish, Spanish, Finnish, Hungarian, Indonesian, Lithuanian, Romanian
and Ukrainian use Moses tokenization and BPE version 0.2. The other 39 models
use SentencePiece. Both paths run natively with CTranslate2 and share the
same page preparation and source revision tracking.

With the native-enabled daemon running, list and install language packs on demand.

```sh
holderctl translation packs list
holderctl translation packs install de-en
holderctl translation packs install es-en
holderctl translation packs install fi-en
```

The daemon downloads and verifies the pack, makes it available to previews
without a restart, and records its version and archive hash when saving a
translation. Translation uses the installed model locally. The HTTP catalog
reports install status and bytes received, and the CLI accepts `--json`.
The daemon checks the installed model files at startup and again when asked
to install a pack. Running the install command again repairs a damaged pack
once a verified replacement is ready. The next preview loads the replacement.
Where language detection is enabled, completing an install also triggers
discovery of eligible saved PDF extractions. Automatic translation uses installed
packs only. It never downloads a model in response to a document.

For a manual model override, point `HOLDER_TRANSLATION_MODEL_DIR` at an unpacked, trusted Argos package
on the machine running the daemon. The package must contain `metadata.json`,
the CTranslate2 `model/` directory and exactly one tokenizer file. Use
`sentencepiece.model` or, for an English target, `bpe.model` (version 0.2).
This configuration serves the language pair declared by that
package. The first preview loads the model from disk. To change packages,
set the new path and restart the daemon.

The Linux test uses the upstream German → English Argos 1.3 archive
(`translate-de_en-1_3.argosmodel`, SHA-256
`becc2b0011f8249fcb89be9ecb75ba0d876b1fab93c28ee6ff0420936897d637`).
With `HOLDER_DAEMON` set to the native-enabled build, set
`HOLDER_TEST_TRANSLATION_MODEL_DIR` to that unpacked directory and run
`python -m pytest contract/tests/conformance/test_extractions.py -k native_german`
from the repository root. The test uses the existing preview, save, and
read operations.

Set `HOLDER_TEST_INSTALL_TRANSLATION_PACK=1` and run the
`managed_translation_pack` conformance case to exercise the real download
and the same preview flow against a fresh daemon data directory.

### Checking the translation catalogue

The daemon compiles its catalogue from `SentencePiecePacks.inc` and
`BpePacks.inc` in `src/translation/`.
The generator reads the pinned upstream index and hashes each approved archive
and its required files, including older text vocabularies. Run it from the
repository root with a dedicated cache directory. The first run downloads
about 4.5 GB. Use `--family Bpe` or `--family SentencePiece` to check just
one family. Omit `--check` to regenerate the files after reviewing a change.
Use an empty cache for an independent recheck or an index update.

```sh
python3 daemon/scripts/translation_catalog.py ~/.cache/holder-argos --check
HOLDER_TEST_TRANSLATION_CATALOG=1 python -m pytest contract/tests/conformance/test_extractions.py -k translation_catalog_inference
```

Set `HOLDER_DAEMON` and `HOLDER_DAEMON_CWD` as below and unset
`HOLDER_TRANSLATION_MODEL_DIR` for the second command. It independently
installs the packs in a disposable daemon, runs native inference for each
source tag, saves the translation and reads back its text and provenance.
The Spanish and Finnish cases also check blank pages, a date and amount
in Spanish, and the line and stanza breaks in the Finnish Sampo fixture.
These samples check compatibility. Broader quality evaluation still needs
representative documents in each language.

### Bundling French → English

Native translation builds stage the pinned Argos French → English 1.9 model
by default. Set `-DHOLDER_BUNDLE_FRENCH_TRANSLATION=OFF` to build the native
engine without the bundled model.
The build verifies the 66.6 MB archive and stages about 81.8 MB of files,
including the upstream README and the OPUS-MT CC BY 4.0 attribution.
Set `HOLDER_FRENCH_TRANSLATION_ARCHIVE` to a local copy of the pinned archive
to build without a network download.

`cmake --install` puts the model under
`${CMAKE_INSTALL_DATADIR}/holder-daemon/translation-models/fr-en`.
Portable packages can place `translation-models/fr-en` beside the executable
or at its installation root. The daemon finds the French model there without
an override or a user setup step. German → English remains an optional download.

The Linux and macOS release jobs build the pinned CPU-only CTranslate2 library
from source. Windows builds the same version through the daemon's vcpkg overlay.
The Ubuntu source package includes the engine sources and approved model archive
so the package build can run offline.

To verify the installed daemon, point `HOLDER_DAEMON` at the installed binary
and `HOLDER_DAEMON_CWD` at its installed data directory containing `schema/`.
Set `HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION=1` and run
`python -m pytest contract/tests/conformance/test_extractions.py -k bundled_french_translation`.
The test rejects outgoing package downloads using a local proxy setting and
checks model provenance and saved pages after a restart.

## HTTP Request Limits

The daemon accepts a request target of up to 128 KiB on the wire. This covers
the 8,192-character card cursor even if each character takes four UTF-8 bytes
and every byte is percent-encoded, with room for the path and other parameters.
The full request line is capped at 128 KiB plus 64 bytes for the method, version,
and delimiters. Request headers have a separate 16 KiB budget, including field
separators and the terminating blank line.
If the request exceeds these limits, the daemon sends a JSON error and closes
that connection. An oversized target or request line returns `414 uri_too_long`.
Oversized headers return `431 request_header_fields_too_large`.

Request bodies are capped at 1 MiB. Saving a translation with
`POST /projects/{project_id}/translations` has a 16 MiB budget for the full
encoded JSON body. A translation preview completes only if its save payload
fits that budget in the daemon's compact UTF-8 JSON encoding. An oversized
request body is rejected with `413 payload_too_large`.

## Local MCP

Set `HOLDER_MCP_PROJECT` to the ID of the project you want to share and
`HOLDER_MCP_TOKEN` to a dedicated random bearer token (32 to 128 base64url
characters) before starting `holderd`. The daemon serves `/mcp` on its normal
loopback listener. Configure a native Streamable HTTP client that speaks
protocol revision `2026-07-28` with that URL and token. Disable the endpoint
by unsetting `HOLDER_MCP_PROJECT`, `HOLDER_MCP_TOKEN`, and
`HOLDER_MCP_USE_DAEMON_AUTH` and restarting the daemon.

The selected project can be browsed with `list_cards` and searched with
`search_cards`. Use `get_card` for a card body, `get_card_metadata` for
metadata without the body, `get_card_breadcrumbs` for its position, and
`get_card_neighbours` for the cards edited just before and after it and
beside it.
Use `resolve_card_reference` to match an ID, eligible ID prefix, or exact
title. Set `request.scope` to `live`, `trashed`, or `either` and omit
`request.project_id` to use the granted project.
Use `list_card_milestones` for its dates and `list_project_tags` for tag
counts. Use `get_calendar` for milestones and card activity within a date
range, or `list_milestones_by_day` and `list_milestones_by_instant` to query
project milestones by date range and optional role. `list_card_links` and
`list_card_backlinks` return links whose endpoints both belong to the
selected project. `get_resource` reads
resource metadata, `list_resources` lists project resources, and
`list_resource_backlinks` finds links to a resource. Use `list_card_resources`
for attachments on a card. `list_trash` lists trashed cards. Omit `project_id`
to use the project configured for MCP.
`search_ai_messages` returns matching excerpts from AI conversations in that
project. Both search tools accept FTS5 queries and return at most 100 results
per call.

For owner access, set `HOLDER_MCP_USE_DAEMON_AUTH=1` and `HOLDER_MCP_PROJECT`
before starting the daemon, and leave `HOLDER_MCP_TOKEN` and
`HOLDER_MCP_ALLOW_WRITES` unset in the daemon environment. This mode accepts
the running daemon's REST bearer token and grants full MCP access within the
selected project. The token also grants REST access, so use this mode with
clients you trust with that credential. The token rotates on daemon restart.
Use the dedicated MCP token mode to delegate narrower access.

Use `list_project_history` or `list_card_history` to browse saved revisions
with a cursor. History pages default to 20 entries and accept up to 50.
`get_card_history_snapshot` and `compare_card_history` inspect a saved version
or compare changes within the granted project.

`list_cards` returns metadata and defaults to 50 cards. Keep the filters and
order unchanged when passing the next cursor. Listing and search accept up
to 100 results per call. Each tool call has a 256 KiB structured result limit.
The endpoint serves finite JSON responses.

Set `HOLDER_MCP_ALLOW_WRITES=1` before starting the daemon to let that
token also create, edit, move and tag cards, manage milestones, and add or
remove links within the selected project. The token can also create and edit
resource metadata, attach or detach resources, and move a card to Trash or
restore it. Trashing one card promotes its live children, and restoring the
card keeps those children in their new places.

Set `HOLDER_MCP_ALLOW_WRITES=full` to additionally allow subtree trashing,
permanent removal of individual trashed cards, and restoring a card from a
saved revision in the granted project. Restoring a parent trashed with its
subtree restores that card alone. Restoring a saved revision creates a new
commit and preserves prior history. Full access also allows deleting a
resource record and removing its card links in the granted project.
Stored file copies stay in their storage locations.

For card, resource and milestone creation, pass an optional
`idempotency_key` of up to 128 ASCII letters, digits, dots, hyphens or
underscores. Retry with the same key and arguments after a lost response.
Keys are scoped to the agent label, project and operation. A successful retry
returns the cached result or a receipt with the original object IDs after a
restart or cache eviction. An uncertain operation keeps its reservation.
Check the project before using a new key when the outcome is uncertain.
The daemon keeps request digests and receipts in `server/mcp-creations.db`
under the Holder data directory.

Set `HOLDER_MCP_AGENT_NAME` to label the configured token for auditing. The
default label is `local-agent`. Use up to 64 ASCII letters, digits, dots,
hyphens or underscores. Clients sharing the token share its label.
The daemon appends write attempts and outcomes to
`server/logs/mcp-audit.jsonl` under the Holder data directory. Events share a
daemon-generated audit ID and include successful object IDs and the eventual
outcome of queued attachment imports. The log records the configured label
and omits bearer tokens, card text and attachment bytes. If the daemon cannot
record a write attempt, it rejects the write. Attribution is available locally
in the daemon audit log.

`import_attachment` accepts up to 32 KiB of standard base64 file content,
a card ID, a configured storage location ID, and a portable ASCII filename.
It requires write access and returns a job ID. Poll `get_attachment_import`
for the outcome. `download_attachment` returns up to 128 KiB of verified file
bytes as standard base64, with the filename, media type and byte count.

For clients configured with a command, launch the installed `holder-mcp`
executable with arguments `--port 11499` (use the running daemon's actual port)
and set `HOLDER_MCP_TOKEN` in that command's environment to the dedicated
token or, in owner mode, to the running daemon's REST bearer token. Supply
`--bind ::1` if the daemon is listening on IPv6 loopback. The bridge supports
`2026-07-28` clients and `2025-11-25` clients that use the initialization
handshake. Start and enable the selected daemon before connecting. The bridge
reports connection and authentication failures to the client over JSON-RPC.

## Optional Runtime Dependencies

- Ollama (for local model execution via AI routes)
  - Not required to build or run the core card/project APIs.
  - Backend looks for `ollama` on `PATH` and connects to `127.0.0.1:11434` by default.
  - Override host/port with `HOLDER_MODEL_RUNNER_HOST` and `HOLDER_MODEL_RUNNER_PORT`.

## Quick Start (Ubuntu)

The idea is that it should work on any OS.

If you want to contribue instructions for your distro/Operating System,
that would be very welcome.

But here are friendly instructions for development on Ubuntu.

```bash
sudo apt update
sudo apt install -y \
  build-essential cmake ninja-build pkg-config git curl python3 \
  libboost-system-dev libboost-filesystem-dev \
  libssl-dev \
  libsqlite3-dev nlohmann-json3-dev libspdlog-dev libyaml-cpp-dev \
  libgit2-dev libmd4c-dev libutf8proc-dev libpoppler-cpp-dev catch2 libsodium-dev \
  libtesseract-dev libleptonica-dev tesseract-ocr-eng tesseract-ocr-fra libcurl4-openssl-dev \
  libsecret-1-dev \
  lcov

# Ubuntu 26.04 also needs the compiled Boost.Process library:
sudo apt install -y libboost-process-dev

./make.sh
```

Server will start at `127.0.0.1:11499` by default and print docs URL + auth token in the terminal log.

## Quick Start (Fedora)

```sh
sudo dnf install -y \
  gcc-c++ cmake ninja-build pkgconf-pkg-config git curl ccache python3 \
  boost-devel openssl-devel sqlite-devel json-devel spdlog-devel yaml-cpp-devel \
  'pkgconfig(libgit2)' md4c-devel utf8proc-devel catch-devel libsodium-devel libsecret-devel \
  'pkgconfig(poppler-cpp)' 'pkgconfig(tesseract)' 'pkgconfig(lept)' \
  tesseract-langpack-eng tesseract-langpack-fra tesseract-langpack-deu libcurl-devel \
  clang18-tools-extra

./make.sh
```

`boost-devel` supplies the Boost headers and compiled libraries. `json-devel`
supplies nlohmann-json, and `catch-devel` supplies Catch2. The quoted
`pkgconfig(libgit2)` capability selects the development package across Fedora
package naming changes (Fedora 45 prerelease uses `libgit2_1.9-devel`).

`make.sh` automatically enables ccache when available. Use `HOLDER_CCACHE=1` to
require it, and `ccache --show-stats` to inspect cache use.

Optional coverage tools (`gcovr` adds the JSON report):

```sh
sudo dnf install -y lcov gcovr valgrind clang-tools-extra
```

On Fedora with GCC 16 headers, use the current Clang tools for static analysis;
Clang 18 cannot parse those headers. Keep Clang 18 for the repository's formatting:

```sh
HOLDER_CLANG_TIDY=clang-tidy HOLDER_RUN_CLANG_TIDY=run-clang-tidy ./make.sh tidy
./make.sh format-check
```

Memcheck defaults to a 900-second timeout per test. Set `HOLDER_CTEST_TIMEOUT`
to override it. To retain separate address/undefined and thread sanitizer builds:

```sh
HOLDER_SAN_DETECT_LEAKS=1 ./make.sh san address,undefined
HOLDER_SAN_BUILD_DIR=build-tsan ./make.sh san thread
```

On Fedora, an uninstrumented glibc can produce a ThreadSanitizer report in
`tzset_internal` during concurrent libgit2 signature creation. If the report matches
the documented internal-lock case in core, rerun with its explicit suppression:

```sh
HOLDER_SAN_BUILD_DIR=build-tsan \
  HOLDER_TSAN_SUPPRESSIONS="$PWD/../core/tools/tsan/glibc.supp" \
  HOLDER_CTEST_TIMEOUT=900 ./make.sh san thread
```

This suppression is opt-in and does not cover Holder code. See the rationale and
source references in [glibc.supp](../core/tools/tsan/glibc.supp).

## Quick Start (FreeBSD)

```sh
sudo pkg install \
  cmake ninja pkgconf git curl \
  boost-libs openssl sqlite3 nlohmann-json spdlog yaml-cpp \
  libgit2 md4c utf8proc catch2 libsodium

./make.sh
```

## Quick Start (Mac OS)

```sh
brew install boost openssl@3 sqlite nlohmann-json spdlog yaml-cpp libgit2 md4c utf8proc poppler tesseract curl catch2 libsodium lcov

CMAKE_PREFIX_PATH="$(brew --prefix curl)${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}" ./make.sh
```

## Quick Start (Windows)

I compiled it using Visual Studio (below), but there is a command line way
if you are an established dev on Windows and know what you are doing.

### Command line version

You may need this:

```powershell
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
```

#### Build

```powershell

cmake --preset windows-vcpkg-debug
cmake --build --preset windows-vcpkg-debug
```

The executables will be under `out/build/windows-vcpkg-debug/`

#### Test run:

```powershell
cmake --preset windows-vcpkg-tests-debug
cmake --build --preset windows-vcpkg-tests-debug
ctest --preset windows-vcpkg-tests-debug
```

From a Windows Bash environment with the MSVC developer environment and
`VCPKG_ROOT` configured, the portable project commands are also available:

```bash
./make.sh build
./make.sh test
```

Some tests are skipped on Windows because they specifically check POSIX permission bits, symlink
failure behavior, or Unix-style build-directory discovery.

### Visual Studio version

Install classic Visual Studio.

The following instructions are for the "Visual Studio Community" not "Visual Studio Code".
The one with the purple logo not the blue logo.
You probably can do it with the blue one but not with these instructions.

The installer gives you a choice of "Workloads".
Choose "Desktop Development with C++" and
accept all the options it preselects (the desktop/CMake tools).

Check out this repo with Git. Visual Studio will automatically configure it with CMake.

The first configure will take a long time as vcpkg builds the dependencies and their dependencies and so on down to the centre of the Earth (think npm or pip).

It is not as verbose as some other build tools, but if it looks frozen at any point, open the Windows Task Manager and you will see if it's busy or not.

You can also look at the installed dependency tree at `../.vcpkg-holder-daemon` and see it filling up with the
best of the last forty years of open source. It will take about 2GB.

### Building the application

Under the configurations drop-down choose `windows-vcpkg-debug`.

Then under the "Build" menu choose "Build All".

This builds `holderd.exe`, `holderctl.exe`, and the `holder-mcp.exe` stdio bridge.

Run them by selecting them as debug targets and using the Debug menu (or F5) or just run them in the command line.

### Running the test suite.

Under the configurations drop-down, choose `windows-vcpkg-tests-debug`

Then under the "Build" menu choose "Build All".

Then under the "Test" menu, go to the submenu "Run Test Preset for windows-vcpkg-tests-debug"
then click on "windows-vcpkg-tests-debug"

## Useful Commands (Linux/BSD/Mac)

```bash
./make.sh --help          # list supported build/test commands
./make.sh                 # configure + build + tests + run holder
./make.sh build           # configure + build without launching holderd
./make.sh test            # configure + build + automated tests
./make.sh Debug           # debug build
./make.sh coverage        # build + run tests + generate HTML coverage report
./make.sh warnings        # build holderd + holderctl with warnings as errors
./make.sh memcheck        # Valgrind memcheck; slow, excludes timing-sensitive tests
./make.sh san             # ASan build + tests
HOLDER_SAN_DETECT_LEAKS=1 ./make.sh san  # ASan + LSan build + tests
./make.sh san address,undefined  # ASan + UBSan build + tests
./make.sh san thread      # TSan build + tests
./build/holderd --help
./build/holderd --reindex
./scripts/cloud-smoke.sh --provider switchyard --token "$HOLDER_TOKEN" --api-key "$SWITCHYARD_API_KEY"
./scripts/factory-reset.sh --force  # This wipes all user data, useful for development and testing the onboarding path. Warning: don't use on the actual holder instance you use as a user.
```

The opt-in local MinIO and hosted S3-compatible storage test is documented in
[`docs/s3-compatible-smoke-test.md`](docs/s3-compatible-smoke-test.md).

The Catch test executable owns a unique `holder_daemon_test_*` scratch tree in
the system temporary directory. Its HTTP helper directories, direct temporary
paths, default test keystore, and default XDG homes live below that tree and
are removed after the session, including when an assertion fails. Explicitly
configured keystore and XDG directories remain caller-owned. Set
`HOLDER_TEST_KEEP_TMP=1` to retain the scratch tree; the executable prints its
path on exit. A crash or forced termination can leave the tree behind for
manual inspection or removal.

With GCC 16, an ASan build can emit `-Wmaybe-uninitialized` warnings for
`_M_invoker` and `_M_manager` in libstdc++'s regex headers when compiling core's
`TagExtractor.cpp`. The same 14 warnings reproduce in a standalone `std::regex`
program with `-O1 -fsanitize=address`, while the build without ASan is clean.
This matches [GCC PR105616](https://gcc.gnu.org/pipermail/gcc-bugs/2022-November/804201.html);
[GCC's documentation](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html)
also notes that sanitizers can increase false-positive uninitialized warnings.
Keep other compiler warnings and runtime sanitizer reports enabled.

`./make.sh san` enables ASan only and defaults to leak detection being off. For
ASan, UBSan, and leak detection together, run:

```sh
HOLDER_SAN_DETECT_LEAKS=1 ./make.sh san address,undefined
```

## Event streams

The authenticated change feed and AI streams support asynchronous subscriptions
with bounded output and explicit reconnect recovery. See
[the event-stream contract](../api/docs/event-streams.md) for snapshot synchronization,
Git revisions, replay limits and client behavior.

## Starting the daemon from a client

`holderctl ensure` checks that a compatible daemon is running and starts one if it is not,
so a client application does not have to reimplement that. It prints one JSON object with
`--json` and uses distinct exit codes. See [the ensure contract](docs/ensure.md).

A daemon started for one client can stop by itself when nothing needs it:
`holderd --idle-exit SECONDS` (or `holderctl ensure --idle-exit SECONDS`). It stays up while a
request, an open event stream or background work needs it. See
[the idle-exit contract](docs/idle-exit.md).

To start a daemon yourself that keeps running until you stop it, use `holderctl start`. It reports
(exit status 15) if the daemon already running is one that will stop itself when idle.

## Project removal and upgrades

Removing a project through the API removes it from this device's database and
records that choice in the local project registry. Startup and database rebuilding
leave it removed, even when its files remain on disk. Files and encryption keys
are retained so the project can be explicitly imported again. If no projects
remain, the next startup creates a new encrypted Home with its own identity and key.

Existing version 1 registries are read automatically. The first project removal
upgrades the registry to version 2 to preserve removal records. Older daemon
versions cannot read version 2; downgrading after a removal is unsupported.
Keep the local registry alongside the device configuration when backing up or
restoring an installation, since project files alone do not record local removals.

The Home lifecycle tests cover restarts, schema upgrades, database reconstruction,
missing and leftover keys, removal failures, and explicit recovery. They use an
isolated test keystore; native Keychain permissions and app signing changes still
need testing on macOS.

### Database recovery

Stop the daemon before running `holderctl database rebuild --dry-run`. The
JSON report shows what the rebuild can reconstruct and how many missing card
files would cause rows to be quarantined. The preview leaves those rows and
the quarantine log alone. An interrupted card change must be recovered before
previewing a rebuild.

A successful rebuild preserves the previous database and its SQLite sidecars
under `server/database-backups/`. A corrupt database or sidecars without a
database go into a `quarantine-*` directory. A successful rebuild of a healthy
database records missing card files in `server/quarantined-cards.json`. The
preserved database still has those rows for later inspection.

If a rebuild fails, keep the database and sidecars, project roots, registry,
device configuration, cloud usage ledger, and access to the original key store.
Correct the reported blocker before retrying. If the error names a stale
`holder.db.rebuild.tmp` file or a backup that could not be restored, preserve
the files and inspect the backup before attempting another rebuild.

## Daemons.

In computing, a daemon is a program that runs as a background process,
rather than being under the direct control of an interactive user.
Sometimes this is called a service, a server or a backend,
but the original term from 1963 is a daemon,
based on the Ancient Greek word δαίμων.
This is a different word than demon, used in later Christian tradition for fallen angel.
Socrates described a daemon as an "attendant, ministering, or indwelling spirit; genius",
more like the Holy Spirit.
Demons are baddies, daemons are goodies.
