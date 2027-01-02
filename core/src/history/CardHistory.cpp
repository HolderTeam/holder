#include "history/CardHistory.h"

#include "card/CardFrontMatter.h"
#include "card/CardPaths.h"
#include "card/TagExtractor.h"
#include "git/GitRepo.h"
#include "git/RevisionReferenceResolver.h"
#include "history/HistoryNames.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "text/Ascii.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace holder::history {
namespace {

constexpr long long kSessionGapSeconds = 10 * 60;
constexpr long long kSessionMaxSeconds = 30 * 60;
constexpr std::size_t kHistoryBatchSize = 64;
constexpr std::size_t kMaxNamedTags = 3;
constexpr std::size_t kMaxDiffLines = 5'000;
constexpr std::size_t kMaxDiffLineBytes = 16 * 1024;
constexpr std::string_view kShortenedLineSuffix = "... [line shortened]";

struct Snapshot {
  bool exists = false;
  holder::core::ParsedCardFile card;
};

std::string decode(const holder::model::Project& project, const std::string& raw) {
  if (project.privacy_mode != "encrypted_git") return raw;
  if (!project.project_key_id.has_value() || project.project_key_id->empty()) {
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::KeyMaterialMissing,
        "Encrypted project is missing its project key id"
    );
  }
  return holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, raw);
}

Snapshot snapshot_at(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& card_id,
    const std::optional<std::string>& oid
) {
  if (!oid.has_value() || oid->empty()) return {};
  auto raw = repo.read_blob_at(*oid, holder::core::card_rel_path(card_id));
  if (!raw.has_value()) raw = repo.read_blob_at(*oid, holder::core::card_trash_rel_path(card_id));
  if (!raw.has_value()) return {};
  const auto decoded = decode(project, *raw);
  if (decoded.find('\0') != std::string::npos) {
    throw std::runtime_error("Historical card content is binary");
  }
  const auto parsed = holder::core::parse_card_file(decoded);
  if (!parsed.has_front_matter || parsed.card.card_id != card_id) {
    throw std::runtime_error("Historical card content is malformed");
  }
  return {.exists = true, .card = parsed};
}

std::string kind_for(const holder::git::GitHistoryCommit& commit) {
  const auto& message = commit.message;
  if (commit.parent_oids.size() > 1 || message.rfind("Merge ", 0) == 0) return "merged";
  if (message == kAiCreate || message == kPlanCreate || message.rfind("Add card ", 0) == 0)
    return "created";
  if (message == kPlanLink || message == kPlanUndoLink) return "links";
  if (message.rfind("Move card ", 0) == 0) return "moved";
  if (message.rfind("Update links for ", 0) == 0 || message.rfind("Attach ", 0) == 0) {
    return "links";
  }
  if (message.rfind("Update milestones for ", 0) == 0) return "milestones";
  if (message == kPlanUndoCreate || message.rfind("Delete card ", 0) == 0) return "deleted";
  if (message.rfind("Restore card ", 0) == 0) return "restored";
  if (message.rfind("Permanently delete card ", 0) == 0) return "permanently_deleted";
  return "updated";
}

bool may_group(const CardHistoryEntry& newer, const holder::git::GitHistoryCommit& older) {
  if (newer.kind != "updated" || kind_for(older) != "updated") return false;
  // An approved change is a distinct decision even if the same person
  // saves another edit a second later.
  const auto separate = [](const std::string& message) {
    return message == kAiEdit || message == kPlanEdit || message == kPlanUndoEdit ||
           message == kPlanTag || message == kPlanUndoTag;
  };
  if (separate(older.message) || (!newer.saves.empty() && separate(newer.saves.front().message)))
    return false;
  if (newer.is_merge || older.parent_oids.size() > 1) return false;
  if (newer.author_name != older.author_name || newer.author_email != older.author_email)
    return false;
  if (newer.parent_oids.size() != 1 || newer.parent_oids.front() != older.oid) return false;
  const auto gap = newer.started_at - older.committed_at;
  const auto span = newer.ended_at - older.committed_at;
  return gap >= 0 && gap <= kSessionGapSeconds && span <= kSessionMaxSeconds;
}

std::string first_meaningful_line(const std::string& text) {
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto end = text.find('\n', start);
    auto line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    line.erase(line.begin(), std::find_if(line.begin(), line.end(), [](unsigned char ch) {
                 return !holder::text::ascii::is_space(ch);
               }));
    line.erase(
        std::find_if(
            line.rbegin(),
            line.rend(),
            [](unsigned char ch) {
              return !holder::text::ascii::is_space(ch);
            }
        ).base(),
        line.end()
    );
    if (!line.empty()) {
      if (line.size() > 72) line = line.substr(0, 69) + "...";
      return line;
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return {};
}

// The tags in the front matter of the card in `has` which the card in `lacks` doesn't carry, listed
// or written.
std::vector<std::string> tags_only_in(const Snapshot& has, const Snapshot& lacks) {
  const auto carried =
      holder::core::card_tags(lacks.card.card.card_type, lacks.card.tags, lacks.card.body);
  auto tags = has.card.tags;
  std::erase_if(tags, [&](const auto& tag) {
    return std::ranges::find(carried, tag) != carried.end();
  });
  std::ranges::sort(tags);
  return tags;
}

// "#a, #b and #c", naming only the first few of many.
std::string name_tags(const std::vector<std::string>& tags) {
  std::vector<std::string> names;
  const auto named = tags.size() > kMaxNamedTags ? kMaxNamedTags - 1 : tags.size();
  for (std::size_t i = 0; i < named; ++i)
    names.push_back("#" + tags[i]);
  if (named < tags.size()) names.push_back(std::to_string(tags.size() - named) + " more");
  std::string out;
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (i > 0) out += i + 1 == names.size() ? " and " : ", ";
    out += names[i];
  }
  return out;
}

std::string describe_tags(const Snapshot& before, const Snapshot& after) {
  const auto added = tags_only_in(after, before);
  const auto removed = tags_only_in(before, after);
  if (added.empty() && removed.empty()) return "Changed tags"; // Only their order or spelling.
  if (removed.empty()) return "Added " + name_tags(added);
  if (added.empty()) return "Removed " + name_tags(removed);
  return "Added " + name_tags(added) + ", removed " + name_tags(removed);
}

std::string describe_change(
    const Snapshot& before,
    const Snapshot& after,
    const std::string& kind
) {
  if (kind == "created" || (!before.exists && after.exists)) return "Card created";
  if (kind == "deleted") return "Moved card to Trash";
  if (kind == "permanently_deleted" || (before.exists && !after.exists)) {
    return "Permanently deleted card";
  }
  if (kind == "restored") return "Restored card from Trash";
  if (kind == "moved") return "Moved card";
  if (kind == "milestones") return "Changed milestones";
  if (kind == "links") return "Changed links or attachments";
  if (kind == "merged") return "Combined changes";
  if (!before.exists || !after.exists) return "Changed card";
  if (before.card.card.title != after.card.card.title) {
    return "Changed title to “" + after.card.card.title + "”";
  }
  if (before.card.links.size() != after.card.links.size()) return "Changed links";
  if (before.card.milestones.size() != after.card.milestones.size()) return "Changed milestones";
  if (before.card.body == after.card.body && before.card.tags != after.card.tags)
    return describe_tags(before, after);
  const auto line = first_meaningful_line(after.card.body);
  return line.empty() ? "Edited card" : "Edited “" + line + "”";
}

std::vector<std::string> lines_of(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    lines.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos) break;
    start = end + 1;
  }
  if (!text.empty() && text.back() == '\n') lines.emplace_back();
  return lines;
} // LCOV_EXCL_LINE - GCC emits an uncovered function-end counter.

std::string bounded_diff_text(const std::string& text, bool& truncated) {
  if (text.size() <= kMaxDiffLineBytes) return text;
  const auto prefix_limit = kMaxDiffLineBytes - kShortenedLineSuffix.size();
  auto end = prefix_limit;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0U) == 0x80U)
    --end;
  truncated = true;
  return text.substr(0, end) + std::string(kShortenedLineSuffix);
}

void append_diff_line(
    std::vector<CardDiffLine>& out,
    char origin,
    const std::string& text,
    long long old_line,
    long long new_line,
    bool& truncated
) {
  out.push_back({origin, bounded_diff_text(text, truncated), old_line, new_line});
}

std::vector<CardDiffLine> line_diff(
    const std::string& old_text,
    const std::string& new_text,
    bool& truncated,
    bool allow_coarse_diff = true
) {
  truncated = false;
  const auto old_lines = lines_of(old_text);
  const auto new_lines = lines_of(new_text);
  // Card bodies are normally small. Keep pathological imported documents bounded; the fallback
  // remains truthful, merely less compact.
  if (!old_lines.empty() && new_lines.size() > 1'000'000U / old_lines.size()) {
    if (!allow_coarse_diff) {
      truncated = true;
      return {};
    }
    std::vector<CardDiffLine> out;
    long long old_no = 1;
    for (const auto& line : old_lines) {
      if (out.size() == kMaxDiffLines) {
        truncated = true;
        return out;
      }
      append_diff_line(out, '-', line, old_no++, -1, truncated);
    }
    long long new_no = 1;
    for (const auto& line : new_lines) {
      if (out.size() == kMaxDiffLines) {
        truncated = true;
        return out;
      }
      append_diff_line(out, '+', line, -1, new_no++, truncated);
    }
    return out;
  } // LCOV_EXCL_LINE - gcov artefact: function exit is executed but never counted.

  std::vector<std::vector<std::size_t>> lcs(
      old_lines.size() + 1,
      std::vector<std::size_t>(new_lines.size() + 1, 0)
  );
  for (std::size_t i = old_lines.size(); i-- > 0;) {
    for (std::size_t j = new_lines.size(); j-- > 0;) {
      lcs[i][j] = old_lines[i] == new_lines[j] ? lcs[i + 1][j + 1] + 1
                                               : std::max(lcs[i + 1][j], lcs[i][j + 1]);
    }
  }

  std::vector<CardDiffLine> out;
  std::size_t i = 0;
  std::size_t j = 0;
  while (i < old_lines.size() || j < new_lines.size()) {
    if (out.size() == kMaxDiffLines) {
      truncated = true;
      break;
    }
    if (i < old_lines.size() && j < new_lines.size() && old_lines[i] == new_lines[j]) {
      append_diff_line(
          out,
          ' ',
          old_lines[i],
          static_cast<long long>(i + 1),
          static_cast<long long>(j + 1),
          truncated
      );
      ++i;
      ++j;
    } else if (j < new_lines.size() && (i == old_lines.size() || lcs[i][j + 1] >= lcs[i + 1][j])) {
      append_diff_line(out, '+', new_lines[j], -1, static_cast<long long>(j + 1), truncated);
      ++j;
    } else {
      append_diff_line(out, '-', old_lines[i], static_cast<long long>(i + 1), -1, truncated);
      ++i;
    }
  }
  return out;
}

CardVersion version_from(const Snapshot& snapshot, const std::optional<std::string>& oid) {
  CardVersion result;
  result.exists = snapshot.exists;
  result.oid = oid.value_or("");
  if (snapshot.exists) {
    result.title = snapshot.card.card.title;
    result.body = snapshot.card.body;
  }
  return result;
} // LCOV_EXCL_LINE - GCC emits an uncovered function-end counter.

std::string comparison_text(const CardVersion& version) {
  if (!version.exists) return {};
  auto text = std::string("# ") + version.title;
  if (!version.body.empty()) text += "\n" + version.body;
  return text;
}

CardHistoryComparison compare_snapshots(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& card_id,
    const std::optional<std::string>& from_oid,
    const std::optional<std::string>& to_oid
) {
  const auto before = snapshot_at(repo, project, card_id, from_oid);
  const auto after = snapshot_at(repo, project, card_id, to_oid);

  CardHistoryComparison result;
  result.from = version_from(before, from_oid);
  result.to = version_from(after, to_oid);
  result.summary = describe_change(before, after, "updated");
  result.added_tags = tags_only_in(after, before);
  result.removed_tags = tags_only_in(before, after);
  result.lines =
      line_diff(comparison_text(result.from), comparison_text(result.to), result.truncated);
  return result;
}

std::string single(const holder::model::Resource& resource, const char* key) {
  const auto found = resource.metadata.find(key);
  return found == resource.metadata.end() || found->second.size() != 1 ? std::string()
                                                                       : found->second.front();
}

// A resource as it is now, or for a removed one, as it was at the commit or just before it.
std::optional<holder::model::Resource> resource_at(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const holder::git::GitHistoryCommit& commit,
    const std::string& resource_id,
    const CardAttachments& attachments
) {
  if (attachments.resource) {
    if (auto current = attachments.resource(resource_id)) return current;
  }
  const auto path = holder::resource::resource_rel_path(resource_id);
  try {
    auto raw = repo.read_blob_at(commit.oid, path);
    if (!raw && !commit.parent_oids.empty())
      raw = repo.read_blob_at(commit.parent_oids.front(), path);
    if (!raw) return std::nullopt;
    return holder::resource::parse_resource_manifest_metadata(decode(project, *raw));
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

// A text or translation of one file of an attachment.
struct AttachmentFile {
  std::string kind;
  std::string attachment_id;
  std::string asset_id;
  std::string language;
};

std::optional<AttachmentFile> attachment_file(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const holder::git::GitHistoryCommit& commit,
    const holder::model::Resource& resource,
    const CardAttachments& attachments
) {
  if (const auto source = single(resource, "extraction.source.resource_id"); !source.empty())
    return AttachmentFile{
        "attachment_text",
        source,
        single(resource, "extraction.source.asset_id"),
        {}
    };
  const auto asset = single(resource, "translation.source.asset_id");
  if (asset.empty()) return std::nullopt;
  auto attachment = single(resource, "translation.attachment.resource_id");
  if (attachment.empty()) {
    // Only PDF translations name their attachment; others name the text they translate.
    const auto text = resource_at(
        repo,
        project,
        commit,
        single(resource, "translation.source.resource_id"),
        attachments
    );
    if (!text) return std::nullopt;
    attachment = single(*text, "extraction.source.resource_id");
    if (attachment.empty()) return std::nullopt;
  }
  return AttachmentFile{
      "attachment_translation",
      attachment,
      asset,
      single(resource, "translation.target_language")
  };
}

std::set<std::string> attached_resources(const Snapshot& snapshot) {
  std::set<std::string> ids;
  if (!snapshot.exists) return ids;
  for (const auto& link : snapshot.card.links)
    if (link.to_type == "resource" && link.kind == "attachment") ids.insert(link.to_card_id);
  return ids;
}

// The files attached to the card at each commit, read once for each version of the card.
class AttachedAt {
 public:
  AttachedAt(
      holder::git::GitRepo& repo,
      const holder::model::Project& project,
      const std::string& card_id
  )
      : repo_(repo),
        project_(project),
        card_id_(card_id) {}

  const std::set<std::string>& at(const std::string& oid) {
    std::optional<std::string> blob;
    try {
      blob = repo_.blob_oid_at(oid, holder::core::card_rel_path(card_id_));
      if (!blob) blob = repo_.blob_oid_at(oid, holder::core::card_trash_rel_path(card_id_));
    } catch (const std::runtime_error&) {
      blob.reset();
    }
    if (!blob) return none_;
    auto found = by_blob_.find(*blob);
    if (found != by_blob_.end()) return found->second;
    std::set<std::string> ids;
    try {
      ids = attached_resources(snapshot_at(repo_, project_, card_id_, oid));
    } catch (const std::exception&) {
    }
    return by_blob_.emplace(*blob, std::move(ids)).first->second;
  }

 private:
  holder::git::GitRepo& repo_;
  const holder::model::Project& project_;
  const std::string& card_id_;
  std::map<std::string, std::set<std::string>> by_blob_;
  const std::set<std::string> none_;
};

// A text or translation that a commit changed, of a file attached to the card at the time.
struct AttachmentEvent {
  std::string path;
  std::string resource_id;
  AttachmentFile file;
};

std::optional<AttachmentEvent> attachment_event(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const holder::git::GitHistoryCommit& commit,
    const std::set<std::string>& attached,
    const CardAttachments& attachments
) {
  if (attached.empty()) return std::nullopt;
  for (const auto& path : commit.changed_paths) {
    if (!path.starts_with("resources/") || !path.ends_with(".json")) continue;
    const auto id = path_to_utf8(path_from_utf8(path).stem());
    // An attachment's own file also changes when it is uploaded or moved; that isn't an event.
    if (attached.contains(id)) continue;
    const auto resource = resource_at(repo, project, commit, id, attachments);
    if (!resource) continue;
    auto file = attachment_file(repo, project, commit, *resource, attachments);
    if (!file || !attached.contains(file->attachment_id)) continue;
    return AttachmentEvent{path, id, std::move(*file)};
  }
  return std::nullopt;
}

// Marks a change to the card's links as attaching or removing a file, when it did.
void apply_link_change(
    CardHistoryEntry& entry,
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& card_id,
    const holder::git::GitHistoryCommit& commit,
    const CardAttachments& attachments
) {
  std::set<std::string> before;
  std::set<std::string> after;
  try {
    if (!commit.parent_oids.empty())
      before = attached_resources(snapshot_at(repo, project, card_id, commit.parent_oids.front()));
    after = attached_resources(snapshot_at(repo, project, card_id, commit.oid));
  } catch (const std::exception&) {
    return;
  }
  const auto added = std::ranges::find_if(after, [&](const auto& id) {
    return !before.contains(id);
  });
  const auto removed = std::ranges::find_if(before, [&](const auto& id) {
    return !after.contains(id);
  });
  if (added == after.end() && removed == before.end()) return;
  const auto& resource_id = added != after.end() ? *added : *removed;
  entry.kind = added != after.end() ? "attached" : "detached";
  entry.resource_id = resource_id;
  if (attachments.title) {
    auto title = attachments.title(resource_id, {});
    if (!title.empty()) {
      entry.resource_title = std::move(title);
      return;
    }
  }
  const auto resource = resource_at(repo, project, commit, resource_id, attachments);
  if (resource && !resource->label.empty()) entry.resource_title = resource->label;
}

bool exists_at(holder::git::GitRepo& repo, const std::string& oid, const std::string& path) {
  try {
    return repo.blob_oid_at(oid, path).has_value();
  } catch (const std::runtime_error&) {
    return false;
  }
}

std::string describe_attachment(holder::git::GitRepo& repo, const CardHistoryEntry& entry) {
  const auto title = "“" + entry.resource_title.value_or("attachment") + "”";
  if (entry.kind == "attached") return "Attached " + title;
  if (entry.kind == "detached") return "Removed " + title;
  const bool before = !entry.parent_oids.empty() &&
                      exists_at(repo, entry.parent_oids.front(), entry.attachment_path);
  const bool after = exists_at(repo, entry.last_oid, entry.attachment_path);
  if (entry.kind == "attachment_text") {
    if (!after) return "Deleted the text of " + title;
    return before ? "Corrected the text of " + title : "Read the text of " + title;
  }
  const auto language = entry.language ? " (" + *entry.language + ")" : std::string();
  if (!after) return "Deleted a translation of " + title + language;
  return before ? "Edited a translation of " + title + language : "Translated " + title + language;
}

} // namespace

holder::core::ParsedCardFile read_saved_card(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& card_id,
    const std::string& oid
) {
  auto snapshot = snapshot_at(repo, project, card_id, oid);
  if (!snapshot.exists) throw std::runtime_error("Card save unavailable.");
  return std::move(snapshot.card);
}

std::vector<CardDiffLine> compare_card_text(
    const std::string& original,
    const std::string& revised,
    bool& truncated
) {
  return line_diff(original, revised, truncated, false);
}

CardHistoryPage CardHistoryService::list(
    const holder::model::Project& project,
    const std::string& card_id,
    std::size_t limit,
    const std::optional<std::string>& cursor,
    const CardAttachments& attachments
) const {
  if (card_id.size() < 4) throw std::invalid_argument("card_id is invalid");
  if (limit == 0 || limit > 200)
    throw std::invalid_argument("history limit must be between 1 and 200");

  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  CardHistoryPage page;
  page.head_oid = repo.head_oid();
  // GCC misses this initializer counter; the live/Trash history test asserts both paths.
  std::vector<std::filesystem::path> paths{
      holder::core::card_rel_path(card_id), // LCOV_EXCL_LINE
      holder::core::card_trash_rel_path(card_id)
  };
  const std::string card_paths_list[] = {
      path_to_generic_utf8(paths[0]),
      path_to_generic_utf8(paths[1])
  };
  const std::unordered_set<std::string> card_paths{card_paths_list[0], card_paths_list[1]};
  // Texts and translations are resources of their own. Watch them all: what counts is which files
  // the card had attached at each commit, not today.
  if (attachments.resource) paths.emplace_back("resources");
  AttachedAt attached_at(repo, project, card_id);
  auto raw_cursor = cursor;
  std::optional<std::string> last_consumed_oid;
  bool source_has_more = true;
  // The save read last, and whether AI wrote or edited it. Reading one in an encrypted project
  // is slow, and each is compared with the saves on both sides.
  std::pair<std::string, bool> last_credit;
  // One budget for the whole request: skipped commits about other resources count too.
  auto budget = max_scanned_commits_;
  while (source_has_more) {
    if (budget == 0) {
      page.scan_limited = true;
      page.next_cursor = raw_cursor;
      break;
    }
    const auto batch =
        repo.history_for_paths(paths, std::max(kHistoryBatchSize, limit), raw_cursor, budget);
    budget -= std::min(budget, batch.scanned_commits);
    const auto& commits = batch.commits;
    if (commits.empty()) {
      if (batch.scan_limited) {
        page.scan_limited = true;
        page.next_cursor = batch.scan_cursor;
      }
      break;
    }

    for (const auto& commit : commits) {
      const bool card_commit = std::ranges::any_of(commit.changed_paths, [&](const auto& path) {
        return card_paths.contains(path);
      });
      std::optional<AttachmentEvent> event;
      if (!card_commit) {
        event = attachment_event(repo, project, commit, attached_at.at(commit.oid), attachments);
        if (!event) {
          last_consumed_oid = commit.oid;
          continue;
        }
      }
      // An encrypted project's ordinary commit messages reveal no AI attribution.
      // Check the card locally before grouping adjacent text saves.
      const auto credited_update = [&](const std::string& oid, const std::string& message) {
        if (project.privacy_mode != "encrypted_git" || !message.starts_with("Update card "))
          return false;
        if (last_credit.first != oid) {
          const auto saved = snapshot_at(repo, project, card_id, oid);
          last_credit = {oid, holder::core::ai_credit(saved.card) != holder::core::AiCredit::None};
        }
        return last_credit.second;
      };
      // Only the card's own edits group; attachment events always stand alone.
      if (!page.entries.empty() && card_commit && !page.entries.back().resource_id &&
          may_group(page.entries.back(), commit) &&
          !credited_update(
              page.entries.back().first_oid,
              page.entries.back().saves.front().message
          ) &&
          !credited_update(commit.oid, commit.message)) {
        auto& entry = page.entries.back();
        entry.first_oid = commit.oid;
        entry.started_at = commit.committed_at;
        entry.parent_oids = commit.parent_oids;
        entry.saves.insert(
            entry.saves.begin(),
            {.oid = commit.oid,
             .parent_oids = commit.parent_oids,
             .authored_at = commit.authored_at,
             .committed_at = commit.committed_at,
             .message = commit.message,
             .missing_author_name = commit.author_name.empty()}
        );
        ++entry.commit_count;
        last_consumed_oid = commit.oid;
        continue;
      }
      if (page.entries.size() == limit) {
        page.next_cursor = last_consumed_oid;
        source_has_more = false;
        break;
      }
      CardHistoryEntry entry;
      entry.first_oid = commit.oid;
      entry.last_oid = commit.oid;
      entry.parent_oids = commit.parent_oids;
      entry.author_name = commit.author_name.empty() ? "Holder" : commit.author_name;
      entry.author_email = commit.author_email;
      entry.started_at = commit.committed_at;
      entry.ended_at = commit.committed_at;
      entry.kind = kind_for(commit);
      // The message is about one card, but trashing that one moves its children out.
      if (entry.kind == "deleted" && repo.read_blob_at(commit.oid, card_paths_list[0]))
        entry.kind = "moved";
      entry.commit_count = 1;
      entry.is_merge = commit.parent_oids.size() > 1;
      if (event && !entry.is_merge) {
        const auto& file = event->file;
        entry.kind = file.kind;
        entry.attachment_path = event->path;
        entry.resource_id = file.attachment_id;
        entry.linked_resource_id = event->resource_id;
        if (attachments.title) {
          auto title = attachments.title(file.attachment_id, file.asset_id);
          if (!title.empty()) entry.resource_title = std::move(title);
        }
        if (!file.language.empty()) entry.language = file.language;
      } else if (entry.kind == "links" && !entry.is_merge) {
        apply_link_change(entry, repo, project, card_id, commit, attachments);
      }
      entry.saves.push_back(
          {.oid = commit.oid,
           .parent_oids = commit.parent_oids,
           .authored_at = commit.authored_at,
           .committed_at = commit.committed_at,
           .message = commit.message,
           .missing_author_name = commit.author_name.empty()}
      );
      // Nothing older can concern a card that didn't exist yet.
      const bool creation = entry.kind == "created" && !entry.is_merge &&
                            (commit.parent_oids.empty() ||
                             (!exists_at(repo, commit.parent_oids.front(), card_paths_list[0]) &&
                              !exists_at(repo, commit.parent_oids.front(), card_paths_list[1])));
      page.entries.push_back(std::move(entry));
      last_consumed_oid = commit.oid;
      if (creation) {
        source_has_more = false;
        break;
      }
    }
    if (!source_has_more) break;
    if (batch.scan_limited) {
      page.scan_limited = true;
      page.next_cursor = batch.scan_cursor;
      break;
    }
    if (!batch.has_more) break;
    raw_cursor = last_consumed_oid;
  }

  std::unordered_set<std::string> visible_entry_oids;
  visible_entry_oids.reserve(page.entries.size());
  for (const auto& entry : page.entries)
    visible_entry_oids.insert(entry.last_oid);

  for (auto& entry : page.entries) {
    for (auto& save : entry.saves)
      save.message = message_with_names(repo, project, save.oid, save.parent_oids, save.message);
    for (const auto& parent_oid : entry.parent_oids) {
      if (visible_entry_oids.contains(parent_oid)) {
        entry.visible_parent_oids.push_back(parent_oid);
      }
    }
    if (entry.resource_id) {
      entry.summary = describe_attachment(repo, entry);
      continue;
    }
    const auto before_oid = entry.parent_oids.empty()
                                ? std::optional<std::string>{}
                                : std::optional<std::string>{entry.parent_oids.front()};
    const auto before = snapshot_at(repo, project, card_id, before_oid);
    const auto after = snapshot_at(repo, project, card_id, entry.last_oid);
    entry.summary = describe_change(before, after, entry.kind);
    // A tag, link or move can carry the same marker. Credit only the save of the text.
    if (after.exists && (entry.kind == "created" || entry.kind == "updated") &&
        (!before.exists || before.card.body != after.card.body ||
         before.card.card.title != after.card.card.title) &&
        entry.saves.front().message != kPlanUndoEdit) {
      const auto credit = holder::core::ai_credit(after.card);
      if (credit == holder::core::AiCredit::Written)
        entry.summary = "Written by AI · " + entry.summary;
      else if (credit == holder::core::AiCredit::Edited)
        entry.summary = "Edited by AI · " + entry.summary;
    }
  }
  return page;
}

CardHistoryComparison CardHistoryService::compare(
    const holder::model::Project& project,
    const std::string& card_id,
    const std::optional<std::string>& from_oid,
    const std::optional<std::string>& to_oid
) const {
  if (card_id.size() < 4) throw std::invalid_argument("card_id is invalid");
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  const auto resolved_to = to_oid.has_value() ? to_oid : repo.head_oid();
  return compare_snapshots(repo, project, card_id, from_oid, resolved_to);
}

CardHistoryChangeResult CardHistoryService::compare_change(
    const holder::model::Project& project,
    const std::string& card_id,
    const std::string& revision_reference
) const {
  if (card_id.size() < 4) throw std::invalid_argument("card_id is invalid");
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));

  CardHistoryChangeResult result;
  result.revision = holder::git::RevisionReferenceResolver(repo).resolve(revision_reference);
  if (result.revision.status != holder::git::RevisionReferenceStatus::Resolved) return result;

  const auto& selected_oid = *result.revision.oid;
  const auto parent_oids = repo.commit_parent_oids(selected_oid);
  const auto from_oid = parent_oids.empty() ? std::optional<std::string>{}
                                            : std::optional<std::string>{parent_oids.front()};
  result.comparison = compare_snapshots(repo, project, card_id, from_oid, selected_oid);
  return result;
}

} // namespace holder::history
