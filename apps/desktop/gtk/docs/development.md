# GTK desktop development

Start with the [dependency and build instructions](../README.md). Run commands from `apps/desktop/gtk/` unless the guide names another directory.

## Repository layout

- `main.vala` — thin GTK app entrypoint
- `src/` — Vala application source
- `tests/` — GLib/Meson unit and controller/view tests
- `data/` — GSettings schemas, desktop metadata, and resources
- `help/` — in-app help markdown
- `docs/` — developer reference and troubleshooting
- `integration/` — behavior tests that launch the GTK app

## Client and backend responsibilities

Keep the app a thin client of the daemon. Storage, indexing, search, Git
operations, AI execution and reusable domain behavior belong in the backend
or core. Use native GTK/libadwaita behavior and preserve the supported runtime
baseline.

The app's backend interface is the documented [HTTP contract](../../../../api/openapi.yaml).
If the app needs a new behavior, update the contract first and follow
[Changing the contract](../../../../api/README.md#changing-the-contract).
Describe changes in meaning in the contract. `compatibility/daemon-api.json`
records the `API_VERSION` range the app accepts.

## Build and test

Run `./make.sh test` to build and run the Meson suite. On macOS, follow the
[accessible runtime setup](accessibility.md) before running the tests.

On Linux, `./make.sh` launches with GTK's standard AT-SPI accessibility backend
enabled. `./make.sh test` and `./make.sh coverage` also enable AT-SPI, using Xvfb
and a private D-Bus session so the accessibility bus does not depend on the
developer's desktop session. The distribution GTK package supplies the backend.
Direct `meson test` runs enable AT-SPI too and need a working accessibility bus.
This command starts one on a headless machine using the Behave runner's setup.

```sh
GDK_BACKEND=x11 xvfb-run -a dbus-run-session -- \
  python3 integration/run.py --headless-child meson test -C build
```

## Test scratch directories

Meson's default test setup runs each desktop test executable in its own
`holder_gtk_test_*` scratch tree. This includes directories made by GLib's
`DirUtils.make_tmp`, files placed under `Environment.get_tmp_dir()`, and the
test process's XDG homes. The wrapper removes the tree after a passing or
failing test; direct execution of a test binary bypasses the wrapper. Set
`HOLDER_TEST_KEEP_TMP=1` when running `meson test` to retain the tree and print
its location. A crash or forced termination of the wrapper can leave its
tree behind for manual inspection or removal. The wrapper never removes
directories supplied by a caller as application profiles.

## Coverage and diagnostics

Coverage support also needs `gcovr`:

```bash
sudo apt install -y gcovr
./make.sh coverage
```

Coverage outputs:

- `build-coverage/coverage/summary-lines.txt`
- `build-coverage/coverage/summary-branches.txt`
- `build-coverage/coverage/coverage.json`
- `build-coverage/coverage/index.html`

Two pre-release checks, each in its own build directory:

```bash
./make.sh warnings   # valac and the hand-written C with warnings as errors (build-warnings)
./make.sh san        # the tests under AddressSanitizer, UBSan and leak detection (build-san)
```

`san` reports a leak only when nothing can reach the memory any more. Fontconfig, Pango, HarfBuzz,
Mesa, libxml2 and VTE keep caches until exit, so `tools/lsan/gtk-stack.supp` suppresses those
libraries, and never GTK, GLib or GObject: an object our code creates and loses is still reported.
In Vala that is usually a reference cycle:

- A lambda that uses only `this` is connected without holding it, but any closure that also captures
  a local gets a block, shared by every closure in that method, which holds `this` and each local any
  of them captures. Stored by something `this` owns (a draw function, a list factory, a delegate
  handed to a member), it keeps both alive: build it in a static method holding the owner `unowned`,
  as `HistoryLaneGutter` and `TrashToolView` do.
- A handler that captures the object it is connected on keeps that object alive. Take it from the
  signal instead: a lambda with one parameter more than the signal gets the sender first, as in
  `notify["active"].connect((row, pspec) => ...)`.
- A dialog or form built in one method, whose handlers capture its own widgets, registers them
  with `SignalScope`: `until_closed(dialog)` or `until_removed(widget)` disconnects them when it is
  done with.

`tests/app_views/lifetime_test.vala` checks that the tool views, the preferences dialog and a scoped
dialog and form are freed once their last reference goes.

## Shared integration tests

Run these commands from `integration/`.

```bash
sudo apt update
sudo apt install -y python3-behave python3-dogtail xvfb at-spi2-core dbus-x11 x11-utils

./make.sh
```

The runner uses `../build/holder-desktop` by default. Set
`HOLDER_FRONTEND_APP_PATH` to use a different executable. From the GTK
directory, maintainers can also use `./integration/make.sh install-dev`.

## Troubleshooting

### Build errors after a Homebrew upgrade

If a previously working build fails after a Homebrew upgrade, refresh Meson's
dependency cache and rebuild the app. Run these commands from
`apps/desktop/gtk/`, using your build directory in place of `build` if it differs.

```sh
meson setup --clearcache --reconfigure build
meson compile -C build holder-desktop
```
