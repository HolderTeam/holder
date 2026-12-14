# holder-android
Holder Android App

## What is Holder?

Holder is a card management application designed to let users follow their own workflow rather than imposing one methodology. It can support Zettelkasten, wiki-style note systems, the Snowflake Method, personal knowledge management, research projects, family/shared projects through Git sync, and other card-based workflows.

For Android, the first goal is not desktop feature parity. The phone should make Holder useful wherever the user is: create, read, edit, search and sync cards, while keeping the core data model in libholder.

A persistent search bar can sit at the top of many primary views. Most other interactions can use full-screen phone views rather than trying to reproduce the desktop layout.


## On-device features

Text recognition, language identification and translation use Google’s ML Kit.
Text recognition and language identification have bundled models, so they work
offline. Translation needs a download of about 30 MB per language, from
Settings → Languages → Translation; English is built in, and downloaded
languages then work offline. The first time any of these features is needed,
such as when you add a JPEG, PNG or PDF that needs indexing, Holder asks once.
The choice covers every ML Kit feature. Settings → Privacy asks the same
question if you get there first, and lets you change the choice later.

- **Recommended** turns these features on. Attachments use Android’s PDF text
  reader where available and the bundled Latin text recogniser for photos and
  pages without embedded text. ML Kit may send device information, diagnostics
  and usage data to Google. It does not send images or text.
- **Strict Privacy** keeps ML Kit off. Saved text remains searchable. Holder can
  read embedded PDF text on Android 15 and later, and on Android 12–14 devices
  with SDK extension S version 13 or later.

To identify a language, open a card’s menu and choose **Identify language**, or
use the button under extracted text. Holder shows the most likely language and,
in smaller text, other possibilities, or says it isn’t sure. Code, links and
images in a card are ignored. Under Strict Privacy the action is hidden.

To translate a PDF, open it and choose **⋮ → Translate with Google**. Holder
suggests the source language from the PDF's saved text and translates into
English unless you choose another language. If a language isn't downloaded yet,
the dialog offers the download, asking first on mobile data. You see every page
before saving. The translation is saved with the project and syncs like the
PDF's saved text. Translation is powered by
[Google Translate](https://cloud.google.com/translate): unedited results show
Google's "translated by Google" badge, and tapping it shows Google's disclaimer.

Feature-specific data, from Google’s ML Kit disclosure:

- **Text recognition** may also report image format and resolution.
- **Language identification** may also report the identified languages.

Code that adds an ML Kit feature goes through `OnDeviceMlKit`, which owns the
privacy check and SDK start-up. Features don’t ask for consent themselves. Add
the feature’s extra data and any model downloads to this list and to the
privacy policy.

Holder indexes new attachments in the background. Search finds the linked cards
and shows an excerpt. Extracted text is a separate project resource and follows
the project’s encryption and sync settings. It leaves the attachment and card
body unchanged. You can still use **Extract text** on an image to review the
text and insert it into a card.

## Version

Gradle reads the repository-root `VERSION` for `versionName`; debug builds append
`-debug`. The APK's `versionCode` is `major * 1000000 + minor * 1000 + patch`:
0.2.6 produces 2006, above the previous code 2. Major must be 0–2099, minor and
patch 0–999, and the result positive. These bounds preserve numeric release
ordering and stay below [Google Play's version-code limit](https://developer.android.com/studio/publish/versioning#version-settings). Each published release
must increase the product version; a rebuild of the same version retains its code.
Missing, unsupported or out-of-range versions fail configuration.

`python3 scripts/test-product-version.py` checks the production Gradle script,
including root-only changes with the configuration cache enabled. CI also checks
the version in the built APK's binary manifest with
`release/scripts/check-android-apk.py`.

## Local Development

The app embeds [core](../../../core/README.md) through its stable C API. Native
code includes `holder/holder_api.h` for operations and host callback registration. Keep shared domain
behavior and its tests in core; change core and the app in the same pull request
when both need an update. Gradle builds core from this checkout for each target
ABI, using core's vcpkg manifest, and packages its schema and resources as
assets. CI builds and unit tests the app for core changes too; emulator tests
are advisory and run for app changes or by manual request. See
[development notes](DEVELOPMENT.md) for icon and native build guidance, and
[testing guidance](TESTING.md) for the test layers.

### Quickstart

The path from a fresh checkout to Holder running on your own devices:

1. **Clone Holder.** The app lives in `apps/mobile/android/` of the
   [holder](https://github.com/HolderTeam/holder) repository and builds
   core from `core/` in the same checkout:

   ```bash
   git clone https://github.com/HolderTeam/holder.git
   cd holder/apps/mobile/android
   ```

2. **Install prerequisites**: Android Studio (gives you the SDK, an
   emulator, and Device Manager -- or install just the SDK command-line
   tools if you'd rather skip the IDE), and NDK `28.2.13676358`
   specifically (installable via Android Studio's SDK Manager -- the exact
   version this project's native build expects).

   On Ubuntu, [vcpkg](https://vcpkg.io) also needs autotools for some
   Android dependency ports:

   ```bash
   sudo apt install autoconf autoconf-archive automake libtool
   ```

   On Fedora, install the equivalent native-build tools:

   ```sh
   sudo dnf install -y \
     autoconf autoconf-archive automake libtool \
     cmake curl git make pkgconf-pkg-config perl perl-IPC-Cmd tar unzip zip
   ```

   Perl and `perl-IPC-Cmd` are required when vcpkg builds OpenSSL for Android.

   Android Studio includes a suitable JDK. If building without Android Studio,
   install and select a JDK supported by the Android Gradle Plugin.

   In Android Studio's SDK Manager, install Android SDK Platform 37 and NDK
   `28.2.13676358`, as well as the corresponding Android SDK Build-Tools and
   CMake packages. The build requires Platform 37 because it compiles and
   targets API 37.

   Then clone and bootstrap vcpkg itself, anywhere on your machine:

   ```bash
   git clone https://github.com/microsoft/vcpkg.git
   ./vcpkg/bootstrap-vcpkg.sh -disableMetrics
   ```

3. **Point the build at your SDK, vcpkg, and target ABIs** -- see
   [Configuring the SDK, vcpkg, and target ABIs](#configuring-the-sdk-vcpkg-and-target-abis)
   below for the two ways to do this.

4. **First build**: `./gradlew :app:assembleDebug`, or just let step 6 do
   it for you. This is where vcpkg fetches and compiles the native
   dependencies for whichever ABIs you configured, so it is slow (minutes,
   longer for two ABIs); every build after that is fast.

5. **Get a device to test on**: for a real phone, enable Developer Options
   and USB debugging, plug it in, and accept the RSA fingerprint prompt on
   the device itself (`adb devices` should report it as `device`, not
   `unauthorized`). For an emulator, create at least one AVD in Android
   Studio's Device Manager first -- neither script here creates one -- then:

   ```bash
   scripts/start-emulators.sh
   ```

6. **Deploy**:

   ```bash
   scripts/deploy-all.sh
   ```

### Configuring the SDK, vcpkg, and target ABIs

Two ways to tell the build where your SDK and vcpkg are, and which ABIs to
build native dependencies for:

- **Environment variables** (recommended -- portable across every project on
  your machine, and needs no per-checkout file):

  ```bash
  export ANDROID_HOME=~/Android/Sdk   # wherever Android Studio put it
  export VCPKG_ROOT=~/vcpkg
  ```

  and, once, in `~/.gradle/gradle.properties` (Gradle's own per-user, all-
  projects settings file -- never checked into any repo):

  ```properties
  holder.android.abis=arm64-v8a,x86_64
  ```

- **`local.properties`**: Android Studio already writes `sdk.dir` here for
  you on first open. Add `vcpkg.dir` and `holder.android.abis` yourself:

  ```properties
  vcpkg.dir=/path/to/vcpkg
  holder.android.abis=arm64-v8a,x86_64
  ```

  `local.properties` is gitignored and machine-specific by Android tooling
  convention (Android Studio rewrites `sdk.dir` in it on its own, so it
  should never be checked in) -- set values here only if you are not using
  the environment variables above; either an env var or a Gradle project
  property (`findProperty`, e.g. via `-Pholder.android.abis=...`) takes
  precedence over the matching `local.properties` value where both exist.

Set `holder.android.abis` to whichever ABI(s) you actually need: `x86_64`
for the emulators above, plus `arm64-v8a` for most real Android phones.
Building for both, as in the examples above, is the friendliest default if
you plan to test on real devices as well as emulators -- it is also what
the build already falls back to if `holder.android.abis` is left unset
entirely. Restricting it to a single ABI you're actively testing makes
native builds faster, at the cost of `scripts/deploy-all.sh` failing
(`INSTALL_FAILED_NO_MATCHING_ABIS`) against any device that ABI doesn't
cover.

### Deploying to every connected device

```bash
scripts/start-emulators.sh
scripts/deploy-all.sh
```

`scripts/deploy-all.sh` builds the debug APK once, then installs and
launches Holder on every connected phone and running emulator `adb` can see
-- a quick way to manually compatibility-test a change across several real
devices/API levels at once instead of repeating build+install+launch by hand
for each one. Devices that are offline or unauthorized are skipped and
reported, not treated as failures.

It also keeps each device awake while plugged in, and captures Holder's
GitHub and crash log lines from each device into `build/device-logs/` until
the device is unplugged. `scripts/deploy-all.sh --mock` builds against a
local mock of GitHub and the sign-in relay instead of the real ones, for
testing sign-in failures on purpose; see [mock-github/README.md](mock-github/README.md).

`scripts/start-emulators.sh` starts every configured Android Virtual Device
that isn't already running (skipping ones that are, never starting
duplicates), including the Gradle-managed test AVDs, which it runs headless
(see [TESTING.md](TESTING.md#running-instrumentation-tests-on-a-local-emulator)).
It waits until they have booted; `--no-wait` returns straight away and
`--stop` stops every running emulator. Since emulators are meant to stay running while you develop,
you normally only need this once per work session to bring your local
emulator set up; `scripts/deploy-all.sh` is the one you run repeatedly
afterward.
