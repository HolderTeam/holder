// People and claims for both the embedded and HTTP contracts.
#include "api/Contract.h"

#include "api/CardAccess.h"
#include "api/CardCursor.h"
#include "api/CoreErrors.h"
#include "api/MilestoneRows.h"
#include "home/ProjectList.h"
#include "identity/IdentityStore.h"
#include "identity/Uuid.h"
#include "project/ProjectRepo.h"
#include "text/Segment.h"

#include <algorithm>
#include <iterator>

namespace holder::contract {
namespace {

template <class F> auto with_people(holder_context& context, F operation) {
  return with_contract_errors([&] {
    identity::IdentityStore store(context.db, context.git);
    try {
      return operation(store);
    } catch (const identity::HistoryError& error) {
      throw HistoryUnavailable(error.what());
    } catch (const identity::NotFound& error) {
      throw NotFound(error.what());
    } catch (const std::invalid_argument& error) {
      throw InvalidArgument(error.what());
    }
  });
}

Identity person(const model::Identity& record) {
  return {record.project_id, record.identity_id, record.created_at, record.preferred_name_claim_id};
}

template <class Kind> model::ClaimReference reference(Kind kind, const std::string& id) {
  switch (kind) {
  case Kind::Identity:
    return {"identity", id};
  case Kind::Card:
    return {"card", id};
  case Kind::Resource:
    return {"resource", id};
  case Kind::Claim:
    return {"claim", id};
  }
  throw InvalidArgument("unknown claim reference type");
}

ClaimReference reference(const model::ClaimReference& ref) {
  using Kind = ClaimReferenceObjectType;
  if (ref.object_type == "identity") return {Kind::Identity, ref.object_id};
  if (ref.object_type == "card") return {Kind::Card, ref.object_id};
  if (ref.object_type == "resource") return {Kind::Resource, ref.object_id};
  return {Kind::Claim, ref.object_id};
}

std::optional<std::variant<model::ClaimFrom, model::ClaimUntil>> period(
    const std::optional<ClaimValidity>& validity
) {
  if (!validity) return std::nullopt;
  if (const auto* from = std::get_if<ClaimFrom>(&*validity))
    return model::ClaimFrom{from->valid_from, from->duration_seconds};
  return model::ClaimUntil{std::get<ClaimUntil>(*validity).valid_until};
}

model::Claim assertion(const std::string& project_id, const NewClaim& input) {
  model::Claim out;
  out.project_id = project_id;
  out.recorded_at = now_epoch_seconds();
  out.subject = reference(input.subject.object_type, input.subject.object_id);
  out.property = input.property;
  if (const auto* text = std::get_if<ClaimText>(&input.value))
    out.value = model::ClaimText{text->text};
  else if (const auto* account = std::get_if<ClaimAccount>(&input.value))
    out.value = model::ClaimAccount{
        account->service,
        account->host,
        account->identifier_type == ClaimAccountIdentifierType::Id ? "id" : "login",
        account->identifier
    };
  else {
    const auto& target = std::get<ClaimRelationship>(input.value).target;
    out.value = model::ClaimRelationship{reference(target.object_type, target.object_id)};
  }
  out.validity = period(input.validity);
  out.asserted_by = input.asserted_by;
  if (input.source) out.source = reference(input.source->object_type, input.source->object_id);
  out.corrects = input.corrects;
  return out;
}

Claim claim_result(const model::Claim& record) {
  Claim out;
  out.project_id = record.project_id;
  out.claim_id = record.claim_id;
  out.subject = reference(record.subject);
  out.property = record.property;
  if (const auto* text = std::get_if<model::ClaimText>(&record.value))
    out.value = ClaimText{ClaimTextKind::Text, text->text};
  else if (const auto* account = std::get_if<model::ClaimAccount>(&record.value))
    out.value = ClaimAccount{
        ClaimAccountKind::Account,
        account->service,
        account->host,
        account->identifier_type == "id" ? ClaimAccountIdentifierType::Id
                                         : ClaimAccountIdentifierType::Login,
        account->identifier
    };
  else
    out.value = ClaimRelationship{
        ClaimRelationshipKind::Reference,
        reference(std::get<model::ClaimRelationship>(record.value).target)
    };
  if (record.validity) {
    if (const auto* from = std::get_if<model::ClaimFrom>(&*record.validity))
      out.validity = ClaimFrom{ClaimFromKind::From, from->valid_from, from->duration_seconds};
    else
      out.validity = ClaimUntil{
          ClaimUntilKind::Until,
          std::get<model::ClaimUntil>(*record.validity).valid_until
      };
  }
  out.recorded_at = record.recorded_at;
  out.asserted_by = record.asserted_by;
  if (record.source) out.source = reference(*record.source);
  out.corrects = record.corrects;
  out.withdrawn = record.withdrawn;
  return out;
}

nlohmann::json decode_page(
    const std::string& cursor,
    const nlohmann::json& query,
    const char* field
) {
  const auto decoded = nlohmann::json::parse(cursor_detail::from_hex(cursor), nullptr, false);
  if (!decoded.is_object() || !decoded.contains("query") || decoded.at("query") != query ||
      !decoded.contains(field) || !decoded.at(field).is_string())
    throw InvalidArgument("invalid cursor for this query");
  const auto after = decoded.at(field).get<std::string>();
  if (std::string_view(field) == "oid") {
    if (after.size() != 40 || after.find_first_not_of("0123456789abcdef") != std::string::npos)
      throw InvalidArgument("invalid Git author cursor");
  } else if (!identity::is_valid_uuid(after))
    throw InvalidArgument("invalid cursor");
  return decoded;
}

std::string page_after(
    const std::optional<std::string>& cursor,
    const nlohmann::json& query,
    const char* field
) {
  if (!cursor) return {};
  return decode_page(*cursor, query, field).at(field).get<std::string>();
}

Page<Claim> claim_page(std::vector<model::Claim> records, const nlohmann::json& query, int limit) {
  Page<Claim> page;
  if (records.size() > static_cast<std::size_t>(limit)) {
    records.pop_back();
    page.next_cursor = encode_cursor({{"query", query}, {"claim_id", records.back().claim_id}});
  }
  page.items.reserve(records.size());
  for (const auto& record : records)
    page.items.push_back(claim_result(record));
  return page;
}

template <typename Role> std::string resource_role(Role role) {
  switch (role) {
  case Role::Creator:
    return "creator";
  case Role::Sender:
    return "sender";
  case Role::Recipient:
    return "recipient";
  case Role::DepictedPerson:
    return "depicted_person";
  }
  throw InvalidArgument("unknown Resource role");
}

template <typename Role>
Page<Claim> attributions(
    holder_context& context,
    const std::string& project_id,
    const model::ClaimReference& endpoint,
    const std::optional<Role>& filter,
    int limit,
    const std::optional<std::string>& cursor
) {
  std::optional<std::string> role;
  if (filter) role = resource_role(*filter);
  const nlohmann::json query = {
      {"project_id", project_id},
      {"object_type", endpoint.object_type},
      {"object_id", endpoint.object_id},
      {"role", role.value_or("")}
  };
  const auto after = page_after(cursor, query, "claim_id");
  return with_people(context, [&](auto& store) {
    return claim_page(
        store.attributions(project_id, endpoint, role, after, limit + 1),
        query,
        limit
    );
  });
}

MyIdentity my_identity(
    holder_context& context,
    const std::string& project_id,
    const std::optional<home::IdentityChange>& change
) {
  return with_people(context, [&](auto& store) {
    const auto lock = home::hold_project_list();
    const auto project = project::ProjectRepo(context.db).get(project_id);
    if (!project) throw NotFound("project not found");
    if (change && !store.available(*project, change->selected) && change->selected)
      throw NotFound("identity not found in this project");
    std::optional<git::RealGitOps> own_git;
    auto& git = context.git ? *context.git : own_git.emplace();
    const auto id = home::my_identity(context.db, git, *project, now_epoch_seconds(), change);
    return MyIdentity{project_id, id, change ? id.has_value() : store.available(*project, id)};
  });
}

} // namespace

MyIdentity get_my_identity(holder_context& context, std::string project_id) {
  return my_identity(context, project_id, std::nullopt);
}

MyIdentity set_my_identity(
    holder_context& context,
    std::string project_id,
    const MyIdentityChoice& choice
) {
  return my_identity(
      context,
      project_id,
      home::IdentityChange{choice.expected_identity_id, choice.identity_id}
  );
}

namespace {

std::optional<git::AuthorMode> preview_mode(GetMyCommitAuthorPreview preview) {
  switch (preview) {
  case GetMyCommitAuthorPreview::Current:
    return std::nullopt;
  case GetMyCommitAuthorPreview::Automatic:
    return git::AuthorMode::Automatic;
  case GetMyCommitAuthorPreview::Anonymous:
    return git::AuthorMode::Anonymous;
  case GetMyCommitAuthorPreview::Git:
    return git::AuthorMode::Git;
  case GetMyCommitAuthorPreview::Github:
    return git::AuthorMode::Github;
  case GetMyCommitAuthorPreview::Pseudonym:
    return git::AuthorMode::Pseudonym;
  }
  throw InvalidArgument("unknown author preview");
}

git::AuthorMode chosen_mode(MyCommitAuthorChoiceMode mode) {
  switch (mode) {
  case MyCommitAuthorChoiceMode::Automatic:
    return git::AuthorMode::Automatic;
  case MyCommitAuthorChoiceMode::Anonymous:
    return git::AuthorMode::Anonymous;
  case MyCommitAuthorChoiceMode::Git:
    return git::AuthorMode::Git;
  case MyCommitAuthorChoiceMode::Github:
    return git::AuthorMode::Github;
  case MyCommitAuthorChoiceMode::Pseudonym:
    return git::AuthorMode::Pseudonym;
  case MyCommitAuthorChoiceMode::Custom:
    return git::AuthorMode::Custom;
  }
  throw InvalidArgument("unknown author choice");
}

MyCommitAuthorMode author_mode(git::AuthorMode mode) {
  switch (mode) {
  case git::AuthorMode::Automatic:
    return MyCommitAuthorMode::Automatic;
  case git::AuthorMode::Anonymous:
    return MyCommitAuthorMode::Anonymous;
  case git::AuthorMode::Git:
    return MyCommitAuthorMode::Git;
  case git::AuthorMode::Github:
    return MyCommitAuthorMode::Github;
  case git::AuthorMode::Pseudonym:
    return MyCommitAuthorMode::Pseudonym;
  case git::AuthorMode::Custom:
    return MyCommitAuthorMode::Custom;
  }
  throw InvalidArgument("unknown author mode");
}

MyCommitAuthorSource author_source(git::AuthorSource source) {
  switch (source) {
  case git::AuthorSource::Host:
    return MyCommitAuthorSource::Host;
  case git::AuthorSource::Git:
    return MyCommitAuthorSource::Git;
  case git::AuthorSource::Github:
    return MyCommitAuthorSource::Github;
  case git::AuthorSource::Custom:
    return MyCommitAuthorSource::Custom;
  case git::AuthorSource::Pseudonym:
    return MyCommitAuthorSource::Pseudonym;
  case git::AuthorSource::Anonymous:
    return MyCommitAuthorSource::Anonymous;
  case git::AuthorSource::Unavailable:
    return MyCommitAuthorSource::Unavailable;
  case git::AuthorSource::Invalid:
    return MyCommitAuthorSource::Invalid;
  }
  throw InvalidArgument("unknown author source");
}

MyCommitAuthor credit(const std::string& project_id, const git::SaveAuthor& save) {
  return {
      project_id,
      save.revision,
      author_mode(save.mode),
      author_source(save.source),
      save.author.name,
      save.author.email
  };
}

} // namespace

MyCommitAuthor get_my_commit_author(
    holder_context& context,
    std::string project_id,
    GetMyCommitAuthorPreview preview
) {
  return with_people(context, [&](auto& store) {
    return credit(project_id, store.save_author(project_id, preview_mode(preview)));
  });
}

MyCommitAuthor set_my_commit_author(
    holder_context& context,
    std::string project_id,
    const MyCommitAuthorChoice& choice
) {
  return with_people(context, [&](auto& store) {
    const git::AuthorChoice change{
        chosen_mode(choice.mode),
        {choice.name, choice.email},
        choice.expected_revision
    };
    const auto saved = store.save_author(project_id, std::nullopt, change);
    // Release the project lock before taking Home's list lock.
    std::optional<git::RealGitOps> own_git;
    auto& git = context.git ? *context.git : own_git.emplace();
    home::save_author_changed(context.db, git, project_id, now_epoch_seconds());
    return credit(project_id, saved);
  });
}

Identity create_identity(holder_context& context, std::string project_id) {
  return with_people(context, [&](auto& store) {
    return person(store.create(project_id, now_epoch_seconds()));
  });
}

IdentityBriefing get_identity_briefing(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    std::string since,
    std::string as_of,
    std::string until,
    std::optional<std::string> viewer_id,
    std::int32_t limit
) {
  return with_people(context, [&](auto& store) {
    const auto evidence =
        store.briefing(project_id, identity_id, since, as_of, until, viewer_id, limit);
    IdentityBriefing out;
    out.project_id = project_id;
    out.identity_id = identity_id;
    out.viewer_id = viewer_id;
    for (const auto& card : evidence.recent_cards)
      out.recent_cards.push_back({card.card_id, card.title, card.role, card.updated_at});
    for (const auto& resource : evidence.recent_resources)
      out.recent_resources.push_back(
          {resource.resource_id,
           resource.label,
           resource.claim_id,
           resource.role,
           resource.updated_at}
      );
    out.recorded_days = to_milestones(evidence.recorded_days);
    out.recorded_instants = to_milestones(evidence.recorded_instants);
    out.unconfirmed_days = to_milestones(evidence.unconfirmed_days);
    out.unconfirmed_instants = to_milestones(evidence.unconfirmed_instants);
    out.upcoming_days = to_milestones(evidence.upcoming_days);
    out.upcoming_instants = to_milestones(evidence.upcoming_instants);
    out.responsible = to_milestones(evidence.responsible);
    out.promised_to = to_milestones(evidence.promised_to);
    out.more = evidence.more;
    return out;
  });
}

Identity get_identity(holder_context& context, std::string project_id, std::string identity_id) {
  return with_people(context, [&](auto& store) {
    const auto record = store.get(project_id, identity_id);
    if (!record) throw NotFound("identity not found");
    return person(*record);
  });
}

Page<Identity> list_identities(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> name,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const nlohmann::json query = {{"project_id", project_id}, {"name", name.value_or("")}};
  const auto after = page_after(cursor, query, "identity_id");
  return with_people(context, [&](auto& store) {
    Page<Identity> page;
    for (const auto& record : store.list(project_id, name, after, limit + 1)) {
      if (page.items.size() == static_cast<std::size_t>(limit)) {
        page.next_cursor = encode_cursor(
            {{"query", query}, {"identity_id", page.items.back().identity_id}}
        );
        break;
      }
      page.items.push_back(person(record));
    }
    return page;
  });
}

Page<IdentitySearchHit> search_identities(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  q = std::string(text::trim_whitespace(q));
  if (q.empty() || q.find('\0') != std::string::npos)
    throw InvalidArgument("a search needs non-blank text without NUL");
  if (limit < 1 || limit > 100) throw InvalidArgument("invalid search limit");
  const nlohmann::json query = {{"project_id", project_id}, {"q", q}, {"order", "linked_words"}};
  identity::SearchPosition after;
  if (cursor) {
    const auto decoded = decode_page(*cursor, query, "identity_id");
    if (!decoded.contains("tier") || !decoded.contains("score") || !decoded.at("score").is_number())
      throw InvalidArgument("invalid search cursor");
    const auto tier = cursor_detail::integer(decoded.at("tier"));
    const auto score = decoded.at("score").get<double>();
    constexpr auto cards_only = identity::SearchPosition::cards_only;
    if (tier < 0 || tier > cards_only || score > 0 || (tier != cards_only && score != 0))
      throw InvalidArgument("invalid search cursor");
    after = {static_cast<int>(tier), score, decoded.at("identity_id").get<std::string>()};
  }
  return with_people(context, [&](auto& store) {
    Page<IdentitySearchHit> page;
    auto rows = store.search(project_id, q, after, limit + 1);
    if (rows.size() > static_cast<std::size_t>(limit)) {
      rows.pop_back();
      const auto& last = rows.back().position;
      page.next_cursor = encode_cursor(
          {{"query", query},
           {"tier", last.tier},
           {"score", last.score},
           {"identity_id", last.identity_id}}
      );
    }
    for (auto& row : rows) {
      auto& hit = page.items.emplace_back();
      hit.identity_id = std::move(row.position.identity_id);
      hit.preferred_name = std::move(row.preferred_name);
      if (row.matched_name)
        hit.matched_name = IdentityNameMatch{
            row.matched_name->claim_id,
            std::get<model::ClaimText>(row.matched_name->value).text,
            row.preferred,
            row.position.tier >= identity::SearchPosition::first_variant
        };
      hit.matching_card_count = row.card_count;
      for (auto& card : row.cards)
        hit.cards.push_back(
            {std::move(card.card_id),
             std::move(card.title),
             std::move(card.excerpt),
             std::move(card.roles),
             card.role_count,
             card.phrase_match}
        );
    }
    return page;
  });
}

Identity set_preferred_name(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    const PreferredName& choice
) {
  return with_people(context, [&](auto& store) {
    return person(
        store.set_preferred_name(project_id, identity_id, choice.expected_claim_id, choice.claim_id)
    );
  });
}

Claim add_claim(holder_context& context, std::string project_id, const NewClaim& claim) {
  return with_people(context, [&](auto& store) {
    return claim_result(store.add_claim(assertion(project_id, claim)));
  });
}

Claim get_claim(holder_context& context, std::string project_id, std::string claim_id) {
  return with_people(context, [&](auto& store) {
    const auto claim = store.get_claim(project_id, claim_id);
    if (!claim) throw NotFound("claim not found");
    return claim_result(*claim);
  });
}

Page<Claim> list_claims(
    holder_context& context,
    std::string project_id,
    ListClaimsObjectType object_type,
    std::string object_id,
    ListClaimsScope scope,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const auto ref = reference(object_type, object_id);
  const nlohmann::json query = {
      {"project_id", project_id},
      {"object_type", ref.object_type},
      {"object_id", object_id},
      {"scope", scope}
  };
  const auto after = page_after(cursor, query, "claim_id");
  return with_people(context, [&](auto& store) {
    std::vector<model::Claim> records;
    switch (scope) {
    case ListClaimsScope::About:
      records = store.claims_about(project_id, ref, after, limit + 1);
      break;
    case ListClaimsScope::Incoming:
      records = store.claims_to(project_id, ref, after, limit + 1);
      break;
    case ListClaimsScope::Relationships:
      records = store.relationships(project_id, ref, after, limit + 1);
      break;
    }
    return claim_page(std::move(records), query, limit);
  });
}

Page<GitAuthorObservation> list_git_authors(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const nlohmann::json query = {{"project_id", project_id}, {"listing", "git_authors"}};
  std::optional<std::string> after;
  if (cursor) after = page_after(cursor, query, "oid");
  return with_people(context, [&](auto& store) {
    const auto observed = store.git_authors(project_id, after, limit);
    Page<GitAuthorObservation> page;
    for (const auto& commit : observed.commits)
      page.items.push_back({commit.oid, commit.author_name, commit.author_email, commit.authored_at}
      );
    if (observed.has_more)
      page.next_cursor = encode_cursor({{"query", query}, {"oid", page.items.back().oid}});
    return page;
  });
}

namespace {

GitContributorState contributor_state(identity::GitAuthorMatch::Reason reason) {
  using Reason = identity::GitAuthorMatch::Reason;
  switch (reason) {
  case Reason::Exact:
    return GitContributorState::Resolved;
  case Reason::Competing:
    return GitContributorState::Ambiguous;
  case Reason::NoClaim:
    return GitContributorState::Unknown;
  case Reason::Fallback:
    return GitContributorState::Fallback;
  case Reason::Invalid:
    return GitContributorState::Invalid;
  }
  throw DataCorrupted("invalid Git author resolution");
}

void count_commit(
    GitContributorPage& page,
    identity::IdentityStore::GitAuthorReader& reader,
    const git::GitHistoryCommit& commit
) {
  // An address can change hands in the middle of this page. Resolve each commit
  // first, even when we have already seen the same name and address.
  const auto& name = commit.author_name;
  const auto& email = commit.author_email;
  const auto when = commit.authored_at;
  const auto match = reader.resolve(name, email, when);
  const auto state = contributor_state(match.reason);
  const auto same_pair = [&](const GitContributorAuthor& pair) {
    return pair.name == name && pair.email == email;
  };
  // The page holds at most 200 observations. Preserve encounter order for
  // both people and their spellings, including unresolved pairs.
  auto group = std::ranges::find_if(page.items, [&](const auto& item) {
    if (match.identity_id) return item.identity_id == match.identity_id;
    return item.state == state && same_pair(item.authors.front());
  });
  if (group == page.items.end()) {
    auto display = match.identity_id ? reader.preferred_name(*match.identity_id) : std::nullopt;
    page.items.push_back({state, match.identity_id, std::move(display), 0, when, when, {}});
    group = std::prev(page.items.end());
  }
  ++group->commit_count;
  group->first_authored_at = std::min(group->first_authored_at, when);
  group->last_authored_at = std::max(group->last_authored_at, when);
  const auto pair = std::ranges::find_if(group->authors, same_pair);
  if (pair == group->authors.end())
    group->authors.push_back({name, email, 1, commit.oid, when});
  else
    ++pair->commit_count;
}

} // namespace

GitContributorPage list_git_contributors(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const nlohmann::json query = {{"project_id", project_id}, {"listing", "git_contributors"}};
  std::optional<std::string> after;
  std::string expected_head;
  if (cursor) {
    const auto decoded = decode_page(*cursor, query, "oid");
    after = decoded.at("oid").get<std::string>();
    if (!decoded.contains("head") || !decoded.at("head").is_string())
      throw InvalidArgument("invalid contributor cursor");
    expected_head = decoded.at("head").get<std::string>();
  }
  return with_people(context, [&](auto& store) {
    identity::IdentityStore::GitAuthorReader reader(store, project_id);
    const auto observed = reader.observations(after, limit);
    if (cursor && expected_head != observed.head_oid)
      throw InvalidArgument("Git history changed. Restart the contributor listing.");
    GitContributorPage page{observed.head_oid, {}, {}};
    for (const auto& commit : observed.history.commits)
      count_commit(page, reader, commit);
    if (observed.history.has_more)
      page.next_cursor = encode_cursor(
          {{"query", query}, {"head", *page.head_oid}, {"oid", observed.history.commits.back().oid}}
      );
    return page;
  });
}

Claim confirm_git_author(
    holder_context& context,
    std::string project_id,
    const GitAuthorConfirmation& confirmation
) {
  NewClaim claim;
  claim.subject = {ClaimReferenceObjectType::Identity, confirmation.identity_id};
  claim.property = "git_author";
  claim.value = ClaimText{ClaimTextKind::Text, confirmation.name + " <" + confirmation.email + ">"};
  claim.validity = confirmation.validity;
  claim.source = confirmation.source;
  claim.asserted_by = confirmation.asserted_by;
  return add_claim(context, std::move(project_id), claim);
}

GitAuthorReviewResult apply_git_author_review(
    holder_context& context,
    std::string project_id,
    const GitAuthorReview& review
) {
  if ((review.action == GitAuthorReviewAction::Link) == review.previous_claim_id.has_value())
    throw InvalidArgument("only corrections and withdrawals require a previous claim");
  if (review.action == GitAuthorReviewAction::Withdraw) {
    if (review.identity_id || review.new_name || review.validity || review.asserted_by ||
        review.source)
      throw InvalidArgument("a withdrawal cannot add any new assertions");
  } else if (review.identity_id.has_value() == review.new_name.has_value()) {
    throw InvalidArgument("choose one existing person or give one new name");
  }
  identity::AuthorReview change;
  change.expected_head_oid = review.expected_head_oid;
  for (const auto& pair : review.authors)
    change.authors.push_back({pair.name, pair.email, pair.expected_claim_ids});
  change.previous_claim_id = review.previous_claim_id;
  change.identity_id = review.identity_id;
  change.new_name = review.new_name;
  change.validity = period(review.validity);
  change.asserted_by = review.asserted_by;
  if (review.source)
    change.source = reference(review.source->object_type, review.source->object_id);
  return with_people(context, [&](auto& store) {
    GitAuthorReviewResult result;
    for (const auto& record : store.apply_author_review(project_id, change, now_epoch_seconds()))
      result.changes.push_back(claim_result(record));
    return result;
  });
}

Page<Claim> list_contributor_accounts(
    holder_context& context,
    std::string project_id,
    long long as_of,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const nlohmann::json query = {
      {"project_id", project_id},
      {"listing", "contributor_accounts"},
      {"as_of", as_of}
  };
  const auto after = page_after(cursor, query, "claim_id");
  return with_people(context, [&](auto& store) {
    return claim_page(
        store.contributor_accounts(project_id, as_of, after, limit + 1),
        query,
        limit
    );
  });
}

Page<Claim> list_git_author_claims(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> identity_id,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  const nlohmann::json query = {
      {"project_id", project_id},
      {"listing", "git_author_claims"},
      {"identity_id", identity_id.value_or("")}
  };
  const auto after = page_after(cursor, query, "claim_id");
  return with_people(context, [&](auto& store) {
    return claim_page(
        store.git_author_claims(project_id, identity_id, after, limit + 1),
        query,
        limit
    );
  });
}

GitAuthorResolution resolve_git_author(
    holder_context& context,
    std::string project_id,
    std::string name,
    std::string email,
    long long authored_at
) {
  return with_people(context, [&](auto& store) -> GitAuthorResolution {
    auto match = store.resolve_git_author(project_id, name, email, authored_at);
    using Reason = identity::GitAuthorMatch::Reason;
    using Status = GitAuthorResolutionState;
    using Why = GitAuthorResolutionReason;
    switch (match.reason) {
    case Reason::Exact:
      return {Status::Resolved, match.identity_id, Why::ExactAuthor, std::move(match.claim_ids)};
    case Reason::Competing:
      return {Status::Ambiguous, {}, Why::CompetingIdentities, std::move(match.claim_ids)};
    case Reason::Fallback:
      return {Status::Unknown, {}, Why::HolderFallback, {}};
    case Reason::Invalid:
      return {Status::Unknown, {}, Why::InvalidAuthor, {}};
    case Reason::NoClaim:
      return {Status::Unknown, {}, Why::NoMatchingClaim, {}};
    }
    throw DataCorrupted("invalid Git author resolution");
  });
}

Claim propose_identity_match(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    const IdentityMatchProposal& proposal
) {
  model::Claim claim;
  claim.project_id = project_id;
  claim.subject = {"identity", identity_id};
  claim.property = "same_person_as";
  claim.value = model::ClaimRelationship{{"identity", proposal.other_id}};
  claim.recorded_at = now_epoch_seconds();
  claim.asserted_by = proposal.asserted_by;
  if (const auto& source = proposal.source)
    claim.source = reference(source->object_type, source->object_id);
  return with_people(context, [&](auto& store) {
    return claim_result(store.add_claim(std::move(claim)));
  });
}

Claim decide_identity_match(
    holder_context& context,
    std::string project_id,
    std::string claim_id,
    const IdentityMatchReview& review
) {
  model::Claim claim;
  claim.project_id = project_id;
  claim.subject = {"claim", claim_id};
  claim.property = "same_person_decision";
  claim.value = model::ClaimText{
      review.decision == IdentityMatchReviewDecision::Confirm ? "confirm" : "decline"
  };
  claim.recorded_at = now_epoch_seconds();
  claim.asserted_by = review.asserted_by;
  if (const auto& source = review.source)
    claim.source = reference(source->object_type, source->object_id);
  return with_people(context, [&](auto& store) {
    return claim_result(store.add_claim(std::move(claim)));
  });
}

IdentityGroup get_identity_group(
    holder_context& context,
    std::string project_id,
    std::string identity_id
) {
  return with_people(context, [&](auto& store) {
    const auto group = store.group(project_id, identity_id);
    IdentityGroup out;
    out.project_id = project_id;
    out.identity_id = identity_id;
    out.identity_ids.assign(group.members.begin(), group.members.end());
    out.matches.reserve(group.matches.size());
    for (const auto& [pair, evidence] : group.matches) {
      auto& match = out.matches.emplace_back();
      match.first_id = pair.first;
      match.second_id = pair.second;
      if (evidence.connects())
        match.state = IdentityMatchState::Confirmed;
      else if (!evidence.confirmations.empty())
        match.state = IdentityMatchState::Disputed;
      else if (!evidence.declines.empty())
        match.state = IdentityMatchState::Declined;
      else
        match.state = IdentityMatchState::Proposed;
      match.proposal_ids.assign(evidence.proposals.begin(), evidence.proposals.end());
      match.confirmation_ids.assign(evidence.confirmations.begin(), evidence.confirmations.end());
      match.decline_ids.assign(evidence.declines.begin(), evidence.declines.end());
    }
    return out;
  });
}

Claim add_resource_attribution(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    const NewResourceAttribution& attribution
) {
  model::Claim claim;
  claim.project_id = project_id;
  claim.subject = {"resource", resource_id};
  claim.property = resource_role(attribution.role);
  claim.value = model::ClaimRelationship{{"identity", attribution.identity_id}};
  claim.recorded_at = now_epoch_seconds();
  claim.asserted_by = attribution.asserted_by;
  if (const auto& source = attribution.source)
    claim.source = reference(source->object_type, source->object_id);
  claim.corrects = attribution.replaces;
  std::optional<identity::ResourceCredit> credit;
  if (const auto& entry = attribution.credit)
    credit = identity::ResourceCredit{entry->field, entry->index, entry->text};
  return with_people(context, [&](auto& store) {
    return claim_result(store.add_resource_attribution(std::move(claim), credit));
  });
}

Page<Claim> list_resource_attributions(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::optional<ListResourceAttributionsRole> role,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  return attributions(context, project_id, {"resource", resource_id}, role, limit, cursor);
}

Page<Claim> list_identity_attributions(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    std::optional<ListIdentityAttributionsRole> role,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  return attributions(context, project_id, {"identity", identity_id}, role, limit, cursor);
}

Claim withdraw_claim(holder_context& context, std::string project_id, std::string claim_id) {
  return with_people(context, [&](auto& store) {
    return claim_result(store.withdraw(project_id, claim_id));
  });
}

} // namespace holder::contract
