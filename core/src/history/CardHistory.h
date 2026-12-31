#pragma once

#include "git/RevisionReferenceResolver.h"
#include "model/Project.h"
#include "model/Resource.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace holder::core {
struct ParsedCardFile;
}

namespace holder::history {

// The same validated, decrypted snapshot that History compares, including
// stored links and tags. Throws if the card is absent or unreadable.
holder::core::ParsedCardFile read_saved_card(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& card_id,
    const std::string& oid
);

// Fixed descriptions, deliberately distinct from older messages ending in
// a private card name. Only the local approval record identifies the assignment.
inline constexpr char kAiCreate[] = "Assistant wrote a card";
inline constexpr char kAiEdit[] = "Assistant edited the card text";
inline constexpr char kPlanCreate[] = "Assistant plan added a card";
inline constexpr char kPlanEdit[] = "Assistant plan edited a card";
inline constexpr char kPlanTag[] = "Assistant plan added a tag";
inline constexpr char kPlanLink[] = "Assistant plan added a link";
inline constexpr char kPlanUndoCreate[] = "Undid Assistant plan card creation";
inline constexpr char kPlanUndoEdit[] = "Undid Assistant plan edit";
inline constexpr char kPlanUndoTag[] = "Undid Assistant plan tag";
inline constexpr char kPlanUndoLink[] = "Undid Assistant plan link";

struct CardHistorySave {
  std::string oid;
  std::vector<std::string> parent_oids;
  long long authored_at = 0;
  long long committed_at = 0;
  std::string message;
  bool missing_author_name = false;
};

struct CardHistoryEntry {
  std::string first_oid;
  std::string last_oid;
  std::vector<std::string> parent_oids;
  // Direct parents which are also represented by an entry in this page. This is
  // deliberately page-local so consumers never need to infer a connection
  // through filtered commits or across a pagination boundary.
  std::vector<std::string> visible_parent_oids;
  std::string author_name;
  std::string author_email;
  long long started_at = 0;
  long long ended_at = 0;
  std::string kind;
  std::string summary;
  std::size_t commit_count = 0;
  bool is_merge = false;
  // Ordered from the first save in an editing session to its final save.
  std::vector<CardHistorySave> saves;
  // Set for the attached, detached, attachment_text and attachment_translation kinds.
  std::optional<std::string> resource_id;
  std::optional<std::string> linked_resource_id;
  std::optional<std::string> resource_title;
  std::optional<std::string> language;
  // The attachment file the commit changed; internal to History.
  std::string attachment_path;
};

// How history looks up a card's attachments. Attachment events are left out when these are
// unset.
struct CardAttachments {
  // A resource as it is now, if it still exists. History reads removed resources from Git.
  std::function<std::optional<holder::model::Resource>(const std::string& resource_id)> resource;
  // The title of one file of an attachment, or of the attachment when asset_id is empty: the
  // first line of its text, else its file name. Empty when unknown.
  std::function<std::string(const std::string& attachment_id, const std::string& asset_id)> title;
};

struct CardHistoryPage {
  std::optional<std::string> head_oid;
  std::vector<CardHistoryEntry> entries;
  std::optional<std::string> next_cursor;
  bool scan_limited = false;
};

struct CardVersion {
  bool exists = false;
  std::string oid;
  std::string title;
  std::string body;
};

struct CardDiffLine {
  char origin = ' ';
  std::string text;
  long long old_line = -1;
  long long new_line = -1;
};

std::vector<CardDiffLine> compare_card_text(
    const std::string& original,
    const std::string& revised,
    bool& truncated
);

struct CardHistoryComparison {
  CardVersion from;
  CardVersion to;
  std::string summary;
  // The tags kept in the card's front matter that it gained and lost, in order. Those written in
  // its text show in the lines.
  std::vector<std::string> added_tags;
  std::vector<std::string> removed_tags;
  std::vector<CardDiffLine> lines;
  bool truncated = false;
};

struct CardHistoryChangeResult {
  holder::git::RevisionReferenceResult revision;
  std::optional<CardHistoryComparison> comparison;
};

class CardHistoryService {
 public:
  explicit CardHistoryService(std::size_t max_scanned_commits = 10'000)
      : max_scanned_commits_(max_scanned_commits) {}

  // Attaching or removing files, and commits that change their text or translations, are listed
  // alongside the card's own changes.
  CardHistoryPage list(
      const holder::model::Project& project,
      const std::string& card_id,
      std::size_t limit = 50,
      const std::optional<std::string>& cursor = std::nullopt,
      const CardAttachments& attachments = {}
  ) const;

  CardHistoryComparison compare(
      const holder::model::Project& project,
      const std::string& card_id,
      const std::optional<std::string>& from_oid,
      const std::optional<std::string>& to_oid = std::nullopt
  ) const;

  // Compare the state introduced by revision_reference against its first
  // parent. Merge commits deliberately use only their first parent; root
  // commits use the same previously-nonexistent state as compare(nullopt, to).
  // The revision result preserves typed not-found/ambiguous resolution and,
  // when resolved, contains the canonical full commit OID.
  CardHistoryChangeResult compare_change(
      const holder::model::Project& project,
      const std::string& card_id,
      const std::string& revision_reference
  ) const;

 private:
  std::size_t max_scanned_commits_;
};

} // namespace holder::history
