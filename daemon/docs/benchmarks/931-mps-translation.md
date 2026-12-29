# CTranslate2 Metal translation on an Apple M1

Benchmarked on December 28, 2026. [Holder #931](https://github.com/HolderTeam/holder/issues/931)

**Keep CPU/FP32 as the shipping path.** MPS/FP16 completed the reviewed PDF workflow in 33% less time on this M1. It introduced a wrong century and dropped text in the saved translation. Cold first-page latency was about one second on both backends.

## Setup

- MacBook Pro `MacBookPro17,1`, Apple M1, 16 GiB RAM, macOS 27.0.1 (26A434), native arm64, Apple clang 21.0.0.
- Holder's local daemon build from the checkout at `9cbcbed00` supplied both executables' unchanged objects. The experiment relinked the translation object for each executable so the only inference differences were the runtime and the device and compute type. The experiment branch is based on `d3df9a687`. The translation and PDF extraction sources are identical at those revisions.
- Both CTranslate2 libraries used v4.9.1 at `88e735ac42a2a97c7c10daec4e7ce9db49edf562`, built in Release mode with Accelerate and Ruy enabled and OpenMP disabled. CPU used `Device::CPU` and FP32. The other runtime was built with `WITH_MPS=ON` and used `Device::MPS` and FP16. CTranslate2 startup logs confirmed the selected device and compute type. Both used Holder's one-thread replica, beam size 4 and existing page and sentence preprocessing.
- The bundled Argos French → English 1.9 archive matched the pinned SHA-256 `3b3052fee6bb1e8e8e632a26a723eb2a2c7710dfe73ba61ffd9b83e85d4f14c1`. Both daemons used its staged files.
- The 11-page Langlois–Seignobos fixture includes a title page followed by dense prose and citations. Its SHA-256 is `e84da3478c1876d620b13ecbaa780b1d2584130c1c70d111671e1636c5fe3ea4`. [PDF fixture](../pdf-demonstrations/langlois-seignobos-historical-method-1899.pdf)

## Method

The runner imported the PDF into a plain project and read the Poppler extraction saved by Holder. Both daemons then requested a French → English preview of that same committed extraction, saved it through the reviewed translation API, and read it back. Each cold run started a new daemon process. Each warm run repeated the request in the same process with the model already resident. Cold refers to the process model cache. The OS file cache was left in its ordinary state.

The end-to-end check used a new project and daemon for each backend and timed from PDF import through extraction, preview, save and readback. The extracted pages had to match the shared extraction exactly. The local `HOLDER_TRANSLATION_MODEL_DIR` override pointed to the staged bundled model and isolated reviewed translation from automatic background work. A pilot with the normal bundled-model registry showed that a background translation could queue ahead of the warm request. The pilot is excluded from the timed comparison.

The instrumented model constructor measured tokenizer and translator initialization. Per-page instrumentation measured time spent translating each page inside the native engine. The nearest HTTP poll timestamps bracketed first-page completion while the document was still in progress. Holder exposes the completed preview after the full document, so first-page timing describes internal progress. Wall-clock times for preview and save include HTTP polling, around 25–31 ms per poll.

## Timings

| Measurement | CPU/FP32 | MPS/FP16 |
| --- | ---: | ---: |
| Cold model initialization | 88 ms | 252 ms |
| Cold request to first page | 1.04–1.07 s | 0.99–1.02 s |
| Cold request to complete preview | 53.16 s | 37.69 s |
| Cold request to save and readback | 53.18 s | 37.71 s |
| Warm request to first page | 0.93–0.95 s | 0.75–0.78 s |
| Warm request to complete preview | 52.36 s | 36.27 s |
| Warm request to save and readback | 52.37 s | 36.28 s |
| Fresh import to first translated page | 1.34–1.37 s | 1.34–1.37 s |
| Fresh import to saved translation readback | 52.70 s | 35.46 s |

MPS took 29% less time for the cold preview and 31% less for the warm preview. The table records one controlled cold and warm run and one independent fresh-import run per backend.

Both backends started and completed all three measured jobs. The backend logs reported the expected devices and precision and emitted the expected experimental-backend notice for MPS. Warm jobs reused the loaded model, and each backend produced identical page text across its three measured jobs.

## Output review

Both backends saved all 11 pages in order and returned nonempty text for each page. Six pages were byte-identical across backends. The five differing pages had seven word-level changes in total.

- The title page was identical. Both retained `1899`, `SEIGNOBOS` and the printed street number `79`. Both rendered `LANGLOIS` as `LANGUAGES`. The names that appeared in the English output stayed the same across backends.
- PDF page 10, printed page 87, contains `Au xviii' siècle, Séguier consacra une` in the extraction. CPU rendered this as `In the 18th century`. MPS rendered it as `In the 17th century`. The other literal digit sequences matched between backends, including `50,000` inscriptions and the `1878` citation on that page.
- On the same page MPS dropped `repeated`, leaving the fragment `leads to and inevitable confusion`. On page 5 it dropped `found` and `number.` from the CPU text in already garbled passages. On page 3, MPS retained the detail about repeating the laborious count that the CPU output shortened to starting over.

This is a comparison of two translations of the same OCR text. The scan already contains recognition errors, and both outputs contain translation errors.

## Reproduction

Use the pinned source preparation and runtime build scripts with separate build and install directories. Pass `-DWITH_MPS=ON` for the Metal runtime. Point the corresponding Holder CMake build at each install with `ctranslate2_DIR`. In the Metal experiment build, change the model loader in `NativeTranslation.cpp` to `Device::MPS` and `ComputeType::FLOAT16` and keep the rest of the inference options the same. Set `CT2_VERBOSE=1` to report the actual loaded device and compute type. [Source preparation](../../packaging/prepare-ctranslate2-source.sh), [runtime build](../../packaging/build-ctranslate2.sh), [model loader](../../src/translation/NativeTranslation.cpp)

Use the bundled model directory as `HOLDER_TRANSLATION_MODEL_DIR` for both processes and run them one at a time. Import the PDF once and read the saved extraction through `GET /projects/{project_id}/extractions`. Reuse the same project and extraction ID. Request `fr` → `en` through `POST /projects/{project_id}/translation-previews` and poll the job. Save the completed preview through `POST /projects/{project_id}/translations` and compare the pages returned by the saved resource. Repeat in the same process for a warm run, then repeat from a fresh PDF import for the end-to-end check.

## Trying the desktop preference

Build the daemon for Apple Silicon with `-DHOLDER_BUILD_CTRANSLATE2_MPS=ON`, or point `ctranslate2_DIR` at a pinned runtime built with `WITH_MPS=ON`. Use the matching desktop build and open **Preferences → Translation**. **Translate with the GPU** appears on macOS when the daemon detects Metal support.

The switch starts off and saves its state on the daemon's device. Enabling the switch requests Metal/FP16 for the page text of reviewed PDF previews. Automatic translations and document titles use CPU/FP32. If Metal fails to open a model or translate a batch, Holder logs the error and retries the full batch on CPU/FP32. Subsequent jobs use CPU until you turn the switch off and back on or restart the daemon. Saved page text records `ctranslate2-mps` for Metal output and `ctranslate2` for CPU output, including a successful CPU retry.

### Staged-runtime check

On the same M1, a local macOS staging layout with the relocated CTranslate2 library completed a reviewed preview of the four-page INSEE demographic report in 57.71 s on CPU and 38.30 s on Metal. Both results were saved and read back in source page order. Three pages matched exactly, and the sequence of digits matched on every page. The staged CPU-only library reported Metal unavailable. A separate test injected a failure on page two and verified that CPU retried the entire translation. [INSEE PDF source](https://www.insee.fr/fr/statistiques/8327319)
