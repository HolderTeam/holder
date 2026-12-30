# Holder GTK desktop

## Install dependencies

### Ubuntu

```sh
sudo apt update
sudo apt install -y build-essential git python3 meson ninja-build pkg-config valac \
  libgtk-4-dev libadwaita-1-dev libgtksourceview-5-dev libpoppler-glib-dev \
  libspelling-1-dev libgee-0.8-dev libsoup-3.0-dev libjson-glib-dev \
  libvte-2.91-gtk4-dev at-spi2-core dbus-x11 xvfb
```

### Fedora

```sh
sudo dnf install -y gcc git python3 meson ninja-build pkgconf-pkg-config vala \
  gtk4-devel libadwaita-devel gtksourceview5-devel poppler-glib-devel \
  libspelling-devel libgee-devel libsoup3-devel json-glib-devel \
  vte291-gtk4-devel at-spi2-core dbus-daemon xorg-x11-server-Xvfb
```

### macOS

Install the Xcode Command Line Tools (`xcode-select --install`) and [Homebrew](https://brew.sh/).

```sh
brew install git python meson ninja pkgconf vala gtk4 adwaita-icon-theme \
  libadwaita poppler gtksourceview5 libspelling libgee libsoup \
  glib-networking json-glib vte3
```

### Windows

Follow the [Windows setup guide](../../../release/website/develop/windows/desktop.md)
to install MSYS2. In the **MSYS2 UCRT64** shell, run this from `apps/desktop/gtk/`.

```sh
./make-win.sh deps
```

## Build

From the repository root, run the same command on Linux, macOS, or in MSYS2 UCRT64 on Windows.

```sh
cd apps/desktop/gtk
./make.sh build
```

[Development and tests](docs/development.md) · [Running with the backend](docs/backend.md) · [Where a new setting goes](docs/settings.md) · [Accessibility](docs/accessibility.md)
