cmake_minimum_required(VERSION 3.28)

include(cmake/HolderVersion.cmake)

project(holder VERSION ${HOLDER_CORE_CMAKE_VERSION} LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

option(HOLDER_CORE_WARNINGS_AS_ERRORS "Treat Holder core warnings as errors" OFF)
option(HOLDER_CORE_SDK "Install a self-describing redistributable SDK" OFF)
option(HOLDER_CORE_BUILD_SHARED "Build a shared libholder alongside the static library" OFF)

# Opt-in sanitizer instrumentation, e.g. -DHOLDER_CORE_SANITIZE=thread or
# -DHOLDER_CORE_SANITIZE=address,undefined. Applied to every target in this
# build (library and tests) so the concurrency tests can be run under
# ThreadSanitizer.
set(HOLDER_CORE_SANITIZE "" CACHE STRING "Sanitizers to enable (thread; address,undefined; ...)")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# There are no C++ modules here, and ccache skips every file compiled with the flags for finding them.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(HOLDER_CORE_SANITIZE)
  add_compile_options(-fsanitize=${HOLDER_CORE_SANITIZE} -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=${HOLDER_CORE_SANITIZE})
endif()
# GCC's manual warns that sanitizers make -Wmaybe-uninitialized report false positives, as it
# does inside libstdc++'s std::regex in this file; the builds without them still check it.
if(HOLDER_CORE_SANITIZE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set_source_files_properties(src/resource/DocumentTitle.cpp
    PROPERTIES COMPILE_OPTIONS -Wno-maybe-uninitialized)
endif()

if(WIN32)
  add_compile_definitions(
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
  )
endif()

if(WIN32 OR ANDROID)
  set(HOLDER_CORE_USE_PKG_CONFIG_DEPS OFF)
else()
  set(HOLDER_CORE_USE_PKG_CONFIG_DEPS ON)
endif()

if(HOLDER_CORE_USE_PKG_CONFIG_DEPS)
  find_package(PkgConfig REQUIRED)
endif()

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(nlohmann_json 3.8.0 REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(spdlog REQUIRED)

if(TARGET yaml-cpp::yaml-cpp)
  set(HOLDER_CORE_YAML_CPP_TARGET yaml-cpp::yaml-cpp)
else()
  set(HOLDER_CORE_YAML_CPP_TARGET yaml-cpp)
endif()

if(WIN32 OR ANDROID)
  find_package(unofficial-sqlite3 CONFIG QUIET)
  if(TARGET unofficial::sqlite3::sqlite3)
    set(HOLDER_CORE_SQLITE3_TARGET unofficial::sqlite3::sqlite3)
  else()
    find_package(SQLite3 REQUIRED)
    set(HOLDER_CORE_SQLITE3_TARGET SQLite::SQLite3)
  endif()

  find_package(unofficial-sodium CONFIG REQUIRED)
  if(TARGET unofficial-sodium::sodium)
    set(HOLDER_CORE_SODIUM_TARGET unofficial-sodium::sodium)
  else()
    message(FATAL_ERROR "unofficial-sodium package did not provide unofficial-sodium::sodium")
  endif()

  find_package(unofficial-libgit2 CONFIG QUIET)
  find_package(libgit2 CONFIG QUIET)
  if(TARGET unofficial::libgit2::libgit2)
    set(HOLDER_CORE_LIBGIT2_TARGET unofficial::libgit2::libgit2)
  elseif(TARGET libgit2::libgit2package)
    set(HOLDER_CORE_LIBGIT2_TARGET libgit2::libgit2package)
  elseif(TARGET libgit2::libgit2)
    set(HOLDER_CORE_LIBGIT2_TARGET libgit2::libgit2)
  elseif(TARGET libgit2package)
    set(HOLDER_CORE_LIBGIT2_TARGET libgit2package)
  elseif(TARGET libgit2)
    set(HOLDER_CORE_LIBGIT2_TARGET libgit2)
  else()
    message(FATAL_ERROR "Could not find a usable libgit2 CMake target")
  endif()

  find_package(md4c CONFIG REQUIRED)
  set(HOLDER_CORE_MD4C_TARGET md4c::md4c)

  find_package(utf8proc CONFIG REQUIRED)
  set(HOLDER_CORE_UTF8PROC_TARGET utf8proc::utf8proc)
else()
  pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
  pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
  pkg_check_modules(LIBGIT2 REQUIRED IMPORTED_TARGET libgit2)
  pkg_check_modules(MD4C REQUIRED IMPORTED_TARGET md4c)
  pkg_check_modules(UTF8PROC REQUIRED IMPORTED_TARGET libutf8proc)
  set(HOLDER_CORE_SQLITE3_TARGET PkgConfig::SQLITE3)
  set(HOLDER_CORE_SODIUM_TARGET PkgConfig::SODIUM)
  set(HOLDER_CORE_LIBGIT2_TARGET PkgConfig::LIBGIT2)
  set(HOLDER_CORE_MD4C_TARGET PkgConfig::MD4C)
  set(HOLDER_CORE_UTF8PROC_TARGET PkgConfig::UTF8PROC)
endif()

# Snowball's stemmers (src/text/Stem.cpp). vcpkg's port and Linux packages give a library and a
# header, but no CMake or pkg-config file.
if(NOT TARGET holder::libstemmer)
  find_path(HOLDER_STEMMER_INCLUDE_DIR libstemmer.h REQUIRED)
  find_library(HOLDER_STEMMER_LIBRARY stemmer REQUIRED)
  add_library(holder::libstemmer UNKNOWN IMPORTED)
  set_target_properties(holder::libstemmer PROPERTIES
    IMPORTED_LOCATION "${HOLDER_STEMMER_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${HOLDER_STEMMER_INCLUDE_DIR}")
endif()

if(HOLDER_CORE_USE_PKG_CONFIG_DEPS AND NOT APPLE)
  pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
else()
  set(LIBSECRET_FOUND 0)
endif()

if(APPLE)
  find_library(HOLDER_CORE_SECURITY_FRAMEWORK Security)
  find_library(HOLDER_CORE_COREFOUNDATION_FRAMEWORK CoreFoundation)
  if(HOLDER_CORE_SECURITY_FRAMEWORK AND HOLDER_CORE_COREFOUNDATION_FRAMEWORK)
    set(HOLDER_CORE_HAVE_MACOS_KEYCHAIN 1)
  else()
    message(WARNING "macOS Keychain frameworks not found; using non-keyring secret fallback")
    set(HOLDER_CORE_HAVE_MACOS_KEYCHAIN 0)
  endif()
else()
  set(HOLDER_CORE_HAVE_MACOS_KEYCHAIN 0)
endif()

if(WIN32)
  set(HOLDER_CORE_HAVE_WINDOWS_CREDENTIAL_MANAGER 1)
else()
  set(HOLDER_CORE_HAVE_WINDOWS_CREDENTIAL_MANAGER 0)
endif()

set(HOLDER_CORE_SOURCES
  src/api/Cards.cpp
  src/api/Breadcrumbs.cpp
  src/api/CardNeighbours.cpp
  src/api/CardReference.cpp
  src/api/Git.cpp
  src/api/History.cpp
  src/api/Trash.cpp
  src/api/Links.cpp
  src/api/MoveCards.cpp
  src/api/Identities.cpp
  src/api/Milestones.cpp
  src/api/HomeDevices.cpp
  src/api/HomeJoining.cpp
  src/api/Projects.cpp
  src/api/ProjectDevices.cpp
  src/api/ProjectMaintenance.cpp
  src/api/RecoveryTokens.cpp
  src/api/Messages.cpp
  src/api/DeviceRequests.cpp
  src/message/DeviceRequestText.cpp
  src/message/HolderMessage.cpp
  src/message/SshPublicKey.cpp
  src/api/RecoveryPeople.cpp
  src/api/RecoverySnapshots.cpp
  src/api/Assets.cpp
  src/api/Rebuild.cpp
  src/api/Resources.cpp
  src/api/Translations.cpp
  src/api/Attachments.cpp
  src/resource/ExtractionStore.cpp
  src/resource/DocumentTitle.cpp
  src/api/Locations.cpp
  src/api/Planning.cpp
  src/api/TermStatistics.cpp
  src/api/CardConnections.cpp
  src/api/SimilarCards.cpp
  src/api/CardKeyphrases.cpp
  src/api/Keyphrases.cpp
  src/api/Text.cpp
  src/api/Search.cpp
  src/api/ContractCApi.cpp
  src/api/HostCApi.cpp
  src/api/RuntimeHosts.cpp
  src/capi/holder.cpp
  src/capi/version.cpp
  src/platform/LogOutput.cpp
  src/platform/ProfileLock.cpp
  src/ai/AiMessageFrontMatter.cpp
  src/ai/AiMessagePaths.cpp
  src/ai/AiMessageRepo.cpp
  src/ai/AiMessageFile.cpp
  src/ai/AiProviderCredentialRecovery.cpp
  src/ai/AiProviderCredentialRepo.cpp
  src/ai/AiProviderSettingRepo.cpp
  src/ai/AiRunRepo.cpp
  src/ai/AiRunnerRepo.cpp
  src/ai/AiThreadRepo.cpp
  src/ai/AiThreadManifest.cpp
  src/card/CardFrontMatter.cpp
  src/card/CardHierarchy.cpp
  src/card/CardMutation.cpp
  src/card/CardPaths.cpp
  src/card/CardPlacementResolver.cpp
  src/card/CardReferenceResolver.cpp
  src/card/CardRepo.cpp
  src/card/CardStore.cpp
  src/card/ConflictCopy.cpp
  src/card/LinkKindCatalog.cpp
  src/card/LinkRepo.cpp
  src/card/LinkMutation.cpp
  src/card/LinkVisibility.cpp
  src/card/MilestoneRepo.cpp
  src/card/TagExtractor.cpp
  src/card/TagRepo.cpp
  src/git/EcdsaDerSigningCredentialProvider.cpp
  src/git/CommitAuthor.cpp
  src/git/SaveAuthor.cpp
  src/git/CommitText.cpp
  src/git/GitHubAccount.cpp
  src/git/GitLocks.cpp
  src/git/InterruptedPull.cpp
  src/git/GitOps.cpp
  src/git/GitErrors.cpp
  src/git/GitRepo.cpp
  src/git/GitSocketStream.cpp
  src/git/RefMessages.cpp
  src/git/RemoteGit.cpp
  src/git/GitHubHostTrust.cpp
  src/git/RepoLocks.cpp
  src/git/RepoSyncMetrics.cpp
  src/git/RevisionReferenceResolver.cpp
  src/git/SshAgentAndFileCredentialProvider.cpp
  src/history/CardHistory.cpp
  src/history/FirstPush.cpp
  src/history/HistoryNames.cpp
  src/history/ProjectHistory.cpp
  src/identity/IdentityManifest.cpp
  src/identity/IdentityStore.cpp
  src/identity/Uuid.cpp
  src/model/IdScheme.cpp
  src/index/FtsIndexer.cpp
  src/index/Reindexer.cpp
  src/index/SimilarCards.cpp
  src/index/TermCounts.cpp
  src/platform/Db.cpp
  src/platform/DatabaseRebuild.cpp
  src/platform/Fs.cpp
  src/platform/AtomicFileWrite.cpp
  src/text/Segment.cpp
  src/text/EmojiData.cpp
  src/text/HtmlEntities.cpp
  src/text/HtmlEntityData.cpp
  src/text/Keyphrases.cpp
  src/text/VocabularyMatch.cpp
  src/text/MergeLines.cpp
  src/text/Stem.cpp
  src/text/StopwordData.cpp
  src/text/Stopwords.cpp
  src/text/Tokenize.cpp
  src/text/Unicode.cpp
  src/text/YamlText.cpp
  src/platform/Migrations.cpp
  src/platform/Tx.cpp
  src/platform/UserWork.cpp
  src/platform/time_zone/TimeZones.cpp
  src/privacy/CryptoService.cpp
  src/privacy/Password.cpp
  src/privacy/PasswordWords.cpp
  src/privacy/PlatformKeyring.cpp
  src/privacy/ProjectPrivacy.cpp
  src/privacy/SecretStore.cpp
  src/project/DefaultProject.cpp
  src/home/AddDevice.cpp
  src/home/DeviceMessages.cpp
  src/home/FollowHome.cpp
  src/home/HomeDevices.cpp
  src/home/RestoredCards.cpp
  src/home/RestoredProject.cpp
  src/home/ShareHome.cpp
  src/home/Home.cpp
  src/home/ProjectList.cpp
  src/home/MergeHome.cpp
  src/home/UseHome.cpp
  src/git/KnownServers.cpp
  src/git/RemoteAddress.cpp
  src/project/ProjectPaths.cpp
  src/project/ProjectManifest.cpp
  src/project/ProjectSettings.cpp
  src/project/ProjectImport.cpp
  src/project/ProjectRepo.cpp
  src/project/ProjectRegistry.cpp
  src/project/ProjectStore.cpp
  src/project/ProjectSyncRepo.cpp
  src/project/Rebuilder.cpp
  src/project/RestoredBackups.cpp
  src/project/StartupRecovery.cpp
  src/resource/LocationRepo.cpp
  src/resource/LocationStore.cpp
  src/resource/MetadataMapping.cpp
  src/resource/AssetEnvelope.cpp
  src/resource/AssetImportService.cpp
  src/resource/AssetLookup.cpp
  src/resource/LocalDirectoryProvider.cpp
  src/resource/LocationBindingStore.cpp
  src/resource/ResourceManifest.cpp
  src/resource/ResourcePaths.cpp
  src/resource/ResourceRepo.cpp
  src/resource/ResourceStore.cpp
  src/sync/IndexFreshness.cpp
  src/sync/ProjectSyncOperation.cpp
  src/sync/ProjectSyncPolicy.cpp
  src/sync/CardMerge.cpp
  src/sync/RecordMerge.cpp
  src/sync/ProjectFileMerge.cpp
  src/sync/PullConflictResolution.cpp
  src/sync/UnreadProject.cpp
)

# The built-in time-zone provider (src/platform/time_zone/TimeZones.h): std::chrono where the C++
# library has its time-zone database, Core Foundation on macOS, and none on Android, whose app
# registers one.
if(ANDROID)
  list(APPEND HOLDER_CORE_SOURCES src/platform/time_zone/TimeZonesNone.cpp)
elseif(APPLE)
  list(APPEND HOLDER_CORE_SOURCES src/platform/time_zone/TimeZonesCoreFoundation.cpp)
else()
  list(APPEND HOLDER_CORE_SOURCES src/platform/time_zone/TimeZonesChrono.cpp)
endif()
if(MSVC)
  # A debug build of it has more sections than an object file holds without this.
  set_property(SOURCE src/api/ContractCApi.cpp APPEND PROPERTY COMPILE_OPTIONS /bigobj)
endif()
add_library(holder STATIC ${HOLDER_CORE_SOURCES})
add_library(Holder::Core ALIAS holder)
set_target_properties(holder PROPERTIES
  EXPORT_NAME Core
  POSITION_INDEPENDENT_CODE ON
)

if(HOLDER_CORE_BUILD_SHARED)
  add_library(holder_shared SHARED ${HOLDER_CORE_SOURCES})
  add_library(Holder::Shared ALIAS holder_shared)
  set_target_properties(holder_shared PROPERTIES
    EXPORT_NAME Shared
    OUTPUT_NAME holder
    VERSION ${PROJECT_VERSION}
    SOVERSION 0
    WINDOWS_EXPORT_ALL_SYMBOLS ON
  )
  if(WIN32)
    # Keep the DLL import library distinct from the existing static holder.lib.
    set_target_properties(holder_shared PROPERTIES ARCHIVE_OUTPUT_NAME holder_import)
  endif()
endif()

function(holder_configure_library target)
  target_compile_features(${target} PUBLIC cxx_std_20)
  target_include_directories(${target} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/holder>
  )

  target_compile_definitions(${target} PUBLIC
    CARD_SERVER_HAVE_LIBGIT2=1
    HOLDER_HAVE_MACOS_KEYCHAIN=${HOLDER_CORE_HAVE_MACOS_KEYCHAIN}
    HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER=${HOLDER_CORE_HAVE_WINDOWS_CREDENTIAL_MANAGER}
  )

  target_compile_definitions(${target} PRIVATE
    HOLDER_VERSION_STRING="${HOLDER_CORE_VERSION}"
    HOLDER_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    HOLDER_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    HOLDER_VERSION_PATCH=${PROJECT_VERSION_PATCH}
  )

  if(LIBSECRET_FOUND)
    target_link_libraries(${target} PUBLIC PkgConfig::LIBSECRET)
    target_compile_definitions(${target} PUBLIC HOLDER_HAVE_LIBSECRET=1)
  else()
    target_compile_definitions(${target} PUBLIC HOLDER_HAVE_LIBSECRET=0)
  endif()

  target_link_libraries(${target} PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
    ${HOLDER_CORE_SQLITE3_TARGET}
    ${HOLDER_CORE_SODIUM_TARGET}
    ${HOLDER_CORE_LIBGIT2_TARGET}
    ${HOLDER_CORE_MD4C_TARGET}
    Threads::Threads
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    ${HOLDER_CORE_YAML_CPP_TARGET}
  )
  # Unicode case folding (src/text/Unicode.cpp); none of its types appear in core's headers.
  target_link_libraries(${target} PRIVATE ${HOLDER_CORE_UTF8PROC_TARGET})
  target_link_libraries(${target} PRIVATE holder::libstemmer)

  if(HOLDER_CORE_HAVE_MACOS_KEYCHAIN)
    target_link_libraries(${target} PUBLIC
      "${HOLDER_CORE_SECURITY_FRAMEWORK}"
      "${HOLDER_CORE_COREFOUNDATION_FRAMEWORK}"
    )
  endif()
  if(APPLE)
    # Time zones (src/platform/time_zone/TimeZonesCoreFoundation.cpp).
    target_link_libraries(${target} PUBLIC "-framework CoreFoundation")
  endif()

  if(HOLDER_CORE_HAVE_WINDOWS_CREDENTIAL_MANAGER)
    target_link_libraries(${target} PUBLIC Advapi32)
  endif()

  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target} PRIVATE
      -Wall -Wextra -Wpedantic
      -Wshadow -Wconversion -Wsign-conversion
      -Wno-unknown-pragmas
    )
    if(HOLDER_CORE_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
  # Sources hold UTF-8 text in string literals, such as the stopword table; without this MSVC
  # reads them in the system's code page.
  if(MSVC)
    target_compile_options(${target} PRIVATE /utf-8)
  endif()
endfunction()

holder_configure_library(holder)
if(HOLDER_CORE_BUILD_SHARED)
  holder_configure_library(holder_shared)
endif()

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

set(HOLDER_CORE_INSTALL_TARGETS holder)
if(HOLDER_CORE_BUILD_SHARED)
  list(APPEND HOLDER_CORE_INSTALL_TARGETS holder_shared)
endif()
install(TARGETS ${HOLDER_CORE_INSTALL_TARGETS}
  EXPORT holderTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(DIRECTORY src/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/holder
  FILES_MATCHING PATTERN "*.h"
)
install(DIRECTORY include/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILES_MATCHING PATTERN "*.h"
)
install(FILES schema/schema.sql DESTINATION ${CMAKE_INSTALL_DATADIR}/holder/schema)
# Notices for third-party code and data built into libholder, such as Snowball's stopword lists.
install(DIRECTORY licenses/ DESTINATION ${CMAKE_INSTALL_DATADIR}/holder/licenses)
install(EXPORT holderTargets
  NAMESPACE Holder::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/holder
)

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/holderConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/holderConfig.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/holder
  PATH_VARS CMAKE_INSTALL_DATADIR
)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/holderConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/holderConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/holderConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/holder
)

if(UNIX AND NOT ANDROID)
  # pkg-config lives below lib/pkgconfig or lib/<multiarch>/pkgconfig.
  if(CMAKE_INSTALL_LIBDIR MATCHES "/")
    set(HOLDER_PC_PREFIX_REL "../../..")
  else()
    set(HOLDER_PC_PREFIX_REL "../..")
  endif()
  set(HOLDER_PC_PRIVATE_REQUIRES "openssl sqlite3 libsodium libgit2 md4c libutf8proc spdlog yaml-cpp")
  if(LIBSECRET_FOUND)
    string(APPEND HOLDER_PC_PRIVATE_REQUIRES " libsecret-1")
  endif()
  if(APPLE)
    set(HOLDER_PC_CXX_RUNTIME "-lc++")
  else()
    set(HOLDER_PC_CXX_RUNTIME "-lstdc++")
  endif()
  configure_file(cmake/holder.pc.in "${CMAKE_CURRENT_BINARY_DIR}/holder.pc" @ONLY)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/holder.pc"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()

if(HOLDER_CORE_SDK)
  if(NOT CMAKE_BUILD_TYPE MATCHES "^(RelWithDebInfo|Release)$")
    message(FATAL_ERROR "SDK builds require RelWithDebInfo or Release")
  endif()
  find_package(Git REQUIRED)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE HOLDER_CORE_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE HOLDER_CORE_GIT_RESULT
  )
  string(LENGTH "${HOLDER_CORE_COMMIT}" HOLDER_CORE_COMMIT_LENGTH)
  if(NOT HOLDER_CORE_GIT_RESULT EQUAL 0 OR NOT HOLDER_CORE_COMMIT MATCHES "^[0-9a-f]+$" OR NOT HOLDER_CORE_COMMIT_LENGTH EQUAL 40)
    message(FATAL_ERROR "SDK builds require a holder-core Git checkout")
  endif()
  if(WIN32)
    set(HOLDER_SDK_PLATFORM windows)
  elseif(APPLE)
    set(HOLDER_SDK_PLATFORM macos)
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(HOLDER_SDK_PLATFORM linux)
  else()
    message(FATAL_ERROR "Unsupported SDK platform: ${CMAKE_SYSTEM_NAME}")
  endif()
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" HOLDER_SDK_ARCHITECTURE)
  if(HOLDER_SDK_ARCHITECTURE MATCHES "^(amd64|x86_64)$")
    set(HOLDER_SDK_ARCHITECTURE x86_64)
  elseif(HOLDER_SDK_ARCHITECTURE MATCHES "^(arm64|aarch64)$")
    set(HOLDER_SDK_ARCHITECTURE arm64)
  else()
    message(FATAL_ERROR "Unsupported SDK architecture: ${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  configure_file(cmake/libholder-manifest.json.in
    "${CMAKE_CURRENT_BINARY_DIR}/libholder-manifest.json" @ONLY)
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libholder-manifest.json" DESTINATION .)
endif()
