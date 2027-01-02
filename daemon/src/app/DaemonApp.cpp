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
#include "card/MilestoneRepo.h"
#include "card/TagExtractor.h"
#include "card/TagRepo.h"
#include "core/ConcurrencyProfilePolicy.h"
#include "core/ShownProject.h"
#include "git/CommitAuthor.h"
#include "git/GitHelper.h"
#include "git/GitOps.h"
#include "git/HelperRemoteGit.h"
#include "git/RemoteGit.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "github/GitHubSharing.h"
#include "github/GitHubSignIn.h"
#include "github/SignInCredentials.h"
#include "home/DeviceInvitations.h"
#include "index/FtsIndexer.h"
#include "index/Reindexer.h"
#include "llm/LocalModelRunner.h"
#include "llm/LocalRunnerClient.h"
#include "llm/RunnerRegistry.h"
#include "platform/CertificateFile.h"
#include "platform/DatabaseRecovery.h"
#include "platform/Db.h"
#include "platform/DeviceConfigStore.h"
#include "platform/InstalledDataPath.h"
#include "platform/LockFile.h"
#include "platform/Migrations.h"
#include "platform/Paths.h"
#include "platform/ServerInfo.h"
#include "platform/Signal.h"
#include "privacy/PrivacyError.h"
#include "privacy/SecretStore.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRegistry.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "project/StartupRecovery.h"
#include "scripts/Scripts.h"
#include "sync/ProjectSyncWorker.h"
#include "sync/UnreadProject.h"
#include "text/IcuTextSegmenter.h"
#include "translation/NativeTranslationPacks.h"

#include <boost/asio/ip/address.hpp>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <algorithm>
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
         "  Local MCP defaults to read-only with daemon authentication on loopback.\n"
         "  Set HOLDER_MCP_USE_DAEMON_AUTH=0 to disable it, or configure a project grant\n"
         "  with HOLDER_MCP_PROJECT and HOLDER_MCP_TOKEN.\n"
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

// Whether the database says something else about a card's milestones than its file does.
bool milestones_differ(
    const std::vector<holder::model::Milestone>& in_file,
    const std::vector<holder::model::Milestone>& in_database
) {
  return std::ranges::any_of(in_file, [&](const auto& milestone) {
    const auto found = std::ranges::find(
        in_database,
        milestone.milestone_id,
        &holder::model::Milestone::milestone_id
    );
    return found == in_database.end() || found->outcome != milestone.outcome ||
           found->people != milestone.people;
  });
}

// Has a project read again once its key is back, so that what the older database lacked isn't
// missed for good.
void leave_unread(const holder::model::Project& project) {
  try {
    holder::project::mark_unread(project.root_path);
    // LCOV_EXCL_START: a project that can't be marked is logged so startup can continue.
  } catch (const std::exception& ex) {
    spdlog::warn("Can't mark project {} as unread: {}", project.project_id, ex.what());
  }
  // LCOV_EXCL_STOP
}

// Reads what a schema change added from the cards' files.
void backfill_cards(
    holder::platform::Db& db,
    holder::index::FtsIndexer& fts,
    holder::card::CardStore& card_store
) {
  holder::project::ProjectRepo project_repo(db);
  holder::card::CardRepo card_repo(db);
  holder::card::TagRepo tag_repo(db);
  holder::card::MilestoneRepo milestone_repo(db);
  std::size_t indexed_cards = 0;
  std::size_t indexed_tags = 0;

  for (const auto& project : project_repo.list()) {
    // It is read in full once its key is back.
    if (holder::project::is_unread(project.root_path)) continue;
    bool out_of_date = false;
    for (const auto& card : card_repo.list_all(project.project_id)) {
      try {
        const auto text = card_store.get_text(card);
        // LCOV_EXCL_START: requires the card file to disappear after the projection scan.
        if (!text.has_value()) {
          spdlog::warn("Skipping tag backfill for card with missing content: {}", card.card_id);
          continue;
        }
        // LCOV_EXCL_STOP
        if (text->card_type != card.card_type) out_of_date = true;
        if (card.deleted_at) continue;
        if (milestones_differ(
                text->milestones,
                milestone_repo.list_for_card(project.project_id, card.card_id)
            ))
          out_of_date = true;
        const auto tags = holder::core::card_tags(text->card_type, text->tags, text->content);
        tag_repo.set_tags_for_card(project.project_id, card.card_id, tags, card.updated_at);
        ++indexed_cards;
        indexed_tags += tags.size();
      } catch (const holder::privacy::PrivacyError& error) {
        spdlog::warn("Skipping tag backfill for card {}: {}", card.card_id, error.what());
        if (error.code() != holder::privacy::PrivacyErrorCode::KeyMaterialMissing &&
            error.code() != holder::privacy::PrivacyErrorCode::KeyringUnavailable)
          continue;
        // Its other cards need the same key, and each try can ask the person to unlock the keyring.
        leave_unread(project);
        out_of_date = false;
        break;
        // LCOV_EXCL_START: individual storage failures are logged so startup can continue.
      } catch (const std::exception& ex) {
        spdlog::warn("Skipping tag backfill for card {}: {}", card.card_id, ex.what());
      }
      // LCOV_EXCL_STOP
    }
    if (!out_of_date) continue;
    // A newer Holder synced card types, or people and outcomes of milestones, that the older one
    // here had nowhere to keep.
    try {
      holder::store::Rebuilder(db, &fts).rebuild_project(project);
      // LCOV_EXCL_START: a project that can't be rebuilt is logged so startup can continue.
    } catch (const std::exception& ex) {
      spdlog::warn("Can't rebuild project {} after the update: {}", project.project_id, ex.what());
    }
    // LCOV_EXCL_STOP
  }

  spdlog::info("Tag index backfill complete: {} cards, {} tags.", indexed_cards, indexed_tags);
}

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

} // namespace

int run_daemon(int argc, char* argv[]) {
  // Before anything of the daemon's own: this shares its data with the one that started it.
  if (argc == 2 && std::string_view(argv[1]) == holder::git::kGitHelperArgument)
    return holder::git::run_git_helper();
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

  holder::platform::use_system_certificate_file();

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
  holder::core::survive_broken_pipes();

  holder::core::LockFile lock(paths.lock_path());
  if (!lock.try_acquire()) {
    spdlog::error(
        "Another holder instance appears to be running (lock busy: {}).",
        paths.lock_path().string()
    );
    // holderctl ensure waits for the other one instead of reporting a failure.
    return 75;
  }

  const auto schema_path = find_schema_sql();
  auto secret_store = holder::privacy::make_default_secret_store(paths.server_dir());
  if (rebuild_database_only) {
    const auto report =
        holder::core::rebuild_database(paths, schema_path, *secret_store, rebuild_dry_run);
    std::cout << report.to_json() << '\n';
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
  const bool rebuilt = startup_health.health == holder::core::DatabaseHealth::Missing ||
                       startup_health.health == holder::core::DatabaseHealth::Corrupt;
  if (rebuilt) {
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
  const auto unread_projects = holder::app::unread_projects(db);
  // A rebuild has just tried them, and each try can ask the person to unlock the keyring.
  if (!rebuilt) holder::sync::read_unread_projects(db, &fts);
  holder::app::recover_existing_projects(db, &fts, paths, !database_existed);
  holder::ai::recover_ai_provider_credentials_from_secret_store(db, *secret_store);
  holder::app::finish_merging_home(db, fts, paths, *secret_store);
  holder::app::bootstrap_default_home_project(db, &fts);
  // Home may have brought back a key too.
  holder::app::restore_ai_state_of_projects_read(db, unread_projects);
  holder::app::backfill_project_manifests(db);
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
  } else if (!mcp_access && !mcp_owner && boost::asio::ip::make_address(bind).is_loopback()) {
    info.mcp_read_only = true;
    // Only the local REST credential can select a project. Delegated grants stay fixed.
    mcp_access = holder::api::mcp::Access{
        .token = info.auth_token,
        .project_id = {},
        .server_version = CARD_SERVER_VERSION,
        .select_project = true
    };
  }
  info.idle_exit_seconds = idle_exit_seconds;

  spdlog::info("holder boot complete.");

  holder::card::CardStore card_store(db, &fts);
  if (schema_migrated) {
    spdlog::info("Rebuilding the tag index after schema migration...");
    backfill_cards(db, fts, card_store);
  }
  if (reindex_only) {
    spdlog::info("Running full reindex...");
    holder::index::Reindexer reindexer(db);
    reindexer.run();
    spdlog::info("Reindex complete.");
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
      "listener concurrency: io={}, ingress={}, save={}, general={} (background up to {}), "
      "sync={}, model={}, writer={}",
      concurrency.io_threads,
      concurrency.ingress_workers,
      concurrency.save_workers,
      concurrency.general_workers,
      concurrency.background_limit,
      concurrency.sync_workers,
      concurrency.model_workers,
      concurrency.writer_workers
  );
  auto translation_jobs = holder::translation::make_native_translation_jobs(paths.data_dir);
  holder::scripts::Scripts scripts(
      paths.data_dir,
      std::make_unique<holder::scripts::PythonInstall>(paths.data_dir / "script-python")
  );
  // Before the server, whose routes use it, so that it outlives them.
  holder::github::GitHubSignIn github_sign_in(*secret_store);
  holder::github::GitHubSharing github_sharing{github_sign_in, stop_with_daemon(signals)};
  const holder::git::CommitAuthorScope commit_author([&github_sign_in](const std::string& remote) {
    return holder::github::signed_in_author(github_sign_in, remote);
  });
  // Before everything that syncs, so that it outlives them.
  const holder::git::RemoteGitScope remote_git(holder::git::helper_remote_git({
      .stopping =
          [&signals] {
            return signals.is_requested();
          },
  }));
  holder::home::DeviceInvitations device_invitations(holder::home::DeviceInvitationOptions{
      .db_path = paths.db_path(),
      .folder = paths.cache_dir / "add-device",
      .credentials =
          [&github_sharing] {
            return holder::github::sign_in_credentials(
                github_sharing.sign_in,
                std::make_shared<holder::git::SshAgentAndFileCredentialProvider>()
            );
          },
  });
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
      &github_sharing,
      &device_invitations,
      &scripts
  );
  const auto bound = server.start();

  holder::sync::ProjectSyncWorker sync_worker(
      paths.db_path(),
      {},
      [&github_sharing] {
        return holder::github::sign_in_credentials(
            github_sharing.sign_in,
            std::make_shared<holder::git::SshAgentAndFileCredentialProvider>()
        );
      },
      [&server] {
        return server.open_stream_count() > 0;
      },
      [&paths, &secret_store](auto& home_db, auto& home_fts, auto& git, const auto& home) {
        holder::app::merge_into_home(home_db, home_fts, git, paths, *secret_store, home);
      },
      [&server] {
        // A window left open all day is no reason to ask its server all day.
        return server.open_stream_count() > 0
                   ? holder::core::shown_project().within(std::chrono::minutes(10))
                   : std::string();
      }
  );
  std::thread sync_worker_thread([&sync_worker, &signals]() { // LCOV_EXCL_LINE
    sync_worker.run(signals);
  });
  SyncThreadGuard sync_thread(signals, std::move(sync_worker_thread));

  info.pid = holder::core::current_pid();
  info.bind = bound.bind;
  info.port = bound.port;
  // A script runs on this computer, so it doesn't need an address that others can reach.
  const bool everywhere = bound.bind == "0.0.0.0" || bound.bind == "::";
  scripts.listening_at(
      "http://" + (everywhere ? "127.0.0.1" : bound.bind) + ":" + std::to_string(bound.port)
  );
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
  scripts.stop();
  idle_monitor.stop_and_join();
  database_health_monitor.stop_and_join();
  const bool shutdown_signal_received = signals.is_requested();
  runner.stop();
  sync_thread.stop_and_join();

  if (shutdown_signal_received) {
    spdlog::info("shutdown signal received: {}", holder::core::signal_name(signals.last_signal()));
  }
  spdlog::info("holder shutdown complete."); // LCOV_EXCL_LINE
  return database_health_failure.load() ? 3 : 0; // LCOV_EXCL_LINE
}

} // namespace holder::app
