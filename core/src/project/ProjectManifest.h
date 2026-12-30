#pragma once

#include "git/GitOps.h"
#include "model/Project.h"

#include <filesystem>
#include <optional>
#include <string>

namespace holder::project {

inline constexpr const char* kProjectBootstrapPath = ".holder/privacy.json";
inline constexpr const char* kProjectManifestPath = ".holder/project.json";
// What the .holder folder is, for anyone browsing the repository. Written when missing, never
// rewritten, so a note someone adds to it stays.
inline constexpr const char* kProjectReadmePath = ".holder/README.md";

// The README's text: the same in every project, naming nothing about it, since it isn't encrypted.
std::string project_readme();
// Device-local marker for a recovery waiting on a remote. It is never tracked by Git.
inline constexpr const char* kPendingRecoveryPath = ".git/holder-recovery-pending";
inline constexpr const char* kDeletedHerePath = ".git/holder-deleted-here";
// On a project whose key couldn't be had when the database was rebuilt: the database has the
// project, under a name taken from its folder, but nothing in it. It is read once its key is back
// (sync/UnreadProject.h). Until then what the database says of it goes nowhere else.
inline constexpr const char* kUnreadPath = ".git/holder-unread";
void mark_unread(const std::filesystem::path& root_path);
bool is_unread(const std::filesystem::path& root_path);
void clear_unread(const std::filesystem::path& root_path);
// The marker names the project when Home's list has it, so that its folder can be found and the
// project opened again if the database is lost first. Empty without a marker, or for one that says
// nothing: a project opened from a file, which nothing else on this device knows about.
void mark_pending_recovery(const std::filesystem::path& root_path, const std::string& project_id);
std::string pending_recovery_id(const std::filesystem::path& root_path);
// The same for a project imported from a file, which nothing else on this device describes until
// its first pull: keeps what the file said with it.
void mark_import_waiting(const holder::model::Project& project);
std::optional<holder::model::Project> waiting_import(const std::filesystem::path& root_path);

// Notes that a project was deleted from this device, where no registry does. Its folder stays, and
// mustn't come back as a project when the database is rebuilt.
void mark_deleted_here(const std::filesystem::path& root_path);
bool is_deleted_here(const std::filesystem::path& root_path);
void clear_deleted_here(const std::filesystem::path& root_path);
// False when what a folder says in the clear names another project.
bool may_be_project(const std::filesystem::path& root_path, const std::string& project_id);

// The bootstrap is deliberately clear text and contains only what is needed to
// identify and, when necessary, decrypt a project after the local index is lost.
std::string render_project_bootstrap(const holder::model::Project& project);

// The project manifest is encrypted with the project key for encrypted_git
// projects. It owns user-facing metadata that must not be inferred from a
// directory name during database reconstruction.
std::string render_project_manifest(const holder::model::Project& project);

// Writes and stages both files, keeping whatever else the manifest says. The caller owns the
// surrounding Git commit so project metadata can be committed atomically with the operation that
// changed it. The remote's address is not written: every device has its own (SSH on one, HTTPS on
// another), so it goes in this repository's Git configuration instead.
void write_project_manifest(holder::git::GitOps& git, const holder::model::Project& project);

// Reads the bootstrap and manifest without consulting SQLite. root_path is
// supplied by device discovery and is never taken from portable project data.
// The remote's address comes from the repository's Git configuration, or from a
// manifest an older version of Holder wrote when that has none.
holder::model::Project read_project_manifest(const std::filesystem::path& root_path);

// The same without the key: only what the files say in the clear.
holder::model::Project describe_without_key(const std::filesystem::path& root_path);

bool has_project_manifest(const std::filesystem::path& root_path);

} // namespace holder::project
