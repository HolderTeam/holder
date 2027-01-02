#include "sync/ProjectFileMerge.h"

#include "ai/AiMessageFile.h"
#include "ai/AiMessageFrontMatter.h"
#include "ai/AiThreadManifest.h"
#include "history/ProjectHistory.h"
#include "home/Home.h"
#include "identity/IdentityManifest.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectSettings.h"
#include "resource/ExtractionStore.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourceStore.h"
#include "resource/TranslationStore.h"
#include "sync/RecordMerge.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace holder::sync {
namespace {

using holder::history::ProjectHistoryObjectKind;
using nlohmann::json;

constexpr const char* kRemoteUrlField = "git_remote_url";

bool is_json_record(const std::string& path) {
  if (!path.ends_with(".json")) return false;
  return path == holder::project::kProjectManifestPath || path.starts_with(".holder/devices/") ||
         holder::home::is_home_path(path) || path.starts_with("resources/") ||
         path.starts_with("locations/") || path.starts_with("ai_threads/");
}

// What Holder works out for itself. Nobody typed it, so a clash isn't news: the newer one is kept.
bool is_working_note(const std::string& path) {
  return path.starts_with("ai_thread_state/") || path.starts_with("ai_nudge_dismissals/");
}

bool is_card(const std::string& path) {
  return path.starts_with("cards/") || path.starts_with("trash/cards/");
}

std::optional<json> parse_object(const std::optional<std::string>& text) {
  if (!text) return std::nullopt;
  auto body = json::parse(*text, nullptr, false);
  if (!body.is_object()) return std::nullopt;
  return std::make_optional<json>(std::move(body));
}

std::optional<std::string> text_at(const json& body, const char* pointer) {
  const json::json_pointer where(pointer);
  if (!body.contains(where) || !body.at(where).is_string()) return std::nullopt;
  return body.at(where).get<std::string>();
}

// What people call the thing a record describes.
std::optional<std::string> label_of(const json& body) {
  for (const auto* pointer :
       {"/resource/label", "/location/name", "/device_name", "/title", "/name"}) {
    if (auto label = text_at(body, pointer)) return label;
  }
  return std::nullopt;
}

// Text Holder saved for a document, or a note that it was deleted: its fields only make sense
// together, and deleting it is meant to outlast another device's edits (see Rebuilder).
bool is_document_text(const std::optional<json>& body) {
  const auto type = body ? text_at(*body, "/resource/type") : std::nullopt;
  return type && (*type == "extraction" || *type == holder::resource::translation_resource_type ||
                  *type == holder::resource::extraction_suppression_type ||
                  *type == holder::resource::translation_suppression_type);
}

std::optional<std::string> label_of(const std::optional<json>& body) {
  return body ? label_of(*body) : std::nullopt;
}

long long changed_at(const std::optional<json>& body) {
  if (!body) return 0;
  for (const auto* field : {"updated_at", "dismissed_at"}) {
    if (const auto found = body->find(field); found != body->end() && found->is_number_integer())
      return found->get<long long>();
  }
  return 0;
}

class FileMerge {
 public:
  FileMerge(
      holder::git::GitOps& git,
      const holder::model::Project& project,
      const holder::git::NonFastForwardPullError& diverged,
      const holder::git::GitRepo::DivergedMergeResult& merged,
      holder::model::PullChanges* changes
  )
      : git_(git),
        project_(project),
        local_(diverged.local_oid_hex),
        remote_(diverged.remote_oid_hex),
        merged_(merged),
        encrypted_(project.privacy_mode == "encrypted_git" && project.project_key_id),
        changes_(changes) {}

  void run(bool recovering) {
    std::vector<std::string> records;
    for (const auto& path : merged_.conflicted_paths) {
      if (is_card(path)) continue;
      if (path == holder::project::kProjectManifestPath) {
        if (!recovering) merge_file(path);
      } else {
        records.push_back(path);
      }
    }
    commit("Merge project settings changed on two devices");
    for (const auto& path : records)
      merge_file(path);
    keep_what_is_still_used();
    commit("Merge project files changed on two devices");
  }

 private:
  // A file at one commit: missing, unreadable (no text), or read.
  struct Version {
    bool exists = false;
    std::optional<std::string> text;
  };

  std::optional<std::string> decode(const std::string& path, const std::string& raw) const {
    // The bootstrap and the note beside it are never encrypted.
    if (!encrypted_ || path == holder::project::kProjectBootstrapPath ||
        path == holder::project::kProjectReadmePath)
      return raw;
    try {
      if (holder::ai::is_ai_message_path(path))
        return holder::ai::decode_ai_message_file(project_, raw);
      return holder::privacy::decrypt_project_blob(
          project_.project_id,
          *project_.project_key_id,
          raw
      );
    } catch (const std::exception&) {
      return std::nullopt;
    }
  }

  Version read(const std::string& commit, const std::string& path) const {
    if (commit.empty()) return {};
    const auto blob = git_.read_blob_at(commit, path_from_utf8(path));
    if (!blob) return {};
    return {true, decode(path, *blob)};
  }

  std::optional<std::string> read_working_file(const std::filesystem::path& path) const {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) return std::nullopt;
    const std::string raw{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    return decode(path_to_generic_utf8(std::filesystem::relative(path, git_.repo_dir())), raw);
  }

  void report(
      const std::string& path,
      std::optional<std::string> label,
      std::optional<std::string> field,
      bool kept_local,
      std::optional<std::string> dropped = std::nullopt
  ) {
    if (changes_ == nullptr) return;
    // What Home holds can be a key, and this is shown and stored unencrypted.
    if (holder::home::is_home_path(path)) dropped.reset();
    changes_->clashes.push_back(
        {holder::history::project_history_object_kind_name(
             holder::history::classify_project_history_path(path)
         ),
         path,
         std::move(label),
         std::move(field),
         kept_local,
         std::move(dropped)}
    );
  }

  void write(const std::string& path, const std::string& raw) { writes_.emplace_back(path, raw); }

  void write_text(const std::string& path, const std::string& text) {
    write(
        path,
        encrypted_ ? holder::privacy::encrypt_project_blob(
                         project_.project_id,
                         *project_.project_key_id,
                         text
                     )
                   : text
    );
  }

  // An older version of Holder may have saved a message unencrypted; it isn't put back like that.
  void keep_ours(const std::string& path, const Version& local) {
    if (local.text && holder::ai::is_ai_message_path(path)) {
      write_text(path, *local.text);
    } else {
      write(path, *git_.read_blob_at(local_, path_from_utf8(path)));
    }
  }

  // Nothing is changed until every path has been checked: a refusal partway would leave files
  // staged, which could block the next pull.
  void commit(const std::string& message) {
    if (writes_.empty() && removals_.empty()) return;
    for (const auto& [path, ignored] : writes_)
      holder::core::require_no_link_below(git_.repo_dir(), path_from_utf8(path));
    for (const auto& path : removals_)
      holder::core::require_no_link_below(git_.repo_dir(), path_from_utf8(path));
    std::vector<std::string> written;
    for (const auto& [path, raw] : writes_) {
      git_.write_file(path_from_utf8(path), raw);
      git_.stage_path(path_from_utf8(path));
      written.push_back(path);
    }
    for (const auto& path : removals_) {
      std::filesystem::remove(git_.repo_dir() / path_from_utf8(path));
      git_.remove_path(path_from_utf8(path));
    }
    if (encrypted_)
      holder::privacy::assert_encryption_index_paths_safe(project_.root_path, written);
    git_.commit(message);
    writes_.clear();
    removals_.clear();
  }

  void merge_file(const std::string& path) {
    const auto base = read(merged_.merge_base_oid_hex, path);
    const auto local = read(local_, path);
    const auto remote = read(remote_, path);

    if (is_working_note(path)) {
      const auto ours = parse_object(local.text);
      if (ours && remote.exists && changed_at(ours) > changed_at(parse_object(remote.text)))
        write(path, *git_.read_blob_at(local_, path_from_utf8(path)));
      return;
    }
    // Both devices moved a message to Trash, and only the time differs.
    if (path.starts_with("trash/")) return;

    if (!local.exists || !remote.exists) {
      merge_removal(path, base, local, remote);
      return;
    }
    if ((path.starts_with("identities/") || path.starts_with("claims/")) &&
        holder::identity::is_identity_record_path(path)) {
      if (path.starts_with("identities/"))
        merge_person_record(path, base, local, remote, holder::identity::parse_identity);
      else
        merge_person_record(path, base, local, remote, holder::identity::parse_claim);
      return;
    }
    // Encrypting the same text twice gives different bytes, so compare what they say.
    if (local.text && (local.text == remote.text || local.text == base.text)) return;
    if (remote.text && remote.text == base.text) {
      keep_ours(path, local);
      return;
    }
    const auto ours = parse_object(local.text);
    const auto theirs = parse_object(remote.text);
    if (is_json_record(path) && ours && theirs && !is_document_text(theirs) &&
        merge_record(path, parse_object(base.text), *ours, *theirs))
      return;
    if (is_document_text(ours) && is_document_text(theirs) && same_but_for_time(*ours, *theirs))
      return;
    report(path, label_of(theirs), std::nullopt, false);
  }

  // Each assertion has its own path. Never combine the text of one version with the
  // evidence or dates of another. Compare parsed records so encryption, whitespace
  // and JSON field order cannot turn an unchanged record into a competing edit.
  template <class Record>
  void merge_person_record(
      const std::string& path,
      const Version& base,
      const Version& local,
      const Version& remote,
      Record (*parse)(const std::string&)
  ) {
    const auto read_version = [&](const Version& version) -> std::optional<Record> {
      if (!version.text) return std::nullopt;
      try {
        auto record = parse(*version.text);
        if (record.project_id != project_.project_id) return std::nullopt;
        if constexpr (std::is_same_v<Record, holder::model::Identity>) {
          if (holder::identity::identity_rel_path(record.identity_id) != path) return std::nullopt;
        } else {
          if (holder::identity::claim_rel_path(record.claim_id) != path) return std::nullopt;
        }
        return record;
      } catch (const std::invalid_argument&) {
        return std::nullopt;
      }
    };
    const auto ours = read_version(local);
    const auto theirs = read_version(remote);
    if (ours && theirs) {
      if (ours == theirs) return;
      if constexpr (std::is_same_v<Record, holder::model::Claim>) {
        // Withdrawal is one-way. Even two imports of the same assertion can
        // disagree on this flag without a common version to compare against.
        if (ours->withdrawn != theirs->withdrawn) {
          auto assertion = *ours;
          assertion.withdrawn = theirs->withdrawn;
          if (assertion == *theirs) {
            if (ours->withdrawn) keep_ours(path, local);
            return;
          }
        }
      }
      const auto original = read_version(base);
      if (ours == original) return;
      if (theirs == original) {
        keep_ours(path, local);
        return;
      }
      if constexpr (std::is_same_v<Record, holder::model::Identity>) {
        if (ours->created_at == theirs->created_at) {
          // The remote choice stands. The other name is still a claim the user can select.
          report(
              path,
              std::nullopt,
              "preferred_name_claim_id",
              false,
              ours->preferred_name_claim_id
          );
          return;
        }
      }
    }
    // Incompatible versions stay whole in Git. Don't put personal details in the
    // unencrypted pull notice. The rebuild validates the version left on disk.
    report(path, std::nullopt, std::nullopt, false);
  }

  static bool same_but_for_time(json a, json b) {
    for (auto* body : {&a, &b})
      body->at("resource").erase("updated_at");
    return a == b;
  }

  void merge_removal(
      const std::string& path,
      const Version& base,
      const Version& local,
      const Version& remote
  ) {
    const auto trash_path = "trash/" + path;
    const bool in_trash = path.starts_with("ai_messages/") &&
                          std::filesystem::exists(git_.repo_dir() / path_from_utf8(trash_path));
    if (remote.exists) {
      // The other device only encrypted it again, which edits nothing.
      if (remote.text && remote.text == base.text) {
        removals_.push_back(path);
        unedited_removals_.push_back(path);
        return;
      }
      // Removed here, edited there: the merge already kept the edit. The copy this device moved
      // to Trash would be the same message twice.
      if (in_trash) removals_.push_back(trash_path);
      const auto theirs = parse_object(remote.text);
      if (!is_document_text(theirs)) report(path, label_of(theirs), std::nullopt, false);
      return;
    }
    // Edited here, removed there.
    if (local.text && local.text == base.text) {
      unedited_removals_.push_back(path);
      return;
    }
    const auto ours = parse_object(local.text);
    if (is_document_text(ours)) {
      report(path, label_of(ours), std::nullopt, false);
      return;
    }
    keep_ours(path, local);
    if (in_trash) removals_.push_back(trash_path);
    report(path, label_of(ours), std::nullopt, true);
  }

  // False when the two can't be combined at all.
  bool merge_record(const std::string& path, std::optional<json> base, json local, json remote) {
    // A format this version doesn't know could mean something else by the same fields.
    for (const auto* field : {"version", "format_version"}) {
      if (local.value(field, json()) != remote.value(field, json())) return false;
    }
    // Each device has its own address for the remote; older versions of Holder still write theirs
    // here (see write_project_manifest). It is never this merge's business.
    std::optional<json> remote_url;
    if (path == holder::project::kProjectManifestPath) {
      if (const auto found = remote.find(kRemoteUrlField); found != remote.end())
        remote_url.emplace(*found);
      for (auto* side : {&local, &remote})
        side->erase(kRemoteUrlField);
      if (base) base->erase(kRemoteUrlField);
    }
    std::vector<RecordClash> clashes;
    auto merged = merge_records(base ? &*base : nullptr, local, remote, clashes);
    if (path == holder::project::kProjectManifestPath) keep_titles_out(local, merged, clashes);
    if (!readable(path, merged)) return false;
    const auto label = label_of(remote);
    for (auto& clash : clashes)
      report(path, label, std::move(clash.field), clash.kept_local, std::move(clash.dropped));
    if (merged == remote) return true;
    if (remote_url) merged[kRemoteUrlField] = *remote_url;
    write_text(path, merged.dump(2) + '\n');
    return true;
  }

  // When two devices disagree about card titles in Git's history, off wins: a title that has
  // reached the server can't be taken back.
  static void keep_titles_out(const json& local, json& merged, std::vector<RecordClash>& clashes) {
    const auto* const field = holder::project::kCardTitlesField;
    const auto clash = std::ranges::find(clashes, field, &RecordClash::field);
    if (clash == clashes.end() || local.value(field, json()) != json(false)) return;
    merged[field] = false;
    clash->kept_local = true;
  }

  // Combining two good records field by field shouldn't make a bad one, but a bad one would stop
  // the project being indexed.
  static bool readable(const std::string& path, const json& merged) {
    try {
      if (path.starts_with("resources/"))
        (void)holder::resource::parse_resource_manifest(merged.dump());
      if (path.starts_with("locations/"))
        (void)holder::resource::parse_location_manifest(merged.dump());
      return true;
    } catch (const std::exception&) {
      return false;
    }
  }

  void keep_what_is_still_used() {
    auto removed = merged_.removed_paths;
    removed.insert(removed.end(), unedited_removals_.begin(), unedited_removals_.end());
    std::set<std::string> locations, threads;
    for (const auto& path : removed) {
      if (written(path)) continue;
      const auto id = path_to_utf8(path_from_utf8(path).stem());
      if (path.starts_with("locations/")) locations.insert(id);
      if (path.starts_with("ai_threads/")) threads.insert(id);
    }
    if (locations.empty() && threads.empty()) return;

    std::set<std::string> used;
    if (!locations.empty()) {
      each_text("resources", ".json", [&](const std::string& text) {
        for (const auto& asset : holder::resource::parse_resource_manifest(text).assets) {
          for (const auto& placement : asset.placements) {
            if (locations.contains(placement.location_id)) used.insert(placement.location_id);
          }
        }
      });
    }
    if (!threads.empty()) {
      for (const auto* folder : {"ai_messages", "trash/ai_messages"}) {
        each_text(folder, ".md", [&](const std::string& text) {
          const auto parsed = holder::core::parse_ai_message_file(text);
          if (threads.contains(parsed.message.thread_id)) used.insert(parsed.message.thread_id);
        });
      }
    }
    for (const auto& path : removed) {
      if (written(path) || !used.contains(path_to_utf8(path_from_utf8(path).stem()))) continue;
      // The device that still uses it still has it.
      const bool here = git_.read_blob_at(local_, path_from_utf8(path)).has_value();
      const auto& commit = here ? local_ : remote_;
      const auto blob = git_.read_blob_at(commit, path_from_utf8(path));
      if (!blob) continue; // LCOV_EXCL_LINE - a removed path is still on the other side.
      write(path, *blob);
      std::erase(removals_, path);
      report(path, label_of(parse_object(decode(path, *blob))), std::nullopt, here);
    }
  }

  bool written(const std::string& path) const {
    return std::ranges::any_of(writes_, [&](const auto& entry) {
      return entry.first == path;
    });
  }

  // A file that can't be read is left for indexing to complain about. Files about to be written
  // are read as they will be.
  template <class Visit>
  void each_text(const std::string& folder, const std::string& extension, const Visit& visit) {
    const auto attempt = [&](const std::optional<std::string>& text) {
      if (!text) return;
      try {
        visit(*text);
      } catch (const std::exception&) {
      }
    };
    const auto root = git_.repo_dir() / folder;
    if (std::filesystem::exists(root)) {
      for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && entry.path().extension() == extension)
          attempt(read_working_file(entry.path()));
      }
    }
    for (const auto& [path, raw] : writes_) {
      if (path.starts_with(folder + "/")) attempt(decode(path, raw));
    }
  }

  holder::git::GitOps& git_;
  const holder::model::Project& project_;
  const std::string local_;
  const std::string remote_;
  const holder::git::GitRepo::DivergedMergeResult& merged_;
  const bool encrypted_;
  holder::model::PullChanges* changes_;
  std::vector<std::pair<std::string, std::string>> writes_;
  std::vector<std::string> removals_;
  // Removed on one device, and not really changed on the other.
  std::vector<std::string> unedited_removals_;
};

} // namespace

void merge_project_files(
    holder::git::GitOps& git,
    const holder::model::Project& project,
    const holder::git::NonFastForwardPullError& diverged,
    const holder::git::GitRepo::DivergedMergeResult& merged,
    bool recovering,
    holder::model::PullChanges* changes
) {
  FileMerge(git, project, diverged, merged, changes).run(recovering);
}

} // namespace holder::sync
