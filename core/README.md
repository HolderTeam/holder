# holder-core

Holder's shared library for storing, searching and syncing project data.

## Install dependencies

### Fedora

```sh
sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config \
  sqlite-devel 'pkgconfig(libgit2)' libsodium-devel md4c-devel utf8proc-devel libstemmer-devel \
  openssl-devel json-devel yaml-cpp-devel spdlog-devel catch-devel libsecret-devel
```

### Ubuntu / Debian

```sh
sudo apt update
sudo apt install -y build-essential cmake ninja-build git pkg-config \
  libsqlite3-dev libgit2-dev libsodium-dev libmd4c-dev libutf8proc-dev libstemmer-dev libssl-dev \
  nlohmann-json3-dev libyaml-cpp-dev libspdlog-dev catch2 libsecret-1-dev
```

### macOS

Install the Xcode Command Line Tools (`xcode-select --install`) and [Homebrew](https://brew.sh/) before running `brew install`.

```sh
brew install cmake ninja git pkg-config sqlite libgit2 libsodium md4c \
  utf8proc openssl@3 nlohmann-json yaml-cpp spdlog catch2
```

### Windows

The [Windows setup guide](../release/website/develop/windows/core.md) shows how to install the tools and build in Visual Studio. [Published guide](https://www.holder.team/develop/windows/core/)

To build and test from the command line, open **x64 Native Tools Command Prompt for VS** and run this from `core`.

```bat
make.bat
```

## Build and test on Linux or macOS

Run these commands from the repository root.

```sh
cd core
./make.sh
```

This builds `libholder` and runs the Core tests. The build requires CMake 3.28 or later and a C++20 compiler.

[Card lifecycle](docs/card-lifecycle.md) · [Identities and claims](docs/identities.md) · [Build and test reference](docs/build-and-test.md) · [Using Core and its SDK](docs/consuming-core.md)
