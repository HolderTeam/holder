# Native CTranslate2 spike

The standalone probe translates text to English on the CPU using CTranslate2,
the model's SentencePiece tokenizer, and ICU sentence boundaries.
It accepts one page of UTF-8 text and prints one translated sentence per line.
The Argos comparison uses the same weights with Argos's Stanza preprocessing.

## Build farm smoke test

Run from this directory with CMake, Ninja and a bootstrapped vcpkg checkout at
Holder's baseline `9e593bb18ea69cc5095e012465dcd675a822ed0d`. On Windows, use a
Visual Studio developer shell. Set `triplet` to `x64-linux`, `x64-windows`,
`arm64-osx`, or `x64-osx` for the host. The vcpkg manifest selects the overlay
in this directory. It builds a shared CTranslate2 library with Ruy and the
upstream CPU dispatch code.

```sh
cmake -S . -B build/smoke -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
  -DVCPKG_TARGET_TRIPLET="$triplet" -DBUILD_TRANSLATION_PROBE=OFF
cmake --build build/smoke
build/smoke/ctranslate2_smoke "$package/model"
```

For PowerShell, use `$env:VCPKG_ROOT` in the toolchain path and run
`build/smoke/ctranslate2_smoke.exe`. The program needs the German-to-English
model below and checks that the output tokens match a known translation.
Record the OS, architecture, toolchain, smoke output, and Release executable
and library sizes. Use `ldd`, `dumpbin /dependents`, or `otool -L` to record
the shared-library dependencies for the host.

## Full probe on Linux

Use CTranslate2 v4.9.1 and initialize its Git submodules. The original timing
comparison used OpenBLAS, Ruy, and compiler OpenMP. On Ubuntu the relevant development
packages are `libopenblas-pthread-dev`, `libsentencepiece-dev`, `libabsl-dev`,
and `libicu-dev`. A local installation prefix also works.

From this directory, with `ct2_source` pointing at the CTranslate2 checkout
and `work` pointing at a scratch directory, build both executables:

```sh
cmake -S "$ct2_source" -B "$work/ct2-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_INSTALL_PREFIX="$work/ct2-install" -DBUILD_CLI=OFF \
  -DWITH_MKL=OFF -DWITH_OPENBLAS=ON -DWITH_RUY=ON -DOPENMP_RUNTIME=COMP
cmake --build "$work/ct2-build" --parallel
cmake --install "$work/ct2-build"

cmake -S . -B "$work/probe-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$work/ct2-install" \
  -DSENTENCEPIECE_EXTRA_LIBRARIES=absl_status
cmake --build "$work/probe-build"
```

The extra SentencePiece link library is needed with the Ubuntu 0.2.2 package,
whose public headers expose Abseil status values. With locally unpacked packages,
set `OPENBLAS_INCLUDE_DIR`, `OPENBLAS_LIBRARY`, `SENTENCEPIECE_INCLUDE_DIR`, and
`SENTENCEPIECE_LIBRARY` in the relevant builds and include the OpenBLAS library
directory in `LD_LIBRARY_PATH`.

Fetch and unpack the German-to-English model. The archive used for the spike
had SHA-256 `becc2b0011f8249fcb89be9ecb75ba0d876b1fab93c28ee6ff0420936897d637`.

```sh
curl -fL 'https://argos-net.com/v1/translate-de_en-1_3.argosmodel?download=1' \
  -o "$work/de-en.argosmodel"
unzip -q "$work/de-en.argosmodel" -d "$work/model"
package="$work/model/translate-de_en-1_3"
```

For the Argos baseline, install these versions in a Python 3.12 virtual
environment. Its first run may fetch Stanza resources. Run it once to prepare
those resources before taking measurements.

```sh
python3.12 -m venv "$work/python"
"$work/python/bin/python" -m pip install \
  --index-url https://download.pytorch.org/whl/cpu 'torch==2.9.1+cpu'
"$work/python/bin/python" -m pip install 'argostranslate==1.11.0' 'ctranslate2==4.9.1'

export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1
for input in sentences.de.txt page.de.txt; do
  /usr/bin/time -f 'rss_kib=%M' \
    "$work/probe-build/native_translation" de "$package" "$input"
  /usr/bin/time -f 'rss_kib=%M' \
    "$work/python/bin/python" compare_argos.py "$package" "$input"
done
```

The probe uses one inference thread, float32, beam size 4, and a batch budget of
32 input tokens, matching the Argos settings used for the comparison. The
programs report time to the first translation and the median of five subsequent
translations with the model already loaded. The first-result time includes
engine setup with a filesystem cache that may already contain model files.

To reproduce the line wrapping in the PDF trial, render the fixture with
Pango and extract with Poppler. Pass the resulting text to both programs.

```sh
pango-view --no-display --font='DejaVu Sans 10' --width=475 --margin=24 \
  --output="$work/page.pdf" page.de.txt
pdftotext -enc UTF-8 "$work/page.pdf" "$work/extracted-page.de.txt"
```

## Findings

Measured on Ubuntu 26.10, x86-64, with an Intel Core i5-13500. Both paths used
the same model weights. The figures compare the complete stacks, including
their different sentence splitters and CPU library builds.

| Input | Stack | First translation | Warm median | Peak RSS |
| --- | --- | ---: | ---: | ---: |
| Three short sentences | Native | 0.70 s | 0.45 s | 750 MiB |
| Three short sentences | Argos | 2.79 s | 0.77 s | 1,652 MiB |
| 293-word page, authored text | Native | 7.08 s | 6.83 s | 752 MiB |
| 293-word page, authored text | Argos | 10.16 s | 8.06 s | 1,653 MiB |
| Same page, extracted from PDF | Native | 6.10 s | 5.94 s | 754 MiB |
| Same page, extracted from PDF | Argos | 10.29 s | 8.17 s | 1,652 MiB |

The short translations matched byte for byte. The native probe made no
network system calls in a traced run. It rejected a single sentence over its
conservative 150-token test limit without emitting a partial result.

On the authored page, the native sentence splitter broke ordinal dates such
as “7. September” and “25. September”, and split “Dr. Weber”. Stanza kept
those expressions together. ICU's German abbreviation filter fixed the name
in a focused test, while the date still split and the filter swallowed a
legitimate boundary. Both engines translated “24 Arbeitsplätze” as “24 jobs”
in this fixture.

Both stacks split sentences at PDF line wraps. “Falls Sie Hilfe benötigen”
produced a translated sentence followed by a stray “needed.” Hard line
wraps need to be resolved within each page before either stack translates
PDF text.

## Packaging

CTranslate2 built from source on Linux. CMake 4 required
`CMAKE_POLICY_VERSION_MINIMUM=3.5` for an upstream submodule. Holder's pinned
vcpkg baseline has ICU and SentencePiece. Shipping native CTranslate2 on
Windows would also require providing a CTranslate2 build, for example through
a vcpkg overlay port. OpenNMT's macOS CPU build uses Accelerate and Ruy.
Holder link-and-run checks on Windows and macOS remain open. [OpenNMT CI](https://github.com/OpenNMT/CTranslate2/blob/v4.9.1/.github/workflows/ci.yml)

Native is viable on Linux and had a substantially smaller process footprint
in this run. Continue with native CTranslate2 and keep Argos as a development
reference for preprocessing and translation comparisons.

### Overlay build

The vcpkg manifest installed, linked, and ran on Linux x64 using the Ruy-only
overlay. The stripped smoke executable was 35,120 bytes, the full probe was
47,408 bytes, and `libctranslate2.so.4.9.1` was 5,617,376 bytes. The CT2
library depends on the standard GNU C/C++ runtimes. The full probe additionally
links ICU, SentencePiece, and the Abseil status library exposed by Ubuntu's
SentencePiece package. Translation model files have a separate footprint.

### ICU sentence boundaries

```sh
python3 check_boundaries.py "$work/probe-build/native_translation"
```

| ICU 78.3 locale | Cases | Extra breaks | Missed breaks |
| --- | ---: | ---: | ---: |
| de | 4 | 4 | 0 |
| de@ss=standard | 4 | 2 | 2 |
| fr | 3 | 1 | 0 |
| fr@ss=standard | 3 | 0 | 0 |
| es | 3 | 1 | 0 |
| es@ss=standard | 3 | 0 | 0 |
| fi, either setting | 3 | 0 | 0 |
| sv, either setting | 3 | 2 | 0 |

The original probe used the German locale with abbreviation filtering disabled.
Enabling the locale's standard filter keeps `Dr. Weber` together. The filter
matches the German `r.` exception at the end of words such as `wieder.` and
`September.`. Removing that entry with `unsuppressBreakAfter(u"r.", error)`
restored a missed boundary in a focused check. The ordinal in `7. September`
still split. A whole-word abbreviation check and a rule for ordinal dates are
separate candidates to evaluate on a larger corpus.
[ICU boundary analysis](https://unicode-org.github.io/icu/userguide/boundaryanalysis/) · [German exceptions](https://github.com/unicode-org/icu/blob/release-78.3/icu4c/source/data/brkitr/de.txt) · [Filter implementation](https://github.com/unicode-org/icu/blob/release-78.3/icu4c/source/common/filteredbrk.cpp)

The 185 KiB German MiniSBD ONNX model matched all four German boundary cases
through the Python reference. A native ONNX Runtime implementation would also need
MiniSBD's character features, batching and output-to-offset logic. The model
includes vocabulary and configuration metadata. [MiniSBD](https://github.com/LibreTranslate/MiniSBD)

### Multilingual translation comparison

The spike compared the two paths on German, French, and Swedish prose using
the weights from the same Argos archive for each pair. These are diagnostic
fixtures for numbers, names, and abbreviations. The Spanish and Finnish
archives currently need a separate BPE tokenizer path in the native probe.

| Input | Argos archive | Observation |
| --- | --- | --- |
| `page.de.txt` | `translate-de_en-1_3.argosmodel` | Dates and honorifics broke in the native splitter. |
| `page.fr.txt` | `translate-fr_en-1_9.argosmodel` | With the French abbreviation filter, both translations matched after normalizing whitespace. |
| `page.sv.txt` | `translate-sv_en-1_5.argosmodel` | ICU split after `kl.` and `Dr.` with either setting. Both outputs rendered 125 kr as $125. |
| `page.es.txt` | `translate-es_en-1_9.argosmodel` | Argos reference ran with the archive's BPE tokenizer. |
| Existing Finnish Sampo verses | `translate-fi_en-1_9.argosmodel` | Argos reference ran with BPE. The literary English fixture is a human translation for review. |

Fetch the archives from the [Argos package index](https://github.com/argosopentech/argospm-index/blob/main/index.json).
The Swedish archive unpacks into `sv_en`. Use `fr@ss=standard` and
`sv@ss=standard` as the locale argument for the filtered comparisons, and
pass the same unpacked model directory and text to `compare_argos.py`.
The native probe handles the SentencePiece space marker that remained in
some French output after decoding.

### PDF document preparation

Holder should retain the original extraction and prepare translation segments
with a mapping back to the source page. Physical lines caused by layout can
be reflowed where the layout supports it. Authored breaks in poetry, paragraph
boundaries, and page boundaries carry meaning and should remain identifiable.
Use the hard-wrapped library page and the existing Sampo fixture to test both
behaviors before comparing sentence splitters on prepared text.
