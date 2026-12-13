# Using Holder Core

## Consumption model

Embedders use the generated [C API](../include/holder/holder_api.h), including host callback registration. This is the interface used by Android and embedded Python. Build against the Core version that matches your client. The C ABI can change before 1.0.

The C++ headers installed from `src/` under `include/holder/` are for first-party consumers such as the daemon and `holderctl`. Build against Core from the same commit. The daemon's Ubuntu package requires the `libholder0` version it was built against.

For a source build, link the exported `Holder::Core` target. The [daemon build guide](../../daemon/docs/core-builds.md) explains how the daemon builds and installs Core locally or uses an existing installation.

Configure a standalone build with `-DHOLDER_CORE_BUILD_SHARED=ON` to also build and install `Holder::Shared`. On Linux the shared files use `libholder.so.<version>`, the ABI generation symlink `libholder.so.0`, and the linker symlink `libholder.so`. The ABI generation is independent of the product version. From 1.0, an incompatible change will require a new SONAME and runtime package name.

`find_package(holder CONFIG REQUIRED)` provides the CMake targets and the relocatable `holder_DATA_DIR` and `holder_SCHEMA_FILE` paths.

## SDK archives

The Core SDK workflow builds, tests, installs and smoke-tests static SDKs for Linux x86_64, macOS arm64 and Windows x86_64 in `RelWithDebInfo` or `Release`. Each archive includes headers, libraries, CMake package files, the schema under `share/holder/`, the license and a `libholder-manifest.json` with the commit, build type, platform, architecture and compiler. The workflow caches the archives by Core's Git tree and uploads them with a `core-selection` index. Daemon CI uses the SDK from the same commit, and release staging takes it from the daemon run it stages.

On Linux and macOS, install compatible versions of the libraries from the [dependency list](../README.md#install-dependencies). CMake exposes these through `Holder::Core`. The static archive depends on the system libraries.

The Windows archive includes dependency headers, import libraries, CMake packages, vcpkg toolchain files, runtime DLLs in `bin/` and license notices under `share/vcpkg-licenses/`. Pass these options to CMake to use the bundled toolchain and dependencies.

```text
-DCMAKE_TOOLCHAIN_FILE=<sdk>/vcpkg/scripts/buildsystems/vcpkg.cmake
-DVCPKG_INSTALLED_DIR=<sdk>/vcpkg/installed
-DVCPKG_TARGET_TRIPLET=x64-windows
-DVCPKG_MANIFEST_MODE=OFF
-DVCPKG_APPLOCAL_DEPS=OFF
```

Supply the runtime DLLs from `bin/` when running the consumer. The archive already contains the dependency builds.

[HolderTeam/holder-sdk](https://github.com/HolderTeam/holder-sdk) publishes the `Release` archives used for each Holder release under `holder-v<VERSION>`. The **Release / Promote core SDK** workflow promotes them and their index from the release's daemon CI run. After Core CI passes on `main`, it publishes reusable `RelWithDebInfo` archives as `core-<tree>-<version>` prereleases with checksums and download URLs. The SDK workflow can reuse an existing archive if the Core tree and product version match.

The [SDK tool](../scripts/core-sdk.py) generates selection indexes and fetches and verifies archives against their size, checksum and manifest. The root Core SDK action uses it to expose `HOLDER_CORE_SDK`, `HOLDER_CORE_BUILD_TYPE` and the Windows toolchain settings in `CMAKE_ARGS`. Its `resolve` subcommand also supports published tags from the former standalone repository.

## Ubuntu packages

[`packaging/linux/debian`](../packaging/linux/debian) packages the CMake install output. `libholder0` contains the shared runtime and schema/resources. `libholder-dev` contains the headers, static library, linker symlink, CMake targets and `holder.pc`. The Ubuntu package workflow installs both packages and compiles external static and shared consumers against them.

The root **Release / Launchpad** workflow uploads signed source packages for noble and resolute. Holder releases upload Core and daemon together, and packaging-only revisions can be uploaded individually. Launchpad builds from source with its own compiler, dependencies and flags. Check Launchpad for the resulting binary package build and publication status.
