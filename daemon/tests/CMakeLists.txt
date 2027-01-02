find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
  find_package(Catch2 REQUIRED)
endif()

if(TARGET Catch2::Catch2)
  include(Catch)
endif()

add_executable(lock_helper
  lock_helper.cpp
  ../src/platform/LockFile.cpp
)
target_include_directories(lock_helper PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_link_libraries(lock_helper PRIVATE
  Boost::filesystem
)

add_executable(detached_process_helper detached_process_helper.cpp)

# Exercise the real generated HTTP dispatcher against operation doubles. Keep
# this binary separate from core so the doubles cannot replace production code.
add_executable(holder_generated_dispatch_tests GeneratedContractDispatch_test.cpp)
target_include_directories(holder_generated_dispatch_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../src
  $<TARGET_PROPERTY:${HOLDER_CORE_TARGET},INTERFACE_INCLUDE_DIRECTORIES>
)
target_link_libraries(holder_generated_dispatch_tests PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  # A debug build of it has more sections than an object file holds without this.
  target_compile_options(holder_generated_dispatch_tests PRIVATE /bigobj)
endif()
if(TARGET Catch2::Catch2)
  target_sources(holder_generated_dispatch_tests PRIVATE catch_main.cpp ../src/platform/Signal.cpp)
  target_link_libraries(holder_generated_dispatch_tests PRIVATE Catch2::Catch2)
else()
  target_link_libraries(holder_generated_dispatch_tests PRIVATE Catch2::Catch2WithMain)
endif()
if(HOLDER_TSAN_USE_SETARCH)
  find_program(SETARCH_EXECUTABLE setarch)
endif()
if(HOLDER_TSAN_USE_SETARCH AND SETARCH_EXECUTABLE)
  add_test(NAME generated_contract_dispatch
    COMMAND ${SETARCH_EXECUTABLE} x86_64 -R $<TARGET_FILE:holder_generated_dispatch_tests>)
else()
  add_test(NAME generated_contract_dispatch COMMAND holder_generated_dispatch_tests)
endif()

add_executable(holder_daemon_tests
  CertificateFile_test.cpp
  ChadJeopardyIdToken_test.cpp
  ChadJeopardyOAuthClient_test.cpp
  ChadJeopardyPlanClient_test.cpp
  ChadJeopardySessions_test.cpp
  EventJournal_test.cpp
  AiContractRuntime_test.cpp
  ChangeFeed_test.cpp
  HttpEvents_test.cpp
  LockFile_test.cpp
  ServerInfo_test.cpp
  Signal_test.cpp
  TrustedCertificates_test.cpp
  SerialExecutor_test.cpp
  ConcurrencyProfilePolicy_test.cpp
  ExecutorGitOps_test.cpp
  HelperRemoteGit_test.cpp
  ExecutorRunnerClient_test.cpp
  RunnerModelRef_test.cpp
  HttpHealth_test.cpp
  HttpListener_test.cpp
  ListenerAcceptError_test.cpp
  HttpAiMessages_test.cpp
  AiDurability_test.cpp
  AiResourceRoutes_test.cpp
  AiMessageCrudRoutes_test.cpp
  HttpAiThreads_test.cpp
  AiThreadRoutes_test.cpp
  HttpAiLocalModelConfig_test.cpp
  HttpAiProviderCatalog_test.cpp
  HttpAiProviderCredentials_test.cpp
  AiNudgeRoutes_test.cpp
  NudgeService_test.cpp
  ThreadTitle_test.cpp
  AiRuntimeStatusRoutes_test.cpp
  HttpAiMessageLinks_test.cpp
  HttpAiRuns_test.cpp
  AiRunQueryRoutes_test.cpp
  HttpAiRunEvents_test.cpp
  PersonLookups_test.cpp
  CardCatchUp_test.cpp
  AiTagAssignments_test.cpp
  HttpAiRunnerPullEvents_test.cpp
  HttpAiRunnerPullRoutes_test.cpp
  AiRunnerRoutes_test.cpp
  HttpAiCapture_test.cpp
  AiMessageCaptureRoutes_test.cpp
  HttpAiComplete_test.cpp
  HttpResources_test.cpp
  PdfExtraction_test.cpp
  TranslationPreview_test.cpp
  LanguageDetection_test.cpp
  GoogleDriveOAuthRoutes_test.cpp
  HttpMcp_test.cpp
  HttpTrash_test.cpp
  TrashRoutes_test.cpp
  HttpRebuild_test.cpp
  RebuildGeneratedRoutes_test.cpp
  ReindexRoutes_test.cpp
  ProjectRoutes_test.cpp
  HttpFirstRun_test.cpp
  HomeLifecycle_test.cpp
  HttpOpenFlow_test.cpp
  HttpProjects_test.cpp
  HttpProjectRecoveryToken_test.cpp
  HttpProjectEncryptionCheck_test.cpp
  HttpProjectGitFailure_test.cpp
  HttpProjectGitTestRemote_test.cpp
  HttpProjectGitPush_test.cpp
  HttpBadJson_test.cpp
  HttpAuth_test.cpp
  StaticRoutes_test.cpp
  HttpRunner_test.cpp
  LocalModelRunner_test.cpp
  OwnedProcess_test.cpp
  PathDiscovery_test.cpp
  Session_test.cpp
  CloudQuota_test.cpp
  UploadTurns_test.cpp
  CloudConfig_test.cpp
  CloudClient_test.cpp
  LocalModelRouting_test.cpp
  ThreadCompaction_test.cpp
  HttpCards_test.cpp
  CardReferenceRoutes_test.cpp
  CardRoutes_test.cpp
  ProjectCardRoutes_test.cpp
  HistoryRoutes_test.cpp
  OpenApiExistingRoutesContract_test.cpp
  HttpSearch_test.cpp
  SearchRoutes_test.cpp
  HttpSearchDisabled_test.cpp
  HttpSearchFlow_test.cpp
  HttpSearchAiFlow_test.cpp
  Entrypoint_test.cpp
  FatalError_test.cpp
  Cli_test.cpp
  HolderCtl_test.cpp
  HolderCtlProvider_test.cpp
  HolderCtlSync_test.cpp
  HttpGitHub_test.cpp
  HttpHomeInvitations_test.cpp
  PythonInstall_test.cpp
  ScriptRunner_test.cpp
  HolderCtlDownload_test.cpp
  HolderCtlExport_test.cpp
  HolderCtlEnsure_test.cpp
  ActivityTracker_test.cpp
  ShownProject_test.cpp
  NewCommits_test.cpp
  DaemonIdleExit_test.cpp
  DetachedProcess_test.cpp
  MilestoneDateTime_test.cpp
  ProjectSyncWorker_test.cpp
  AiLocalModelConfigRepo_test.cpp
  RunnerRegistry_test.cpp
  Paths_test.cpp
  DatabaseRecovery_test.cpp
  DeviceConfigStore_test.cpp
  S3SigV4_test.cpp
  S3CompatibleProvider_test.cpp
  GoogleOAuth_test.cpp
  DriveApi_test.cpp
  GoogleDriveProvider_test.cpp
  GitHubClient_test.cpp
  GitHubSignIn_test.cpp
  GitHubSyncAsAccount_test.cpp
  GitHubContributors_test.cpp
  ../src/platform/LockFile.cpp
  ../src/app/Entrypoint.cpp
  ../src/app/FatalError.cpp
  ${HOLDER_COMMON_DIR}/src/platform/BaseDir.cpp
  ${HOLDER_COMMON_DIR}/src/platform/Paths.cpp
  ../src/platform/CertificateFile.cpp
  ../src/platform/DatabaseRecovery.cpp
  ../src/platform/ProjectFileRemoval.cpp
  ../src/platform/DeviceConfigStore.cpp
  ../src/platform/ServerInfo.cpp
  ../src/platform/Signal.cpp
  ../src/platform/ComputerName.cpp
  ../src/platform/ThreadPriority.cpp
  ../src/platform/TrustedCertificates.cpp
  ../src/core/SerialExecutor.cpp
  ../src/core/ConcurrencyProfilePolicy.cpp
  ../src/ai/AiNudgeRepo.cpp
  ../src/ai/AiThreadDurability.cpp
  ../src/ai/AiNudgeDurability.cpp
  ../src/ai/AiThreadStateDurability.cpp
  ../src/ai/FastModel.cpp
  ../src/ai/NudgeService.cpp
  ../src/ai/NudgeWording.cpp
  ../src/ai/Conversations.cpp
  ../src/ai/ThreadTitle.cpp
  ../src/ai/TitleText.cpp
  ../src/ai/AiLocalModelConfigRepo.cpp
  ../src/llm/LocalModelRunner.cpp
  ../src/llm/OwnedProcess.cpp
  ../src/llm/LocalRunnerClient.cpp
  ../src/llm/ExecutorRunnerClient.cpp
  ../src/llm/RunnerModelRef.cpp
  ../src/llm/RunnerRegistry.cpp
  ../src/api/HttpServer.cpp
  ../src/api/McpAssets.cpp
  ../src/api/McpCreation.cpp
  ../src/api/McpEndpoint.cpp
  ../src/api/ProjectLookups.cpp
  ../src/api/CardCatchUp.cpp
  ../src/api/GeneratedRoutes.cpp
  ../src/api/Health.cpp
  ../src/api/LocationRead.cpp
  ../src/api/LocationWrite.cpp
  ../src/api/AiMessageRead.cpp
  ../src/api/AiMessageWrite.cpp
  ../src/api/AiLocalModelConfig.cpp
  ../src/api/AiProviderCatalog.cpp
  ../src/api/AiRunnerRead.cpp
  ../src/api/AiRunnerWrite.cpp
  ../src/api/RunnerPull.cpp
  ../src/api/AssetImportRead.cpp
  ../src/api/AiRuns.cpp
  ../src/api/AiCardDecision.cpp
  ../src/api/AiPlanDecision.cpp
  ../src/api/AiAssignmentUndo.cpp
  ../src/api/AiTagAssignments.cpp
  ../src/api/AiStatus.cpp
  ../src/api/AiThreadRead.cpp
  ../src/api/AiThreadWrite.cpp
  ../src/api/AssetImportWrite.cpp
  ../src/api/ProviderCredentials.cpp
  ../src/api/ProviderSignIn.cpp
  ../src/api/GitHubSharing.cpp
  ../src/api/HomeInvitations.cpp
  ../src/api/ProviderSettings.cpp
  ../src/api/Listener.cpp
  ../src/api/AiNudges.cpp
  ../src/api/AssetContent.cpp
  ../src/api/ExtractionPreview.cpp
  ../src/api/TranslationPreviewJobs.cpp
  ../src/extraction/PdfText.cpp
  ../src/extraction/OcrLanguageSelection.cpp
  ../src/extraction/PdfExtractionWorker.cpp
  ../src/api/OcrPacks.cpp
  ../src/api/ScriptPythonRoutes.cpp
  ../src/scripts/PythonInstall.cpp
  ../src/scripts/ScriptRunner.cpp
  ../src/scripts/ScriptText.cpp
  ../src/scripts/Scripts.cpp
  ../src/api/ScriptRoutes.cpp
  ../src/api/support/VerifiedDownload.cpp
  ../src/translation/TranslationPreview.cpp
  ../src/translation/BackgroundPdfTranslation.cpp
  ../src/api/EventCursor.cpp
  ../src/api/Streams.cpp
  ../src/api/GoogleDriveOAuth.cpp
  ../src/api/routes/GoogleDriveOAuthRoutes.cpp
  ../src/api/routes/ai/runs/AiRunPostRoute.cpp
  ../src/api/routes/ai/runs/AiRunQueryRoutes.cpp
  ../src/api/routes/ai/runner/AiRunnerPullEventRoutes.cpp
  ../src/api/StaticFiles.cpp
  ../src/api/support/PathDiscovery.cpp
  ../src/platform/InstalledDataPath.cpp
  ../src/api/support/CloudConfig.cpp
  ../src/api/support/CloudClient.cpp
  ../src/api/support/CloudQuota.cpp
  ../src/api/support/ThreadCompaction.cpp
  ../src/api/support/LocalModelRouting.cpp
  ../src/api/support/AssetImportJobs.cpp
  ../src/api/support/UploadTurns.cpp
  ../src/api/support/StorageErrors.cpp
  ../src/api/support/StorageProviders.cpp
  ../src/api/support/RunEventStore.cpp
  ../src/api/support/EventJournal.cpp
  ../src/api/support/SseStream.cpp
  ../src/api/support/StreamServer.cpp
  ../src/api/support/ChangeFeed.cpp
  ../src/api/support/EventService.cpp
  ../src/api/Session.cpp
  ../src/git/ExecutorGitOps.cpp
  ../src/git/HelperRemoteGit.cpp
  ../src/sync/NewCommits.cpp
  ../src/sync/ProjectSyncWorker.cpp
  ../src/storage/S3SigV4.cpp
  ../src/storage/S3CompatibleProvider.cpp
  ../src/storage/google/GoogleOAuth.cpp
  ../src/storage/google/DriveApi.cpp
  ../src/storage/google/GoogleNetwork.cpp
  ../src/storage/google/GoogleDriveProvider.cpp
  ../src/github/GitHubTransport.cpp
  ../src/github/GitHubClient.cpp
  ../src/github/GitHubSignIn.cpp
  ../src/github/Contributors.cpp
  ../src/github/SignInCredentials.cpp
  ../src/home/DeviceInvitations.cpp
  ../src/app/Bootstrap.cpp
  ${HOLDER_CLI_DIR}/src/commands/MilestoneDateTime.cpp
  ${HOLDER_CLI_DIR}/src/commands/Common.cpp
  ${HOLDER_CLI_DIR}/src/commands/Download.cpp
  ${HOLDER_CLI_DIR}/src/commands/HttpStream.cpp
  ${HOLDER_CLI_DIR}/src/commands/Ensure.cpp
  ${HOLDER_COMMON_DIR}/src/platform/DetachedProcess.cpp
)
target_sources(holder_daemon_tests PRIVATE MosesBpe_test.cpp ../src/translation/MosesBpe.cpp
  IcuTextSegmenter_test.cpp ../src/text/IcuTextSegmenter.cpp)
target_link_libraries(holder_daemon_tests PRIVATE ICU::i18n ICU::uc LibArchive::LibArchive)
if(APPLE)
  target_link_libraries(holder_daemon_tests PRIVATE
    "-framework SystemConfiguration" "-framework CoreFoundation")
endif()
if(MSVC)
  set_property(SOURCE MosesBpe_test.cpp ../src/translation/MosesBpe.cpp IcuTextSegmenter_test.cpp
    APPEND PROPERTY COMPILE_OPTIONS /utf-8)
endif()
if(WIN32)
  foreach(program holder_daemon_tests lock_helper detached_process_helper) # as holderd has
    target_sources(${program} PRIVATE ../cmake/windows-utf8.manifest)
  endforeach()
endif()
target_include_directories(holder_daemon_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../src
  ${HOLDER_CLI_DIR}/src
  ${HOLDER_COMMON_DIR}/src
  ${HOLDER_GENERATED_INCLUDE_DIR}
)
target_include_directories(holder_daemon_tests SYSTEM PRIVATE "${HOLDER_POPPLER_CPP_INCLUDE_ROOT}")
if(MSVC)
  target_compile_options(holder_daemon_tests PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/WinEnvCompat.h")
  # As in ../CMakeLists.txt.
  set_property(SOURCE ../src/api/GeneratedRoutes.cpp APPEND PROPERTY COMPILE_OPTIONS /bigobj)
endif()

if(TARGET Catch2::Catch2)
  target_sources(holder_daemon_tests PRIVATE catch_main.cpp)
  target_link_libraries(holder_daemon_tests PRIVATE Catch2::Catch2)
elseif(TARGET Catch2::Catch2WithMain)
  target_link_libraries(holder_daemon_tests PRIVATE Catch2::Catch2WithMain)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # Tests locate source fixtures via __FILE__. Debian remaps that path to "."
  # for reproducibility; keep absolute paths in this unshipped test target.
  target_compile_options(holder_daemon_tests PRIVATE
    "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=${CMAKE_SOURCE_DIR}")
endif()

# The fmt false positives holderd skips on GCC 12 and 13 (see ../CMakeLists.txt).
target_compile_options(holder_daemon_tests PRIVATE ${HOLDER_GCC_FMT_FALSE_POSITIVE})

set_property(SOURCE DetachedProcess_test.cpp PROPERTY COMPILE_DEFINITIONS
  DETACHED_PROCESS_HELPER_PATH="$<TARGET_FILE:detached_process_helper>"
)

target_compile_definitions(holder_daemon_tests PRIVATE
  LOCK_HELPER_PATH="$<TARGET_FILE:lock_helper>"
  CARD_SERVER_API_VERSION="${HOLDER_DAEMON_API_VERSION}"
  CARD_SERVER_VERSION="${HOLDER_DAEMON_VERSION}"
  OPENAPI_YAML_PATH="${HOLDER_API_DIR}/openapi.yaml"
  OPENAPI_JSON_PATH="${HOLDER_API_DIR}/openapi.json"
  OPENAPI_YAML_PATH="${HOLDER_API_DIR}/openapi.yaml"
  SCHEMA_SQL_PATH="${HOLDER_CORE_SCHEMA}"
  DAEMON_AI_CATALOG_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../config/ai_catalog.yaml"
  HOLDER_BIN_PATH="$<TARGET_FILE:holderd>"
  HOLDER_CTL_PATH="$<TARGET_FILE:holderctl>"
)
add_dependencies(holder_daemon_tests holder_generated_dispatch_tests detached_process_helper lock_helper holderd holderctl holder-mcp holder_openapi_documents)

if(HOLDER_ENABLE_ENCRYPTED_GIT)
  target_compile_definitions(holder_daemon_tests PRIVATE
    HOLDER_ENABLE_ENCRYPTED_GIT=1
  )
else()
  target_compile_definitions(holder_daemon_tests PRIVATE HOLDER_ENABLE_ENCRYPTED_GIT=0)
endif()

target_link_libraries(holder_daemon_tests PRIVATE
  holder_chadjeopardy_auth
  holder_oauth_request
  holder_translation_text
  ${HOLDER_CORE_TARGET}
  ${HOLDER_POPPLER_CPP_TARGET}
  ${HOLDER_OCR_TARGETS}
  CURL::libcurl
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
target_include_directories(holder_daemon_tests SYSTEM PRIVATE "${HOLDER_JWT_CPP_SOURCE}/include")
if(WIN32)
  target_link_libraries(holder_daemon_tests PRIVATE Crypt32)
endif()
if(TARGET Boost::system)
  target_link_libraries(holder_daemon_tests PRIVATE Boost::system)
endif()
if(TARGET Boost::process)
  target_link_libraries(holder_daemon_tests PRIVATE Boost::process)
endif()

if(CARD_SERVER_ENABLE_LIBGIT2)
  target_link_libraries(holder_daemon_tests PRIVATE ${HOLDER_LIBGIT2_TARGET})
  target_compile_definitions(holder_daemon_tests PRIVATE CARD_SERVER_HAVE_LIBGIT2=1)
else()
  target_compile_definitions(holder_daemon_tests PRIVATE CARD_SERVER_HAVE_LIBGIT2=0)
endif()

if(TARGET PkgConfig::LIBSECRET)
  target_link_libraries(holder_daemon_tests PRIVATE PkgConfig::LIBSECRET)
  target_compile_definitions(holder_daemon_tests PRIVATE HOLDER_HAVE_LIBSECRET=1)
else()
  target_compile_definitions(holder_daemon_tests PRIVATE HOLDER_HAVE_LIBSECRET=0)
endif()
target_compile_definitions(holder_daemon_tests PRIVATE
  HOLDER_HAVE_MACOS_KEYCHAIN=${HOLDER_HAVE_MACOS_KEYCHAIN}
  HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER=${HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER}
)
if(HOLDER_HAVE_MACOS_KEYCHAIN)
  target_link_libraries(holder_daemon_tests PRIVATE
    "${HOLDER_SECURITY_FRAMEWORK}"
    "${HOLDER_COREFOUNDATION_FRAMEWORK}"
  )
endif()
if(HOLDER_HAVE_WINDOWS_CREDENTIAL_MANAGER)
  target_link_libraries(holder_daemon_tests PRIVATE Advapi32)
endif()

# catch_main.cpp gives each test process its own keystore and XDG directories.
# Do not set HOLDER_TEST_KEYSTORE_DIR here: discovered tests run concurrently and
# deterministic key IDs would make them write to the same key file.

holder_stage_windows_runtime(holder_daemon_tests)

if(HOLDER_CATCH_DISCOVER_TESTS AND COMMAND catch_discover_tests)
  catch_discover_tests(holder_daemon_tests
    PROPERTIES
      SKIP_RETURN_CODE 4
  )
  set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/daemon-test-timeouts.cmake")
elseif(HOLDER_TSAN_USE_SETARCH)
  find_program(SETARCH_EXECUTABLE setarch)
  if(SETARCH_EXECUTABLE)
    add_test(NAME holder_daemon_tests COMMAND ${SETARCH_EXECUTABLE} x86_64 -R $<TARGET_FILE:holder_daemon_tests>)
  else()
    message(WARNING "setarch not found; TSan test may fail before running tests")
    add_test(NAME holder_daemon_tests COMMAND holder_daemon_tests)
  endif()
else()
  add_test(NAME holder_daemon_tests COMMAND holder_daemon_tests)
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_test(NAME holder_mcp_stdio
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/mcp_bridge_smoke.py"
      $<TARGET_FILE:holderd> $<TARGET_FILE:holder-mcp>)
  set_tests_properties(holder_mcp_stdio PROPERTIES TIMEOUT 60)
endif()

# Wrapper tests use temporary repositories and mocked tools; no network or Home.
if(UNIX AND Python3_Interpreter_FOUND)
  add_test(NAME make_sh_sdk_selection
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/test_make.py")
endif()
