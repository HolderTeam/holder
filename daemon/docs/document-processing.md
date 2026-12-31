# Document processing

## Text recognition

The daemon uses Tesseract for PNG and JPEG attachments and for PDF pages with
no embedded text. A recognized image is saved as a single page. PDF
extractions keep their original page numbers and embedded text.

The Ubuntu daemon package recommends English and French Tesseract data,
which standard APT installs include. The Windows, macOS, and Linux AppImage
bundles include pinned English and French Tesseract data and its Apache-2.0
license. The daemon locates the bundled data relative to its executable.
Background PDF extraction can select an installed OCR language when local
language detection is enabled. It falls back to English (`eng`) when it
cannot select one. Set `HOLDER_OCR_LANGUAGE` to override automatic selection
with an installed language such as `fra` or a combination such as `eng+fra`.
Automatic image OCR uses the same setting and defaults to English.
Set `TESSDATA_PREFIX` to use a specific directory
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
that preview.
If recognition is needed and the selected language data is unavailable,
the preview returns an error. Accept a preview to save its recognized text.
After saving, `GET /projects/{project_id}/extractions/{resource_id}/ocr`
reports the Tesseract version, languages actually loaded, and pages with
recognized text.

## Local translation previews

The daemon uses its **Primary language** for background PDF translation. Set
it in the desktop Languages panel or run `holderctl translation primary-language fr`.
On first connection, GTK seeds an unset target with the first supported desktop
locale. A headless daemon defaults to English until a client saves a choice.
Run the command without a language tag to see the available targets. A project can
have its own on this device: set it in Project Settings, under **Overrides**, or with
`PUT /projects/{project_id}/translation-language`. French can
use the downloadable English-to-French pack. The daemon checks the language of
each page, keeps blank pages and pages already in the target language, and
saves the result against the exact extraction revision. Pages whose language
is inconclusive stay unchanged and are flagged for review in the saved
translation. When a required model is missing, the PDF text view points to
Languages. Installing
the pack or changing the Primary language wakes the worker. Previously
saved translations remain available in the viewer.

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

macOS and Windows builds enable local source-language detection and fetch the
pinned libexttextcat source and fingerprints. The backend artifacts and
installers carry the fingerprints. Linux release builds also enable detection. The AppImage
ships the catalogue, and the Debian package uses `libexttextcat-data`. For a
local Linux build, install `libexttextcat-dev` and `libexttextcat-data` and
configure with `-DHOLDER_ENABLE_LANGUAGE_DETECTION=ON`.
Set `HOLDER_LANGUAGE_FINGERPRINTS_DIR` to use another catalogue.
On a native translation preview request, omit `source_language` to try
detection on the saved text. Short or ambiguous samples and samples that
disagree require an explicit source language. If the source appears to be
in the target language, the preview stops before invoking the translator.
The translation engine still needs a model for the resolved pair.

Daemon builds use CPU-only CTranslate2 4.9.1 and the development packages in
the [setup instructions](../README.md#install-dependencies). The Windows
presets install the pinned runtime through vcpkg. On other platforms, CMake
builds it in the daemon build directory if it cannot find an existing install
of that version. Build and packaging jobs with a prebuilt runtime can add its
install directory to `CMAKE_PREFIX_PATH`. On Unix, `cmake --install` installs
the linked shared CTranslate2 runtime alongside Holder's other libraries.
The installed daemon locates it relative to the executable, including when
the build used a separate CTranslate2 prefix.

The [macOS setup](../README.md#macos) installs the libraries needed by the CI
backend artifact, which bundles CTranslate2. If `holderd --version` reports a
missing dylib, use `otool -L` to check the library version the artifact expects.

On Linux and FreeBSD, the daemon build checks that the runtime keeps its
bundled spdlog and fmt symbols private so they can coexist with the daemon's
logging libraries. Use `daemon/packaging/build-ctranslate2.sh` when preparing
a separate runtime install for those builds.

### Adding languages

The desktop and `holderctl` use the same daemon catalogue. In **Preferences →
Languages**, find the language and choose **Add**. The download size is shown
first. German includes scan recognition when the system doesn't already provide
it. Other translation downloads work with saved text independently of OCR
language availability.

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

Daemon builds stage the pinned Argos French → English 1.9 model by default.
Set `-DHOLDER_BUNDLE_FRENCH_TRANSLATION=OFF` to omit the bundled model.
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

## Automatic OCR language selection

In the reviewed OCR preview, choose **Automatic** or request the extraction
preview with `ocr_language=auto`. For a PDF, Holder takes a bounded sample
from the first, middle, and last pages that need OCR. An image supplies one
OCR sample. Holder tries the configured recognizer first, then an installed
English, French, or German recognizer if the configured one cannot load.
The local fingerprint detector can identify a language different from the
recognizer used for sampling. The daemon currently maps English, French,
and German findings to their corresponding installed Tesseract settings.

The preview records the Actions that actually ran, including sample pages,
the recognizer, the detected language, and the configuration selected.
A PDF that needs no OCR reports that result directly. Automatic selection
skips inconclusive text windows and requires at least one conclusive language
finding. If findings disagree, there is no conclusive finding, or the detected
language has no usable configuration, the preview asks for an explicit choice.
Automatic selection uses installed capabilities and never downloads a pack.
Omitting the preview language uses the configured default.

Translation previews use the same language detection Action on saved text
when the source language is omitted. The translation job exposes the Action
trace, including when local detection is inconclusive. See [Goal-Oriented
Action Planning](../../contract/PLANNING.md) for the shared contract.
