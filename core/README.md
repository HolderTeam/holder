# holder-core

`holder-core` is Holder's platform-independent storage and domain library.

This contains the parts that are shared by the daemon and the embedded clients such as Android.

- SQLite repositories and migrations.
- Card, project, resource, sync-policy, search-index, and AI data models.
- Git repository operations built on libgit2.
- Project privacy, encryption, and secret storage abstractions.

The daemon and the Android apps owns their own process supervision, HTTP routes, local model runners, platform startup paths, and service behavior.

## Dependecies

To build it you need the required dependencies:

- SQLite
- libgit2
- libsodium
- md4c
- utf8proc
- OpenSSL
- nlohmann-json
- yaml-cpp
- spdlog

Operating specific dependencies are outlined below.

### Fedora

```sh
sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config \
  sqlite-devel 'pkgconfig(libgit2)' libsodium-devel md4c-devel utf8proc-devel \
  openssl-devel json-devel yaml-cpp-devel spdlog-devel catch-devel \
  libsecret-devel ccache lcov gcovr valgrind libasan libubsan libtsan \
  clang18-tools-extra
```

### Ubuntu / Debian

```sh
sudo apt update
sudo apt install -y build-essential cmake ninja-build git pkg-config \
  libsqlite3-dev libgit2-dev libsodium-dev libmd4c-dev libutf8proc-dev libssl-dev \
  nlohmann-json3-dev libyaml-cpp-dev libspdlog-dev catch2 libsecret-1-dev \
  ccache lcov gcovr
```

### macOS (Homebrew)

You need Xcode Command Line Tools and Homebrew installed:

```sh
brew install cmake ninja git pkg-config ccache \
  sqlite libgit2 libsodium md4c utf8proc openssl@3 \
  nlohmann-json yaml-cpp spdlog catch2

./make.sh
```

### Windows

Where did the instructions go? Also make a proper link to ../release/website/develop/windows/core.md

Which is rendered at https://www.holder.team/develop/windows/core/


## Build

```sh
./make.sh
```

That configures CMake, builds `libholder` and the core tests, and runs CTest.
A C++20 compiler and CMake 3.22 or newer are required; Ninja is recommended.

The raw CMake commands are:

```sh
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

