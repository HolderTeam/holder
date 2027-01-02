#pragma once

#include "git/GitOps.h"
#include "model/Identity.h"
#include "model/Milestone.h"
#include "model/Project.h"
#include "platform/Db.h"
#include "platform/Fs.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace holder::identity {

struct NotFound : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct MatchEvidence {
  std::set<std::string> proposals;
  std::set<std::string> confirmations;
  std::set<std::string> declines;

  bool connects() const { return !confirmations.empty() && declines.empty(); }
};

struct PersonGroup {
  std::set<std::string> members;
  std::map<std::pair<std::string, std::string>, MatchEvidence> matches;
};

struct HistoryError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct GitAuthorMatch {
  enum class Reason { Exact, Competing, NoClaim, Fallback, Invalid };
  Reason reason = Reason::NoClaim;
  std::optional<std::string> identity_id;
  std::vector<std::string> claim_ids;
};

struct ReviewedAuthor {
  std::string name;
  std::string email;
  std::vector<std::string> expected_claim_ids;
};

struct AuthorReview {
  std::string expected_head_oid;
  std::vector<ReviewedAuthor> authors;
  std::optional<std::string> previous_claim_id;
  std::optional<std::string> identity_id;
  std::optional<std::string> new_name;
  std::optional<std::variant<model::ClaimFrom, model::ClaimUntil>> validity;
  std::optional<std::string> asserted_by;
  std::optional<model::ClaimReference> source;
};

struct ResourceCredit {
  std::string field;
  int index;
  std::string text;
};

struct SearchPosition {
  // Whole name, leading prefix and later word, repeated for spelling variants.
  static constexpr int first_variant = 3;
  static constexpr int cards_only = 6;
  int tier = -1;
  double score = 0;
  std::string identity_id;
};

struct CardEvidence {
  std::string card_id;
  std::string title;
  std::string excerpt;
  std::vector<std::string> roles;
  long long role_count;
  bool phrase_match;
};

struct PersonMatch {
  SearchPosition position;
  std::optional<std::string> preferred_name;
  std::optional<model::Claim> matched_name;
  bool preferred = false;
  std::vector<CardEvidence> cards;
  long long card_count = 0;
};

struct PersonBriefing {
  struct CardLink {
    std::string card_id;
    std::string title;
    std::string role;
    long long updated_at;
  };
  struct ResourceClaim {
    std::string resource_id;
    std::string label;
    std::string claim_id;
    std::string role;
    long long updated_at;
  };
  std::vector<CardLink> recent_cards;
  std::vector<ResourceClaim> recent_resources;
  std::vector<model::Milestone> recorded_days;
  std::vector<model::Milestone> recorded_instants;
  std::vector<model::Milestone> unconfirmed_days;
  std::vector<model::Milestone> unconfirmed_instants;
  std::vector<model::Milestone> upcoming_days;
  std::vector<model::Milestone> upcoming_instants;
  std::vector<model::Milestone> responsible;
  std::vector<model::Milestone> promised_to;
  std::vector<std::string> more;
};

class IdentityStore {
  struct Access;

 public:
  explicit IdentityStore(platform::Db& db, git::GitOps* git = nullptr, core::Fs* fs = nullptr);
  IdentityStore(const IdentityStore&) = delete;
  IdentityStore& operator=(const IdentityStore&) = delete;

  // One project mutation, e.g. add a name claim and change the person's preferred name.
  // Callers allocate IDs with generate_id(project.id_scheme). Correct an assertion by adding
  // a new claim. When saving both together, list the original claim before its correction.
  // The only change to an existing assertion is withdrawal.
  void save(
      const std::string& project_id,
      const std::vector<model::Identity>& people,
      const std::vector<model::Claim>& claims
  );

  // The snapshot includes claims even when no person or card points at them.
  using RecoveryRecord = std::variant<model::Identity, model::Claim>;
  // Open before starting a read transaction. Access can finish an interrupted mutation
  // or rebuild the index. Keep the authenticated project locked across all pages.
  class RecoveryReader {
   public:
    RecoveryReader(IdentityStore& store, const std::string& project_id);
    ~RecoveryReader();
    std::vector<RecoveryRecord> read(const std::string& after, int limit) const;

   private:
    platform::Db& db_;
    std::unique_ptr<Access> access_;
  };
  // Recreate historical choices (including a subsequently withdrawn name) in a new project.
  void restore(
      const std::string& project_id,
      const std::vector<model::Identity>& people,
      const std::vector<model::Claim>& claims
  );

  std::optional<model::Identity> get(const std::string& project_id, const std::string& id);
  // Check access even for an empty choice. Home can arrive before a project's first pull.
  bool available(const model::Project& project, const std::optional<std::string>& id);
  std::optional<model::Claim> get_claim(const std::string& project_id, const std::string& id);
  model::Identity create(const std::string& project_id, std::int64_t now);
  model::Identity set_preferred_name(
      const std::string& project_id,
      const std::string& id,
      const std::optional<std::string>& expected,
      const std::optional<std::string>& name
  );
  // Assign an ID and check new references under the same project lock as the write.
  model::Claim add_claim(model::Claim claim);
  git::SaveAuthor save_author(
      const std::string& project_id,
      std::optional<git::AuthorMode> preview,
      const std::optional<git::AuthorChoice>& change = std::nullopt
  );
  git::GitHistoryPage git_authors(
      const std::string& project_id,
      const std::optional<std::string>& after,
      int limit
  );
  // Recheck all evidence before writing any part of a confirmed review.
  std::vector<model::Claim> apply_author_review(
      const std::string& project_id,
      const AuthorReview& review,
      std::int64_t now
  );
  std::vector<model::Claim> git_author_claims(
      const std::string& project_id,
      const std::optional<std::string>& identity_id,
      const std::string& after,
      int limit
  );
  std::vector<model::Claim> contributor_accounts(
      const std::string& project_id,
      std::int64_t as_of,
      const std::string& after,
      int limit
  );
  // One authenticated project snapshot for a history page. Only look up author
  // pairs on that page, then check each save against the pair's validity periods.
  class GitAuthorReader {
   public:
    GitAuthorReader(IdentityStore& store, const std::string& project_id);
    ~GitAuthorReader();
    GitAuthorMatch resolve(
        const std::string& name,
        const std::string& email,
        std::int64_t authored_at
    );
    std::optional<std::string> preferred_name(const std::string& identity_id);
    // Use the same project lock as resolve() while walking the commits it describes.
    struct Observations {
      std::optional<std::string> head_oid;
      git::GitHistoryPage history;
    };
    Observations observations(const std::optional<std::string>& after, int limit) const;

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
  };
  GitAuthorMatch resolve_git_author(
      const std::string& project_id,
      const std::string& name,
      const std::string& email,
      std::int64_t authored_at
  );
  PersonGroup group(const std::string& project_id, const std::string& identity_id);
  // Check the credit against the locked Resource and commit the quotation, match and
  // any withdrawal together. Generic add_claim never withdraws an earlier assertion.
  model::Claim add_resource_attribution(
      model::Claim claim,
      const std::optional<ResourceCredit>& credit
  );
  std::vector<model::Claim> attributions(
      const std::string& project_id,
      const model::ClaimReference& endpoint,
      const std::optional<std::string>& role,
      const std::string& after,
      int limit
  );
  model::Claim withdraw(const std::string& project_id, const std::string& id);
  std::vector<model::Identity> list(
      const std::string& project_id,
      const std::optional<std::string>& name,
      const std::string& after,
      int limit
  );
  std::vector<model::Identity> find_by_name(const std::string& project_id, const std::string& name);
  PersonBriefing briefing(
      const std::string& project_id,
      const std::string& identity_id,
      const std::string& since,
      const std::string& as_of,
      const std::string& until,
      const std::optional<std::string>& viewer_id,
      int limit
  );
  std::vector<PersonMatch> search(
      const std::string& project_id,
      const std::string& query,
      const SearchPosition& after,
      int limit
  );
  std::vector<model::Claim> claims_about(
      const std::string& project_id,
      const model::ClaimReference& subject,
      const std::string& after = {},
      int limit = -1
  );
  std::vector<model::Claim> claims_to(
      const std::string& project_id,
      const model::ClaimReference& target,
      const std::string& after = {},
      int limit = -1
  );
  std::vector<model::Claim> relationships(
      const std::string& project_id,
      const model::ClaimReference& endpoint,
      const std::string& after,
      int limit
  );

 private:
  void save_locked(
      const Access& access,
      const std::vector<model::Identity>& people,
      const std::vector<model::Claim>& claims,
      bool restoring = false
  );
  platform::Db& db_;
  std::unique_ptr<git::RealGitOps> owned_git_;
  git::GitOps& git_;
  core::RealFs real_fs_;
  core::Fs& fs_;
};

// An older client may have checked out records before its database had these tables.
// Call under the project lock, after handling any interrupted mutation.
bool needs_identity_index(platform::Db& db, const model::Project& project);

// Populate the new word index from existing live name keys inside the migration transaction.
void backfill_name_words(platform::Db& db);

// Rebuilder owns the project lock and transaction. An absent directory means no records.
void rebuild_identities(platform::Db& db, core::Fs& fs, const model::Project& project);

} // namespace holder::identity
