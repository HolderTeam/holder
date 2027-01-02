#include "identity/IdentityStore.h"

#include "card/CardMutation.h"
#include "card/MilestoneRepo.h"
#include "identity/IdentityManifest.h"
#include "identity/Uuid.h"
#include "model/ConflictError.h"
#include "model/GitLockedError.h"
#include "platform/Migrations.h"
#include "platform/PathText.h"
#include "platform/Tx.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "resource/ExtractionStore.h"
#include "resource/TranslationStore.h"
#include "text/Segment.h"
#include "text/Tokenize.h"
#include "text/Unicode.h"

#include <sqlite3.h>

#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <utility>

namespace holder::identity {
namespace {
using namespace holder::model;
using platform::Db;
namespace fs = std::filesystem;

// Store the complete record alongside just the fields used for lookup. In particular, no
// relationship key is unique: identical assertions can be made by different people.
class Statement {
 public:
  Statement(Db& db, const char* sql)
      : db_(db.handle()) {
    check(sqlite3_prepare_v2(db_, sql, -1, &statement_, nullptr));
  }
  ~Statement() { sqlite3_finalize(statement_); }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  void reset() { check(sqlite3_reset(statement_)); }

  void bind(int index, int value) { check(sqlite3_bind_int(statement_, index, value)); }
  void bind(int index, long long value) { check(sqlite3_bind_int64(statement_, index, value)); }
  void bind(int index, double value) { check(sqlite3_bind_double(statement_, index, value)); }

  void bind(int index, const std::string& value) {
    check(sqlite3_bind_text64(
        statement_,
        index,
        value.data(),
        value.size(),
        SQLITE_TRANSIENT,
        SQLITE_UTF8
    ));
  }

  bool next() {
    const int rc = sqlite3_step(statement_);
    if (rc == SQLITE_ROW) return true;
    if (rc != SQLITE_DONE) check(rc);
    return false;
  }

  bool missing(int column) const { return sqlite3_column_type(statement_, column) == SQLITE_NULL; }
  long long integer(int column) const { return sqlite3_column_int64(statement_, column); }
  double real(int column) const { return sqlite3_column_double(statement_, column); }

  std::string record(int column = 0) const {
    const auto* bytes = sqlite3_column_text(statement_, column);
    if (!bytes) throw IdentityRecordError("missing identity or claim data");
    return {
        reinterpret_cast<const char*>(bytes),
        static_cast<std::size_t>(sqlite3_column_bytes(statement_, column))
    };
  }

 private:
  void check(int rc) const {
    if (rc != SQLITE_OK)
      throw std::runtime_error(std::string("identity index: ") + sqlite3_errmsg(db_));
  }
  sqlite3* db_;
  sqlite3_stmt* statement_ = nullptr;
};

void index_person(Db& db, const Identity& person, const std::string& json) {
  Statement stmt(
      db,
      "INSERT INTO identities(project_id,identity_id,record_json) VALUES(?,?,?) "
      "ON CONFLICT(project_id,identity_id) DO UPDATE SET record_json=excluded.record_json;"
  );
  stmt.bind(1, person.project_id);
  stmt.bind(2, person.identity_id);
  stmt.bind(3, json);
  stmt.next();
}

// Keep a single copy of the full search spelling at offset zero. The bytes before
// a word can shrink (e.g. José -> Jose), so record its position in both spellings.
void index_name_words(
    Db& db,
    const std::string& project_id,
    const std::string& claim_id,
    const std::string& key
) {
  const auto segments = text::fallback_segments(key);
  Statement insert(
      db,
      "INSERT INTO claim_name_words(project_id,claim_id,start_byte,search_byte,word_key) "
      "VALUES(?1,?2,?3,?4,?5);"
  );
  insert.bind(1, project_id);
  insert.bind(2, claim_id);
  const auto add = [&](std::size_t start, std::size_t search_start, const std::string& word) {
    insert.bind(3, static_cast<int>(start));
    insert.bind(4, static_cast<int>(search_start));
    insert.bind(5, word);
    insert.next();
    insert.reset();
  };
  std::string search;
  std::size_t previous = 0;
  for (const auto& token : segments.tokens) {
    search.append(key, previous, token.start - previous);
    const auto original = std::string_view(key).substr(token.start, token.end - token.start);
    const auto word = text::name_search_key(original);
    if (token.start != 0) {
      const auto kind = text::token_kind(original);
      if (kind == text::TokenKind::Word || kind == text::TokenKind::Number)
        add(token.start, search.size(), word);
    }
    search += word;
    previous = token.end;
  }
  search.append(key, previous);
  add(0, 0, search);
}

void index_claim(Db& db, const Claim& claim, const std::string& json, bool include_words = true) {
  Statement stmt(
      db,
      "INSERT INTO claims(project_id,claim_id,subject_type,subject_id,property,"
      "target_type,target_id,name_key,record_json) VALUES(?,?,?,?,?,?,?,?,?) "
      "ON CONFLICT(project_id,claim_id) DO UPDATE SET "
      "name_key=excluded.name_key, record_json=excluded.record_json;"
  );
  stmt.bind(1, claim.project_id);
  stmt.bind(2, claim.claim_id);
  stmt.bind(3, claim.subject.object_type);
  stmt.bind(4, claim.subject.object_id);
  stmt.bind(5, claim.property);
  if (const auto* link = std::get_if<ClaimRelationship>(&claim.value)) {
    stmt.bind(6, link->target.object_type);
    stmt.bind(7, link->target.object_id);
  }
  std::string key;
  const bool is_name = claim.subject.object_type == "identity" && claim.property == "known_as";
  if (is_name && !claim.withdrawn) {
    if (const auto* name = std::get_if<ClaimText>(&claim.value)) {
      const auto spelling = text::trim_whitespace(name->text);
      if (!spelling.empty()) {
        key = text::caseless_key(spelling);
        stmt.bind(8, key);
      }
    }
  }
  stmt.bind(9, json);
  stmt.next();
  if (!include_words || !is_name) return;
  // A claim is immutable except for withdrawal. Rebuilds first delete the claims,
  // which also deletes their words via the composite foreign key.
  if (claim.withdrawn) {
    Statement remove(db, "DELETE FROM claim_name_words WHERE project_id=? AND claim_id=?;");
    remove.bind(1, claim.project_id);
    remove.bind(2, claim.claim_id);
    remove.next();
  } else if (!key.empty()) {
    index_name_words(db, claim.project_id, claim.claim_id, key);
  }
}

// A parser failure here concerns a stored file or index row, never the caller's new input.
template <typename T>
T stored_record(
    T (*parse)(const std::string&),
    const std::string& bytes,
    const std::string& source
) {
  try {
    return parse(bytes);
  } catch (const std::invalid_argument& error) {
    throw IdentityRecordError(source + ": " + error.what());
  }
}

std::optional<Identity> person_row(Db& db, const std::string& project_id, const std::string& id) {
  Statement stmt(db, "SELECT record_json FROM identities WHERE project_id=? AND identity_id=?;");
  stmt.bind(1, project_id);
  stmt.bind(2, id);
  if (!stmt.next()) return std::nullopt;
  return stored_record(parse_identity, stmt.record(), "identity index");
}

std::optional<Claim> claim_row(Db& db, const std::string& project_id, const std::string& id) {
  Statement stmt(db, "SELECT record_json FROM claims WHERE project_id=? AND claim_id=?;");
  stmt.bind(1, project_id);
  stmt.bind(2, id);
  if (!stmt.next()) return std::nullopt;
  return stored_record(parse_claim, stmt.record(), "claim index");
}

std::vector<Claim> matching_claims(
    Db& db,
    const char* sql,
    const std::string& project_id,
    const ClaimReference& ref,
    const std::string& after,
    int limit
) {
  Statement stmt(db, sql);
  stmt.bind(1, project_id);
  stmt.bind(2, ref.object_type);
  stmt.bind(3, ref.object_id);
  stmt.bind(4, after);
  stmt.bind(5, limit);
  std::vector<Claim> claims;
  while (stmt.next())
    claims.push_back(stored_record(parse_claim, stmt.record(), "claim index"));
  return claims;
}

Project require_project(Db& db, const std::string& project_id) {
  const auto project = project::ProjectRepo(db).get(project_id);
  if (!project) throw NotFound("project not found");
  return *project;
}

const std::string& key_id(const Project& project) {
  if (!project.project_key_id || project.project_key_id->empty())
    throw privacy::PrivacyError(
        privacy::PrivacyErrorCode::KeyMaterialMissing,
        "project has no key ID"
    );
  return *project.project_key_id;
}

// Only ordinary .json files are records. Finder metadata and interrupted .holder-write-*
// files can share a directory with them. Reject links before checking the extension.
bool is_record_file(const fs::directory_entry& entry) {
  if (entry.is_symlink()) throw std::runtime_error("symlink in identity records");
  if (entry.is_directory()) return false;
  if (!entry.is_regular_file()) throw std::runtime_error("unexpected file in identity records");
  return entry.path().extension() == ".json" &&
         !privacy::left_by_the_system(path_to_utf8(entry.path().filename()));
}

std::string read_record(core::Fs& files, const Project& project, const std::string& path) {
  core::require_no_link_below(path_from_utf8(project.root_path), path);
  const auto raw = files.read_file(path_from_utf8(project.root_path) / path);
  if (project.privacy_mode == "plain") return raw;
  return privacy::decrypt_project_blob(project.project_id, key_id(project), raw);
}

// Refuse to create over an unindexed file or replace a file that has gone missing, changed
// outside Holder, or can no longer be decoded. The caller can rebuild and retry.
template <typename T>
void check_original(
    core::Fs& files,
    const Project& project,
    const std::string& path,
    const std::optional<T>& indexed,
    T (*parse)(const std::string&)
) {
  core::require_no_link_below(path_from_utf8(project.root_path), path);
  const auto absolute = path_from_utf8(project.root_path) / path;
  if (files.exists(absolute) != indexed.has_value() ||
      (indexed && (!fs::is_regular_file(absolute) || fs::hard_link_count(absolute) != 1 ||
                   stored_record(parse, read_record(files, project, path), path) != *indexed)))
    throw ConflictError("identity record differs from the index: " + path);
}

void check_name(Db& db, const Identity& person, bool selecting) {
  if (!person.preferred_name_claim_id) return;
  const auto name = claim_row(db, person.project_id, *person.preferred_name_claim_id);
  // During reconstruction an unavailable or withdrawn name is retained for the unnamed fallback.
  if (!name) {
    if (selecting) throw NotFound("preferred name claim not found");
    return;
  }
  const auto* spelling = std::get_if<ClaimText>(&name->value);
  if (name->subject != ClaimReference{"identity", person.identity_id} ||
      name->property != "known_as" || !spelling ||
      (selecting && (name->withdrawn || text::trim_whitespace(spelling->text).empty())))
    throw std::invalid_argument("invalid preferred name claim");
}

// Only a new assertion needs its endpoints to exist. Old citations survive trash, purge
// and withdrawal, and must remain readable even when a source has disappeared.
void require_reference(Db& db, const std::string& project_id, const ClaimReference& ref) {
  const char* sql;
  if (ref.object_type == "identity")
    sql = "SELECT 1 FROM identities WHERE project_id=? AND identity_id=?";
  else if (ref.object_type == "claim")
    sql = "SELECT 1 FROM claims WHERE project_id=? AND claim_id=?";
  else if (ref.object_type == "card")
    sql = "SELECT 1 FROM cards WHERE project_id=? AND card_id=? AND deleted_at IS NULL";
  else if (ref.object_type == "resource")
    sql = "SELECT 1 FROM resources WHERE project_id=? AND resource_id=? AND type NOT IN (?,?)";
  else
    throw std::invalid_argument("unknown claim reference type");
  Statement stmt(db, sql);
  stmt.bind(1, project_id);
  stmt.bind(2, ref.object_id);
  if (ref.object_type == "resource") {
    stmt.bind(3, resource::extraction_suppression_type);
    stmt.bind(4, resource::translation_suppression_type);
  }
  if (!stmt.next()) throw NotFound("claim reference not found in this project");
}

void require_claim_references(Db& db, const Claim& claim) {
  const auto& project = claim.project_id;
  require_reference(db, project, claim.subject);
  if (const auto* link = std::get_if<ClaimRelationship>(&claim.value))
    require_reference(db, project, link->target);
  if (claim.asserted_by) require_reference(db, project, {"identity", *claim.asserted_by});
  if (claim.source) require_reference(db, project, *claim.source);
}

// These two shapes also identify eligible claims from an older project or another
// device. An unrelated text claim, a self-link or a dated assertion cannot join people.
const ClaimReference* match_target(const Claim& claim) {
  const auto* link = std::get_if<ClaimRelationship>(&claim.value);
  if (claim.property != "same_person_as" || claim.subject.object_type != "identity" || !link ||
      link->target.object_type != "identity" || link->target == claim.subject || claim.validity ||
      claim.corrects)
    return nullptr;
  return &link->target;
}

const ClaimText* match_decision(const Claim& claim) {
  const auto* choice = std::get_if<ClaimText>(&claim.value);
  if (claim.property != "same_person_decision" || claim.subject.object_type != "claim" || !choice ||
      (choice->text != "confirm" && choice->text != "decline") || claim.validity || claim.corrects)
    return nullptr;
  return choice;
}

// A human-readable, unambiguous key in the existing text claim format. Do not
// case-fold, normalise or split a no-reply address to match a different author.
bool author_part(std::string_view part) {
  return !text::trim_whitespace(part).empty() &&
         part.find_first_of("<>\r\n\0", 0, 5) == std::string_view::npos;
}

bool fallback_address(std::string_view email) {
  return text::caseless_key(text::trim_whitespace(email)) == "holder@localhost";
}

bool is_git_author(const Claim& claim) {
  const auto* value = std::get_if<ClaimText>(&claim.value);
  if (claim.property != "git_author" || claim.subject.object_type != "identity" || !value)
    return false;
  std::string_view key = value->text;
  const auto split = key.find(" <");
  if (split == std::string_view::npos || !key.ends_with('>')) return false;
  const auto email = key.substr(split + 2, key.size() - split - 3);
  return author_part(key.substr(0, split)) && author_part(email) && !fallback_address(email);
}

bool applies_at(const Claim& claim, std::int64_t when) {
  if (!claim.validity) return true;
  if (const auto* from = std::get_if<ClaimFrom>(&*claim.validity)) {
    // The manifest rejects non-positive durations and overflowing exclusive ends.
    return when >= from->valid_from &&
           (!from->duration_seconds || when < from->valid_from + *from->duration_seconds);
  }
  return when < std::get<ClaimUntil>(*claim.validity).valid_until;
}

void check_match(Db& db, const Claim& claim) {
  if (claim.property == "same_person_as" && !match_target(claim))
    throw std::invalid_argument("a match requires two different people and no dates or correction");
  if (claim.property != "same_person_decision") return;
  if (!match_decision(claim))
    throw std::invalid_argument("expected a confirmation or decline about a match proposal");
  const auto proposal = claim_row(db, claim.project_id, claim.subject.object_id);
  if (!proposal) throw NotFound("match proposal not found");
  const auto* target = match_target(*proposal);
  if (!target) throw std::invalid_argument("expected a same_person_as proposal");
  if (proposal->withdrawn) throw ConflictError("match proposal is withdrawn");
  require_reference(db, claim.project_id, proposal->subject);
  require_reference(db, claim.project_id, *target);
}

// Quote both whole phrases and individual words. Only Holder supplies FTS operators.
std::string literal_phrase(std::string_view text) {
  std::string phrase = "\"";
  for (const char ch : text) {
    if (ch == '"') phrase += '"';
    phrase += ch;
  }
  phrase += '"';
  return phrase;
}

std::string all_words(std::string_view query) {
  // Use the card index's own word boundaries, including for punctuation and accents.
  std::set<std::string> seen;
  std::string expression;
  for (const auto& token : text::index_tokens(query)) {
    if (!seen.insert(token.normalized).second) continue;
    if (!expression.empty()) expression += " AND ";
    expression += literal_phrase(query.substr(token.start, token.end - token.start));
  }
  return seen.size() > 1 ? expression : std::string{};
}

} // namespace

// Scope the lock and the key to one operation, including reads from the local projection.
struct IdentityStore::Access {
  Project project;
  git::GitOperationGuard lock;
  privacy::ProjectKeyScope keys;

  Access(IdentityStore& owner, const std::string& project_id)
      : project(require_project(owner.db_, project_id)),
        lock(owner.git_.lock_operation(path_from_utf8(project.root_path))) {
    // A keyring entry alone does not prove that this project can be unlocked. Authenticate
    // its manifest before returning cached plaintext or encrypting new data with this key.
    if (project.privacy_mode == "encrypted_git") {
      core::require_no_link_below(
          path_from_utf8(project.root_path),
          project::kProjectBootstrapPath
      );
      core::require_no_link_below(path_from_utf8(project.root_path), project::kProjectManifestPath);
      const auto disk = project::read_project_manifest(path_from_utf8(project.root_path));
      if (disk.project_id != project_id || disk.privacy_mode != project.privacy_mode ||
          disk.project_key_id != project.project_key_id)
        throw privacy::PrivacyError(
            privacy::PrivacyErrorCode::EnvelopeMetadataMismatch,
            "identity project metadata mismatch"
        );
    }
    if (card::CardMutation::pending(path_from_utf8(project.root_path))) {
      index::FtsIndexer fts(owner.db_);
      store::Rebuilder(owner.db_, &fts, &owner.fs_).rebuild_project(project);
    } else if (needs_identity_index(owner.db_, project)) {
      platform::Tx tx(owner.db_);
      rebuild_identities(owner.db_, owner.fs_, project);
      tx.commit();
    }
  }
};

IdentityStore::IdentityStore(Db& db, git::GitOps* git, core::Fs* files)
    : db_(db),
      owned_git_(git ? nullptr : std::make_unique<git::RealGitOps>()),
      git_(git ? *git : *owned_git_),
      fs_(files ? *files : real_fs_) {}

std::optional<Identity> IdentityStore::get(const std::string& project_id, const std::string& id) {
  Access access(*this, project_id);
  return person_row(db_, project_id, id);
}

bool IdentityStore::available(const Project& project, const std::optional<std::string>& id) {
  if (fs::exists(path_from_utf8(project.root_path) / project::kPendingRecoveryPath) &&
      !project::has_project_manifest(path_from_utf8(project.root_path)))
    return false;
  Access access(*this, project.project_id);
  return id && person_row(db_, project.project_id, *id).has_value();
}

std::optional<Claim> IdentityStore::get_claim(
    const std::string& project_id,
    const std::string& id
) {
  Access access(*this, project_id);
  return claim_row(db_, project_id, id);
}

std::vector<Identity> IdentityStore::find_by_name(
    const std::string& project_id,
    const std::string& name
) {
  return list(project_id, name, "", -1);
}

std::vector<Identity> IdentityStore::list(
    const std::string& project_id,
    const std::optional<std::string>& name,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  Statement stmt(
      db_,
      name
          ? "SELECT record_json FROM identities WHERE project_id=?1 AND identity_id>?2 "
            "AND identity_id IN (SELECT subject_id FROM claims WHERE project_id=?1 AND name_key=?4) "
            "ORDER BY identity_id LIMIT ?3;"
          : "SELECT record_json FROM identities WHERE project_id=?1 AND identity_id>?2 "
            "ORDER BY identity_id LIMIT ?3;"
  );
  stmt.bind(1, project_id);
  stmt.bind(2, after);
  stmt.bind(3, limit);
  if (name) {
    const auto spelling = text::trim_whitespace(*name);
    if (spelling.empty()) throw std::invalid_argument("name must not be blank");
    stmt.bind(4, text::caseless_key(spelling));
  }
  std::vector<Identity> people;
  while (stmt.next())
    people.push_back(stored_record(parse_identity, stmt.record(), "identity index"));
  return people;
}

PersonBriefing IdentityStore::briefing(
    const std::string& project_id,
    const std::string& identity_id,
    const std::string& since,
    const std::string& as_of,
    const std::string& until,
    const std::optional<std::string>& viewer_id,
    int limit
) {
  if (limit < 1 || limit > 20) throw std::invalid_argument("invalid briefing limit");
  if (viewer_id == identity_id) throw std::invalid_argument("the viewer must be another person");
  const auto first = milestone_datetime_epoch(since);
  const auto now = milestone_datetime_epoch(as_of);
  const auto last = milestone_datetime_epoch(until);
  const auto first_day = since.substr(0, 10);
  const auto today = as_of.substr(0, 10);
  const auto last_day = until.substr(0, 10);
  if (first > now || now > last || first_day > today || today > last_day)
    throw std::invalid_argument("briefing bounds must be in order for both days and instants");

  // Access can finish recovery before opening one consistent snapshot for every section.
  Access access(*this, project_id);
  platform::Tx read(db_, platform::Tx::Mode::Read);
  if (!person_row(db_, project_id, identity_id) ||
      (viewer_id && !person_row(db_, project_id, *viewer_id)))
    throw NotFound("identity not found");

  PersonBriefing result;
  auto recent = [&](const char* sql, const char* name, auto append) {
    Statement rows(db_, sql);
    rows.bind(1, project_id);
    rows.bind(2, identity_id);
    rows.bind(3, first);
    rows.bind(4, now);
    rows.bind(5, limit + 1);
    int count = 0;
    while (rows.next()) {
      if (count++ == limit) {
        result.more.emplace_back(name);
        break;
      }
      append(rows);
    }
  };
  // Without ANALYZE, SQLite can scan the date range once per link or visit all project
  // claims. Drive these reads by the person, then fetch each linked source by ID.
  recent(
      R"sql(
SELECT c.card_id, c.title, l.kind, c.updated_at
FROM card_links l INDEXED BY idx_card_links_to
CROSS JOIN cards c INDEXED BY idx_cards_project_card_id
  ON c.project_id = l.project_id AND c.card_id = l.from_card_id
WHERE l.project_id = ?1 AND l.to_card_id = ?2 AND l.to_type = 'identity'
  AND (l.target_project_id IS NULL OR l.target_project_id = ?1)
  AND c.deleted_at IS NULL AND c.updated_at BETWEEN ?3 AND ?4
ORDER BY c.updated_at DESC, c.card_id, l.kind LIMIT ?5
)sql",
      "recent_cards",
      [&](const Statement& row) {
        result.recent_cards.push_back({row.record(0), row.record(1), row.record(2), row.integer(3)}
        );
      }
  );
  // A credit string alone does not identify anyone. Keep the assertion ID and the
  // original relationship property, even when two sources disagree.
  recent(
      R"sql(
SELECT r.resource_id, r.label, a.claim_id, a.property, r.updated_at
FROM claims a INDEXED BY idx_claims_target
CROSS JOIN resources r ON r.project_id = a.project_id AND r.resource_id = a.subject_id
WHERE a.project_id = ?1 AND a.target_type = 'identity' AND a.target_id = ?2
  AND a.subject_type = 'resource' AND r.updated_at BETWEEN ?3 AND ?4
  AND r.type NOT IN ('extraction_suppression', 'translation_suppression')
  AND json_extract(a.record_json, '$.withdrawn') = 0
ORDER BY r.updated_at DESC, r.resource_id, a.claim_id LIMIT ?5
)sql",
      "recent_resources",
      [&](const Statement& row) {
        result.recent_resources.push_back(
            {row.record(0), row.record(1), row.record(2), row.record(3), row.integer(4)}
        );
      }
  );

  card::MilestoneRepo milestones(db_);
  auto section = [&](const char* name, const card::PersonMilestoneQuery& query) {
    auto page = milestones.list_for_person(project_id, identity_id, query, limit);
    if (page.next) result.more.emplace_back(name);
    return std::move(page.items);
  };
  using card::MeetingSection;
  auto meetings = [&](const char* name, MeetingSection group, bool days) {
    card::PersonMilestoneQuery query;
    query.role = "participant";
    query.counterpart_id = viewer_id;
    query.kind = "meeting";
    query.meeting_section = group;
    query.date_role = group == MeetingSection::Recorded ? "occurred" : "start";
    if (group != MeetingSection::Recorded) query.outcome = "outstanding";
    const bool upcoming = group == MeetingSection::Upcoming;
    if (days) {
      query.first_day = upcoming ? today : first_day;
      query.last_day = upcoming ? last_day : today;
    } else {
      query.first_instant = upcoming ? now : first;
      query.last_instant = upcoming ? last : now;
    }
    return section(name, query);
  };
  result.recorded_days = meetings("recorded_days", MeetingSection::Recorded, true);
  result.recorded_instants = meetings("recorded_instants", MeetingSection::Recorded, false);
  result.unconfirmed_days = meetings("unconfirmed_days", MeetingSection::Unconfirmed, true);
  result.unconfirmed_instants =
      meetings("unconfirmed_instants", MeetingSection::Unconfirmed, false);
  result.upcoming_days = meetings("upcoming_days", MeetingSection::Upcoming, true);
  result.upcoming_instants = meetings("upcoming_instants", MeetingSection::Upcoming, false);

  card::PersonMilestoneQuery work;
  work.counterpart_id = viewer_id;
  work.outcome = "outstanding";
  work.role = "responsible";
  result.responsible = section("responsible", work);
  work.role = "promised_to";
  result.promised_to = section("promised_to", work);
  read.commit();
  return result;
}

std::vector<PersonMatch> IdentityStore::search(
    const std::string& project_id,
    const std::string& query,
    const SearchPosition& after,
    int limit
) {
  Access access(*this, project_id);
  // Seek by the broader spelling, then rank the original folded spelling first.
  // Binary ranges use FF as a bound above every UTF-8 suffix. For later words,
  // verify the entire phrase at the indexed offset, including any following words.
  const auto key = text::caseless_key(query);
  const auto search = text::name_search_key(key);
  const auto tokens = text::fallback_segments(search).tokens;
  // Choose one card query for the entire project before paging. Only a phrase on a live
  // card linked to an existing person can rule out the fallback. Keep both lookups driven
  // by FTS and use that same expression for scoring and highlighting.
  Statement stmt(db_, R"sql(
WITH name_matches AS (
  SELECT c.subject_id AS person, c.claim_id, c.name_key,
         CASE WHEN c.name_key = ?2 THEN 0
              WHEN c.name_key >= ?2 AND c.name_key < (?2 || X'FF') THEN 1
              WHEN w.word_key = ?9 THEN 3 ELSE 4 END AS tier
  FROM claim_name_words w
  CROSS JOIN claims c ON c.project_id = w.project_id AND c.claim_id = w.claim_id
  WHERE w.project_id = ?1 AND w.start_byte = 0
    AND w.word_key >= ?9 AND w.word_key < (?9 || X'FF')
  UNION ALL
  SELECT c.subject_id, c.claim_id, c.name_key,
         CASE WHEN substr(CAST(c.name_key AS BLOB), w.start_byte + 1, length(CAST(?2 AS BLOB)))
                        = CAST(?2 AS BLOB) THEN 2 ELSE 5 END
  FROM claim_name_words w
  CROSS JOIN claim_name_words f ON f.project_id = w.project_id AND f.claim_id = w.claim_id
                              AND f.start_byte = 0
  CROSS JOIN claims c ON c.project_id = w.project_id AND c.claim_id = w.claim_id
  WHERE w.project_id = ?1 AND w.start_byte > 0
    AND w.word_key >= ?8 AND w.word_key < (?8 || X'FF')
    AND substr(CAST(f.word_key AS BLOB), w.search_byte + 1, length(CAST(?9 AS BLOB))) = CAST(?9 AS BLOB)
), names AS (
  SELECT person, claim_id, tier,
         row_number() OVER (PARTITION BY person ORDER BY tier, name_key, claim_id) AS position
  FROM name_matches
), linked AS NOT MATERIALIZED (
  SELECT c.card_id, l.to_card_id AS person
  FROM cards c
  CROSS JOIN card_links l ON l.project_id = ?1 AND l.from_card_id = c.card_id
  WHERE c.project_id = ?1 AND c.deleted_at IS NULL
    AND l.to_type = 'identity' AND (l.target_project_id IS NULL OR l.target_project_id = ?1)
), card_query AS MATERIALIZED (
  SELECT CASE WHEN ?10 = '' OR EXISTS (
    SELECT 1 FROM cards_fts
    CROSS JOIN linked l ON l.card_id = cards_fts.card_id
    CROSS JOIN identities i ON i.project_id = ?1 AND i.identity_id = l.person
    WHERE cards_fts.project_id = ?1 AND cards_fts MATCH ?3
  ) THEN ?3 ELSE ?10 END AS pattern
), hits AS MATERIALIZED (
  SELECT DISTINCT l.person, l.card_id, cards_fts.rowid AS doc, bm25(cards_fts) AS score
  FROM card_query q CROSS JOIN cards_fts
  CROSS JOIN linked l ON l.card_id = cards_fts.card_id
  WHERE cards_fts.project_id = ?1 AND cards_fts MATCH q.pattern
), candidates AS (
  SELECT person, tier, 0.0 AS score, claim_id FROM names WHERE position = 1
  UNION ALL
  SELECT person, 6, min(score), NULL FROM hits GROUP BY person
), best AS (
  SELECT person, min(tier) AS tier, CASE WHEN min(tier) = 6 THEN min(score) ELSE 0.0 END AS score,
         max(claim_id) AS claim_id
  FROM candidates GROUP BY person
), page AS MATERIALIZED (
  SELECT b.* FROM best b
  CROSS JOIN identities i ON i.project_id = ?1 AND i.identity_id = b.person
  WHERE (b.tier, b.score, b.person) > (?4, ?5, ?6)
  ORDER BY b.tier, b.score, b.person LIMIT ?7
), ranked AS (
  SELECT h.*, count(*) OVER (PARTITION BY person) AS card_count,
         row_number() OVER (PARTITION BY person ORDER BY score, card_id) AS position
  FROM hits h WHERE person IN (SELECT person FROM page)
), selected_cards AS MATERIALIZED (
  SELECT r.*, c.title, q.pattern = ?3 AS phrase_match,
         (SELECT snippet(cards_fts, -1, '[', ']', '...', 16)
          FROM cards_fts WHERE rowid = r.doc AND cards_fts MATCH q.pattern) AS excerpt
  FROM ranked r CROSS JOIN cards c ON c.card_id = r.card_id AND c.project_id = ?1
  CROSS JOIN card_query q
  WHERE r.position <= 3
), roles AS (
  SELECT c.person, c.card_id, l.kind,
         count(*) OVER (PARTITION BY c.person, c.card_id) AS role_count,
         row_number() OVER (PARTITION BY c.person, c.card_id ORDER BY l.kind) AS position
  FROM selected_cards c CROSS JOIN card_links l
    ON l.project_id = ?1 AND l.from_card_id = c.card_id AND l.to_card_id = c.person
  WHERE l.to_type = 'identity' AND (l.target_project_id IS NULL OR l.target_project_id = ?1)
)
SELECT p.person, p.tier, p.score, i.record_json, n.record_json,
       c.card_count, c.card_id, c.title, c.excerpt, r.kind, r.role_count, c.phrase_match
FROM page p CROSS JOIN identities i ON i.project_id = ?1 AND i.identity_id = p.person
LEFT JOIN claims n ON n.project_id = ?1 AND n.claim_id = p.claim_id
LEFT JOIN selected_cards c ON c.person = p.person
LEFT JOIN roles r ON r.person = p.person AND r.card_id = c.card_id AND r.position <= 3
ORDER BY p.tier, p.score, p.person, c.position, r.position
)sql");
  stmt.bind(1, project_id);
  stmt.bind(2, key);
  stmt.bind(3, literal_phrase(query));
  stmt.bind(4, after.tier);
  stmt.bind(5, after.score);
  stmt.bind(6, after.identity_id);
  stmt.bind(7, limit);
  stmt.bind(8, tokens.empty() ? search : search.substr(0, tokens.front().end));
  stmt.bind(9, search);
  stmt.bind(10, all_words(query));

  std::vector<PersonMatch> results;
  while (stmt.next()) {
    const auto id = stmt.record(0);
    if (results.empty() || results.back().position.identity_id != id) {
      auto& match = results.emplace_back();
      match.position = {static_cast<int>(stmt.integer(1)), stmt.real(2), id};
      const auto person = stored_record(parse_identity, stmt.record(3), "identity index");
      if (person.project_id != project_id || person.identity_id != id)
        throw IdentityRecordError("mismatched identity in search index");
      const auto spelling = [&](const Claim& claim) {
        const auto* name = std::get_if<ClaimText>(&claim.value);
        if (claim.project_id != project_id || claim.subject != ClaimReference{"identity", id} ||
            claim.property != "known_as" || claim.withdrawn || !name)
          throw IdentityRecordError("invalid name in search index");
        return name->text;
      };
      if (!stmt.missing(4)) {
        match.matched_name = stored_record(parse_claim, stmt.record(4), "claim index");
        const auto name = spelling(*match.matched_name);
        match.preferred = person.preferred_name_claim_id == match.matched_name->claim_id;
        if (match.preferred) match.preferred_name = name;
      }
      if (!match.preferred && person.preferred_name_claim_id) {
        const auto display = claim_row(db_, project_id, *person.preferred_name_claim_id);
        if (display && !display->withdrawn) match.preferred_name = spelling(*display);
      }
      match.card_count = stmt.integer(5);
    }
    if (stmt.missing(6)) continue;
    auto& cards = results.back().cards;
    if (cards.empty() || cards.back().card_id != stmt.record(6))
      cards.push_back(
          {stmt.record(6),
           stmt.record(7),
           stmt.record(8),
           {},
           stmt.integer(10),
           stmt.integer(11) != 0}
      );
    cards.back().roles.push_back(stmt.record(9));
  }
  return results;
}

std::vector<Claim> IdentityStore::claims_about(
    const std::string& project_id,
    const ClaimReference& subject,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  return matching_claims(
      db_,
      "SELECT record_json FROM claims WHERE project_id=? AND subject_type=? "
      "AND subject_id=? AND claim_id>? ORDER BY claim_id LIMIT ?;",
      project_id,
      subject,
      after,
      limit
  );
}

std::vector<Claim> IdentityStore::claims_to(
    const std::string& project_id,
    const ClaimReference& target,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  return matching_claims(
      db_,
      "SELECT record_json FROM claims WHERE project_id=? AND target_type=? "
      "AND target_id=? AND claim_id>? ORDER BY claim_id LIMIT ?;",
      project_id,
      target,
      after,
      limit
  );
}

std::vector<Claim> IdentityStore::relationships(
    const std::string& project_id,
    const ClaimReference& endpoint,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  return matching_claims(
      db_,
      "SELECT record_json FROM claims WHERE project_id=?1 AND target_id IS NOT NULL AND "
      "((subject_type=?2 AND subject_id=?3) OR (target_type=?2 AND target_id=?3)) "
      "AND claim_id>?4 ORDER BY claim_id LIMIT ?5;",
      project_id,
      endpoint,
      after,
      limit
  );
}

Identity IdentityStore::create(const std::string& project_id, std::int64_t now) {
  Access access(*this, project_id);
  Identity person{project_id, generate_id(access.project.id_scheme), now, std::nullopt};
  save_locked(access, {person}, {});
  return person;
}

Identity IdentityStore::set_preferred_name(
    const std::string& project_id,
    const std::string& id,
    const std::optional<std::string>& expected,
    const std::optional<std::string>& name
) {
  Access access(*this, project_id);
  auto person = person_row(db_, project_id, id);
  if (!person) throw NotFound("identity not found");
  if (person->preferred_name_claim_id != expected)
    throw ConflictError("the preferred name has changed");
  // A no-op save skips validation. A reselected name may have been withdrawn since it was chosen.
  if (name == expected) check_name(db_, *person, true);
  person->preferred_name_claim_id = name;
  save_locked(access, {*person}, {});
  return *person;
}

Claim IdentityStore::add_claim(Claim claim) {
  const auto& project = claim.project_id;
  Access access(*this, project);
  claim.claim_id = generate_id(access.project.id_scheme);
  require_claim_references(db_, claim);
  check_match(db_, claim);
  if (claim.property == "git_author" && !is_git_author(claim))
    throw std::invalid_argument("expected a non-fallback Git author Name <email> on a person");
  if (claim.corrects) {
    const auto original = claim_row(db_, project, *claim.corrects);
    if (!original) throw NotFound("claim to correct not found");
    if (original->subject != claim.subject || original->property != claim.property)
      throw std::invalid_argument("a correction must concern the same subject and property");
  }
  save_locked(access, {}, {claim});
  return claim;
}

static IdentityStore::GitAuthorReader::Observations read_authors(
    const Project& project,
    const std::optional<std::string>& after,
    int limit
) {
  try {
    git::GitRepo repo;
    repo.open_existing(path_from_utf8(project.root_path));
    const auto count = static_cast<std::size_t>(limit);
    auto head = repo.head_oid();
    auto page = repo.history_all(count, after, count + 1, git::HistoryDetail::AuthorOnly);
    if (head != repo.head_oid())
      throw std::invalid_argument("Git history changed. Restart the listing.");
    return {std::move(head), std::move(page)};
  } catch (const std::invalid_argument&) {
    throw;
  } catch (const std::exception&) {
    throw HistoryError("could not read project Git authors");
  }
}

git::SaveAuthor IdentityStore::save_author(
    const std::string& project_id,
    std::optional<git::AuthorMode> preview,
    const std::optional<git::AuthorChoice>& change
) {
  Access access(*this, project_id);
  try {
    git::GitRepo repo;
    repo.open_existing_without_config_changes(path_from_utf8(access.project.root_path));
    return change ? repo.set_save_author(*change) : repo.save_author(preview);
  } catch (const model::ConflictError&) {
    throw;
  } catch (const model::GitLockedError&) {
    throw;
  } catch (const std::runtime_error&) {
    throw HistoryError("could not access this project's Git author settings");
  }
}

git::GitHistoryPage IdentityStore::git_authors(
    const std::string& project_id,
    const std::optional<std::string>& after,
    int limit
) {
  Access access(*this, project_id);
  return read_authors(access.project, after, limit).history;
}

// Read the project's own assertions in one pass. Keep competing associations so a
// viewer cannot silently choose one person for an account claimed by several.
std::vector<Claim> IdentityStore::contributor_accounts(
    const std::string& project_id,
    std::int64_t as_of,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  Statement rows(db_, R"sql(
SELECT c.record_json FROM claims c
CROSS JOIN identities i ON i.project_id = c.project_id AND i.identity_id = c.subject_id
WHERE c.project_id = ?1 AND c.claim_id > ?2 AND c.subject_type = 'identity'
  AND c.property = 'account'
ORDER BY c.claim_id
)sql");
  rows.bind(1, project_id);
  rows.bind(2, after);
  std::vector<Claim> result;
  while (result.size() < static_cast<std::size_t>(limit) && rows.next()) {
    auto claim = stored_record(parse_claim, rows.record(), "contributor account");
    if (!claim.withdrawn && std::holds_alternative<ClaimAccount>(claim.value) &&
        applies_at(claim, as_of))
      result.push_back(std::move(claim));
  }
  return result;
}

std::vector<Claim> IdentityStore::git_author_claims(
    const std::string& project_id,
    const std::optional<std::string>& identity_id,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  if (identity_id) require_reference(db_, project_id, {"identity", *identity_id});
  Statement rows(db_, R"sql(
SELECT c.record_json FROM claims c INDEXED BY idx_claims_git_listing
CROSS JOIN identities i ON i.project_id = c.project_id AND i.identity_id = c.subject_id
WHERE c.project_id = ?1 AND c.subject_type = 'identity' AND c.property = 'git_author'
  AND c.claim_id > ?2 AND (?3 IS NULL OR c.subject_id = ?3)
  AND json_extract(c.record_json, '$.withdrawn') = 0
ORDER BY c.claim_id
)sql");
  rows.bind(1, project_id);
  rows.bind(2, after);
  if (identity_id) rows.bind(3, *identity_id);
  std::vector<Claim> result;
  while (result.size() < static_cast<std::size_t>(limit) && rows.next()) {
    auto claim = stored_record(parse_claim, rows.record(), "Git author index");
    if (is_git_author(claim)) result.push_back(std::move(claim));
  }
  return result;
}

namespace {

// Use exactly the same live evidence for History and the last check before a review write.
struct AuthorEvidence {
  Statement rows;
  std::map<std::string, std::vector<Claim>> pairs;

  AuthorEvidence(Db& db, const std::string& project_id)
      : rows(db, R"sql(
SELECT c.record_json FROM claims c INDEXED BY idx_claims_git_author
CROSS JOIN identities i ON i.project_id = c.project_id AND i.identity_id = c.subject_id
WHERE c.project_id = ?1 AND c.subject_type = 'identity' AND c.property = 'git_author'
  AND json_extract(c.record_json, '$.value.text') = ?2
ORDER BY c.claim_id
)sql") {
    rows.bind(1, project_id);
  }

  const std::vector<Claim>& evidence(const std::string& key) {
    auto [found, inserted] = pairs.try_emplace(key);
    if (!inserted) return found->second;
    rows.reset();
    rows.bind(2, key);
    while (rows.next()) {
      auto claim = stored_record(parse_claim, rows.record(), "Git author index");
      // Some SQLite versions truncate JSON strings at a NUL. Recheck the original bytes.
      const auto* value = std::get_if<ClaimText>(&claim.value);
      if (!claim.withdrawn && value && value->text == key)
        found->second.push_back(std::move(claim));
    }
    return found->second;
  }
};

} // namespace

std::vector<Claim> IdentityStore::apply_author_review(
    const std::string& project_id,
    const AuthorReview& review,
    std::int64_t now
) {
  Access access(*this, project_id);
  const auto& project = access.project;
  if (review.authors.empty() || review.authors.size() > 200 ||
      (review.previous_claim_id && review.authors.size() != 1))
    throw std::invalid_argument("review one to 200 authors, or one association to change");
  if (read_authors(project, {}, 1).head_oid != review.expected_head_oid)
    throw ConflictError("project history changed. Review the commits again.");

  AuthorEvidence live(db_, project_id);
  std::set<std::string> seen;
  std::vector<Claim> changes;
  for (const auto& pair : review.authors) {
    const auto key = pair.name + " <" + pair.email + ">";
    if (!author_part(pair.name) || !author_part(pair.email) || fallback_address(pair.email) ||
        !seen.insert(key).second)
      throw std::invalid_argument("expected distinct, complete, non-fallback Git authors");
    std::vector<std::string> ids;
    for (const auto& claim : live.evidence(key)) {
      ids.push_back(claim.claim_id);
      if (claim.claim_id == review.previous_claim_id) {
        changes.push_back(claim);
        changes.back().withdrawn = true;
      }
    }
    if (ids != pair.expected_claim_ids)
      throw ConflictError("the Git author claims changed. Review the evidence again.");
  }
  // Corrections can change the person, but only for the original exact author pair.
  if (review.previous_claim_id && changes.empty())
    throw ConflictError("the selected claim is not live for this Git author");

  std::vector<Identity> people;
  auto person = review.identity_id;
  if (review.new_name) {
    if (person || text::trim_whitespace(*review.new_name).empty())
      throw std::invalid_argument("choose one person or supply a nonblank new name");
    person = generate_id(project.id_scheme);
    Claim name;
    name.project_id = project_id;
    name.claim_id = generate_id(project.id_scheme);
    name.subject = {"identity", *person};
    name.property = "known_as";
    name.value = ClaimText{*review.new_name};
    name.recorded_at = now;
    name.asserted_by = review.asserted_by;
    people.push_back({project_id, *person, now, name.claim_id});
    changes.push_back(std::move(name));
  } else if (person) {
    require_reference(db_, project_id, {"identity", *person});
  } else if (!review.previous_claim_id) {
    throw std::invalid_argument("an association needs a person");
  }
  if (review.asserted_by) require_reference(db_, project_id, {"identity", *review.asserted_by});
  if (review.source) require_reference(db_, project_id, *review.source);
  if (person) {
    for (const auto& pair : review.authors) {
      Claim claim;
      claim.project_id = project_id;
      claim.claim_id = generate_id(project.id_scheme);
      claim.subject = {"identity", *person};
      claim.property = "git_author";
      claim.value = ClaimText{pair.name + " <" + pair.email + ">"};
      claim.recorded_at = now;
      claim.validity = review.validity;
      claim.asserted_by = review.asserted_by;
      claim.source = review.source;
      claim.corrects = review.previous_claim_id;
      changes.push_back(std::move(claim));
    }
  }
  save_locked(access, people, changes);
  return changes;
}

struct IdentityStore::GitAuthorReader::Impl {
  Db& db;
  Access access;
  platform::Tx snapshot;
  AuthorEvidence live;
  std::map<std::string, std::optional<std::string>> names;

  Impl(IdentityStore& store, const std::string& project_id)
      : db(store.db_),
        access(store, project_id),
        snapshot(db, platform::Tx::Mode::Read),
        live(db, project_id) {}
};

IdentityStore::GitAuthorReader::GitAuthorReader(IdentityStore& store, const std::string& project_id)
    : impl_(std::make_unique<Impl>(store, project_id)) {}

IdentityStore::GitAuthorReader::~GitAuthorReader() = default;

IdentityStore::GitAuthorReader::Observations IdentityStore::GitAuthorReader::observations(
    const std::optional<std::string>& after,
    int limit
) const {
  return read_authors(impl_->access.project, after, limit);
}

std::optional<std::string> IdentityStore::GitAuthorReader::preferred_name(
    const std::string& identity_id
) {
  auto [found, inserted] = impl_->names.try_emplace(identity_id);
  if (!inserted) return found->second;
  const auto& project = impl_->access.project.project_id;
  const auto person = person_row(impl_->db, project, identity_id);
  if (person && person->preferred_name_claim_id) {
    const auto display = claim_row(impl_->db, project, *person->preferred_name_claim_id);
    if (display && !display->withdrawn &&
        display->subject == ClaimReference{"identity", identity_id} &&
        display->property == "known_as") {
      const auto* name = std::get_if<ClaimText>(&display->value);
      if (name && !text::trim_whitespace(name->text).empty()) found->second = name->text;
    }
  }
  return found->second;
}

GitAuthorMatch IdentityStore::GitAuthorReader::resolve(
    const std::string& name,
    const std::string& email,
    std::int64_t authored_at
) {
  using Reason = GitAuthorMatch::Reason;
  if (fallback_address(email)) return {Reason::Fallback, {}, {}};
  if (!author_part(name) || !author_part(email)) return {Reason::Invalid, {}, {}};
  GitAuthorMatch result;
  for (const auto& claim : impl_->live.evidence(name + " <" + email + ">")) {
    if (!applies_at(claim, authored_at)) continue;
    result.claim_ids.push_back(claim.claim_id);
    if (result.reason == Reason::NoClaim) {
      result.identity_id = claim.subject.object_id;
      result.reason = Reason::Exact;
    } else if (result.identity_id != claim.subject.object_id) {
      result.identity_id.reset();
      result.reason = Reason::Competing;
    }
  }
  return result;
}

GitAuthorMatch IdentityStore::resolve_git_author(
    const std::string& project_id,
    const std::string& name,
    const std::string& email,
    std::int64_t authored_at
) {
  return GitAuthorReader(*this, project_id).resolve(name, email, authored_at);
}

PersonGroup IdentityStore::group(const std::string& project_id, const std::string& identity_id) {
  Access access(*this, project_id);
  platform::Tx read(db_, platform::Tx::Mode::Read);
  require_reference(db_, project_id, {"identity", identity_id});

  // Seek from either endpoint without scanning the project's other claims. An
  // unavailable endpoint can still be cited in history but cannot be a member.
  Statement adjacent(db_, R"sql(
SELECT p.record_json FROM claims p INDEXED BY idx_claims_subject
CROSS JOIN identities i ON i.project_id = p.project_id AND i.identity_id = p.target_id
WHERE p.project_id = ?1 AND p.subject_type = 'identity' AND p.subject_id = ?2
  AND p.property = 'same_person_as' AND p.target_type = 'identity'
UNION ALL
SELECT p.record_json FROM claims p INDEXED BY idx_claims_target
CROSS JOIN identities i ON i.project_id = p.project_id AND i.identity_id = p.subject_id
WHERE p.project_id = ?1 AND p.target_type = 'identity' AND p.target_id = ?2
  AND p.property = 'same_person_as' AND p.subject_type = 'identity'
)sql");
  Statement decisions(db_, R"sql(
SELECT record_json FROM claims INDEXED BY idx_claims_subject
WHERE project_id = ?1 AND subject_type = 'claim' AND subject_id = ?2
  AND property = 'same_person_decision'
)sql");
  adjacent.bind(1, project_id);
  decisions.bind(1, project_id);
  PersonGroup result;
  std::vector<std::string> pending{identity_id};
  while (!pending.empty()) {
    auto current = std::move(pending.back());
    pending.pop_back();
    if (!result.members.insert(current).second) continue;

    // Collect all proposals for each neighbour before following any of them.
    // Opposite decisions can arrive on separate devices or on reversed proposals.
    std::map<std::string, MatchEvidence> neighbours;
    adjacent.reset();
    adjacent.bind(2, current);
    while (adjacent.next()) {
      const auto proposal = stored_record(parse_claim, adjacent.record(), "match proposal");
      const auto* target = match_target(proposal);
      if (proposal.withdrawn || !target) continue;
      const auto& other = current == proposal.subject.object_id ? target->object_id
                                                                : proposal.subject.object_id;
      if (result.members.contains(other)) continue;
      auto& pair = neighbours[other];
      pair.proposals.insert(proposal.claim_id);
      decisions.reset();
      decisions.bind(2, proposal.claim_id);
      while (decisions.next()) {
        const auto vote = stored_record(parse_claim, decisions.record(), "match decision");
        const auto* choice = match_decision(vote);
        if (vote.withdrawn || !choice) continue;
        auto& ids = choice->text == "confirm" ? pair.confirmations : pair.declines;
        ids.insert(vote.claim_id);
      }
    }
    for (auto& [other, pair] : neighbours) {
      if (pair.connects()) pending.push_back(other);
      result.matches.emplace(std::minmax(current, other), std::move(pair));
    }
  }
  read.commit();
  return result;
}

Claim IdentityStore::add_resource_attribution(
    Claim claim,
    const std::optional<ResourceCredit>& credit
) {
  const auto& project = claim.project_id;
  Access access(*this, project);
  const auto* link = std::get_if<ClaimRelationship>(&claim.value);
  if (claim.subject.object_type != "resource" || !link || link->target.object_type != "identity")
    throw std::invalid_argument("expected a Resource to person relationship");
  require_claim_references(db_, claim);
  std::vector<Claim> changes;
  if (claim.corrects) {
    auto old = claim_row(db_, project, *claim.corrects);
    if (!old) throw NotFound("attribution to replace not found");
    const auto* target = std::get_if<ClaimRelationship>(&old->value);
    if (old->subject != claim.subject || old->property != claim.property || !target ||
        target->target.object_type != "identity")
      throw std::invalid_argument("expected an attribution for this Resource and role");
    if (old->withdrawn) throw ConflictError("attribution has already been withdrawn");
    old->withdrawn = true;
    changes.push_back(std::move(*old));
  }
  if (credit) {
    // The Resource's owner was checked above. Check the position and spelling while
    // holding the same project lock as the write, even for two identical names.
    Statement entry(
        db_,
        "SELECT value FROM resource_metadata WHERE resource_id=? AND property=? AND value_index=?"
    );
    entry.bind(1, claim.subject.object_id);
    entry.bind(2, credit->field);
    entry.bind(3, credit->index);
    if (!entry.next() || entry.record() != credit->text)
      throw ConflictError("the Resource credit no longer matches");
    Claim quote;
    quote.project_id = project;
    quote.claim_id = generate_id(access.project.id_scheme);
    quote.subject = claim.subject;
    quote.property = "credit:" + std::to_string(credit->index) + ":" + credit->field;
    quote.value = ClaimText{credit->text};
    quote.recorded_at = claim.recorded_at;
    quote.asserted_by = claim.asserted_by;
    quote.source = claim.source;
    claim.source = ClaimReference{"claim", quote.claim_id};
    changes.push_back(std::move(quote));
  }
  claim.claim_id = generate_id(access.project.id_scheme);
  changes.push_back(claim);
  save_locked(access, {}, changes);
  return claim;
}

std::vector<Claim> IdentityStore::attributions(
    const std::string& project_id,
    const ClaimReference& endpoint,
    const std::optional<std::string>& role,
    const std::string& after,
    int limit
) {
  Access access(*this, project_id);
  require_reference(db_, project_id, endpoint);
  // Start with the requested endpoint's index. Filter both ends and the role before
  // applying the limit so missing sources and other roles cannot consume a page.
  const bool by_person = endpoint.object_type == "identity";
  const std::string sql = std::string("SELECT a.record_json FROM claims a INDEXED BY ") +
                          (by_person ? "idx_claims_target" : "idx_claims_subject") + R"sql(
CROSS JOIN resources r ON r.project_id = a.project_id AND r.resource_id = a.subject_id
CROSS JOIN identities i ON i.project_id = a.project_id AND i.identity_id = a.target_id
WHERE a.project_id = ?1 AND a.subject_type = 'resource' AND a.target_type = 'identity'
  AND r.type NOT IN (?5, ?6)
  AND a.property IN ('creator', 'sender', 'recipient', 'depicted_person')
  AND (?3 IS NULL OR a.property = ?3)
  AND json_extract(a.record_json, '$.withdrawn') = 0 AND a.claim_id > ?4
  AND )sql" + (by_person ? "a.target_id" : "a.subject_id") +
                          " = ?2 ORDER BY a.claim_id LIMIT ?7";
  Statement rows(db_, sql.c_str());
  rows.bind(1, project_id);
  rows.bind(2, endpoint.object_id);
  if (role) rows.bind(3, *role);
  rows.bind(4, after);
  rows.bind(5, resource::extraction_suppression_type);
  rows.bind(6, resource::translation_suppression_type);
  rows.bind(7, limit);
  std::vector<Claim> out;
  while (rows.next())
    out.push_back(stored_record(parse_claim, rows.record(), "claim index"));
  return out;
}

Claim IdentityStore::withdraw(const std::string& project_id, const std::string& id) {
  Access access(*this, project_id);
  auto claim = claim_row(db_, project_id, id);
  if (!claim) throw NotFound("claim not found");
  claim->withdrawn = true;
  save_locked(access, {}, {*claim});
  return *claim;
}

void IdentityStore::save(
    const std::string& project_id,
    const std::vector<Identity>& people,
    const std::vector<Claim>& claims
) {
  Access access(*this, project_id);
  save_locked(access, people, claims);
}

IdentityStore::RecoveryReader::RecoveryReader(IdentityStore& store, const std::string& project_id)
    : db_(store.db_),
      access_(std::make_unique<Access>(store, project_id)) {}

IdentityStore::RecoveryReader::~RecoveryReader() = default;

std::vector<IdentityStore::RecoveryRecord> IdentityStore::RecoveryReader::read(
    const std::string& after,
    int limit
) const {
  const auto& project_id = access_->project.project_id;
  const auto after_id = after.empty() ? "" : after.substr(after.find('/') + 1);
  std::vector<RecoveryRecord> out;
  // Two indexed seeks, so a page boundary never requires rescanning earlier records.
  if (!after.starts_with("claim/")) {
    Statement people(
        db_,
        "SELECT record_json FROM identities WHERE project_id=? AND identity_id>? "
        "ORDER BY identity_id LIMIT ?;"
    );
    people.bind(1, project_id);
    people.bind(2, after_id);
    people.bind(3, limit);
    while (people.next())
      out.emplace_back(stored_record(parse_identity, people.record(), "identity index"));
  }
  if (out.size() < static_cast<std::size_t>(limit)) {
    Statement claims(
        db_,
        "SELECT record_json FROM claims WHERE project_id=? AND claim_id>? "
        "ORDER BY claim_id LIMIT ?;"
    );
    claims.bind(1, project_id);
    claims.bind(2, after.starts_with("claim/") ? after_id : "");
    claims.bind(3, limit - static_cast<int>(out.size()));
    while (claims.next())
      out.emplace_back(stored_record(parse_claim, claims.record(), "claim index"));
  }
  return out;
}

void IdentityStore::restore(
    const std::string& project_id,
    const std::vector<Identity>& people,
    const std::vector<Claim>& claims
) {
  Access access(*this, project_id);
  save_locked(access, people, claims, true);
}

void IdentityStore::save_locked(
    const Access& access,
    const std::vector<Identity>& people,
    const std::vector<Claim>& claims,
    bool restoring
) {
  const auto& project = access.project;
  const auto& project_id = project.project_id;
  git_.open_for_writing(path_from_utf8(project.root_path));
  platform::Tx tx(db_);
  std::vector<std::pair<std::string, std::string>> writes;
  std::vector<std::string> paths;
  std::set<std::string> seen;
  auto prepare = [&](const std::string& path, const std::string& json) {
    paths.push_back(path);
    writes.emplace_back(
        path,
        project.privacy_mode == "plain"
            ? json
            : privacy::encrypt_project_blob(project_id, key_id(project), json)
    );
  };

  for (const auto& claim : claims) {
    const auto path = claim_rel_path(claim.claim_id);
    if (claim.project_id != project_id || !seen.insert(path).second)
      throw std::invalid_argument("foreign or duplicate claim in change");
    auto prior = claim_row(db_, project_id, claim.claim_id);
    check_original(fs_, project, path, prior, parse_claim);
    if (prior) {
      if (*prior == claim) continue;
      prior->withdrawn = true;
      if (*prior != claim) throw ConflictError("correct an assertion with a new claim");
    } else {
      // Check new names on both the individual and batch save paths. A legacy blank
      // spelling must still be readable and withdrawable.
      if (claim.property == "known_as") {
        const auto* name = std::get_if<ClaimText>(&claim.value);
        if (claim.subject.object_type != "identity" || !name ||
            text::trim_whitespace(name->text).empty())
          throw std::invalid_argument("a name must be nonblank text about a person");
      }
      if (!restoring && claim.corrects && !claim_row(db_, project_id, *claim.corrects))
        throw std::invalid_argument("missing claim to correct");
    }
    const auto json = render_claim(claim);
    index_claim(db_, claim, json);
    prepare(path, json);
  }
  for (const auto& person : people) {
    const auto path = identity_rel_path(person.identity_id);
    if (person.project_id != project_id || !seen.insert(path).second)
      throw std::invalid_argument("foreign or duplicate identity in change");
    const auto prior = person_row(db_, project_id, person.identity_id);
    check_original(fs_, project, path, prior, parse_identity);
    if (prior == person) continue;
    if (prior && prior->created_at != person.created_at)
      throw ConflictError("identity creation time is immutable");
    check_name(db_, person, !restoring);
    const auto json = render_identity(person);
    index_person(db_, person, json);
    prepare(path, json);
  }
  if (paths.empty()) return;
  card::commit_project_mutation(
      fs_,
      git_,
      project,
      tx,
      paths,
      {},
      writes,
      "Update identities and claims"
  );
}

void backfill_name_words(Db& db) {
  Statement names(
      db,
      "SELECT project_id,claim_id,name_key FROM claims WHERE name_key IS NOT NULL;"
  );
  while (names.next())
    index_name_words(db, names.record(0), names.record(1), names.record(2));
}

bool needs_identity_index(Db& db, const Project& project) {
  Statement existing(
      db,
      "SELECT 1 FROM identities WHERE project_id=?1 UNION ALL "
      "SELECT 1 FROM claims WHERE project_id=?1 LIMIT 1;"
  );
  existing.bind(1, project.project_id);
  if (existing.next()) return false;
  for (const auto* directory : {"identities", "claims"}) {
    core::require_no_link_below(path_from_utf8(project.root_path), directory);
    const auto path = path_from_utf8(project.root_path) / directory;
    if (!fs::is_directory(path)) continue;
    for (const auto& entry : fs::recursive_directory_iterator(path)) {
      if (is_record_file(entry)) return true;
    }
  }
  return false;
}

void rebuild_identities(Db& db, core::Fs& files, const Project& project) {
  if (sqlite3_get_autocommit(db.handle()) != 0)
    throw std::invalid_argument("identity rebuild requires a transaction");
  privacy::ProjectKeyScope keys;
  for (const auto* sql :
       {"DELETE FROM identities WHERE project_id=?;", "DELETE FROM claims WHERE project_id=?;"}) {
    Statement remove(db, sql);
    remove.bind(1, project.project_id);
    remove.next();
  }
  const fs::path root = path_from_utf8(project.root_path);
  // Index all assertions first so checking a preferred name never depends on traversal order.
  // Offline recovery can preview a v21–v23 database before the new word index exists.
  const bool include_words = platform::Migrations::read_schema_version(db) >= 24;
  for (const std::string directory : {"claims", "identities"}) {
    core::require_no_link_below(root, directory);
    if (!files.exists(root / directory)) continue;
    for (const auto& entry : fs::recursive_directory_iterator(root / directory)) {
      if (!is_record_file(entry)) continue;
      const auto path = path_to_generic_utf8(entry.path().lexically_relative(root));
      if (!is_identity_record_path(path))
        throw IdentityRecordError("unexpected file in " + directory);
      const auto json = read_record(files, project, path);
      try {
        if (directory == "claims") {
          const auto claim = parse_claim(json);
          if (claim.project_id != project.project_id || claim_rel_path(claim.claim_id) != path)
            throw std::invalid_argument("claim project or path mismatch");
          index_claim(db, claim, json, include_words);
        } else {
          const auto person = parse_identity(json);
          if (person.project_id != project.project_id ||
              identity_rel_path(person.identity_id) != path)
            throw std::invalid_argument("identity project or path mismatch");
          check_name(db, person, false);
          index_person(db, person, json);
        }
      } catch (const std::invalid_argument& error) {
        throw IdentityRecordError(path + ": " + error.what());
      }
    }
  }
}

} // namespace holder::identity
