import com.android.build.api.dsl.ManagedVirtualDevice
import java.io.File
import java.util.Properties

plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
}

apply(from = rootProject.file("gradle/product-version.gradle.kts"))
val holderProductVersion = extra["holderProductVersion"] as String
val holderProductVersionCode = extra["holderProductVersionCode"] as Int

// Core is built from source from core/ in this repository, the same commit as the app. The app
// uses only its generated C API (holder/holder_api.h); its schema is packaged as an asset.
val holderCoreDir = rootProject.projectDir.resolve("../../../core").canonicalFile
val holderNdkVersion = "28.2.13676358"
val localProperties = Properties().apply {
    val file = rootProject.file("local.properties")
    if (file.isFile) {
        file.inputStream().use(::load)
    }
}
val holderAndroidAbis = (findProperty("holder.android.abis") as String?
    ?: localProperties.getProperty("holder.android.abis"))
    ?.split(",")
    ?.map { it.trim() }
    ?.filter { it.isNotEmpty() }
    ?: listOf("arm64-v8a", "x86_64")
val vcpkgRoot = System.getenv("VCPKG_ROOT")
    ?: localProperties.getProperty("vcpkg.dir")

// Play upload key for release bundles; see DEVELOPMENT.md's "Release signing".
fun holderUploadSetting(name: String, env: String): String? =
    (findProperty("holder.upload.$name") as String?
        ?: localProperties.getProperty("holder.upload.$name")
        ?: System.getenv(env))?.takeIf { it.isNotBlank() }
val holderUploadStoreFile = holderUploadSetting("storeFile", "HOLDER_UPLOAD_STORE_FILE")
val vcpkgInstalledDir = rootProject.layout.buildDirectory.dir("vcpkg_installed").get().asFile
val vcpkgAndroidWrapper = project.layout.projectDirectory.file("src/main/cpp/vcpkg-android-wrapper.cmake").asFile
// Debug builds only: the base URL of the local mock GitHub (mock-github/mock_github.py), e.g.
// -Pholder.githubMock=http://127.0.0.1:8765, which a device reaches through adb reverse. Empty
// means the real GitHub and relay. Not an emulator's 10.0.2.2: from Android 17 an app targeting
// API 37 needs the local network permission for that, while loopback is always allowed.
val holderGitHubMock = (findProperty("holder.githubMock") as String?).orEmpty().trimEnd('/')
if (holderGitHubMock.isNotEmpty() && !Regex("http://(127\\.0\\.0\\.1|localhost):[0-9]+").matches(holderGitHubMock)) {
    throw GradleException("holder.githubMock must be http://127.0.0.1:<port> or http://localhost:<port>")
}

// Debug builds only: joining Home by a code from the person's computer. Off until the
// fixes for the security review have been checked (#1014). The camera permission is in the debug manifest until then.
val holderUnreviewedAddDevice = findProperty("holder.unreviewedAddDevice") == "true"

val androidSdkDir = System.getenv("ANDROID_HOME")
    ?: System.getenv("ANDROID_SDK_ROOT")
    ?: localProperties.getProperty("sdk.dir")
val holderNdkDir = androidSdkDir?.let { File(it, "ndk/$holderNdkVersion") }

android {
    namespace = "team.holder.android"
    compileSdk {
        version = release(37) { minorApiLevel = 2 }
    }
    ndkVersion = holderNdkVersion

    defaultConfig {
        applicationId = "team.holder.android"
        minSdk = 28
        targetSdk = 37
        versionCode = holderProductVersionCode
        versionName = holderProductVersion

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"

        ndk {
            abiFilters += holderAndroidAbis
        }

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
                arguments += "-DHOLDER_CORE_DIR=${holderCoreDir.absolutePath}"
                // The NDK's Clang warns about things core's GCC builds don't, so this build is
                // where they fail.
                arguments += "-DHOLDER_CORE_WARNINGS_AS_ERRORS=ON"
                if (!vcpkgRoot.isNullOrBlank()) {
                    val ndkDir = holderNdkDir
                        ?: throw GradleException("ANDROID_HOME, ANDROID_SDK_ROOT, or local.properties sdk.dir is required when VCPKG_ROOT is set")
                    arguments += listOf(
                        "-DCMAKE_TOOLCHAIN_FILE=${vcpkgAndroidWrapper.absolutePath}",
                        "-DVCPKG_ROOT=$vcpkgRoot",
                        "-DHOLDER_ANDROID_NDK_HOME=${ndkDir.absolutePath}",
                        "-DANDROID_NDK=${ndkDir.absolutePath}",
                        "-DVCPKG_MANIFEST_DIR=${holderCoreDir.absolutePath}",
                        "-DVCPKG_INSTALLED_DIR=${vcpkgInstalledDir.absolutePath}",
                        "-DCMAKE_TRY_COMPILE_PLATFORM_VARIABLES=VCPKG_ROOT;HOLDER_ANDROID_NDK_HOME;VCPKG_MANIFEST_DIR;VCPKG_INSTALLED_DIR",
                    )
                }
            }
        }
    }

    signingConfigs {
        getByName("debug") {
            // The default debug signing config auto-generates ~/.android/debug.keystore with a
            // random key the first time it's needed -- fine for a single dev machine, but a
            // GitHub Actions runner is a fresh machine every run, so CI-built debug APKs were
            // each getting a *different* signing certificate. Since the Google Drive "Android"
            // OAuth client is matched by package name + certificate SHA-1 (see the debug
            // buildType comment below), that meant Drive sign-in broke on every new CI build
            // regardless of what was registered in Google Cloud Console. Use one fixed,
            // checked-in keystore instead, for every build everywhere: this is the standard
            // Android debug keystore (alias "androiddebugkey", password "android" -- not a
            // secret, and not usable for anything other than local/CI testing installs).
            storeFile = file("debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
        if (holderUploadStoreFile != null) {
            create("upload") {
                storeFile = file(holderUploadStoreFile)
                storePassword = holderUploadSetting("storePassword", "HOLDER_UPLOAD_STORE_PASSWORD")
                    ?: error("holder.upload.storeFile is set, but holder.upload.storePassword is not")
                keyAlias = holderUploadSetting("keyAlias", "HOLDER_UPLOAD_KEY_ALIAS")
                    ?: error("holder.upload.storeFile is set, but holder.upload.keyAlias is not")
                keyPassword = holderUploadSetting("keyPassword", "HOLDER_UPLOAD_KEY_PASSWORD")
                    ?: error("holder.upload.storeFile is set, but holder.upload.keyPassword is not")
            }
        }
    }
    buildTypes {
        release {
            if (holderUploadStoreFile != null) signingConfig = signingConfigs.getByName("upload")
            optimization {
                enable = false
            }
            // The OAuth callback App Link's host -- see the matching intent-filter in
            // AndroidManifest.xml. Real production traffic only ever goes through
            // holder-github-service's production deployment.
            manifestPlaceholders["oauthHost"] = "auth.holder.ws"
            buildConfigField("String", "GITHUB_MOCK_URL", "\"\"")
            buildConfigField("boolean", "UNREVIEWED_ADD_DEVICE", "false")
        }
        debug {
            signingConfig = signingConfigs.getByName("debug")
            // See the release block's identical comment -- debug builds authorize against
            // holder-github-service's development deployment (its own GitHub App, its own
            // client_id -- see GitHubEnvironment.kt), never production's.
            manifestPlaceholders["oauthHost"] = "auth-dev.holder.ws"
            // Points GitHub sign-in, the relay and the GitHub API at the local mock when
            // -Pholder.githubMock is set; see GitHubEnvironment.kt. Release builds never can.
            buildConfigField("String", "GITHUB_MOCK_URL", "\"$holderGitHubMock\"")
            buildConfigField("boolean", "UNREVIEWED_ADD_DEVICE", "$holderUnreviewedAddDevice")
            // Distinct applicationId so a locally-built debug APK installs alongside a real
            // release install rather than overwriting it -- Android sandboxes app data per
            // applicationId, so this gets the debug build a fully separate data directory,
            // database, and SharedPreferences automatically. FileProvider authorities in this
            // app are already built from ${applicationId}/context.packageName rather than a
            // hardcoded literal, so this doesn't need any FileProvider changes.
            //
            // The Google Drive "Android" OAuth client is matched by Google against package
            // name + signing certificate SHA-1, not an embedded client ID, so a debug build
            // under this new applicationId needs its own OAuth client registered in Google
            // Cloud Console (package name "team.holder.android.debug", SHA-1 from the fixed
            // debug.keystore above -- ./gradlew signingReport shows it, or `keytool -list -v
            // -keystore app/debug.keystore -storepass android` directly) before Drive sign-in
            // works in debug builds.
            applicationIdSuffix = ".debug"
            versionNameSuffix = "-debug"
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    buildFeatures {
        compose = true
        // Off by default since AGP 8 -- needed for GitHubEnvironment.kt's BuildConfig.DEBUG
        // branch (debug vs. release picking a different GitHub App/relay deployment).
        buildConfig = true
    }
    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.31.6"
        }
    }
    sourceSets {
        getByName("main") {
            assets.directories.add(holderCoreDir.resolve("schema").absolutePath)
        }
    }
    testOptions {
        unitTests.isReturnDefaultValues = true
        managedDevices {
            // Every device below is an x86_64 image without ARM translation, so each names the ABI
            // it tests: AGP defaults to x86_64 today but switches to arm64-v8a in AGP 10.
            //
            // minSdk floor. Left as a generic old profile rather than matched to real hardware:
            // an old device paired with an old API level is an unremarkable combination.
            //
            // PARKED (see android.yml: gated to workflow_dispatch, not run on push/PR). Google no
            // longer publishes an aosp x86_64 image for API 28 (ARM only now), and there's no ATD
            // (lightweight, no-GMS) image at API 28 either -- confirmed directly against Google's
            // system-image catalog (sys-img/google_atd), which only carries ATD images from API 30
            // up. "google" is the only x86_64 source left at API 28, and its full GMS background
            // stack (Phenotype sync, Play services chimera scans, a real keyboard, live font
            // fetches) made WholeAppSmokeTest stall for 5+ minutes in CI, reproduced across
            // several runs. Ruled out a fixed-budget problem (300s wasn't enough). NOT ruled out:
            // whether this is GitHub's runner simply lacking headroom, or a load-sensitive race
            // (in Holder, in Compose/instrumentation, or in the emulator itself) that GMS's
            // background load happens to trigger -- one clean local run on an identical AVD
            // (33s, no stall) is too weak a signal to tell those apart. pixel2Api30 below is the
            // fast, reliable stand-in for "old API" coverage until this gets run down further.
            val pixel2Api28 = localDevices.create("pixel2Api28") {
                device = "Pixel 2"
                apiLevel = 28
                systemImageSource = "google"
                require64Bit = true
                testedAbi = "x86_64"
            }
            // Fast, reliable near-floor coverage while pixel2Api28 above is parked -- aosp-atd is
            // the lightest image source that exists at all (no GMS background stack), but only
            // from API 30 up, one level above the app's actual minSdk 28.
            val pixel2Api30 = localDevices.create("pixel2Api30") {
                device = "Pixel 2"
                apiLevel = 30
                systemImageSource = "aosp-atd"
                require64Bit = true
                testedAbi = "x86_64"
            }
            // Recent-Android coverage on a long-settled image. "Pixel 6" reads sensibly next to
            // a modern API level and matches a real device on the team, so a failure here can
            // be reproduced by hand. Newer device profiles ("Pixel 10a" etc.) still aren't
            // usable -- recent AOSP images don't ship the devices.xml that would define them,
            // and AGP only knows older profiles internally.
            val pixel6Api34 = localDevices.create("pixel6Api34") {
                device = "Pixel 6"
                apiLevel = 34
                systemImageSource = "aosp"
                require64Bit = true
                testedAbi = "x86_64"
            }
            // The SDK level the app actually ships against (targetSdk 37, and a Play submission
            // requirement). Its AOSP emulator image under CI's software renderer is genuinely
            // flakier than 28/34 -- the same smoke test passes some runs and 60s-times-out on
            // others, on identical code -- so this leg is advisory in CI (continue-on-error in
            // the workflow): it still runs and reports, it just doesn't turn the run red on its
            // own. (No emulator test is part of the required "Android CI result" anyway.) It uses
            // the ATD image, like pixel2Api30: by 2026-10 Google no longer published the plain
            // AOSP API 36 image for x86_64, only for ARM, so "aosp" could not set up the device.
            val pixel6Api36 = localDevices.create("pixel6Api36") {
                device = "Pixel 6"
                apiLevel = 36
                systemImageSource = "aosp-atd"
                require64Bit = true
                testedAbi = "x86_64"
                pageAlignment = ManagedVirtualDevice.PageAlignment.FORCE_4KB_PAGES
            }
            // Android 17 with Google APIs, for the GitHub sign-in test (GitHubMockSignInTest via
            // mock-github/run_device_tests.py). It needs a real browser, which the aosp and ATD
            // images do not have. pixel2Api28 above is its Android 9 counterpart.
            val pixel6Api37 = localDevices.create("pixel6Api37") {
                device = "Pixel 6"
                apiLevel = 37
                systemImageSource = "google"
                require64Bit = true
                testedAbi = "x86_64"
            }
            groups.create("githubSignIn") {
                targetDevices.add(pixel2Api28)
                targetDevices.add(pixel6Api37)
            }
            groups.create("ciPhones") {
                targetDevices.add(pixel2Api28)
                targetDevices.add(pixel2Api30)
                targetDevices.add(pixel6Api34)
                targetDevices.add(pixel6Api36)
            }
        }
    }
}

// Release APKs are never signed with the upload key.
val holderUploadKeyConfigured = holderUploadStoreFile != null
tasks.matching { it.name == "packageRelease" }.configureEach {
    if (holderUploadKeyConfigured) {
        doFirst {
            throw GradleException(
                "Release APKs must not be signed with the upload key. Remove the holder.upload.* " +
                    "settings to build an unsigned release APK, or run bundleRelease for Google Play."
            )
        }
    }
}

dependencies {
    implementation(platform(libs.androidx.compose.bom))
    implementation(libs.androidx.activity.compose)
    implementation(libs.androidx.compose.material3)
    implementation(libs.androidx.compose.material.icons.core)
    implementation(libs.androidx.compose.ui)
    implementation(libs.androidx.compose.ui.graphics)
    implementation(libs.androidx.compose.ui.tooling.preview)
    implementation(libs.androidx.core.ktx)
    implementation(libs.androidx.lifecycle.runtime.ktx)
    implementation(libs.androidx.navigation.compose)
    implementation(libs.commonmark)
    implementation(libs.commonmark.ext.gfm.strikethrough)
    implementation(libs.commonmark.ext.gfm.tables)
    implementation(libs.commonmark.ext.task.list.items)
    implementation(libs.commonmark.ext.autolink)
    implementation(libs.commonmark.ext.gfm.alerts)
    implementation(libs.androidx.datastore.preferences)
    implementation(libs.androidx.work.runtime.ktx)
    implementation(libs.play.services.auth)
    implementation(libs.okhttp)
    implementation(libs.androidx.browser)
    implementation(libs.kotlinx.coroutines.play.services)
    implementation(libs.mlkit.text.recognition)
    implementation(libs.mlkit.language.id)
    implementation(libs.mlkit.translate)
    // Reads a QR code on the phone, without Google's services.
    implementation(libs.androidx.camera.camera2)
    implementation(libs.androidx.camera.lifecycle)
    implementation(libs.androidx.camera.compose)
    implementation(libs.zxing.core)
    implementation(libs.androidx.glance.appwidget)
    testImplementation(libs.junit)
    // The real org.json, not the android.jar compile-time stub every other JVM unit test
    // avoids relying on -- SnapshotReaderTest genuinely needs working JSONObject/JSONArray
    // parsing, not just something that compiles. Same package name as the stub; whichever is
    // first on the unit-test classpath wins, and testImplementation deps come before
    // android.jar there. Real device code paths (HolderNative, SnapshotWriter/Reader in
    // production) still use the platform's own real implementation, same as always -- this
    // only affects the host-JVM test classpath.
    testImplementation(libs.org.json)
    androidTestImplementation(platform(libs.androidx.compose.bom))
    androidTestImplementation(libs.androidx.compose.ui.test.junit4)
    androidTestImplementation(libs.androidx.espresso.core)
    androidTestImplementation(libs.androidx.junit)
    androidTestImplementation(libs.androidx.uiautomator)
    debugImplementation(libs.androidx.compose.ui.test.manifest)
    debugImplementation(libs.androidx.compose.ui.tooling)
}
