# holder_frontend_tests

Shared behavior-level frontend tests for Holder clients.

This package is intended to hold:
- Shared `.feature` files
- Shared step orchestration
- Per-client driver adapters (Linux, macOS, Windows)

## Current status

Implemented first vertical slice:
- Feature: create a card
- Feature: show and hide the terminal
- Driver: Linux dogtail adapter

## Quick start (Linux)

On Fedora:

```sh
sudo dnf install python3-behave python3-dogtail python3-xlib xorg-x11-server-Xvfb at-spi2-core dbus-daemon
```

On Ubuntu:

```sh
sudo apt update
sudo apt install -y python3-behave python3-dogtail python3-xlib xvfb at-spi2-core dbus-x11 x11-utils
```

From `integration`, build the daemon and desktop from the same checkout, then run the headless suite:

```sh
cmake --build ../../../../daemon/build --parallel 4
meson compile -C ../build holder-desktop

./make.sh
```

If your app binary is elsewhere:

```bash
HOLDER_FRONTEND_APP_PATH=/path/to/holder-desktop ./make.sh
```

Run visibly on your desktop (debug mode):

```bash
HOLDER_TEST_HEADLESS=0 ./make.sh
```

Optional fallback for maintainers who want editable package installs:

```bash
./make.sh install-dev
```

## What `./make.sh` runs

- A single Behave run for scenarios tagged `@linux`
- Entire run executes with an isolated Holder backend instance
- Entire run executes inside `dbus-run-session` + `xvfb-run` for headless UI automation

## Environment

- `HOLDER_FRONTEND_TARGET` (default: `linux`)
- `HOLDER_FRONTEND_APP_PATH` (default: `../build/holder-desktop`)
- `HOLDER_TEST_HEADLESS` (default: `1`; set `0` for headed/visible run)

## Packaged PDF smoke tests

Linux desktop CI runs both scenarios with the staged GTK app and the installed
daemon package. The runner needs French Tesseract data and the bundled French
→ English translation model.

```sh
env -u HOLDER_OCR_LANGUAGE HOLDER_TEST_PACKAGED_PDF=1 \
  HOLDER_BACKEND_BIN=/path/to/bin/holderd \
  HOLDER_DIR=/path/to/share/holder-daemon \
  HOLDER_FRONTEND_APP_PATH=/path/to/holder-desktop \
  ./make.sh --name '^Find a French scan in English'
```

The automatic scenario attaches `bibliotheque.pdf` through GTK. Both pages
are images. Page 2 contains enough French prose for Holder to choose French
OCR from a sample. The test checks the OCR provenance, waits for Holder to
save the English translation, searches for `library` in GTK and checks the
highlighted word on the saved page through AT-SPI. It repeats the search
after a project rebuild and GTK restart.

Run the manual scenario with `HOLDER_OCR_LANGUAGE=fra` and
`--name 'Reopen a translated French scan'`. It attaches an embedded-text PDF
and a French scan using GTK's file picker and checks automatic preview and
saved text. It then loads a Git revision grouping both PDFs in one Resource,
opens the matching scan, and saves and reopens the translation after
rebuilding the project. The daemon
API seeds the separate project's copy of the scan. The two-page
`fiche-par-idee.pdf` fixture uses the existing OCR test JPEG on page 2 and
embedded text on page 1.

## Runner design

- `./make.sh` is intentionally minimal and delegates to `./run.py`.
- `run.py` contains orchestration (Behave invocation + isolated backend lifecycle).

## Next steps

- Add backend-aware lifecycle fixture hooks (shared)
- Add macOS and Windows drivers implementing the same driver contract
- Expand shared features gradually (search, edit/save, AI thread/run)

Use `./make.sh linux --access` to opt into the shared source-runtime selector.
Linux uses AT-SPI. The shared driver adapter applies runtime selection directly
at the native process launch; future macOS drivers can use the same adapter.
See the desktop README's accessible source runtime section for preparation,
inspection and macOS loader details. This does not add a macOS GUI driver.
