# Core build and test reference

Start with the [dependency commands and first build](../README.md). Run the commands below from `core/`.

## Build targets

The CI build and test entry points are `./make.sh build` and `./make.sh test`. The first builds the library and the second builds and runs the tests. The equivalent CMake steps for a build with tests are below.

```sh
cmake -S . -B build -G Ninja
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Use `-DBUILD_TESTING=OFF` for a library-only CMake build without Catch2. Linux can use libsecret for keyring integration. `make.sh` uses ccache when installed. Set `HOLDER_CCACHE=0` to disable it and run `ccache --show-stats` to inspect its results.

## Diagnostics

```sh
./make.sh warnings Debug
./make.sh memcheck
./make.sh memcheck 'UUID'
./make.sh san address,undefined
./make.sh san thread
./make.sh tidy
```

These use `build-warnings`, `build-memcheck`, `build-san` and `build-tidy`. Warnings, Valgrind and sanitizers default to Debug. Set `HOLDER_MEMCHECK_BUILD_TYPE` to change the Valgrind build type, or pass the build type after the sanitizer list.

Valgrind tracks uninitialized reads and reports definite and possible leaks. The build uses `-O1 -g` to keep line numbers and reduce runtime. Override the per-test timeout with `HOLDER_CTEST_TIMEOUT`. The defaults are 900 seconds for Valgrind, 300 for the ThreadSanitizer suite and 30 for individual ASan/UBSan tests. Set `HOLDER_SAN_DETECT_LEAKS=1` to enable ASan leak detection. On Linux, the ThreadSanitizer suite uses `setarch -R`.

For a glibc `tzset_internal` report during concurrent libgit2 signature creation, see the rationale in [glibc.supp](../tools/tsan/glibc.supp). That report has been seen on Fedora 45 and Ubuntu 26.04. Use an absolute suppression path because CTest changes directory.

```sh
HOLDER_TSAN_SUPPRESSIONS="$PWD/tools/tsan/glibc.supp" ./make.sh san thread
```

`./make.sh tidy` defaults to `clang-tidy-18` and `run-clang-tidy-18`, supplied by Fedora's `clang18-tools-extra` package. The repository's `.clang-tidy` sets the analyzer and bug checks. `./make.sh format-check` and `./make.sh format` use `clang-format-18`. Set `HOLDER_CLANG_TIDY` and `HOLDER_RUN_CLANG_TIDY` to select different executables. On Fedora with GCC 16 headers, Clang 18 cannot parse the system C++ headers. Install `clang-tools-extra` and select Fedora's current tools as shown below.

```sh
HOLDER_CLANG_TIDY=clang-tidy HOLDER_RUN_CLANG_TIDY=run-clang-tidy ./make.sh tidy
```

## Stress and coverage

The `[stress]` cases exercise truncated and mutated manifests and replace storage providers while callbacks are running. This command runs them with the Git concurrency tests.

```sh
./build/tests/holder_core_tests '[stress],[concurrency]'
```

Run the same filter against `build-san/tests/holder_core_tests` after an ASan/UBSan build. The ThreadSanitizer suite includes these cases too.

`./make.sh coverage` uses GCC/gcov, lcov, genhtml and Python 3. Install gcovr 7.2 or later for the optional JSON report; 7.0, which Ubuntu 24.04 has, fails on files with 10,000 lines or more. The script runs the coverage filter's unit tests before building. The [coverage audit](coverage-audit.md) records the GCC counter filtering rules, the failure-injection tests and their platform requirements, and the remaining exclusions. The filter implementation is in [coverage_filters.py](../scripts/coverage_filters.py).

## Troubleshooting

### Switching OS or toolchain

Use a fresh build directory, for example `BUILD_DIR=out/build/fedora ./make.sh`. If you copied diagnostic build directories from another system, move them aside before running those commands.

### Build errors after a Homebrew upgrade

If `PkgConfig::LIBGIT2` points to a missing directory in the Homebrew Cellar, or CMake can no longer find `OpenSSL::SSL` after an upgrade, the cache may still reference old library versions. Build in a fresh directory and keep the old build for reference.

```sh
BUILD_DIR=build-homebrew ./make.sh build
```

To reuse the default Ninja build directory, refresh its cache and rebuild. Reapply any custom CMake options when you refresh the cache.

```sh
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
./make.sh build
```
