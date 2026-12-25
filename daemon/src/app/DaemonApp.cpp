#include "app/DaemonApp.h"
#include "core/ActivityTracker.h"

#include "ai/AiNudgeDurability.h"
#include "ai/AiProviderCredentialRecovery.h"
#include "ai/AiThreadDurability.h"
#include "ai/AiThreadStateDurability.h"
#include "api/HttpServer.h"
#include "api/TranslationPreviewJobs.h"
#include "api/support/CloudQuota.h"
#include "app/Bootstrap.h"
#include "app/RuntimeGuards.h"
#include "capi/Context.h"
#include "card/CardRepo.h"
#include "card/CardStore.h"
#include "card/TagExtractor.h"
#include "card/TagRepo.h"
#include "core/ConcurrencyProfilePolicy.h"
#include "git/GitOps.h"
#include "github/DeviceKeys.h"
#include "github/DeviceRequestMonitor.h"
#include "github/GitHubSharing.h"
#include "github/GitHubSignIn.h"
#include "github/SharingSettings.h"
#include "github/SignInCredentials.h"
#include "index/FtsIndexer.h"
#include "index/Reindexer.h"
#include "llm/LocalModelRunner.h"
#include "llm/LocalRunnerClient.h"
#include "llm/RunnerRegistry.h"
#include "platform/DatabaseRecovery.h"
#include "platform/Db.h"
#include "platform/DeviceConfigStore.h"
#include "platform/InstalledDataPath.h"
#include "platform/LockFile.h"
#include "platform/Migrations.h"
#include "platform/Paths.h"
#include "platform/ServerInfo.h"
#include "platform/Signal.h"
#include "privacy/SecretStore.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/StartupRecovery.h"
#include "sync/ProjectSyncWorker.h"
#include "text/IcuTextSegmenter.h"
#include "translation/NativeTranslationPacks.h"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifndef CARD_SERVER_VERSION
#define CARD_SERVER_VERSION "0.0.0"
#endif
#ifndef CARD_SERVER_API_VERSION
#define CARD_SERVER_API_VERSION "0.0"
#endif

namespace holder::app {
namespace {

void print_usage(std::ostream& out) {
  out << "Usage: holderd [--help] [--version] [--bind <addr>] [--port <port>] "
         "[--idle-exit <seconds>] [--reindex] [--rebuild-database [--dry-run]]\n"
         "\n"
         "  --idle-exit <seconds>  Exit after this many seconds with no requests, open event\n"
         "                         streams or background work. Off by default.\n"
         "  Set HOLDER_MCP_PROJECT and HOLDER_MCP_TOKEN to enable local read-only MCP.\n"
         "  Set HOLDER_MCP_USE_DAEMON_AUTH=1 with HOLDER_MCP_PROJECT for owner access.\n";
} // LCOV_EXCL_LINE: function cleanup after the covered startup validation throw.

std::filesystem::path find_schema_sql() {
  namespace fs = std::filesystem;

  // Dev-friendly: run from repo root
  fs::path p1 = fs::current_path() / "schema" / "schema.sql";
  if (fs::exists(p1)) return p1;

  // Or if run from build/ directory
  fs::path p2 = fs::current_path().parent_path() / "schema" / "schema.sql";
  if (fs::exists(p2)) return p2;

  // Or if run from the daemon source tree with its bundled holder-core dependency.
  fs::path p3 = fs::current_path() / "submodules" / "holder-core" / "schema" / "schema.sql";
  if (fs::exists(p3)) return p3;

  // Support the sibling holder-core layout used for local development.
  fs::path p4 = fs::current_path().parent_path() / "holder-core" / "schema" / "schema.sql";
  if (fs::exists(p4)) return p4;

  if (auto installed = holder::core::installed_data_path("schema/schema.sql")) // LCOV_EXCL_LINE
    return installed.value(); // LCOV_EXCL_LINE

  throw std::runtime_error("Cannot find schema/schema.sql from current directory."
  ); // LCOV_EXCL_LINE
} // LCOV_EXCL_LINE: schema lookup cleanup after the covered startup validation throw.

void backfill_card_tags(holder::platform::Db& db, holder::card::CardStore& card_store) {
  holder::project::ProjectRepo project_repo(db);
  holder::card::CardRepo card_repo(db);
  holder::card::TagRepo tag_repo(db);
  std::size_t indexed_cards = 0;
  std::size_t indexed_tags = 0;

  for (const auto& project : project_repo.list()) {
    for (const auto& card : card_repo.list_all(project.project_id)) {
      if (card.deleted_at.has_value()) continue;

      try {
        const auto text = card_store.get_text(card);
        // LCOV_EXCL_START: requires the card file to disappear after the projection scan.
        if (!text.has_value()) {
          spdlog::warn("Skipping tag backfill for card with missing content: {}", card.card_id);
          continue;
        }
        // LCOV_EXCL_STOP
        const auto tags = holder::core::card_tags(text->tags, text->content);
        tag_repo.set_tags_for_card(project.project_id, card.card_id, tags, card.updated_at);
        ++indexed_cards;
        indexed_tags += tags.size();
        // LCOV_EXCL_START: individual storage failures are logged so startup can continue.
      } catch (const std::exception& ex) {
        spdlog::warn("Skipping tag backfill for card {}: {}", card.card_id, ex.what());
      }
      // LCOV_EXCL_STOP
    }
  }

  spdlog::info("Tag index backfill complete: {} cards, {} tags.", indexed_cards, indexed_tags);
}

void backfill_project_manifests(holder::platform::Db& db) {
  holder::project::ProjectRepo projects(db);
  for (const auto& project : projects.list()) {
    holder::git::RealGitOps git;
    auto operation = git.lock_operation(project.root_path);
    if (std::filesystem::exists(
            std::filesystem::path(project.root_path) / holder::project::kPendingRecoveryPath
        ) ||
        holder::project::has_project_manifest(project.root_path))
      continue;
    holder::project::write_project_manifest(git, project);
    git.commit("Add durable project metadata");
    spdlog::info("Added durable project metadata: {}", project.root_path);
  }
}

// What the device request monitor works with. It runs on its own thread, so it opens the database
// itself each time, as the sync worker does.
// Keeps a daemon that is stopping from waiting for several more answers from GitHub.
std::function<void()> stop_with_daemon(const holder::core::SignalHandler& signals) {
  return [&signals] {
    if (signals.is_requested())
      throw holder::github::GitHubError(
          holder::github::ErrorKind::Offline,
          "the daemon is stopping"
      );
  };
}

holder::github::DeviceRequestMonitorOptions device_request_options(
    const std::filesystem::path& db_path,
    holder::github::GitHubSignIn& sign_in,
    const holder::core::SignalHandler& signals
) {
  holder::github::DeviceRequestMonitorOptions options;
  options.client = [&sign_in, &signals] {
    return sign_in.client(stop_with_daemon(signals));
  };
  options.projects = [db_path] {
    holder::platform::Db db;
    db.open(db_path, holder::platform::DbOpen::ExistingOnly);
    std::vector<holder::github::SharedProject> shared;
    for (const auto& project : holder::project::ProjectRepo(db).list())
      if (project.git_remote_url) shared.push_back({project.project_id, *project.git_remote_url});
    return shared;
  };
  options.record = [db_path](
                       const std::string& project_id,
                       const holder::contract::ProjectDevice& device,
                       std::optional<long long> replaced_key_id
                   ) {
    holder::platform::Db db;
    db.open(db_path, holder::platform::DbOpen::ExistingOnly);
    holder::index::FtsIndexer fts(db);
    holder_context context(db, fts);
    (void)holder::contract::record_project_device(context, project_id, device);
    if (!replaced_key_id) return;
    try {
      holder::contract::remove_project_device(context, project_id, *replaced_key_id);
    } catch (const holder::contract::NotFound&) {
      // The key it replaced was never recorded.
    } catch (const std::exception& error) {
      spdlog::warn("couldn't remove the record of a replaced device key: {}", error.what());
    }
  };
  options.records = [db_path](const std::string& project_id) {
    const auto with_project = [db_path](const auto& use) {
      holder::platform::Db db;
      db.open(db_path, holder::platform::DbOpen::ExistingOnly);
      holder::index::FtsIndexer fts(db);
      holder_context context(db, fts);
      return use(context);
    };
    return holder::github::DeviceRecords{
        [=] {
          return with_project([&](holder_context& context) {
            return holder::contract::list_project_devices(context, project_id);
          });
        },
        [=](long long deploy_key_id) {
          with_project([&](holder_context& context) {
            holder::contract::remove_project_device(context, project_id, deploy_key_id);
          });
        },
    };
  };
  return options;
}

} // namespace

int run_daemon(int argc, char* argv[]) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--version") {
      std::cout << "holderd " << CARD_SERVER_VERSION << "\n";
      return 0;
    }
    if (arg == "--help" || arg == "-h") {
      print_usage(std::cout);
      return 0;
    }
  }

  auto paths = holder::core::Paths::resolve("holder");
  paths.ensure_dirs();

  const auto log_path = paths.log_dir() / "server.log";
  auto stdout_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
  auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(log_path.string(), true);
  auto logger =
      std::make_shared<spdlog::logger>("holder", spdlog::sinks_init_list{stdout_sink, file_sink});
  spdlog::set_default_logger(logger);
  const char* log_pattern = "[%Y-%m-%d %H:%M:%S.%e] [%l] %v";
  spdlog::set_pattern(log_pattern);

  auto console_logger =
      std::make_shared<spdlog::logger>("holder_console", spdlog::sinks_init_list{stdout_sink});
  console_logger->set_pattern(log_pattern);
  spdlog::flush_on(spdlog::level::info);

  spdlog::info("holder starting…");
  // Core divides text with ICU's dictionaries from here on, not its own fallback.
  holder::contract::register_text_segmenter(holder::text::make_icu_text_segmenter());
  spdlog::info("data_dir:   {}", paths.data_dir.string());
  spdlog::info("db_path:    {}", paths.db_path().string());
  spdlog::info("log_path:   {}", log_path.string());

  std::string bind = "127.0.0.1";
  unsigned short port = 11499;
  int idle_exit_seconds = 0;
  bool reindex_only = false;
  bool rebuild_database_only = false;
  bool rebuild_dry_run = false;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--bind" && i + 1 < argc) {
      bind = argv[++i];
    } else if (arg == "--port" && i + 1 < argc) {
      try {
        const int parsed = std::stoi(argv[++i]);
        if (parsed < 0 || parsed > 65535) {
          spdlog::error("Invalid --port value: {}", parsed);
          return 2;
        }
        port = static_cast<unsigned short>(parsed);
      } catch (const std::exception& ex) {
        spdlog::error("Invalid --port value: {} ({})", argv[i], ex.what());
        return 2;
      }
    } else if (arg == "--idle-exit" && i + 1 < argc) {
      try {
        const int parsed = std::stoi(argv[++i]);
        if (parsed < 1 || parsed > 86400) {
          spdlog::error("Invalid --idle-exit value: {} (use 1 to 86400 seconds)", parsed);
          return 2;
        }
        idle_exit_seconds = parsed;
      } catch (const std::exception& ex) {
        spdlog::error("Invalid --idle-exit value: {} ({})", argv[i], ex.what());
        return 2;
      }
    } else if (arg == "--help" || arg == "-h") {
      print_usage(std::cout); // LCOV_EXCL_LINE: handled by the pre-logging argument pass.
      return 0; // LCOV_EXCL_LINE
    } else if (arg == "--reindex") {
      reindex_only = true;
    } else if (arg == "--rebuild-database") {
      rebuild_database_only = true;
    } else if (arg == "--dry-run") {
      rebuild_dry_run = true;
    } else {
      spdlog::error("Unknown argument: {}", arg);
      return 2;
    }
  }

  std::optional<holder::api::mcp::Access> mcp_access;
  const auto* mcp_project = std::getenv("HOLDER_MCP_PROJECT");
  const auto* mcp_token = std::getenv("HOLDER_MCP_TOKEN");
  const auto* mcp_owner = std::getenv("HOLDER_MCP_USE_DAEMON_AUTH");
  const std::string_view owner_mode = mcp_owner ? mcp_owner : "0";
  if (owner_mode != "0" && owner_mode != "1") {
    spdlog::error("HOLDER_MCP_USE_DAEMON_AUTH must be 0 or 1.");
    return 2;
  }
  const bool use_daemon_auth = owner_mode == "1";
  if (mcp_project || mcp_token || use_daemon_auth) {
    if (!mcp_project || !*mcp_project) {
      spdlog::error("MCP requires HOLDER_MCP_PROJECT.");
      return 2;
    }
    constexpr std::string_view token_chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-";
    const std::string_view token = mcp_token ? mcp_token : "";
    const auto* mcp_writes = std::getenv("HOLDER_MCP_ALLOW_WRITES");
    const std::string_view writes = mcp_writes ? mcp_writes : "";
    if (use_daemon_auth) {
      if (mcp_token || mcp_writes) {
        spdlog::error("HOLDER_MCP_USE_DAEMON_AUTH=1 requires HOLDER_MCP_TOKEN and "
                      "HOLDER_MCP_ALLOW_WRITES to be unset.");
        return 2;
      }
    } else {
      if (token.size() < 32 || token.size() > 128 ||
          token.find_first_not_of(token_chars) != std::string_view::npos) {
        spdlog::error("MCP requires a 32 to 128 character base64url HOLDER_MCP_TOKEN.");
        return 2;
      }
      if (mcp_writes && writes != "0" && writes != "1" && writes != "full") {
        spdlog::error("HOLDER_MCP_ALLOW_WRITES must be 0, 1, or full.");
        return 2;
      }
    }
    const auto* configured_agent = std::getenv("HOLDER_MCP_AGENT_NAME");
    const std::string_view agent = configured_agent ? configured_agent : "local-agent";
    if (agent.empty() || agent.size() > 64 ||
        agent.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-"
        ) != std::string_view::npos) {
      spdlog::error("HOLDER_MCP_AGENT_NAME must be a 1 to 64 character agent label.");
      return 2;
    }
    mcp_access = holder::api::mcp::Access{
        std::string(token),
        mcp_project,
        CARD_SERVER_VERSION,
        use_daemon_auth || writes == "1" || writes == "full",
        std::string(agent),
        use_daemon_auth || writes == "full"
    };
  }

  holder::core::SignalHandler signals;

  holder::core::LockFile lock(paths.lock_path());
  if (!lock.try_acquire()) {
    spdlog::error(
        "Another holder instance appears to be running (lock busy: {}).",
        paths.lock_path().string()
    );
    return 2;
  }

  const auto schema_path = find_schema_sql();
  auto secret_store = holder::privacy::make_default_secret_store(paths.server_dir());
  if (rebuild_database_only) {
    const auto report =
        holder::core::rebuild_database(paths, schema_path, *secret_store, rebuild_dry_run);
    std::cout << report.to_json() << '\n';
    spdlog::shutdown();
    return 0;
  }
  if (rebuild_dry_run) {
    spdlog::error("--dry-run requires --rebuild-database");
    return 2;
  }

  const auto startup_health = holder::core::inspect_database_health(paths.db_path());
  // LCOV_EXCL_START: requires a filesystem I/O fault during the startup health probe.
  if (startup_health.health == holder::core::DatabaseHealth::IoError) {
    throw std::runtime_error("database I/O failure: " + startup_health.detail);
  }
  // LCOV_EXCL_STOP
  if (startup_health.health == holder::core::DatabaseHealth::Missing ||
      startup_health.health == holder::core::DatabaseHealth::Corrupt) {
    spdlog::warn(
        "Database health is {}; rebuilding the local projection before startup.",
        startup_health.health == holder::core::DatabaseHealth::Missing ? "missing" : "corrupt"
    );
    const auto report = holder::core::rebuild_database(paths, schema_path, *secret_store, false);
    spdlog::info("Database reconstruction completed: {}", report.to_json());
  }

  const bool database_existed = std::filesystem::exists(paths.db_path());
  holder::platform::Db db;
  db.open(paths.db_path());

  holder::platform::Migrations::ensure_schema(db, schema_path);
  const bool schema_migrated = holder::platform::Migrations::migrate_to_latest(db);
  holder::platform::Migrations::ensure_schema_version(
      db,
      holder::platform::Migrations::latest_schema_version
  );
  holder::core::initialize_device_config(db, paths.device_config_path());
  holder::api::support::initialize_cloud_usage_ledger(db, paths.cloud_usage_ledger_path());
  holder::index::FtsIndexer fts(db);

  holder::project::ProjectRepo project_repo(db);
  holder::app::recover_existing_projects(db, &fts, paths, !database_existed);
  holder::ai::recover_ai_provider_credentials_from_secret_store(db, *secret_store);
  holder::app::bootstrap_default_home_project(db, &fts);
  backfill_project_manifests(db);
  const auto thread_manifests_added = holder::ai::backfill_ai_thread_manifests(db);
  // LCOV_EXCL_START: logging-only startup branch; backfill behavior is tested at its owner.
  if (thread_manifests_added > 0) {
    spdlog::info("Added durable metadata for {} AI threads.", thread_manifests_added);
  }
  // LCOV_EXCL_STOP
  const auto thread_states_added = holder::ai::backfill_thread_compaction_states(db);
  // LCOV_EXCL_START: logging-only startup branch; backfill behavior is tested at its owner.
  if (thread_states_added > 0) {
    spdlog::info("Added durable state for {} AI threads.", thread_states_added);
  }
  // LCOV_EXCL_STOP
  const auto nudge_dismissals_added = holder::ai::backfill_nudge_dismissals(db);
  // LCOV_EXCL_START: logging-only startup branch; backfill behavior is tested at its owner.
  if (nudge_dismissals_added > 0) {
    spdlog::info("Added durable tombstones for {} dismissed AI nudges.", nudge_dismissals_added);
  }
  // LCOV_EXCL_STOP
  holder::core::ProjectRegistry(paths.project_registry_path()).remember(project_repo.list());
  try {
    holder::core::audit_durable_database_ownership(db, paths);
    holder::core::mark_database_rebuild_ready(paths);
  } // LCOV_EXCL_START: startup only logs an audit failure; failure behavior is tested at the owner.
  catch (const std::exception& ex) {
    spdlog::warn("Database rebuild readiness audit is incomplete: {}", ex.what());
  }
  // LCOV_EXCL_STOP

  holder::core::ServerInfo info;
  info.started_at = std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::system_clock::now().time_since_epoch()
  )
                        .count();
  info.api_version = CARD_SERVER_API_VERSION;
  info.server_version = CARD_SERVER_VERSION;
  info.auth_token = holder::core::generate_auth_token();
  if (use_daemon_auth) {
    mcp_access->token = info.auth_token;
  }
  info.idle_exit_seconds = idle_exit_seconds;

  spdlog::info("holder boot complete.");

  holder::card::CardStore card_store(db, &fts);
  if (schema_migrated) {
    spdlog::info("Rebuilding the tag index after schema migration...");
    backfill_card_tags(db, card_store);
  }
  if (reindex_only) {
    spdlog::info("Running full reindex...");
    holder::index::Reindexer reindexer(db);
    reindexer.run();
    spdlog::info("Reindex complete.");
    spdlog::shutdown();
    return 0;
  }
  holder::llm::LocalModelRunner runner;
  runner.start_background_probe();
  holder::llm::LocalRunnerClient local_runner_client(&runner);
  local_runner_client.start_background_probe();
  holder::llm::RunnerRegistry runner_registry(&db, &local_runner_client);
  const CasteResult machine_caste = detect_caste();
  const auto concurrency = holder::core::concurrency_profile_for_caste(machine_caste.caste);
  spdlog::info("machine caste: {} ({})", caste_name(machine_caste.caste), machine_caste.reason);
  spdlog::info(
      "listener concurrency: io={}, ingress={}, save={}, general={}, writer={}",
      concurrency.io_threads,
      concurrency.ingress_workers,
      concurrency.save_workers,
      concurrency.general_workers,
      concurrency.writer_workers
  );
  auto translation_jobs = holder::translation::make_native_translation_jobs(paths.data_dir);
  // Before the server, whose routes use it, so that it outlives them.
  holder::github::GitHubSignIn github_sign_in(*secret_store);
  holder::github::SharingSettings sharing_settings(paths.server_dir() / "github-sharing.json");
  holder::github::DeviceRequestMonitor device_requests(
      sharing_settings,
      device_request_options(paths.db_path(), github_sign_in, signals)
  );
  holder::github::DeviceKeys device_keys(
      *secret_store,
      paths.server_dir() / "github-device-keys.json"
  );
  holder::github::GitHubSharing github_sharing{
      github_sign_in,
      sharing_settings,
      device_requests,
      device_keys,
      stop_with_daemon(signals),
  };
  holder::api::HttpServer server(
      bind,
      port,
      db,
      info.auth_token,
      &card_store,
      &fts,
      nullptr,
      &runner_registry,
      concurrency,
      std::move(mcp_access),
      translation_jobs.get(),
      &github_sharing
  );
  const auto bound = server.start();

  holder::sync::ProjectSyncWorker sync_worker(paths.db_path(), {}, [&github_sharing] {
    return holder::github::sign_in_credentials(
        github_sharing.sign_in,
        github_sharing.keys.credentials()
    );
  });
  std::thread sync_worker_thread([&sync_worker, &signals]() { // LCOV_EXCL_LINE
    sync_worker.run(signals);
  });
  SyncThreadGuard sync_thread(signals, std::move(sync_worker_thread));

  std::thread device_requests_thread([&device_requests, &signals]() { // LCOV_EXCL_LINE
    device_requests.run(signals);
  });
  SyncThreadGuard device_requests_guard(signals, std::move(device_requests_thread));

  info.pid = holder::core::current_pid();
  info.bind = bound.bind;
  info.port = bound.port;
  holder::core::write_server_info(paths.info_path(), info);
  spdlog::info("listening on {}:{}", info.bind, info.port);
  spdlog::info("docs available at http://{}:{}/docs", info.bind, info.port);
  console_logger->info(
      "docs available at http://{}:{}/docs (auth token: {})",
      info.bind,
      info.port,
      info.auth_token
  );

  std::atomic<bool> database_health_failure{false};
  std::atomic<bool> database_health_stop_requested{false};
  std::thread database_health_monitor_thread([&]() { // LCOV_EXCL_LINE: thread entry cleanup line.
    while (!database_health_stop_requested.load() && !signals.is_requested()) {
      for (int tenth_seconds = 0;
           tenth_seconds < 50 && !database_health_stop_requested.load() && !signals.is_requested();
           ++tenth_seconds) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
      if (database_health_stop_requested.load() || signals.is_requested()) break;
      const auto health = holder::core::inspect_database_health(paths.db_path());
      if (health.health == holder::core::DatabaseHealth::Healthy) continue;
      database_health_failure.store(true);
      if (health.health == holder::core::DatabaseHealth::Corrupt) {
        spdlog::critical(
            "SQLite corruption detected during runtime; stopping all work so the database can "
            "be quarantined and rebuilt on the next start: {}",
            health.detail
        );
      } else {
        spdlog::critical(
            "SQLite health check failed during runtime; stopping without classifying the "
            "failure as corruption: {}",
            health.detail
        );
      }
      signals.request_stop();
      server.stop();
      break;
    }
  });
  StopFlagThreadGuard database_health_monitor(
      database_health_stop_requested,
      std::move(database_health_monitor_thread)
  );

  // With --idle-exit the daemon stops itself once nothing needs it: no request or background
  // work in progress, no open event stream, and nothing has happened for the quiet period.
  // Starting the clock now gives the process that started us time to connect.
  std::atomic<bool> idle_monitor_stop_requested{false};
  std::thread idle_monitor_thread;
  if (idle_exit_seconds > 0) {
    spdlog::info(
        "idle exit enabled: stopping after {} seconds without activity.",
        idle_exit_seconds
    );
    holder::core::activity().touch();
    idle_monitor_thread = std::thread([&]() { // LCOV_EXCL_LINE: thread entry cleanup line.
      const auto quiet = std::chrono::seconds(idle_exit_seconds);
      std::size_t previous_streams = 0;
      while (!idle_monitor_stop_requested.load() && !signals.is_requested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (idle_monitor_stop_requested.load() || signals.is_requested()) break;
        const auto open_streams = server.open_stream_count();
        // A client leaving counts as activity, so one that reconnects its stream (after a
        // network blip, say) still finds the daemon there for a full quiet period.
        if (open_streams < previous_streams) holder::core::activity().touch();
        previous_streams = open_streams;
        if (!holder::core::activity().idle(quiet, open_streams)) continue;

        // Anything committed but not yet pushed goes out before the daemon stops. The push is
        // not counted as activity, so if nothing used the daemon in the meantime it stops
        // right after, and if something did, it carries on.
        try {
          sync_worker.run_final_push();
        } catch (const std::exception& ex) {
          spdlog::warn("final push before exiting failed: {}", ex.what());
        }
        if (!holder::core::activity().idle(quiet, server.open_stream_count())) continue;

        if (holder::core::activity().goodbye_pending()) {
          spdlog::info(
              "a client said goodbye and nothing has happened since; exiting without waiting "
              "the full {} seconds.",
              idle_exit_seconds
          );
        } else {
          spdlog::info(
              "idle for {} seconds with no requests, event streams or background work; exiting.",
              idle_exit_seconds
          );
        }
        signals.request_stop();
        server.stop();
        break;
      }
    });
  }
  StopFlagThreadGuard idle_monitor(idle_monitor_stop_requested, std::move(idle_monitor_thread));

  server.run(signals);
  if (translation_jobs) translation_jobs->stop();
  idle_monitor.stop_and_join();
  database_health_monitor.stop_and_join();
  const bool shutdown_signal_received = signals.is_requested();
  runner.stop();
  sync_thread.stop_and_join();
  device_requests_guard.stop_and_join();

  if (shutdown_signal_received) {
    spdlog::info("shutdown signal received: {}", holder::core::signal_name(signals.last_signal()));
  }
  spdlog::info("holder shutdown complete."); // LCOV_EXCL_LINE
  spdlog::shutdown(); // LCOV_EXCL_LINE
  return database_health_failure.load() ? 3 : 0; // LCOV_EXCL_LINE
}

} // namespace holder::app
