# Daemon build and test reference

Start with the [dependency commands](../README.md). Run the examples from
`daemon/`. Daemon builds require CMake 3.28 or later, Ninja, a C++20 compiler
and Boost 1.83 or later. The build helper uses Python 3 when selecting Core SDKs and manages
the `caste` dependency. In a Git checkout it initializes the submodule. With
a source ZIP, it fetches the pinned archive using curl or wget. See
[Core builds](core-builds.md) for selecting a local installation, SDK or
system package and for CI and release behavior.

## Windows

Use the [Windows setup guide](../../release/website/develop/windows/daemon.md)
to install Visual Studio tools and prepare the submodule. `make.bat` uses
the `windows-vcpkg-tests-debug` preset. Find the programs and tests in
`out/build/windows-vcpkg-tests-debug/`.

The `windows-vcpkg-debug` preset builds the programs without the test
suite. Some tests cover POSIX permissions, symlinks and Unix-style build
paths and are skipped on Windows. From Windows Bash with the MSVC developer
environment and `VCPKG_ROOT` set, `./make.sh build` and `./make.sh test`
also work.

In Visual Studio Community, open `daemon/` as a local folder. Select
`windows-vcpkg-tests-debug`, use **Build All**, then run that preset from
**Test → Run Test Preset**.

`make.bat` uses Visual Studio's bundled vcpkg when the prompt supplies
`VCINSTALLDIR` and `VCPKG_ROOT` is unset. To use a separate installation, set
`VCPKG_ROOT` to the directory containing `scripts/buildsystems/vcpkg.cmake`.

## Build and test commands

```bash
./make.sh --help          # list supported build/test commands
./make.sh                 # configure, build, test and start holderd
./make.sh build           # configure + build without launching holderd
./make.sh test            # configure + build + automated tests
./make.sh test Debug      # debug build and automated tests
./make.sh coverage        # build + run tests + generate HTML coverage report
./make.sh warnings        # build with warnings as errors
./make.sh memcheck        # run tests under Valgrind, skipping timing-sensitive tests
./make.sh san             # ASan build + tests
HOLDER_SAN_DETECT_LEAKS=1 ./make.sh san  # ASan + LSan build + tests
./make.sh san address,undefined  # ASan + UBSan build + tests
./make.sh san thread      # TSan build + tests
```

To test card retrieval through the stdio bridge with an installed Ollama model,
see [MCP with a local model](mcp-local-model.md). The regular bridge tests run
without Ollama.

The opt-in local MinIO and hosted S3-compatible storage test is documented in
[S3-compatible smoke test](s3-compatible-smoke-test.md).

From a disposable development checkout, use `./scripts/cloud-smoke.sh` to
exercise the configured cloud provider. For example, the Switchyard smoke
test uses `--provider switchyard --token "$HOLDER_TOKEN" --api-key "$SWITCHYARD_API_KEY"`.
Use `./scripts/factory-reset.sh --force` only with disposable development data.
It deletes all local user data for the target installation.

## Test scratch directories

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

## Optional diagnostic tools

`make.sh` automatically enables ccache when available. Use `HOLDER_CCACHE=1` to
require it, and `ccache --show-stats` to inspect cache use.

Coverage uses `lcov` and `genhtml`. Install `gcovr` for the JSON report.
On Ubuntu, use `sudo apt install lcov gcovr valgrind ccache`. On macOS,
`brew install lcov ccache` installs coverage and compiler caching tools.

### Fedora

```sh
sudo dnf install -y lcov gcovr valgrind ccache clang18-tools-extra clang-tools-extra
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
source references in [glibc.supp](../../core/tools/tsan/glibc.supp).

## Troubleshooting

### Build errors after a Homebrew upgrade

The daemon has its own CMake cache. If `Holder::Core` points to an old
Homebrew libgit2 path or CMake can no longer find `OpenSSL::SSL`, move
`daemon/build/` aside and run the default build from `daemon/`.

```sh
export CMAKE_PREFIX_PATH="$(brew --prefix curl):$(brew --prefix icu4c):$(brew --prefix libarchive)${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
./make.sh build
```

The build helper rebuilds and installs Core before configuring the daemon.
If the helper also encounters stale paths in Core, move `core/build/` aside
before retrying. See the [Core recovery steps](../../core/docs/build-and-test.md#build-errors-after-a-homebrew-upgrade)
for the standalone Core build.

To reuse `daemon/build/`, refresh the daemon cache with the existing local
Core install. If that install is missing or stale, use the fresh-directory
steps above. Keep the Homebrew paths from the first command and reapply any
custom CMake options when refreshing.

```sh
cmake --fresh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DHOLDER_CORE_INSTALL="$PWD/../core/out/install/local"
./make.sh build
```
