# Holder Local Daemon

Holder's local server for cards, projects and attachments.

## Install dependencies

### Ubuntu

```sh
sudo apt update
sudo apt install -y build-essential cmake ninja-build pkg-config git curl python3 \
  libboost-filesystem-dev libssl-dev libsqlite3-dev \
  nlohmann-json3-dev libspdlog-dev libyaml-cpp-dev libgit2-dev libmd4c-dev \
  libutf8proc-dev libstemmer-dev libsodium-dev libsecret-1-dev libpoppler-cpp-dev \
  libtesseract-dev libleptonica-dev tesseract-ocr-eng tesseract-ocr-fra \
  libcurl4-openssl-dev libsentencepiece-dev libabsl-dev libicu-dev libarchive-dev \
  catch2
```

On Ubuntu 26.04, also run `sudo apt install -y libboost-process-dev`.

### Fedora

```sh
sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config curl python3 \
  boost-devel openssl-devel sqlite-devel json-devel spdlog-devel yaml-cpp-devel \
  'pkgconfig(libgit2)' md4c-devel utf8proc-devel libstemmer-devel libsodium-devel libsecret-devel \
  'pkgconfig(poppler-cpp)' 'pkgconfig(tesseract)' 'pkgconfig(lept)' \
  tesseract-langpack-eng tesseract-langpack-fra libcurl-devel sentencepiece-devel \
  abseil-cpp-devel libicu-devel libarchive-devel catch-devel
```

### FreeBSD

```sh
sudo pkg install bash cmake ninja pkgconf git curl python3 boost-libs openssl \
  sqlite3 nlohmann-json spdlog yaml-cpp libgit2 md4c utf8proc libsodium \
  poppler tesseract tesseract-data sentencepiece abseil icu libarchive catch2
```

### macOS

Install the Xcode Command Line Tools (`xcode-select --install`) and [Homebrew](https://brew.sh/).

```sh
brew install cmake ninja git pkg-config python boost openssl@3 sqlite \
  nlohmann-json spdlog yaml-cpp libgit2 md4c utf8proc libsodium \
  poppler tesseract curl catch2 abseil icu4c libarchive sentencepiece
export CMAKE_PREFIX_PATH="$(brew --prefix curl):$(brew --prefix icu4c):$(brew --prefix libarchive)${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
```

### Windows

The [Windows setup guide](../release/website/develop/windows/daemon.md) covers installing the tools and building in VS Code. [Published guide](https://www.holder.team/develop/windows/daemon/)

To build and test from the command line, open **x64 Native Tools Command Prompt for VS** and run this from `daemon`.

```bat
make.bat
```

## Build and test on Linux, FreeBSD or macOS

Run these commands from the repository root.

```sh
cd daemon
./make.sh test
```

This builds Core and the daemon, then runs the daemon tests. The first build
also fetches the pinned CTranslate2 sources and French → English model.

[Daemon documentation](docs/development.md)
