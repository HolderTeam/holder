cmake_minimum_required(VERSION 3.28)

# The whole framework has one version, in VERSION at the repository root. A source tree exported
# from daemon/ alone (the Debian source package) cannot see the root, so it carries a copy beside
# this file instead; the root file wins when both exist. A Git checkout must keep
# its root VERSION rather than falling back to potentially stale exported metadata.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")
  set(HOLDER_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../.git")
  message(FATAL_ERROR "Missing repository-root VERSION; refusing a stale exported version")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
  set(HOLDER_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
else()
  message(FATAL_ERROR "Missing VERSION; prepare the standalone daemon source before building")
endif()
# Resolve native path spellings before Ninja records the dependency shared with Core.
file(REAL_PATH "${HOLDER_VERSION_FILE}" HOLDER_VERSION_FILE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HOLDER_VERSION_FILE}")
file(READ "${HOLDER_VERSION_FILE}" HOLDER_DAEMON_VERSION)
string(STRIP "${HOLDER_DAEMON_VERSION}" HOLDER_DAEMON_VERSION)
if(HOLDER_DAEMON_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)(-[0-9A-Za-z-]+(\\.[0-9A-Za-z-]+)*)?(\\+[0-9A-Za-z-]+(\\.[0-9A-Za-z-]+)*)?$")
  # CMake's project(VERSION) accepts only numeric components. Keep the full
  # SemVer for the daemon's reported version and expose its numeric core to
  # CMake's project version machinery.
  set(HOLDER_DAEMON_CMAKE_VERSION
      "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
else()
  message(FATAL_ERROR
    "${HOLDER_VERSION_FILE} must contain a semantic version like 0.1.0 or 2.0.0-dev")
endif()

# api/ (the HTTP contract: openapi.yaml and API_VERSION), cli/ (holderctl) and common/ (the platform
# files holderd and holderctl share) live beside daemon/ in the framework repository. A Debian
# source package is exported from daemon/ alone, so its workflow copies the three directories in;
# the ones inside this directory are used when the ones next to it are out of reach.
foreach(dir api cli common)
  string(TOUPPER "${dir}" upper)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../${dir}")
    set(HOLDER_${upper}_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../${dir}")
  elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${dir}")
    set(HOLDER_${upper}_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${dir}")
  else()
    message(FATAL_ERROR
      "The ${dir}/ directory was not found next to or inside ${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endforeach()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HOLDER_API_DIR}/API_VERSION")
file(READ "${HOLDER_API_DIR}/API_VERSION" HOLDER_DAEMON_API_VERSION)
string(STRIP "${HOLDER_DAEMON_API_VERSION}" HOLDER_DAEMON_API_VERSION)
if(NOT HOLDER_DAEMON_API_VERSION MATCHES "^[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "${HOLDER_API_DIR}/API_VERSION must contain a compatibility version like 0.1")
endif()

project(card_server VERSION "${HOLDER_DAEMON_CMAKE_VERSION}" LANGUAGES CXX)
include(GNUInstallDirs)

# ----------------------------
# Build options
# ----------------------------
option(CARD_SERVER_ENABLE_MD4C "Enable markdown parsing via md4c" ON)
option(CARD_SERVER_ENABLE_LIBGIT2 "Enable git support via libgit2" ON)
option(HOLDER_ENABLE_ENCRYPTED_GIT "Enable encrypted_git feature paths" ON)
option(HOLDER_BUNDLE_FRENCH_TRANSLATION "Bundle French to English model data" ON)
set(HOLDER_FRENCH_TRANSLATION_ARCHIVE "" CACHE FILEPATH "Use a local copy of the pinned French translation archive")
option(HOLDER_ENABLE_LANGUAGE_DETECTION "Enable local source-language detection with libexttextcat" OFF)
option(HOLDER_USE_SYSTEM_CASTE "Use packaged libcaste instead of submodules/caste" OFF)
option(HOLDER_USE_SYSTEM_CORE "Link packaged shared libholder instead of the canonical SDK" OFF)
option(HOLDER_CATCH_DISCOVER_TESTS "Discover Catch2 tests as individual CTest tests" ON)
option(HOLDER_TSAN_USE_SETARCH "Run tests through setarch -R for GCC ThreadSanitizer" OFF)
option(HOLDER_WARNINGS_AS_ERRORS "Treat Holder target compiler warnings as errors" OFF)
set(HOLDER_CORE_SOURCE_DIR "" CACHE PATH "Explicit core source-development override")
if(NOT "$ENV{HOLDER_CORE_SOURCE_DIR}" STREQUAL "")
  set(HOLDER_CORE_SOURCE_DIR "$ENV{HOLDER_CORE_SOURCE_DIR}")
endif()
file(TO_CMAKE_PATH "${HOLDER_CORE_SOURCE_DIR}" HOLDER_CORE_SOURCE_DIR)
set(HOLDER_CORE_SDK "" CACHE PATH "Verified installed core SDK")
if(NOT "$ENV{HOLDER_CORE_SDK}" STREQUAL "")
  set(HOLDER_CORE_SDK "$ENV{HOLDER_CORE_SDK}")
endif()
file(TO_CMAKE_PATH "${HOLDER_CORE_SDK}" HOLDER_CORE_SDK)
set(HOLDER_CORE_INSTALL "" CACHE PATH "Installed local core package")
if(NOT "$ENV{HOLDER_CORE_INSTALL}" STREQUAL "")
  set(HOLDER_CORE_INSTALL "$ENV{HOLDER_CORE_INSTALL}")
endif()
file(TO_CMAKE_PATH "${HOLDER_CORE_INSTALL}" HOLDER_CORE_INSTALL)
if(WIN32 AND HOLDER_CORE_SDK AND NOT HOLDER_USE_SYSTEM_CORE AND NOT HOLDER_CORE_SOURCE_DIR)
  list(PREPEND CMAKE_PREFIX_PATH "${HOLDER_CORE_SDK}/vcpkg/installed/x64-windows")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# There are no C++ modules here, and ccache skips every file compiled with the flags for finding them.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
  # NOMINMAX: windows.h otherwise defines min and max as macros, which break std::min and std::max.
  add_compile_definitions(
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
    NOMINMAX
  )
endif()
if(APPLE)
  # Apple's libc++ has std::jthread and std::stop_token, but hides them until LLVM 20. They are
  # header-only, so this needs no extra library.
  add_compile_definitions(_LIBCPP_ENABLE_EXPERIMENTAL)
endif()

# Sensible defaults for a service-like binary
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "" FORCE)
endif()

# ----------------------------
# Dependencies
# ----------------------------
if(WIN32)
  set(HOLDER_USE_PKG_CONFIG_DEPS OFF)
else()
  set(HOLDER_USE_PKG_CONFIG_DEPS ON)
endif()

if(HOLDER_USE_PKG_CONFIG_DEPS)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(UTF8PROC REQUIRED IMPORTED_TARGET libutf8proc)
  set(HOLDER_UTF8PROC_TARGET PkgConfig::UTF8PROC)
  pkg_check_modules(POPPLER_CPP REQUIRED IMPORTED_TARGET poppler-cpp>=0.88)
  set(HOLDER_POPPLER_CPP_TARGET PkgConfig::POPPLER_CPP)
  pkg_check_modules(TESSERACT REQUIRED IMPORTED_TARGET tesseract>=5)
  pkg_check_modules(LEPTONICA REQUIRED IMPORTED_TARGET lept)
  set(HOLDER_OCR_TARGETS PkgConfig::TESSERACT PkgConfig::LEPTONICA)
else()
  find_package(utf8proc CONFIG REQUIRED)
  set(HOLDER_UTF8PROC_TARGET utf8proc::utf8proc)
  find_package(unofficial-poppler CONFIG REQUIRED)
  set(HOLDER_POPPLER_CPP_TARGET unofficial::poppler::poppler-cpp)
  find_package(Tesseract 5 CONFIG REQUIRED)
  find_package(Leptonica CONFIG REQUIRED)
  set(HOLDER_OCR_TARGETS Tesseract::libtesseract ${Leptonica_LIBRARIES})
endif()
find_path(HOLDER_POPPLER_CPP_INCLUDE_ROOT NAMES poppler/cpp/poppler-document.h
  HINTS "${POPPLER_CPP_INCLUDEDIR}" REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(CURL 7.85 REQUIRED)
find_package(Threads REQUIRED)

# Boost: Beast/Asio/System are header-only for our usage; Filesystem still
# needs a compiled component. Boost.Process is header-only on Noble but is a
# split compiled component on newer Ubuntu, so link it when its config exists.
find_package(Boost 1.83.0 CONFIG REQUIRED COMPONENTS filesystem)
find_package(boost_process CONFIG QUIET)

# JSON + logging (apt-friendly)
# Ubuntu packages:
#   nlohmann-json3-dev
#   libspdlog-dev (often brings libfmt-dev)
find_package(nlohmann_json 3.8.0 REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(spdlog REQUIRED)
if(TARGET yaml-cpp::yaml-cpp)
  set(HOLDER_YAML_CPP_TARGET yaml-cpp::yaml-cpp)
else()
  set(HOLDER_YAML_CPP_TARGET yaml-cpp)
endif()

# sqlite3 + libsodium
if(WIN32)
  find_package(unofficial-sqlite3 CONFIG QUIET)
  if(TARGET unofficial::sqlite3::sqlite3)
    set(HOLDER_SQLITE3_TARGET unofficial::sqlite3::sqlite3)
  else()
    find_package(SQLite3 REQUIRED)
    set(HOLDER_SQLITE3_TARGET SQLite::SQLite3)
  endif()

  find_package(unofficial-sodium CONFIG REQUIRED)
  if(TARGET unofficial-sodium::sodium)
    set(HOLDER_SODIUM_TARGET unofficial-sodium::sodium)
  else()
    message(FATAL_ERROR "unofficial-sodium package did not provide unofficial-sodium::sodium")
  endif()
else()
  pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
  pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
  set(HOLDER_SQLITE3_TARGET PkgConfig::SQLITE3)
  set(HOLDER_SODIUM_TARGET PkgConfig::SODIUM)
endif()

# libgit2
if(CARD_SERVER_ENABLE_LIBGIT2)
  if(WIN32)
    find_package(unofficial-libgit2 CONFIG QUIET)
    find_package(libgit2 CONFIG QUIET)
    if(TARGET unofficial::libgit2::libgit2)
      set(HOLDER_LIBGIT2_TARGET unofficial::libgit2::libgit2)
    elseif(TARGET libgit2::libgit2package)
      set(HOLDER_LIBGIT2_TARGET libgit2::libgit2package)
    elseif(TARGET libgit2::libgit2)
      set(HOLDER_LIBGIT2_TARGET libgit2::libgit2)
    elseif(TARGET libgit2package)
      set(HOLDER_LIBGIT2_TARGET libgit2package)
    elseif(TARGET libgit2)
      set(HOLDER_LIBGIT2_TARGET libgit2)
    else()
      message(FATAL_ERROR "Could not find a usable libgit2 CMake target")
    endif()
  else()
    pkg_check_modules(LIBGIT2 REQUIRED IMPORTED_TARGET libgit2)
    set(HOLDER_LIBGIT2_TARGET PkgConfig::LIBGIT2)
  endif()
endif()

# markdown parsing via md4c (apt: libmd4c-dev)
if(CARD_SERVER_ENABLE_MD4C)
  if(WIN32)
    find_package(unofficial-md4c CONFIG QUIET)
    find_package(md4c CONFIG QUIET)
    if(TARGET md4c::md4c)
      set(HOLDER_MD4C_TARGET md4c::md4c)
    elseif(TARGET unofficial::md4c::md4c)
      set(HOLDER_MD4C_TARGET unofficial::md4c::md4c)
    elseif(TARGET unofficial-md4c::md4c)
      set(HOLDER_MD4C_TARGET unofficial-md4c::md4c)
    elseif(TARGET md4c)
      set(HOLDER_MD4C_TARGET md4c)
    else()
      message(FATAL_ERROR "Could not find a usable md4c CMake target")
    endif()
  else()
    pkg_check_modules(MD4C REQUIRED IMPORTED_TARGET md4c)
    set(HOLDER_MD4C_TARGET PkgConfig::MD4C)
  endif()
endif()

# optional keyring integration (apt: libsecret-1-dev)
if(HOLDER_USE_PKG_CONFIG_DEPS AND NOT APPLE)
  pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
else()
  set(LIBSECRET_FOUND 0)
endif()
if(APPLE)
  find_library(HOLDER_SECURITY_FRAMEWORK Security)
  find_library(HOLDER_COREFOUNDATION_FRAMEWORK CoreFoundation)
  if(HOLDER_SECURITY_FRAMEWORK AND HOLDER_COREFOUNDATION_FRAMEWORK)
    set(HOLDER_HAVE_MACOS_KEYCHAIN 1)
  else()
    message(WARNING "macOS Keychain frameworks not found; using non-keyring secret fallback")
    set(HOLDER_HAVE_MACOS_KEYCHAIN 0)
  endif()
else()
  set(HOLDER_HAVE_MACOS_KEYCHAIN 0)
endif()
if(WIN32)
  set(HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER 1)
else()
  set(HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER 0)
endif()

# Holder depends on caste for hardware capability classification.
if(HOLDER_USE_SYSTEM_CASTE)
  find_package(caste CONFIG REQUIRED)
  set(HOLDER_CASTE_TARGET caste::caste)
else()
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/submodules/caste/CMakeLists.txt")
    message(FATAL_ERROR
      "Missing dependency at submodules/caste. "
      "Run: git submodule update --init --recursive -- submodules/caste")
  endif()
  set(CASTE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(CASTE_BUILD_CLI OFF CACHE BOOL "" FORCE)
  set(CASTE_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
  if(WIN32 OR APPLE)
    set(CASTE_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  endif()
  add_subdirectory(submodules/caste)
  set(HOLDER_CASTE_TARGET caste)
endif()

if(HOLDER_CORE_SOURCE_DIR AND HOLDER_USE_SYSTEM_CORE)
  message(FATAL_ERROR "Select one core mode: source override or system package")
endif()
if(HOLDER_CORE_INSTALL AND (HOLDER_CORE_SOURCE_DIR OR HOLDER_CORE_SDK OR HOLDER_USE_SYSTEM_CORE))
  message(FATAL_ERROR "Select one core mode: local installation, source override, SDK or system package")
endif()
if(HOLDER_CORE_SOURCE_DIR)
  # Core owns its test suite. This explicit development path only builds the
  # library required by daemon; daemon's tests are enabled independently below.
  set(_daemon_build_testing "${BUILD_TESTING}")
  set(_daemon_core_sdk "${HOLDER_CORE_SDK}")
  set(BUILD_TESTING OFF)
  set(HOLDER_CORE_SDK OFF)
  # Old builds may still register tests from the former core submodule.
  file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/holder-core/CTestTestfile.cmake")
  add_subdirectory("${HOLDER_CORE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/holder-core" EXCLUDE_FROM_ALL)
  set(HOLDER_CORE_SDK "${_daemon_core_sdk}")
  if(_daemon_build_testing STREQUAL "")
    unset(BUILD_TESTING)
  else()
    set(BUILD_TESTING "${_daemon_build_testing}")
  endif()
  set(HOLDER_CORE_TARGET Holder::Core)
  set(HOLDER_CORE_SCHEMA "${HOLDER_CORE_SOURCE_DIR}/schema/schema.sql")
elseif(HOLDER_CORE_INSTALL)
  # Let CMake search the installation prefix so it can locate lib, lib64, or
  # a platform-specific library directory. Discard a package path cached by
  # an earlier configuration before selecting this installation.
  unset(holder_DIR CACHE)
  find_package(holder CONFIG REQUIRED PATHS "${HOLDER_CORE_INSTALL}" NO_DEFAULT_PATH)
  set(HOLDER_LOCAL_CORE_PACKAGE_DIR "${holder_DIR}" CACHE INTERNAL "Previously selected local core package")
  if(NOT DEFINED holder_BUILD_TYPE OR NOT CMAKE_BUILD_TYPE STREQUAL holder_BUILD_TYPE)
    message(FATAL_ERROR "Installed core build type '${holder_BUILD_TYPE}' does not match daemon '${CMAKE_BUILD_TYPE}'; rebuild and install core with the matching build type")
  endif()
  set(HOLDER_CORE_TARGET Holder::Core)
  set(HOLDER_CORE_SCHEMA "${holder_SCHEMA_FILE}")
elseif(HOLDER_USE_SYSTEM_CORE)
  if(holder_DIR STREQUAL "${HOLDER_CORE_SDK}/lib/cmake/holder" OR holder_DIR STREQUAL HOLDER_LOCAL_CORE_PACKAGE_DIR)
    unset(holder_DIR CACHE)
  endif()
  find_package(holder CONFIG REQUIRED)
  if(NOT TARGET Holder::Shared)
    message(FATAL_ERROR "System core requires libholder-dev with Holder::Shared")
  endif()
  set(HOLDER_CORE_TARGET Holder::Shared)
  if(NOT DEFINED holder_DATA_DIR)
    # Support the initial 0.2.0 Ubuntu packages as well as newer packages that
    # expose resource paths directly through their CMake config.
    find_path(holder_DATA_DIR schema/schema.sql
      PATHS /usr/share/holder /usr/local/share/holder REQUIRED)
  endif()
  set(HOLDER_CORE_SCHEMA "${holder_DATA_DIR}/schema/schema.sql")
else()
  if(NOT EXISTS "${HOLDER_CORE_SDK}/libholder-manifest.json")
    message(FATAL_ERROR "No core selected. Run make.sh to build and install core separately, or select HOLDER_CORE_INSTALL, HOLDER_CORE_SDK or HOLDER_USE_SYSTEM_CORE.")
  endif()
  file(READ "${HOLDER_CORE_SDK}/libholder-manifest.json" _core_manifest)
  string(JSON _core_build_type GET "${_core_manifest}" build_type)
  if(NOT CMAKE_BUILD_TYPE STREQUAL _core_build_type)
    message(FATAL_ERROR "Core SDK build type ${_core_build_type} does not match daemon ${CMAKE_BUILD_TYPE}")
  endif()
  set(holder_DIR "${HOLDER_CORE_SDK}/lib/cmake/holder" CACHE PATH "Selected core CMake package" FORCE)
  find_package(holder CONFIG REQUIRED PATHS "${holder_DIR}" NO_DEFAULT_PATH)
  set(HOLDER_CORE_TARGET Holder::Core)
  set(HOLDER_CORE_SCHEMA "${HOLDER_CORE_SDK}/share/holder/schema/schema.sql")
  configure_file("${HOLDER_CORE_SDK}/libholder-manifest.json"
    "${CMAKE_CURRENT_BINARY_DIR}/core-build.json" COPYONLY)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/core-build.json"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon)
endif()
if(NOT EXISTS "${HOLDER_CORE_SCHEMA}")
  message(FATAL_ERROR "Selected core installation lacks its schema")
endif()

function(holder_stage_windows_runtime target)
  if(WIN32 AND HOLDER_CORE_SDK AND NOT HOLDER_CORE_SOURCE_DIR AND NOT HOLDER_USE_SYSTEM_CORE)
    file(GLOB runtime_dlls CONFIGURE_DEPENDS
      "${HOLDER_CORE_SDK}/bin/*.dll"
      "${VCPKG_INSTALLED_DIR}/x64-windows/bin/*.dll")
    if(runtime_dlls)
      add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${runtime_dlls} "$<TARGET_FILE_DIR:${target}>"
        COMMAND_EXPAND_LISTS)
    endif()
  endif()
endfunction()

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/config")

# Keep a build-tree schema beside holderd for development runs and staged artifacts.
# The only tracked schema source is core's, installed with it.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/schema")
configure_file("${HOLDER_CORE_SCHEMA}"
  "${CMAKE_CURRENT_SOURCE_DIR}/schema/schema.sql" COPYONLY)
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/schema")
configure_file(
  "${HOLDER_CORE_SCHEMA}"
  "${CMAKE_CURRENT_BINARY_DIR}/schema/schema.sql"
  COPYONLY
)

# ----------------------------
# Target
# ----------------------------
set(HOLDER_JWT_CPP_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/vendor/jwt-cpp")
if(NOT EXISTS "${HOLDER_JWT_CPP_SOURCE}/include/jwt-cpp/jwt.h")
  set(HOLDER_JWT_CPP_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/submodules/jwt-cpp")
endif()
if(NOT EXISTS "${HOLDER_JWT_CPP_SOURCE}/include/jwt-cpp/jwt.h")
  message(FATAL_ERROR "Missing jwt-cpp. From the repository root run: git submodule update --init -- daemon/submodules/jwt-cpp")
endif()
add_library(holder_oauth_request STATIC src/auth/OAuthRequest.cpp)
target_include_directories(holder_oauth_request PRIVATE src)
target_link_libraries(holder_oauth_request PRIVATE OpenSSL::Crypto)

add_library(holder_chadjeopardy_auth STATIC
  src/auth/LoopbackListener.cpp
  src/auth/chadjeopardy/IdToken.cpp
  src/auth/chadjeopardy/OAuthClient.cpp
  src/auth/chadjeopardy/PlanClient.cpp
  src/auth/chadjeopardy/SessionManager.cpp
  src/auth/chadjeopardy/SessionStore.cpp
)
target_include_directories(holder_chadjeopardy_auth PRIVATE src)
target_include_directories(holder_chadjeopardy_auth SYSTEM PRIVATE "${HOLDER_JWT_CPP_SOURCE}/include")
target_link_libraries(holder_chadjeopardy_auth PRIVATE
  holder_oauth_request ${HOLDER_CORE_TARGET} Boost::headers CURL::libcurl OpenSSL::Crypto
  nlohmann_json::nlohmann_json Threads::Threads
)

add_library(holder_translation_text STATIC
  src/translation/LanguageDetection.cpp
  src/translation/LanguageAction.cpp
  src/translation/TranslationText.cpp
)
target_include_directories(holder_translation_text PRIVATE src "${HOLDER_COMMON_DIR}/src")
target_link_libraries(holder_translation_text PRIVATE ${HOLDER_CORE_TARGET} ${HOLDER_UTF8PROC_TARGET})
if(APPLE)
  include(cmake/MacOSLanguageDetection.cmake)
  target_link_libraries(holder_translation_text PRIVATE holder_exttextcat)
elseif(WIN32)
  include(cmake/WindowsLanguageDetection.cmake)
  target_link_libraries(holder_translation_text PRIVATE holder_exttextcat)
  set(HOLDER_LANGUAGE_FINGERPRINTS_DIR "")
elseif(HOLDER_ENABLE_LANGUAGE_DETECTION)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(EXTTEXTCAT REQUIRED IMPORTED_TARGET libexttextcat>=3.4.7)
  set(HOLDER_LANGUAGE_FINGERPRINTS_DIR "/usr/share/libexttextcat" CACHE PATH
    "Directory containing the libexttextcat fingerprint catalogue")
  target_link_libraries(holder_translation_text PRIVATE PkgConfig::EXTTEXTCAT)
endif()
if(APPLE OR WIN32 OR HOLDER_ENABLE_LANGUAGE_DETECTION)
  target_compile_definitions(holder_translation_text PRIVATE
    HOLDER_LANGUAGE_FINGERPRINTS_DIR="${HOLDER_LANGUAGE_FINGERPRINTS_DIR}")
endif()

add_executable(holderd
  src/main.cpp
  src/app/DaemonApp.cpp
  src/app/Bootstrap.cpp
  src/app/Entrypoint.cpp
  src/app/FatalError.cpp
  ${HOLDER_COMMON_DIR}/src/platform/BaseDir.cpp
  ${HOLDER_COMMON_DIR}/src/platform/DetachedProcess.cpp
  src/platform/CertificateFile.cpp
  src/platform/InstalledDataPath.cpp
  ${HOLDER_COMMON_DIR}/src/platform/Paths.cpp
  src/platform/DatabaseRecovery.cpp
  src/platform/DeviceConfigStore.cpp
  src/platform/LockFile.cpp
  src/platform/ProjectFileRemoval.cpp
  src/platform/ServerInfo.cpp
  src/platform/Signal.cpp
  src/platform/ComputerName.cpp
  src/platform/ThreadPriority.cpp
  src/platform/TrustedCertificates.cpp
  src/core/SerialExecutor.cpp
  src/core/ConcurrencyProfilePolicy.cpp
  src/ai/AiNudgeRepo.cpp
  src/ai/AiThreadDurability.cpp
  src/ai/AiNudgeDurability.cpp
  src/ai/AiThreadStateDurability.cpp
  src/ai/FastModel.cpp
  src/ai/NudgeService.cpp
  src/ai/NudgeWording.cpp
  src/ai/Conversations.cpp
  src/ai/ThreadTitle.cpp
  src/ai/TitleText.cpp
  src/ai/AiLocalModelConfigRepo.cpp
  src/llm/LocalModelRunner.cpp
  src/llm/OwnedProcess.cpp
  src/llm/LocalRunnerClient.cpp
  src/llm/ExecutorRunnerClient.cpp
  src/llm/RunnerModelRef.cpp
  src/llm/RunnerRegistry.cpp
  src/api/HttpServer.cpp
  src/api/McpAssets.cpp
  src/api/McpCreation.cpp
  src/api/McpEndpoint.cpp
  src/api/ProjectLookups.cpp
  src/api/CardCatchUp.cpp
  src/api/GeneratedRoutes.cpp
  src/api/Health.cpp
  src/api/LocationRead.cpp
  src/api/LocationWrite.cpp
  src/api/AiMessageRead.cpp
  src/api/AiMessageWrite.cpp
  src/api/AiLocalModelConfig.cpp
  src/api/AiProviderCatalog.cpp
  src/api/AiRunnerRead.cpp
  src/api/AiRunnerWrite.cpp
  src/api/RunnerPull.cpp
  src/api/AssetImportRead.cpp
  src/api/AiRuns.cpp
  src/api/AiCardDecision.cpp
  src/api/AiPlanDecision.cpp
  src/api/AiAssignmentUndo.cpp
  src/api/AiTagAssignments.cpp
  src/api/AiStatus.cpp
  src/api/AiThreadRead.cpp
  src/api/AiThreadWrite.cpp
  src/api/AssetImportWrite.cpp
  src/api/ProviderCredentials.cpp
  src/api/ProviderSignIn.cpp
  src/api/GitHubSharing.cpp
  src/api/HomeInvitations.cpp
  src/api/ProviderSettings.cpp
  src/api/Listener.cpp
  src/api/AiNudges.cpp
  src/api/AssetContent.cpp
  src/api/ExtractionPreview.cpp
  src/api/TranslationPreviewJobs.cpp
  src/extraction/PdfText.cpp
  src/extraction/OcrLanguageSelection.cpp
  src/extraction/PdfExtractionWorker.cpp
  src/translation/TranslationPreview.cpp
  src/translation/BackgroundPdfTranslation.cpp
  src/api/EventCursor.cpp
  src/api/Streams.cpp
  src/api/GoogleDriveOAuth.cpp
  src/api/routes/GoogleDriveOAuthRoutes.cpp
  src/api/routes/ai/runs/AiRunPostRoute.cpp
  src/api/routes/ai/runs/AiRunQueryRoutes.cpp
  src/api/routes/ai/runner/AiRunnerPullEventRoutes.cpp
  src/api/StaticFiles.cpp
  src/api/support/PathDiscovery.cpp
  src/api/support/CloudConfig.cpp
  src/api/support/CloudClient.cpp
  src/api/support/CloudQuota.cpp
  src/api/support/ThreadCompaction.cpp
  src/api/support/LocalModelRouting.cpp
  src/api/support/AssetImportJobs.cpp
  src/api/support/UploadTurns.cpp
  src/api/support/StorageErrors.cpp
  src/api/support/StorageProviders.cpp
  src/api/support/VerifiedDownload.cpp
  src/api/OcrPacks.cpp
  src/api/ScriptPythonRoutes.cpp
  src/api/support/RunEventStore.cpp
  src/api/support/EventJournal.cpp
  src/api/support/SseStream.cpp
  src/api/support/StreamServer.cpp
  src/api/support/ChangeFeed.cpp
  src/api/support/EventService.cpp
  src/api/Session.cpp
  src/git/ExecutorGitOps.cpp
  src/git/GitHelper.cpp
  src/git/HelperRemoteGit.cpp
  src/sync/NewCommits.cpp
  src/sync/ProjectSyncWorker.cpp
  src/storage/S3SigV4.cpp
  src/storage/S3CompatibleProvider.cpp
  src/storage/google/GoogleOAuth.cpp
  src/storage/google/DriveApi.cpp
  src/storage/google/GoogleNetwork.cpp
  src/storage/google/GoogleDriveProvider.cpp
  src/github/GitHubTransport.cpp
  src/github/GitHubClient.cpp
  src/github/GitHubSignIn.cpp
  src/github/Contributors.cpp
  src/github/SignInCredentials.cpp
  src/home/DeviceInvitations.cpp
  # add more sources as you create them, e.g.:
  # src/api/router.cpp
  # src/store/sqlite_store.cpp
  # src/git/git_store.cpp
  # src/index/fts.cpp
  # src/markdown/parse_links.cpp
)

# The daemon serves api/openapi.json and api/openapi.yaml from bytes compiled into it, so it
# always serves the contract it was built from and no file has to be shipped beside it.
set(HOLDER_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
  OUTPUT "${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiJson.h"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${HOLDER_GENERATED_INCLUDE_DIR}"
  COMMAND ${CMAKE_COMMAND}
    -DINPUT=${HOLDER_API_DIR}/openapi.json
    -DOUTPUT=${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiJson.h
    -DNAME=openapi_json
    -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake
  DEPENDS "${HOLDER_API_DIR}/openapi.json" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake"
  VERBATIM
)
add_custom_command(
  OUTPUT "${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiYaml.h"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${HOLDER_GENERATED_INCLUDE_DIR}"
  COMMAND ${CMAKE_COMMAND}
    -DINPUT=${HOLDER_API_DIR}/openapi.yaml
    -DOUTPUT=${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiYaml.h
    -DNAME=openapi_yaml
    -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake
  DEPENDS "${HOLDER_API_DIR}/openapi.yaml" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake"
  VERBATIM
)
set(HOLDER_MCP_TOOLS "${CMAKE_CURRENT_SOURCE_DIR}/src/api/generated/McpTools.json")
add_custom_command(
  OUTPUT "${HOLDER_GENERATED_INCLUDE_DIR}/McpToolsJson.h"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${HOLDER_GENERATED_INCLUDE_DIR}"
  COMMAND ${CMAKE_COMMAND}
    -DINPUT=${HOLDER_MCP_TOOLS}
    -DOUTPUT=${HOLDER_GENERATED_INCLUDE_DIR}/McpToolsJson.h
    -DNAME=mcp_tools_json
    -P ${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake
  DEPENDS "${HOLDER_MCP_TOOLS}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/embed_file.cmake"
  VERBATIM
)
add_custom_target(holder_openapi_documents DEPENDS
  "${HOLDER_GENERATED_INCLUDE_DIR}/McpToolsJson.h"
  "${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiJson.h"
  "${HOLDER_GENERATED_INCLUDE_DIR}/OpenApiYaml.h"
)
add_dependencies(holderd holder_openapi_documents)

target_include_directories(holderd PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${HOLDER_COMMON_DIR}/src
  ${HOLDER_GENERATED_INCLUDE_DIR}
)

target_compile_definitions(holderd PRIVATE
  CARD_SERVER_API_VERSION="${HOLDER_DAEMON_API_VERSION}"
  CARD_SERVER_VERSION="${HOLDER_DAEMON_VERSION}"
  HOLDER_INSTALL_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}/holder-daemon"
)
if(HOLDER_ENABLE_ENCRYPTED_GIT)
  target_compile_definitions(holderd PRIVATE
    HOLDER_ENABLE_ENCRYPTED_GIT=1
  )
else()
  target_compile_definitions(holderd PRIVATE HOLDER_ENABLE_ENCRYPTED_GIT=0)
endif()

# GCC 12 and 13 report -Warray-bounds and -Wstringop-overflow inside fmt v9's
# basic_memory_buffer growth code (reached through spdlog) when optimising, in whichever file
# happens to inline it; they are false positives in the library
# (https://github.com/fmtlib/fmt/issues/3533), and GCC 14 does not report them. Only those
# compilers, with fmt 9 (found through spdlog), are told to skip the checks, so newer GCC and
# Clang keep them.
set(HOLDER_GCC_FMT_FALSE_POSITIVE "")
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 14
   AND fmt_VERSION VERSION_GREATER_EQUAL 9 AND fmt_VERSION VERSION_LESS 10)
  set(HOLDER_GCC_FMT_FALSE_POSITIVE -Wno-array-bounds -Wno-stringop-overflow)
endif()

# Warnings (GNU/Clang)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(holderd PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow -Wconversion -Wsign-conversion
    -Wno-unknown-pragmas
    ${HOLDER_GCC_FMT_FALSE_POSITIVE}
  )
  if(HOLDER_WARNINGS_AS_ERRORS)
    target_compile_options(holderd PRIVATE -Werror)
  endif()
endif()

# Link libs
find_package(ICU REQUIRED COMPONENTS i18n uc)
find_path(HOLDER_SENTENCEPIECE_INCLUDE_DIR sentencepiece_processor.h REQUIRED)
find_library(HOLDER_SENTENCEPIECE_LIBRARY sentencepiece REQUIRED)
find_package(absl CONFIG REQUIRED)
find_package(LibArchive REQUIRED)
include(cmake/CTranslate2Runtime.cmake)
if(MSVC)
  set_property(SOURCE src/translation/MosesBpe.cpp APPEND PROPERTY COMPILE_OPTIONS /utf-8)
  # A debug build of it has more sections than an object file holds without this.
  set_property(SOURCE src/api/GeneratedRoutes.cpp APPEND PROPERTY COMPILE_OPTIONS /bigobj)
endif()
target_sources(holderd PRIVATE src/translation/MosesBpe.cpp
  src/translation/NativeTranslation.cpp
  src/translation/NativeTranslationPacks.cpp
  src/scripts/PythonInstall.cpp
  src/scripts/ScriptRunner.cpp
  src/scripts/ScriptText.cpp
  src/scripts/Scripts.cpp
  src/api/ScriptRoutes.cpp
  src/text/IcuTextSegmenter.cpp)
target_include_directories(holderd SYSTEM PRIVATE "${HOLDER_SENTENCEPIECE_INCLUDE_DIR}")
set_property(SOURCE src/translation/NativeTranslation.cpp APPEND PROPERTY
  COMPILE_DEFINITIONS HOLDER_CTRANSLATE2_VERSION="${ctranslate2_VERSION}")
if(APPLE)
  # The computer's name.
  target_link_libraries(holderd PRIVATE "-framework SystemConfiguration" "-framework CoreFoundation")
endif()
target_link_libraries(holderd PRIVATE CTranslate2::ctranslate2 ICU::i18n ICU::uc absl::status
  LibArchive::LibArchive
  "${HOLDER_SENTENCEPIECE_LIBRARY}")
if(WIN32 AND VCPKG_TARGET_TRIPLET)
  # The vcpkg SentencePiece archive does not carry its link dependencies.
  find_package(Protobuf CONFIG REQUIRED)
  target_link_libraries(holderd PRIVATE protobuf::libprotobuf-lite
    absl::strings absl::flags absl::flags_parse absl::log absl::check)
endif()
if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|FreeBSD)$")
  set_property(TARGET holderd APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckCTranslate2Elf.cmake")
  add_custom_command(TARGET holderd PRE_LINK
    COMMAND "${CMAKE_COMMAND}" "-DNM=${CMAKE_NM}"
      "-DLIBRARY=$<TARGET_FILE:CTranslate2::ctranslate2>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckCTranslate2Elf.cmake"
    VERBATIM)
endif()
target_include_directories(holderd SYSTEM PRIVATE "${HOLDER_POPPLER_CPP_INCLUDE_ROOT}")
target_link_libraries(holderd PRIVATE
  holder_chadjeopardy_auth
  holder_oauth_request
  holder_translation_text
  ${HOLDER_POPPLER_CPP_TARGET}
  ${HOLDER_OCR_TARGETS}
  CURL::libcurl
  ${HOLDER_CORE_TARGET}
  Boost::filesystem
  OpenSSL::SSL
  OpenSSL::Crypto
  ${HOLDER_SQLITE3_TARGET}
  ${HOLDER_SODIUM_TARGET}
  Threads::Threads
  nlohmann_json::nlohmann_json
  spdlog::spdlog
  ${HOLDER_YAML_CPP_TARGET}
  ${HOLDER_CASTE_TARGET}
)
if(TARGET Boost::system)
  target_link_libraries(holderd PRIVATE Boost::system)
endif()
if(TARGET Boost::process)
  target_link_libraries(holderd PRIVATE Boost::process)
endif()

# Feature-linked deps
if(CARD_SERVER_ENABLE_LIBGIT2)
  target_link_libraries(holderd PRIVATE ${HOLDER_LIBGIT2_TARGET})
  target_compile_definitions(holderd PRIVATE CARD_SERVER_HAVE_LIBGIT2=1)
else()
  target_compile_definitions(holderd PRIVATE CARD_SERVER_HAVE_LIBGIT2=0)
endif()

if(CARD_SERVER_ENABLE_MD4C)
  target_link_libraries(holderd PRIVATE ${HOLDER_MD4C_TARGET})
  target_compile_definitions(holderd PRIVATE CARD_SERVER_HAVE_MD4C=1)
else()
  target_compile_definitions(holderd PRIVATE CARD_SERVER_HAVE_MD4C=0)
endif()

if(LIBSECRET_FOUND)
  target_link_libraries(holderd PRIVATE PkgConfig::LIBSECRET)
  target_compile_definitions(holderd PRIVATE HOLDER_HAVE_LIBSECRET=1)
else()
  target_compile_definitions(holderd PRIVATE HOLDER_HAVE_LIBSECRET=0)
endif()
target_compile_definitions(holderd PRIVATE
  HOLDER_HAVE_MACOS_KEYCHAIN=${HOLDER_HAVE_MACOS_KEYCHAIN}
  HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER=${HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER}
)
if(HOLDER_HAVE_MACOS_KEYCHAIN)
  target_link_libraries(holderd PRIVATE
    "${HOLDER_SECURITY_FRAMEWORK}"
    "${HOLDER_COREFOUNDATION_FRAMEWORK}"
  )
endif()
if(HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER)
  target_link_libraries(holderd PRIVATE Advapi32)
endif()
if(WIN32)
  target_link_libraries(holderd PRIVATE Crypt32)
endif()

if(WIN32)
  add_custom_target(holder_runtime_data
    COMMAND ${CMAKE_COMMAND} -E make_directory
      "${CMAKE_CURRENT_BINARY_DIR}/schema"
      "${CMAKE_CURRENT_BINARY_DIR}/config"
      "${CMAKE_CURRENT_BINARY_DIR}/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/config/ai_catalog.yaml"
      "${CMAKE_CURRENT_SOURCE_DIR}/config/git_providers.yaml"
      "${CMAKE_CURRENT_BINARY_DIR}/config"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${HOLDER_API_DIR}/openapi.yaml"
      "${CMAKE_CURRENT_BINARY_DIR}/openapi.yaml"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/swagger-ui"
      "${CMAKE_CURRENT_BINARY_DIR}/assets/swagger-ui"
    VERBATIM
  )
  add_dependencies(holderd holder_runtime_data)
endif()

add_executable(holderctl
  ${HOLDER_CLI_DIR}/src/holderctl.cpp
  ${HOLDER_CLI_DIR}/src/commands/Common.cpp
  ${HOLDER_CLI_DIR}/src/commands/Download.cpp
  ${HOLDER_CLI_DIR}/src/commands/HttpStream.cpp
  ${HOLDER_CLI_DIR}/src/commands/DaemonCommands.cpp
  ${HOLDER_CLI_DIR}/src/commands/Ensure.cpp
  ${HOLDER_CLI_DIR}/src/commands/MilestoneDateTime.cpp
  ${HOLDER_CLI_DIR}/src/commands/Support.cpp
  ${HOLDER_CLI_DIR}/src/commands/People.cpp
  ${HOLDER_CLI_DIR}/src/commands/ContributorAccess.cpp
  ${HOLDER_CLI_DIR}/src/commands/ContributorReview.cpp
  ${HOLDER_CLI_DIR}/src/commands/ai.cpp
  ${HOLDER_CLI_DIR}/src/commands/AiRun.cpp
  ${HOLDER_CLI_DIR}/src/commands/briefing.cpp
  ${HOLDER_CLI_DIR}/src/commands/contributors.cpp
  ${HOLDER_CLI_DIR}/src/commands/github.cpp
  ${HOLDER_CLI_DIR}/src/commands/card.cpp
  ${HOLDER_CLI_DIR}/src/commands/hierarchy.cpp
  ${HOLDER_CLI_DIR}/src/commands/history.cpp
  ${HOLDER_CLI_DIR}/src/commands/me.cpp
  ${HOLDER_CLI_DIR}/src/commands/links.cpp
  ${HOLDER_CLI_DIR}/src/commands/milestones.cpp
  ${HOLDER_CLI_DIR}/src/commands/project.cpp
  ${HOLDER_CLI_DIR}/src/commands/recovery.cpp
  ${HOLDER_CLI_DIR}/src/commands/reindex.cpp
  ${HOLDER_CLI_DIR}/src/commands/resource.cpp
  ${HOLDER_CLI_DIR}/src/commands/sync.cpp
  ${HOLDER_CLI_DIR}/src/commands/tags.cpp
  ${HOLDER_CLI_DIR}/src/commands/trash.cpp
  ${HOLDER_CLI_DIR}/src/commands/SystemCommands.cpp
  ${HOLDER_COMMON_DIR}/src/platform/BaseDir.cpp
  ${HOLDER_COMMON_DIR}/src/platform/DetachedProcess.cpp
  ${HOLDER_COMMON_DIR}/src/platform/Paths.cpp
)
target_include_directories(holderctl PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${HOLDER_CLI_DIR}/src
  ${HOLDER_COMMON_DIR}/src
)
target_compile_definitions(holderctl PRIVATE
  CARD_SERVER_VERSION="${HOLDER_DAEMON_VERSION}"
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(holderctl PRIVATE
    -Wall -Wextra -Wpedantic
    -Wshadow -Wconversion -Wsign-conversion
    -Wno-unknown-pragmas
    ${HOLDER_GCC_FMT_FALSE_POSITIVE}
  )
  if(HOLDER_WARNINGS_AS_ERRORS)
    target_compile_options(holderctl PRIVATE -Werror)
  endif()
endif()
target_link_libraries(holderctl PRIVATE
  ${HOLDER_CORE_TARGET}
  Boost::filesystem
  Threads::Threads
  nlohmann_json::nlohmann_json
)
if(TARGET Boost::process)
  target_link_libraries(holderctl PRIVATE Boost::process)
endif()
if(WIN32)
  target_link_libraries(holderctl PRIVATE Shell32)
endif()

add_executable(holder-mcp
  ${HOLDER_CLI_DIR}/src/holder-mcp.cpp
  ${HOLDER_CLI_DIR}/src/commands/Common.cpp
  ${HOLDER_COMMON_DIR}/src/platform/BaseDir.cpp
  ${HOLDER_COMMON_DIR}/src/platform/Paths.cpp
)
target_include_directories(holder-mcp PRIVATE ${HOLDER_CLI_DIR}/src ${HOLDER_COMMON_DIR}/src)
target_link_libraries(holder-mcp PRIVATE Boost::headers Threads::Threads nlohmann_json::nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(holder-mcp PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
  if(HOLDER_WARNINGS_AS_ERRORS)
    target_compile_options(holder-mcp PRIVATE -Werror)
  endif()
endif()
if(WIN32)
  target_link_libraries(holder-mcp PRIVATE ws2_32 Shell32)
endif()

if(WIN32)
  # Paths are then UTF-8 as on other systems, which is what SQLite and libgit2 expect. Otherwise Holder
  # can't start for somebody with an accent, or another script, in their user name.
  foreach(program holderd holderctl holder-mcp)
    target_sources(${program} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/windows-utf8.manifest")
  endforeach()
endif()

# ----------------------------
# Install
# ----------------------------
install(TARGETS holderd RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS holderctl holder-mcp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES "${HOLDER_JWT_CPP_SOURCE}/LICENSE"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/holder-daemon" RENAME jwt-cpp-LICENSE)
holder_stage_windows_runtime(holderd)
holder_stage_windows_runtime(holderctl)
if(WIN32)
  holder_stage_windows_fingerprints(holderd)
endif()

get_target_property(ctranslate2_type CTranslate2::ctranslate2 TYPE)
if(UNIX AND ctranslate2_type STREQUAL "SHARED_LIBRARY")
  file(RELATIVE_PATH runtime_lib_dir "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_LIBDIR}")
  if(APPLE)
    set_property(TARGET holderd APPEND PROPERTY INSTALL_RPATH "@loader_path/${runtime_lib_dir}")
  else()
    set_property(TARGET holderd APPEND PROPERTY INSTALL_RPATH "\$ORIGIN/${runtime_lib_dir}")
  endif()
  install(IMPORTED_RUNTIME_ARTIFACTS CTranslate2::ctranslate2
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
  # The runtime built by packaging/build-ctranslate2.sh ships notices beside lib/.
  install(DIRECTORY "$<TARGET_FILE_DIR:CTranslate2::ctranslate2>/../share/ctranslate2/licenses/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/holder-daemon/ctranslate2" OPTIONAL)
endif()

install(
  FILES "${HOLDER_CORE_SCHEMA}"
  DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon/schema
)
# Core's third-party notices travel with holderd when it links core statically; a system
# libholder0 ships its own. They sit beside the schema in a core tree or installation.
if(NOT HOLDER_CORE_TARGET STREQUAL "Holder::Shared")
  cmake_path(GET HOLDER_CORE_SCHEMA PARENT_PATH _core_schema_dir)
  cmake_path(GET _core_schema_dir PARENT_PATH _core_data_dir)
  install(DIRECTORY "${_core_data_dir}/licenses/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/holder-daemon/holder-core" OPTIONAL)
endif()
install(FILES
  config/ai_catalog.yaml
  config/git_providers.yaml
  DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon/config
)
install(FILES ${HOLDER_API_DIR}/openapi.yaml DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon)
install(DIRECTORY assets/swagger-ui DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon/assets)

if(HOLDER_BUNDLE_FRENCH_TRANSLATION)
  include(packaging/french-translation-model.cmake)
  set(french_model_stage "${CMAKE_CURRENT_BINARY_DIR}/translation-models")
  set(french_model_stamp "${french_model_stage}/fr-en/.archive-sha256")
  set(french_model_files ${HOLDER_FRENCH_MODEL_FILES} french-translation-NOTICE.txt)
  list(TRANSFORM french_model_files PREPEND "${french_model_stage}/fr-en/")
  add_custom_command(OUTPUT "${french_model_stamp}"
    BYPRODUCTS ${french_model_files}
    COMMAND "${CMAKE_COMMAND}" "-DSTAGING_DIR=${french_model_stage}"
      "-DARCHIVE=${HOLDER_FRENCH_TRANSLATION_ARCHIVE}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/packaging/stage-french-translation.cmake"
    DEPENDS packaging/stage-french-translation.cmake packaging/french-translation-model.cmake
      packaging/french-translation-NOTICE.txt ${HOLDER_FRENCH_TRANSLATION_ARCHIVE}
    VERBATIM)
  add_custom_target(holder_french_translation_model DEPENDS "${french_model_stamp}")
  add_dependencies(holderd holder_french_translation_model)
  install(DIRECTORY "${french_model_stage}/fr-en"
    DESTINATION ${CMAKE_INSTALL_DATADIR}/holder-daemon/translation-models)
endif()

# ----------------------------
# Tests
# ----------------------------
if(WIN32 AND NOT DEFINED BUILD_TESTING)
  set(BUILD_TESTING OFF CACHE BOOL "Build tests")
endif()
include(CTest)
if(BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
