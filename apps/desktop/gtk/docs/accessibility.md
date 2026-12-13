# GTK source accessibility runtime

On macOS, `./make.sh`, `./make.sh run`, and `./make.sh access` build Holder
against Homebrew GTK and use the same prepared AccessKit runtime for the test
suite and app launch. Standalone tests, coverage, and macOS Desktop CI also
run the suite with AccessKit. Use `./make.sh noaccess` for a build and launch
with Homebrew GTK that skips the test suite. On Linux, `./make.sh access`
selects GTK's existing AT-SPI backend for the app launch.

On macOS, install the [development dependencies](../README.md#macos) and add Rust
with `brew install rust`. Run the commands below from `apps/desktop/gtk/`.
First use needs network access and builds an isolated copy of the Homebrew-selected GTK source
with AccessKit C 0.18.0. Preparation can take several minutes. The shared recipe
is [build-macos-accessible-gtk.sh](../../../../release/staging/scripts/build-macos-accessible-gtk.sh).
It verifies source archive checksums. The recipe builds into a separate
directory and macOS staging uses the same recipe for the packaged app.

The selector caches under `build-access-runtime/` (override with
`HOLDER_ACCESS_CACHE=/absolute/path`). Cache identity includes source provenance,
the recipe and selector, architecture, macOS/SDK/compiler, build configuration,
and the versions, locations and dylib hashes of GTK consumers and their
pkg-config dependencies. Dependency upgrades select a new cache. Installed GTK
must match Homebrew's source metadata; incompatible AccessKit APIs fail Meson
configuration rather than silently omitting accessibility. A modified or
incomplete cache is rejected with its directory path: remove that specific
directory and retry to rebuild. Old completed cache directories may be removed
when no running app uses them.

## Prepare and inspect the runtime

```bash
python3 scripts/accessible_runtime.py prepare
python3 scripts/accessible_runtime.py inspect
python3 scripts/accessible_runtime.py check-menus
```

Preparation and inspection validate the cache and run a native probe that loads libadwaita,
GtkSourceView, VTE and libspelling together. Inspection reports GTK's version and
all loaded image paths and rejects multiple GTK libraries or AccessKit loaded
outside the selected runtime. Source checksums are retained in the runtime's
`gtk-accessibility-build.json`; cache inputs and artifact hashes live beside it
in `identity.json`.

`check-menus` additionally opens a temporary test window and checks its own
native macOS accessibility objects for menu names, mnemonic stripping,
disabled/check states, focus, bounds, activation, reopening, changed labels and
submenus, plus normal label roles, markup, and explicit names across text
updates and reset. It does not use Holder data or require external accessibility
permissions. GTK's internal menu label uses its normal `LABEL` role from GTK
4.24.2 on ([GTK MR !10510](https://gitlab.gnome.org/GNOME/gtk/-/merge_requests/10510),
backported in !10582), so the shared recipe builds Homebrew's GTK source
unpatched. Upgrade GTK with `brew upgrade gtk4` before preparing the runtime
if the installed version predates 4.24.2.

## Launch through the runtime

The launcher sets `GTK_A11Y=accesskit` and `DYLD_LIBRARY_PATH` immediately before
executing the native Holder binary. Do not put `/bin/sh`, `/usr/bin/env`, or
`open -a` between selection and the app: macOS can strip loader variables at
those boundaries. `run` accepts a native executable and its arguments, for
example `python3 scripts/accessible_runtime.py run ./build/holder-desktop`.
When running directly, supply `GSETTINGS_SCHEMA_DIR="$PWD/build/data"` as needed;
`./make.sh` supplies the normal source-tree environment automatically.

GUI test drivers can import `scripts/accessible_runtime.py` and call
`launch_environment(base_env)` directly at `subprocess.Popen([native_app],
env=...)`. The integration drivers share this adapter in `drivers/base.py`;
`./integration/make.sh linux --access` opts into it and uses AT-SPI. The existing
integration suite still has only a Linux driver; this mode does not add a macOS
automation driver.

## Verify accessibility

For manual macOS verification, open Accessibility Inspector (Xcode's developer
tools) or turn on VoiceOver and inspect the launched Holder process. Check named
project/card controls, search, editor text/caret and keyboard focus; open and
close a dialog and the app-menu popover. Check actual app mappings with
`vmmap <PID>` and confirm one `libgtk-4.1.dylib` from the printed runtime plus its
AccessKit library. Check menu navigation and actions with VoiceOver as well as
the automated native menu test; full VoiceOver usability remains unverified.
The normal label role exposes a text child under each menu item; specifically
check for duplicate announcements or extra navigation stops.

Cache lifecycle tests can be run with
`python3 tests/accessible_runtime_test.py`.

Native validation on 2026-11-26 (Apple Silicon): a fresh unpatched GTK 4.24.2
runtime with AccessKit C 0.18.0 passed loaded-library verification and every
`check-menus` stage. GDK frame-timing warnings and `gdk_surface_thaw_updates`
assertions appeared, but the test exited successfully. VoiceOver navigation,
announcements, and editor text/caret behavior remain manual checks. See
[issue #398](https://github.com/HolderTeam/holder/issues/398#issuecomment-7198144266)
for the validation details.

## Run the macOS tests with Meson

```bash
meson setup build-macos --prefix=/
meson compile -C build-macos
accessible_runtime="$(python3 scripts/accessible_runtime.py prepare)"
HOLDER_DESKTOP_TEST_ACCESSIBLE_RUNTIME="$accessible_runtime" \
  meson test -C build-macos --print-errorlogs
```
