// Project activity history served through the shared contract.
#include "api/CardAccess.h"
#include "api/Contract.h"

#include "capi/Context.h"
#include "git/CommitAuthor.h"
#include "git/CommitText.h"
#include "git/GitRepo.h"
#include "git/RepoLocks.h"
#include "git/RevisionReferenceResolver.h"
#include "history/CardHistory.h"
#include "history/HistoryNames.h"
#include "history/ProjectHistory.h"
#include "identity/IdentityStore.h"
#include "model/CardFileError.h"
#include "model/GitLockedError.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceRepo.h"
#include "resource/ResourceStore.h"
#include "text/Ascii.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

namespace holder::contract {
namespace {

constexpr std::size_t max_history_response_bytes = 2 * 1024 * 1024;

// Open the Identity projection only for the returned page. An unavailable project
// key must not expose a cached name or prevent an otherwise readable Git listing.
class PageAuthors {
 public:
  PageAuthors(holder_context& context, const std::string& project_id)
      : store_(context.db, context.git),
        project_id_(project_id) {}

  std::optional<HistoryAttribution> resolve(
      const std::string& name,
      const std::string& email,
      long long authored_at
  ) {
    identity::GitAuthorMatch match;
    std::optional<std::string> display;
    try {
      if (!opened_) {
        opened_ = true;
        reader_.emplace(store_, project_id_);
      }
      if (!reader_) return {};
      match = reader_->resolve(name, email, authored_at);
      if (match.identity_id) display = reader_->preferred_name(*match.identity_id);
    } catch (const holder::privacy::PrivacyError&) {
      return unavailable("project metadata could not be authenticated");
    } catch (const model::IdentityRecordError&) {
      return unavailable("damaged identity or claim record");
    } catch (const std::exception&) {
      return unavailable(reader_ ? "identity lookup failed" : "cannot open the identity index");
    }
    using Status = HistoryAttributionState;
    if (match.identity_id) {
      if (display) {
        if (display->size() > remaining_)
          throw HistoryResponseTooLarge("History response exceeds the 2 MiB limit.");
        remaining_ -= display->size();
      }
      return HistoryAttribution{Status::Resolved, match.identity_id, std::move(display)};
    }
    const auto disputed = match.reason == identity::GitAuthorMatch::Reason::Competing;
    return HistoryAttribution{disputed ? Status::Ambiguous : Status::Unknown, {}, {}};
  }

 private:
  std::optional<HistoryAttribution> unavailable(const char* reason) {
    // Discard partial evidence. People reports the underlying error, which can contain
    // private paths or record contents. Log only the category once per page.
    reader_.reset();
    spdlog::warn("Skipping author attribution for this history page: {}", reason);
    return {};
  }

  identity::IdentityStore store_;
  const std::string& project_id_;
  bool opened_ = false;
  std::optional<identity::IdentityStore::GitAuthorReader> reader_;
  std::size_t remaining_ = max_history_response_bytes;
};

HistoryAuthor author_of(const std::string& name, const std::string& email) {
  return {name, email, holder::git::username_in(email), {}};
}

const char* state_name(HistoryAttributionState state) {
  switch (state) {
  case HistoryAttributionState::Resolved:
    return "resolved";
  case HistoryAttributionState::Unknown:
    return "unknown";
  case HistoryAttributionState::Ambiguous:
    return "ambiguous";
  case HistoryAttributionState::Mixed:
    return "mixed";
  }
  throw HistoryUnavailable("unknown author attribution state");
}

void add_attribution(nlohmann::json& object, const std::optional<HistoryAttribution>& match) {
  if (!match) return;
  object["attribution"] = {
      {"state", state_name(match->state)},
      {"identity_id",
       match->identity_id ? nlohmann::json(*match->identity_id) : nlohmann::json(nullptr)},
      {"display_name",
       match->display_name ? nlohmann::json(*match->display_name) : nlohmann::json(nullptr)}
  };
}

nlohmann::json author_json(const HistoryAuthor& author) {
  nlohmann::json object = {
      {"name", author.name},
      {"email", author.email},
      {"username", author.username ? nlohmann::json(*author.username) : nlohmann::json(nullptr)}
  };
  add_attribution(object, author.attribution);
  return object;
}

holder::history::ProjectHistoryObjectKind to_core(ListProjectHistoryKind kind) {
  using Kind = holder::history::ProjectHistoryObjectKind;
  switch (kind) {
  case ListProjectHistoryKind::Card:
    return Kind::Card;
  case ListProjectHistoryKind::Resource:
    return Kind::Resource;
  case ListProjectHistoryKind::Location:
    return Kind::Location;
  case ListProjectHistoryKind::AiData:
    return Kind::AiData;
  case ListProjectHistoryKind::ProjectSettings:
    return Kind::ProjectSettings;
  case ListProjectHistoryKind::Unknown:
    return Kind::Unknown;
  }
  throw InvalidArgument("unknown history object kind");
}

HistoryAffectedObjectKind to_contract(holder::history::ProjectHistoryObjectKind kind) {
  using Kind = holder::history::ProjectHistoryObjectKind;
  switch (kind) {
  case Kind::Card:
    return HistoryAffectedObjectKind::Card;
  case Kind::Resource:
    return HistoryAffectedObjectKind::Resource;
  case Kind::Location:
    return HistoryAffectedObjectKind::Location;
  case Kind::AiData:
    return HistoryAffectedObjectKind::AiData;
  case Kind::ProjectSettings:
    return HistoryAffectedObjectKind::ProjectSettings;
  case Kind::Unknown:
    return HistoryAffectedObjectKind::Unknown;
  }
  throw HistoryUnavailable("unknown history object kind"
  ); // LCOV_EXCL_LINE - private output mapping handles every declared enum value.
}

const char* kind_name(HistoryAffectedObjectKind kind) {
  switch (kind) {
  case HistoryAffectedObjectKind::Card:
    return "card";
  case HistoryAffectedObjectKind::Resource:
    return "resource";
  case HistoryAffectedObjectKind::Location:
    return "location";
  case HistoryAffectedObjectKind::AiData:
    return "ai_data";
  case HistoryAffectedObjectKind::ProjectSettings:
    return "project_settings";
  case HistoryAffectedObjectKind::Unknown:
    return "unknown";
  }
  throw HistoryUnavailable("unknown history object kind"
  ); // LCOV_EXCL_LINE - private output mapping handles every declared enum value.
}

void check_cursor(const std::optional<std::string>& cursor) {
  if (!cursor || cursor->empty()) return;
  if (cursor->size() != 40 || !std::ranges::all_of(*cursor, [](unsigned char ch) {
        return holder::text::ascii::is_hex_digit(ch);
      }))
    throw InvalidArgument("cursor must be a full commit OID");
}

ProjectHistoryPage read(
    holder_context& context,
    const std::string& project_id,
    std::int32_t limit,
    const std::optional<std::string>& cursor,
    std::optional<ListProjectHistoryKind> kind
) {
  const auto project = holder::project::ProjectRepo(context.db).get(project_id);
  if (!project) throw NotFound("Project not found.");
  check_cursor(cursor);
  const auto page = holder::history::ProjectHistoryService().list(
      *project,
      static_cast<std::size_t>(limit),
      cursor && !cursor->empty() ? cursor : std::nullopt,
      kind ? std::optional(to_core(*kind)) : std::nullopt
  );
  ProjectHistoryPage out{page.head_oid, {}, page.next_cursor, page.scan_limited};
  PageAuthors authors(context, project_id);
  for (const auto& activity : page.activities) {
    ProjectActivity item{
        activity.oid,
        activity.parent_oids,
        author_of(activity.author_name, activity.author_email),
        activity.authored_at,
        activity.committed_at,
        activity.message,
        {},
        activity.is_merge
    };
    item.author.attribution = authors.resolve(
        activity.missing_author_name ? "" : activity.author_name,
        activity.author_email,
        activity.authored_at
    );
    for (const auto& object : activity.affected_objects) {
      HistoryAffectedObject affected{to_contract(object.kind), {}, {}};
      for (const auto& path : object.items) {
        const auto name = holder::git::readable_text(path.path);
        affected.paths.push_back(name);
        affected.items.push_back({name, path.title, path.detail});
      }
      item.affected_objects.push_back(std::move(affected));
    }
    out.activities.push_back(std::move(item));
  }
  return out;
}

// Apply the same 2 MiB bound to the complete HTTP response as the old route.
std::size_t response_size(const ProjectHistoryPage& page) {
  const auto nullable = [](const auto& value) -> nlohmann::json {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
  };
  nlohmann::json activities = nlohmann::json::array();
  for (const auto& activity : page.activities) {
    nlohmann::json affected = nlohmann::json::array();
    for (const auto& object : activity.affected_objects) {
      nlohmann::json items = nlohmann::json::array();
      for (const auto& path : object.items) {
        nlohmann::json item = {{"path", path.path}};
        if (path.title) item["title"] = *path.title;
        if (path.detail) item["detail"] = *path.detail;
        items.push_back(std::move(item));
      }
      affected.push_back(
          // LCOV_EXCL_START - GCC cleanup-only counter; the call is measured on adjacent lines.
          {{"kind", kind_name(object.kind)}, {"paths", object.paths}, {"items", std::move(items)}}
          // LCOV_EXCL_STOP
      );
    } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
    activities.push_back(
        {{"oid", activity.oid},
         {"parent_oids", activity.parent_oids},
         {"author", author_json(activity.author)},
         {"authored_at", activity.authored_at},
         {"committed_at", activity.committed_at},
         {"message", activity.message},
         {"affected_objects", std::move(affected)},
         {"is_merge", activity.is_merge}}
    );
  } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
  return nlohmann::json({{"ok", true},
                         {"data",
                          {{"head_oid", nullable(page.head_oid)},
                           {"activities", std::move(activities)},
                           {"next_cursor", nullable(page.next_cursor)},
                           {"scan_limited", page.scan_limited}}}})
      .dump()
      .size();
}

} // namespace

ProjectHistoryPage list_project_history(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor,
    std::optional<ListProjectHistoryKind> kind
) {
  try {
    auto page = read(context, project_id, limit, cursor, kind);
    if (response_size(page) > max_history_response_bytes)
      throw HistoryResponseTooLarge("History response exceeds the 2 MiB limit.");
    return page;
  } catch (const Error&) {
    throw;
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  } catch (const holder::privacy::PrivacyError& error) {
    using Code = holder::privacy::PrivacyErrorCode;
    // LCOV_EXCL_START - current history enrichment absorbs privacy failures; retained for future
    // backends.
    if (error.code() == Code::KeyMaterialMissing || error.code() == Code::KeyringUnavailable)
      throw HistoryKeyUnavailable(error.what());
    throw HistoryUnavailable(error.what());
    // LCOV_EXCL_STOP
  } catch (const std::exception& error) {
    throw HistoryUnavailable(error.what());
  }
}

namespace {

template <class Operation> auto object_history_guard(Operation operation) {
  try {
    return operation();
  } catch (const Error&) {
    throw;
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  } catch (const holder::model::CardFileError& error) {
    throw DataCorrupted(error.what());
  } catch (const holder::model::GitLockedError& error) {
    throw RepositoryLocked(error.what());
  } catch (const holder::privacy::PrivacyError& error) {
    using Code = holder::privacy::PrivacyErrorCode;
    if (error.code() == Code::KeyMaterialMissing || error.code() == Code::KeyringUnavailable)
      throw HistoryKeyUnavailable(error.what());
    throw HistoryUnavailable(error.what());
  } catch (const std::exception& error) {
    throw HistoryUnavailable(error.what());
  }
}

holder::model::Project history_project(holder_context& context, const std::string& id) {
  auto project = holder::project::ProjectRepo(context.db).get(id);
  if (!project) throw NotFound("Project not found.");
  return std::move(*project);
}

std::string history_revision(
    const holder::model::Project& project,
    const std::string& reference,
    const std::string& parameter
) {
  if (reference.size() < 8 || reference.size() > 40 ||
      !std::ranges::all_of(reference, [](unsigned char ch) {
        return holder::text::ascii::is_hex_digit(ch);
      }))
    throw InvalidArgument(parameter + " must be an 8-40 character hexadecimal revision reference");
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  const auto result = holder::git::RevisionReferenceResolver(repo).resolve(reference);
  switch (result.status) {
  case holder::git::RevisionReferenceStatus::Resolved:
    return *result.oid;
  case holder::git::RevisionReferenceStatus::Ambiguous:
    throw RevisionAmbiguous(parameter + " revision reference is ambiguous: " + reference);
  case holder::git::RevisionReferenceStatus::NotFound:
    throw NotFound(parameter + " revision was not found: " + reference);
  }
  throw HistoryUnavailable("unknown revision reference status"
  ); // LCOV_EXCL_LINE - resolver output switch is exhaustive.
}

template <class Operation>
auto restore_object_history(
    holder_context& context,
    const std::string& project_id,
    const std::string& oid,
    Operation restore
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    const auto repo_mutex = holder::git::repo_mutex_for(path_from_utf8(project.root_path));
    const std::lock_guard<std::recursive_mutex> guard(*repo_mutex);
    return restore(project, history_revision(project, oid, "oid"));
  });
}

std::string restored_revision(const holder::model::Project& project) {
  holder::git::GitRepo repo;
  repo.open_existing(path_from_utf8(project.root_path));
  auto oid = repo.head_oid();
  if (!oid) throw HistoryUnavailable("restored revision is missing");
  return std::move(*oid);
}

CardHistoryVersion history_version(const holder::history::CardVersion& value) {
  return {value.exists, value.oid, value.title, value.body};
}

nlohmann::json history_json(const CardHistoryVersion& value) {
  return {
      {"exists", value.exists},
      {"oid", value.oid},
      {"title", value.title},
      {"body", value.body}
  };
}

void bound_object_history(const nlohmann::json& data) {
  if (nlohmann::json({{"ok", true}, {"data", data}}).dump().size() > max_history_response_bytes)
    throw HistoryResponseTooLarge("History response exceeds the 2 MiB limit.");
}

} // namespace

namespace {

std::string first_line(const std::vector<std::string>& pages) {
  constexpr std::string_view blank = " \t\r\f\v";
  for (const auto& page : pages) {
    std::size_t start = 0;
    while (start <= page.size()) {
      const auto end = std::min(page.find_first_of("\r\n", start), page.size());
      const auto line = std::string_view(page).substr(start, end - start);
      const auto first = line.find_first_not_of(blank);
      if (first != std::string_view::npos)
        return std::string(line.substr(first, line.find_last_not_of(blank) - first + 1));
      start = end + 1;
    }
  }
  return {};
}

std::string single(const holder::model::Resource& resource, const char* key) {
  const auto found = resource.metadata.find(key);
  return found == resource.metadata.end() || found->second.size() != 1 ? std::string()
                                                                       : found->second.front();
}

// Looks up the card's attachments in the index, caching titles for one request.
holder::history::CardAttachments card_attachments(
    holder::platform::Db& db,
    const std::string& project_id
) {
  holder::history::CardAttachments attachments;
  attachments.resource = [&db](const std::string& resource_id) {
    return holder::resource::ResourceRepo(db).get(resource_id);
  };
  auto titles = std::make_shared<std::map<std::pair<std::string, std::string>, std::string>>();
  attachments.title = [&db,
                       project_id,
                       titles](const std::string& attachment_id, const std::string& asset_id) {
    const auto key = std::pair{attachment_id, asset_id};
    if (const auto found = titles->find(key); found != titles->end()) return found->second;
    holder::resource::ResourceRepo resources(db);
    std::string title;
    if (const auto bundle = resources.get_bundle(attachment_id)) {
      // The first line of the file's text, else its name. For the attachment as a whole, the
      // first of its files with text, else the first file's name.
      std::string name;
      for (const auto& asset : bundle->assets) {
        if (!asset_id.empty() && asset.asset_id != asset_id) continue;
        if (name.empty()) name = asset.original_filename;
        for (const auto& text : resources.list_for_extraction_source(project_id, asset.asset_id)) {
          if (single(text, "extraction.source.resource_id") != attachment_id) continue;
          const auto pages = text.metadata.find("extraction.pages");
          if (pages != text.metadata.end()) title = first_line(pages->second);
          if (!title.empty()) break;
        }
        if (!title.empty()) break;
      }
      if (title.empty()) title = name;
    }
    titles->emplace(key, title);
    return title;
  };
  return attachments;
}

} // namespace

CardHistoryPage list_card_history(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    check_cursor(cursor);
    const auto page = holder::history::CardHistoryService().list(
        project,
        card_id,
        static_cast<std::size_t>(limit),
        cursor && !cursor->empty() ? cursor : std::nullopt,
        card_attachments(context.db, project_id)
    );
    CardHistoryPage out{page.head_oid, {}, page.next_cursor, page.scan_limited};
    PageAuthors authors(context, project_id);
    nlohmann::json entries = nlohmann::json::array();
    for (const auto& entry : page.entries) {
      CardHistoryEntry item{
          entry.first_oid,
          entry.last_oid,
          entry.parent_oids,
          entry.visible_parent_oids,
          author_of(entry.author_name, entry.author_email),
          entry.started_at,
          entry.ended_at,
          entry.kind,
          entry.summary,
          static_cast<std::int32_t>(entry.commit_count),
          entry.is_merge,
          {},
          entry.resource_id,
          entry.linked_resource_id,
          entry.resource_title,
          entry.language
      };
      nlohmann::json saves = nlohmann::json::array();
      for (const auto& save : entry.saves) {
        auto match = authors.resolve(
            save.missing_author_name ? "" : entry.author_name,
            entry.author_email,
            save.authored_at
        );
        // Grouping is a property of Git history. Do not split a session or assign
        // the whole session to one person when a mapping changes between saves.
        auto& group = item.author.attribution;
        if (item.saves.empty() || !match)
          group = match;
        else if (group &&
                 (group->state != match->state || group->identity_id != match->identity_id))
          group = HistoryAttribution{HistoryAttributionState::Mixed, {}, {}};
        item.saves.push_back(
            {save.oid,
             save.parent_oids,
             save.authored_at,
             save.committed_at,
             save.message,
             std::move(match)}
        );
        saves.push_back(
            {{"oid", save.oid},
             {"parent_oids", save.parent_oids},
             {"authored_at", save.authored_at},
             {"committed_at", save.committed_at},
             {"message", save.message}}
        );
        add_attribution(saves.back(), item.saves.back().attribution);
      }
      entries.push_back(
          {{"first_oid", item.first_oid},
           {"last_oid", item.last_oid},
           {"parent_oids", item.parent_oids},
           {"visible_parent_oids", item.visible_parent_oids},
           {"author", author_json(item.author)},
           {"started_at", item.started_at},
           {"ended_at", item.ended_at},
           {"kind", item.kind},
           {"summary", item.summary},
           {"commit_count", item.commit_count},
           {"is_merge", item.is_merge},
           {"saves", std::move(saves)}}
      );
      for (const auto& [key, value] :
           {std::pair{"resource_id", item.resource_id},
            std::pair{"linked_resource_id", item.linked_resource_id},
            std::pair{"resource_title", item.resource_title},
            std::pair{"language", item.language}})
        if (value) entries.back()[key] = *value;
      out.entries.push_back(std::move(item));
    }
    bound_object_history(
        {{"head_oid", page.head_oid ? nlohmann::json(*page.head_oid) : nlohmann::json(nullptr)},
         {"entries", std::move(entries)},
         {"next_cursor",
          page.next_cursor ? nlohmann::json(*page.next_cursor) : nlohmann::json(nullptr)},
         {"scan_limited", page.scan_limited}}
    );
    return out;
  });
}

CardHistoryComparison compare_card_history(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string to_oid,
    std::optional<std::string> from_oid,
    CompareCardHistoryMode mode
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    holder::history::CardHistoryService service;
    holder::history::CardHistoryComparison comparison;
    if (mode == CompareCardHistoryMode::Change) {
      const auto resolved = history_revision(project, to_oid, "to_oid");
      auto change = service.compare_change(project, card_id, resolved);
      if (!change.comparison) throw HistoryUnavailable("resolved history change has no comparison");
      comparison = std::move(*change.comparison);
    } else {
      if (!from_oid) throw InvalidArgument("from_oid and to_oid are required in since mode");
      comparison = service.compare(
          project,
          card_id,
          history_revision(project, *from_oid, "from_oid"),
          history_revision(project, to_oid, "to_oid")
      );
    }
    CardHistoryComparison out{
        history_version(comparison.from),
        history_version(comparison.to),
        comparison.summary,
        comparison.added_tags,
        comparison.removed_tags,
        {},
        comparison.truncated
    };
    nlohmann::json lines = nlohmann::json::array();
    for (const auto& line : comparison.lines) {
      const auto origin = std::string(1, line.origin);
      const auto old_line = line.old_line < 0 ? std::optional<long long>{}
                                              : std::optional<long long>{line.old_line};
      const auto new_line = line.new_line < 0 ? std::optional<long long>{}
                                              : std::optional<long long>{line.new_line};
      out.lines.push_back({origin, line.text, old_line, new_line});
      lines.push_back(
          {{"origin", origin},
           {"text", line.text},
           {"old_line", old_line ? nlohmann::json(*old_line) : nlohmann::json(nullptr)},
           {"new_line", new_line ? nlohmann::json(*new_line) : nlohmann::json(nullptr)}}
      );
    } // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.
    bound_object_history(
        {{"before", history_json(out.before)},
         {"after", history_json(out.after)},
         {"summary", out.summary},
         {"added_tags", out.added_tags},
         {"removed_tags", out.removed_tags},
         {"lines", std::move(lines)},
         {"truncated", out.truncated}}
    );
    return out;
  });
}

CardHistorySnapshot get_card_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string oid
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    const auto resolved = history_revision(project, oid, "oid");
    const auto snapshot =
        holder::history::CardHistoryService().compare(project, card_id, std::nullopt, resolved).to;
    auto out = CardHistorySnapshot{card_id, history_version(snapshot)};
    bound_object_history({{"card_id", out.card_id}, {"snapshot", history_json(out.snapshot)}});
    return out;
  });
}

CardHistoryRestoreResult restore_card_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string oid
) {
  return restore_object_history(
      context,
      project_id,
      oid,
      [&](const auto& project, const auto& resolved) {
        auto store = card_store(context);
        if (!card_in(store, project_id, card_id)) throw NotFound("Card not found.");
        store.restore_version(card_id, resolved, now_epoch_seconds());
        const auto restored = store.get(card_id);
        if (!restored) throw HistoryUnavailable("restored card is missing");
        return CardHistoryRestoreResult{
            std::move(card_id),
            resolved,
            restored_revision(project),
            restored->title,
            restored->updated_at,
            restored->deleted_at
        };
      }
  );
}

namespace {

std::string resource_history_path(const std::string& resource_id) {
  constexpr auto allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
  if (resource_id.size() < 4 || resource_id.find_first_not_of(allowed) != std::string::npos)
    throw InvalidArgument("a resource ID must have at least four ASCII letters, digits, - or _");
  return holder::resource::resource_rel_path(resource_id);
}

std::optional<ResourceHistoryMetadata> resource_metadata_at(
    holder::git::GitRepo& repo,
    const holder::model::Project& project,
    const std::string& resource_id,
    const std::string& path,
    const std::string& oid
) {
  auto raw = repo.read_blob_at(oid, path);
  if (!raw) return std::nullopt;
  if (project.privacy_mode == "encrypted_git") {
    if (!project.project_key_id || project.project_key_id->empty())
      throw HistoryKeyUnavailable("Encrypted project is missing its project key id");
    *raw = holder::privacy::decrypt_project_blob(project.project_id, *project.project_key_id, *raw);
  }
  auto resource = holder::resource::parse_resource_manifest_metadata(*raw);
  if (resource.resource_id != resource_id || resource.project_id != project.project_id)
    throw HistoryUnavailable("Historical resource manifest has a mismatched identity");
  return ResourceHistoryMetadata{
      std::move(resource.type),
      std::move(resource.label),
      std::move(resource.metadata)
  };
}

bool same_metadata(
    const std::optional<ResourceHistoryMetadata>& before,
    const std::optional<ResourceHistoryMetadata>& after
) {
  if (!before || !after) return before.has_value() == after.has_value();
  return std::tie(before->type, before->label, before->metadata) ==
         std::tie(after->type, after->label, after->metadata);
}

std::string resource_restore_message_prefix(const std::string& resource_id) {
  return "Restore resource metadata " + resource_id + " from ";
}

} // namespace

ResourceHistoryPage list_resource_history(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::int32_t limit,
    std::optional<std::string> cursor
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    const auto path = resource_history_path(resource_id);
    check_cursor(cursor);
    if (cursor && cursor->empty()) cursor.reset();
    if (limit < 1 || limit > 200) throw InvalidArgument("history limit must be between 1 and 200");

    const auto repo_mutex = holder::git::repo_mutex_for(path_from_utf8(project.root_path));
    const std::lock_guard<std::recursive_mutex> guard(*repo_mutex);
    holder::git::GitRepo repo;
    repo.open_existing(path_from_utf8(project.root_path));
    ResourceHistoryPage page{repo.head_oid(), {}, std::nullopt, false};
    // Asset-only commits consume scan work but do not take a slot on the returned page.
    constexpr std::size_t max_candidates = 200;
    const auto batch = repo.history_for_paths({path}, max_candidates, cursor);
    if (batch.has_more) page.next_cursor = batch.commits.back().oid;
    if (batch.scan_limited) {
      page.scan_limited = true;
      page.next_cursor = batch.scan_cursor;
    }

    PageAuthors authors(context, project_id);
    nlohmann::json revisions = nlohmann::json::array();
    const auto restore_prefix = resource_restore_message_prefix(resource_id);
    for (const auto& commit : batch.commits) {
      const auto after = resource_metadata_at(repo, project, resource_id, path, commit.oid);
      const auto before =
          commit.parent_oids.empty()
              ? std::nullopt
              : resource_metadata_at(repo, project, resource_id, path, commit.parent_oids.front());
      if (same_metadata(before, after) && !commit.message.starts_with(restore_prefix)) continue;
      if (page.revisions.size() == static_cast<std::size_t>(limit)) {
        page.next_cursor = page.revisions.back().oid;
        page.scan_limited = false;
        break;
      }
      const auto message = holder::history::message_with_names(
          repo,
          project,
          commit.oid,
          commit.parent_oids,
          commit.message
      );
      auto author = author_of(commit.author_name, commit.author_email);
      author.attribution =
          authors.resolve(commit.author_name, commit.author_email, commit.authored_at);
      page.revisions.push_back(
          {commit.oid, std::move(author), commit.committed_at, message, commit.authored_at}
      );
      revisions.push_back(
          {{"oid", commit.oid},
           {"author", author_json(page.revisions.back().author)},
           {"authored_at", commit.authored_at},
           {"committed_at", commit.committed_at},
           {"message", message}}
      );
    }
    bound_object_history(
        {{"head_oid", page.head_oid ? nlohmann::json(*page.head_oid) : nlohmann::json(nullptr)},
         {"revisions", std::move(revisions)},
         {"next_cursor",
          page.next_cursor ? nlohmann::json(*page.next_cursor) : nlohmann::json(nullptr)},
         {"scan_limited", page.scan_limited}}
    );
    return page;
  });
}

ResourceHistorySnapshot get_resource_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::string oid
) {
  return object_history_guard([&] {
    const auto project = history_project(context, project_id);
    const auto path = resource_history_path(resource_id);
    const auto resolved = history_revision(project, oid, "oid");
    holder::git::GitRepo repo;
    repo.open_existing(path_from_utf8(project.root_path));
    auto snapshot = resource_metadata_at(repo, project, resource_id, path, resolved);
    nlohmann::json data = nullptr;
    if (snapshot)
      data = {
          {"type", snapshot->type},
          {"label", snapshot->label},
          {"metadata", snapshot->metadata}
      };
    bound_object_history(
        {{"resource_id", resource_id}, {"oid", resolved}, {"snapshot", std::move(data)}}
    );
    return ResourceHistorySnapshot{std::move(resource_id), resolved, std::move(snapshot)};
  });
}

ResourceHistoryRestoreResult restore_resource_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::string oid
) {
  return restore_object_history(
      context,
      project_id,
      oid,
      [&](const auto& project, const auto& resolved) {
        const auto path = resource_history_path(resource_id);
        auto resource = holder::resource::ResourceRepo(context.db).get(resource_id);
        if (!resource || resource->project_id != project_id) throw NotFound("Resource not found.");

        holder::git::GitRepo repo;
        repo.open_existing(path_from_utf8(project.root_path));
        auto saved = resource_metadata_at(repo, project, resource_id, path, resolved);
        if (!saved) throw NotFound("Resource did not exist at the selected revision.");

        resource->type = std::move(saved->type);
        resource->label = std::move(saved->label);
        resource->metadata = std::move(saved->metadata);
        const auto now = now_epoch_seconds();
        // Each explicit restore gets a new revision, including during the same second.
        resource->updated_at = now == resource->updated_at ? now + 1 : now;
        holder::resource::ResourceStore(context.db, nullptr, context.git)
            .restore_metadata(*resource, resource_restore_message_prefix(resource_id) + resolved);
        return ResourceHistoryRestoreResult{
            std::move(resource_id),
            resolved,
            restored_revision(project)
        };
      }
  );
}

} // namespace holder::contract
