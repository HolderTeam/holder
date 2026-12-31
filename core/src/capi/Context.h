#pragma once

// What the C API's opaque handles hold. Shared by the host callback adapters (holder.cpp) and
// the implementations of the contract's operations (src/api/), which receive a holder_context&.

#include "git/GitCredentialProvider.h"
#include "index/FtsIndexer.h"
#include "platform/Db.h"
#include "platform/ProfileLock.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace holder::git {
class EcdsaDerSigningCredentialProvider;
class GitOps;
class RealGitOps;
} // namespace holder::git
namespace holder::home {
class HomeJoining;
}
namespace holder::model {
struct Location;
}
namespace holder::privacy {
class SecretStore;
}
namespace holder::resource {
class StorageProvider;
}

// The services operations run with. holder_context_open makes a context that owns its database
// and indexer; a host with its own, such as a daemon worker, makes one on them instead, and they
// must outlive it.
struct holder_context {
  holder_context()
      : owned_db(std::make_unique<holder::platform::Db>()),
        owned_fts(std::make_unique<holder::index::FtsIndexer>(*owned_db)),
        db(*owned_db),
        fts(*owned_fts) {}

  holder_context(
      holder::platform::Db& host_db,
      holder::index::FtsIndexer& host_fts,
      holder::git::GitOps* host_git = nullptr
  )
      : db(host_db),
        fts(host_fts),
        git(host_git) {}

  holder_context(const holder_context&) = delete;
  holder_context& operator=(const holder_context&) = delete;

  std::filesystem::path data_dir;
  std::filesystem::path db_path;
  // Where new projects go when their caller names no directory: data_dir/projects for
  // holder_context_open; a host gives its own.
  std::filesystem::path projects_root;
  // The host's project registry (project/ProjectRegistry.h), which finds projects outside
  // projects_root and remembers removals; empty for none.
  std::filesystem::path registry_path;

  // Declare before the owned services so they close before releasing the profile.
  std::unique_ptr<holder::platform::ProfileLock> profile_lock;

 private:
  std::unique_ptr<holder::platform::Db> owned_db;
  std::unique_ptr<holder::index::FtsIndexer> owned_fts;

 public:
  holder::platform::Db& db;
  holder::index::FtsIndexer& fts;
  // Git work for cards; null for core's own. A daemon passes the one its workers share.
  holder::git::GitOps* git = nullptr;
  // This device's own SSH key. Nullable. For using it: git_credentials.
  std::shared_ptr<holder::git::EcdsaDerSigningCredentialProvider> credential_provider;
  // A host can supply its device keyring for location binding metadata.
  holder::privacy::SecretStore* secret_store = nullptr;

  // For a host that keeps each location's sign-in or folder itself, instead of registering a
  // provider for each kind (holder::capi::storage_provider).
  struct HostStorage {
    // Opens a location. One that is just being made has the location whose place it shares.
    std::function<std::shared_ptr<holder::resource::StorageProvider>(
        const holder::model::Location& location,
        const holder::model::Location* same_place_as
    )>
        open;
    std::filesystem::path staging_root;
  };
  HostStorage host_storage;

  // While this device is joining a Home (api/HomeJoining.cpp).
  std::shared_ptr<holder::home::HomeJoining> home_joining;
};

namespace holder::capi {

// Marks a data directory whose database may be rebuilt from its managed projects alone.
inline std::filesystem::path rebuild_readiness_path(const std::filesystem::path& data_dir) {
  return data_dir / "server" / "database-rebuild-ready.json";
}

// What core's own Git can sign in with: the host's GitHub sign-in, then the context's SSH signer,
// or the keys Git finds without one. Null for those keys alone.
std::shared_ptr<holder::git::GitCredentialProvider> git_credentials(const holder_context& context);
void set_git_credentials(const holder_context& context, holder::git::RealGitOps& git);

// Tells Home's list about a project that was added or changed (home/ProjectList.h). Not while a
// project is locked.
void settle_project_list(const holder_context& context);

// Finishes merging two Homes, if Holder was stopped while it did. Doesn't use the network, so what
// has to be sent first waits for the next sync. Before anything reads or syncs a project. Never
// throws: the next start tries again.
void finish_home_at_start(holder_context& context);

} // namespace holder::capi

struct holder_error {
  std::string message;
};
