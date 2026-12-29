#include "history/HistoryNames.h"

#include "card/CardFrontMatter.h"
#include "card/CardPaths.h"
#include "card/ConflictCopy.h"
#include "identity/Uuid.h"
#include "privacy/ProjectPrivacy.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"

#include <exception>
#include <optional>
#include <string_view>

namespace holder::history {
namespace {

constexpr std::size_t kUuidLength = 36;

} // namespace

std::optional<std::string> name_at(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& commit_oid,
    const std::string& id
) {
  const auto read = [&](const std::string& path) -> std::optional<std::string> {
    const auto raw = repo.read_blob_at(commit_oid, path);
    if (!raw) return std::nullopt;
    return holder::privacy::decrypt_project_blob(
        project.project_id,
        project.project_key_id.value_or(""),
        *raw
    );
  };
  try {
    for (const auto& path :
         {holder::core::card_rel_path(id), holder::core::card_trash_rel_path(id)}) {
      if (const auto text = read(path)) return holder::core::parse_card_file(*text).card.title;
    }
    if (const auto text = read(holder::resource::resource_rel_path(id)))
      return holder::resource::parse_resource_manifest_metadata(*text).label;
    if (const auto text = read(holder::resource::location_rel_path(id)))
      return holder::resource::parse_location_manifest(*text).name;
  } catch (const std::exception&) {
    // History stays useful when one old file can't be read.
  }
  return std::nullopt;
}

std::string message_with_names(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& commit_oid,
    const std::vector<std::string>& parent_oids,
    const std::string& message
) {
  if (project.privacy_mode != "encrypted_git") return message;
  std::string out;
  std::size_t at = 0;
  while (at < message.size()) {
    if (message.size() - at < kUuidLength) break;
    const auto id = message.substr(at, kUuidLength);
    if (!holder::identity::is_valid_uuid(id)) {
      out += message[at++];
      continue;
    }
    auto name = name_at(repo, project, commit_oid, id);
    if (!name && !parent_oids.empty()) name = name_at(repo, project, parent_oids.front(), id);
    out += name && !name->empty() ? *name : id;
    at += kUuidLength;
    // The title of a conflicted copy ends with it too.
    const std::string_view suffix = holder::card::kConflictCopySuffix;
    if (name && name->ends_with(suffix) && std::string_view(message).substr(at) == suffix)
      at = message.size();
  }
  return out + message.substr(at);
}

} // namespace holder::history
