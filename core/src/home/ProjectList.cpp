#include "home/ProjectList.h"

#include "git/GitRepo.h"
#include "git/KnownServers.h"
#include "git/RemoteAddress.h"
#include "git/RepoLocks.h"
#include "home/Home.h"
#include "home/HomeDevices.h"
#include "home/MergeHome.h"
#include "home/RestoredProject.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "model/ConflictError.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/PrivacyError.h"
#include "privacy/ProjectPrivacy.h"
#include "privacy/SecretStore.h"
#include "project/ProjectManifest.h"
#include "project/ProjectPaths.h"
#include "project/ProjectRepo.h"
#include "project/ProjectSyncRepo.h"
#include "project/RestoredBackups.h"
#include "sync/PullConflictResolution.h"
#include "sync/UnreadProject.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace holder::home {
namespace {

namespace fs = std::filesystem;
using holder::model::Project;
using nlohmann::json;

// One field for each key, so that merging two devices' records never drops one.
constexpr const char* kKeyField = "key:";
// In what was seen: the project's cards haven't been here yet.
constexpr const char* kWaiting = "waiting";
// In what was seen, once it is taken off this device: the folder it leaves behind.
constexpr const char* kLastFolder = "last_folder";
// The project's SSH server, and the keys it is trusted by.
constexpr const char* kServer = "server";
// In what was seen, beside the projects: the keys this device last had for each server.
constexpr const char* kSeenServers = "servers";
// One field for each other address the project was listed with, before two Homes became one, with
// the server there or true. What is there may not be anywhere else, so it goes once a device has
// sent it to the listed address.
constexpr const char* kAddressField = "address:";
constexpr const char* kNotFound = "not_found";
// In what was seen, beside the projects: when this device last asked such an address.
constexpr const char* kAsked = "asked";
constexpr long long kAskAgain = 24 * 60 * 60;
// In a record: when the person removed the project from their list. The rest stays, as Home may
// have the only key to a copy on a server.
constexpr const char* kRemovedAt = "removed_at";
// In what was seen of a project: Home still needs the keys that changed here.
constexpr const char* kKeysNotSaved = "keys_not_saved";

bool waits_for_first_sync(const Project& project) {
  return fs::exists(path_from_utf8(project.root_path) / holder::project::kPendingRecoveryPath);
}

std::optional<std::string> text(const json& body, const std::string& field) {
  const auto value = body.find(field);
  if (value == body.end() || !value->is_string()) return std::nullopt;
  auto found = value->get<std::string>();
  return found.empty() ? std::nullopt : std::make_optional(std::move(found));
}

bool removed(const json& record) { return !record.value(kRemovedAt, json()).is_null(); }

bool encrypted(const Project& project) { return project.privacy_mode == "encrypted_git"; }

std::optional<std::string> address_of(const Project& project) {
  if (!project.git_remote_url || project.git_remote_url->empty()) return std::nullopt;
  return holder::git::remote_for_sharing(project.git_remote_url);
}

bool same_address(const std::optional<std::string>& a, const std::optional<std::string>& b) {
  if (!a || !b) return a.has_value() == b.has_value();
  return holder::git::same_repository(*a, *b);
}

// The SSH server at an address, by what a device can trust it by. None for GitHub, whose keys are
// pinned, and for an address that isn't SSH.
std::optional<json> server_at(const std::optional<std::string>& address) {
  const auto server = address ? holder::git::ssh_server(*address) : std::nullopt;
  if (!server || server->first == "github.com") return std::nullopt;
  return json{{"host", server->first}, {"port", server->second}, {"keys", json::array()}};
}

std::vector<std::string> strings_in(const json& list) {
  std::vector<std::string> out;
  if (list.is_array())
    for (const auto& one : list)
      if (one.is_string()) out.push_back(one.get<std::string>());
  return out;
}

// The keys [body] has for [server]; none when it is about another server.
std::vector<std::string> keys_for(const json& body, const json& server) {
  const auto noted = body.find(kServer);
  if (noted == body.end() || !noted->is_object() ||
      noted->value("host", json()) != server["host"] ||
      noted->value("port", json()) != server["port"])
    return {};
  return strings_in(noted->value("keys", json()));
}

// Nothing when this device's list of servers can't be read, which mustn't hold up the project.
std::optional<std::vector<std::string>> keys_here(const json& server) {
  try {
    return holder::git::known_keys(
        holder::git::known_servers_file(),
        server["host"].get<std::string>(),
        server["port"].get<int>()
    );
  } catch (const std::exception& error) {
    spdlog::warn("Can't read which servers this device trusts: {}", error.what());
    return std::nullopt;
  }
}

void mark_not_found(json& noted) {
  if (!noted.is_object()) noted = json::object();
  noted[kNotFound] = true;
}

// Whether a device took the address off the list because it couldn't find it.
bool was_not_found(const json& record, const std::string& address) {
  const auto noted = record.value(kAddressField + address, json());
  return noted.is_object() && noted.contains(kNotFound);
}

void note_address(json& record, const std::string& address, const json& from) {
  const bool not_found = was_not_found(record, address);
  const auto server = server_at(address);
  auto& noted = record[kAddressField + address];
  noted = true;
  if (server)
    if (auto keys = keys_for(from, *server); !keys.empty()) {
      noted = *server;
      noted["keys"] = std::move(keys);
    }
  if (not_found) mark_not_found(noted);
}

// Adds what only another Home's record of the project says. Returns whether there was anything.
bool add_from_other_home(json& record, const json& other) {
  const auto before = record;
  for (const auto& [field, value] : other.items())
    if ((field.starts_with(kKeyField) || field.starts_with(kAddressField)) &&
        !record.contains(field))
      record[field] = value;
  const auto address = text(other, "git_remote_url");
  const auto listed = text(record, "git_remote_url");
  if (address && !listed) {
    record["git_remote_url"] = *address;
    if (other.contains(kServer)) record[kServer] = other[kServer];
  } else if (address && !same_address(address, listed)) {
    note_address(record, *address, other);
  }
  // Only one of them removed it, and it's better to see one too many than to miss one.
  if (removed(record) && !removed(other)) record.erase(kRemovedAt);
  return record != before;
}

void describe_project(const Project& project, json& record) {
  record["project_id"] = project.project_id;
  record["privacy_mode"] = project.privacy_mode;
  record["id_scheme"] = holder::model::to_string(project.id_scheme);
  if (project.git_provider && !record.contains("git_provider"))
    record["git_provider"] = *project.git_provider;
  if (encrypted(project)) {
    if (!project.project_key_id || project.project_key_id->empty())
      throw std::runtime_error("it has no key yet");
    const auto field = kKeyField + *project.project_key_id;
    if (!record.contains(field))
      record[field] =
          holder::privacy::export_project_key(project.project_id, *project.project_key_id);
    if (!record.contains("project_key_id")) record["project_key_id"] = *project.project_key_id;
  }
}

constexpr auto kMyIdentity = "my_identity_id";
// A single field so a merge can't combine one choice's mode with another's address.
constexpr auto kSaveAuthor = "save_author";
constexpr auto kSeenAuthors = "save_author_revisions";
constexpr auto kPendingIdentity = "org.holder.PendingIdentity";

// Without Home's key every record would look damaged.
void require_key(const Project& home) {
  (void)holder::privacy::load_project_key_bytes(home.project_id, home.project_key_id.value_or(""));
}

std::optional<std::string> chosen_person(const json& record) {
  if (record.at(kMyIdentity).is_null()) return std::nullopt;
  auto id = text(record, kMyIdentity);
  if (!id || !holder::identity::is_valid_uuid(*id))
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::EnvelopeInvalid,
        "invalid identity in Home"
    );
  return id;
}

// A Home opened from a file must not receive any private information until the
// owner actually adopts it. Keep the preference on this device in the meantime.
bool awaiting_adoption(const Project& home, const Project& project) {
  return home.project_id != project.project_id && is_any_home(project);
}

json project_record(const Project& home, const Project& project) {
  require_key(home);
  if (home.project_id == project.project_id) return home_mark(home);
  auto record = get_home_record(home, kProjectRecords, project.project_id);
  if (!record) return json::object();
  if (text(*record, "project_id") != project.project_id)
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::EnvelopeMetadataMismatch,
        "Home record names another project"
    );
  return std::move(*record);
}

void fill_project(const Project& project, json& record) {
  if (record.empty()) {
    if (holder::project::is_unread(path_from_utf8(project.root_path)))
      throw holder::privacy::PrivacyError(
          holder::privacy::PrivacyErrorCode::KeyMaterialMissing,
          "the project hasn't been read since its key was missing"
      );
    describe_project(project, record);
    record["name"] = project.name;
    if (auto address = address_of(project)) record["git_remote_url"] = *address;
  }
}

void write_choice(
    holder::git::GitOps& git,
    const Project& home,
    const Project& project,
    json record,
    long long now
) {
  record["updated_at"] = now;
  if (home.project_id == project.project_id)
    update_home_mark(git, home, std::move(record));
  else
    put_home_record(git, home, kProjectRecords, project.project_id, std::move(record));
}

void remember(
    holder::git::GitOps& git,
    const Project& home,
    const Project& project,
    json record,
    const std::optional<std::string>& person,
    long long now
) {
  fill_project(project, record);
  if (person && !holder::identity::is_valid_uuid(*person))
    throw holder::privacy::PrivacyError(
        holder::privacy::PrivacyErrorCode::EnvelopeInvalid,
        "invalid choice of person"
    );
  // An explicit clear survives a move from a device still holding an older choice.
  record[kMyIdentity] = person ? json(*person) : json(nullptr);
  write_choice(git, home, project, std::move(record), now);
}

// A setting in another person's project is never a source. Only the owner's
// encrypted record can supply a default for a checkout with no choice yet.
void inherit_author(const Project& project, const json& record) {
  if (!record.contains(kSaveAuthor)) return;
  holder::git::GitRepo repo;
  repo.open_existing_without_config_changes(path_from_utf8(project.root_path));
  repo.inherit_save_author(text(record, kSaveAuthor).value_or(""));
}

void copy_choices(const json& from, json& to) {
  for (const auto field : {kMyIdentity, kSaveAuthor})
    if (from.contains(field) && !to.contains(field)) to[field] = from.at(field);
}

class ProjectList {
 public:
  ProjectList(
      holder::platform::Db& db,
      holder::git::GitOps& git,
      const Project& home,
      long long now
  )
      : db_(db),
        repo_(db),
        git_(git),
        home_(home),
        now_(now),
        seen_path_(path_from_utf8(home.root_path) / kSeenProjectsPath) {}

  // The first choice predates Home on some devices. Remember it if Home has no
  // default yet. Only a new choice here may replace a default from another device.
  // Keep just its revision here, never a name or address in the seen file.
  void settle_author(
      const Project& project,
      const json* listed = nullptr,
      bool just_chosen = false
  ) {
    const auto& id = project.project_id;
    const holder::git::TwoRepoLocks locks(
        path_from_utf8(project.root_path),
        path_from_utf8(home_.root_path)
    );
    holder::git::GitRepo repo;
    repo.open_existing_without_config_changes(path_from_utf8(project.root_path));
    auto choice = repo.save_author_setting();
    // Most projects have no explicit choice. Avoid decrypting their records twice.
    if (listed && !listed->contains(kSaveAuthor) && !choice) return;
    const auto revisions = seen_.find(kSeenAuthors);
    const auto previous = revisions != seen_.end() ? text(*revisions, id) : std::nullopt;
    if (choice && previous == choice->revision && !just_chosen &&
        (!listed || listed->contains(kSaveAuthor)))
      return;
    auto operation = git_.lock_operation(path_from_utf8(home_.root_path));
    auto record = project_record(home_, project);
    if (!choice && record.contains(kSaveAuthor)) {
      repo.inherit_save_author(text(record, kSaveAuthor).value_or(""));
      choice = repo.save_author_setting();
    }
    if (!choice) return;
    if (!record.contains(kSaveAuthor) || just_chosen ||
        (previous && *previous != choice->revision)) {
      fill_project(project, record);
      record[kSaveAuthor] = choice->encoded;
      write_choice(git_, home_, project, std::move(record), now_);
      ++changes_.recorded;
    }
    seen_[kSeenAuthors][id] = choice->revision;
    write_seen();
  }

  void author_changed(const Project& project) {
    read_seen();
    settle_author(project, nullptr, true);
  }

  ProjectListChanges settle() {
    read_seen();
    attempt(home_.project_id, [&] {
      settle_author(home_);
    });
    auto listed = list_home_records(home_, kProjectRecords);
    std::map<std::string, json> records;
    for (auto& record : listed.records)
      records.emplace(record.id, std::move(record.body));

    for (const auto& project : repo_.list()) {
      // Never a Home, not even another device's. One that can't be read may hold a key.
      if (is_any_home(project) || std::ranges::binary_search(listed.unreadable, project.project_id))
        continue;
      const auto record = records.find(project.project_id);
      const bool done = attempt(project.project_id, [&] {
        auto body = record == records.end() ? json::object() : record->second;
        if (!holder::project::is_unread(path_from_utf8(project.root_path))) {
          settle_one(project, std::move(body));
          return;
        }
        // Its real name and address come first, or the list would get the makeshift ones.
        unlock(project, body);
        holder::index::FtsIndexer fts(db_);
        holder::sync::read_unread_project(db_, &fts, project);
        settle_one(*repo_.get(project.project_id), std::move(body));
      });
      if (!done)
        keys_not_saved(project);
      else
        attempt(project.project_id, [&] {
          settle_author(project, record == records.end() ? nullptr : &record->second);
        });
    }
    // Not until every project on a server has had its turn. One removed here stays noted, so that
    // Home doesn't bring it back.
    for (const auto& [server, keys] : keys_to_note_)
      saw_keys(server, keys);
    for (const auto& [id, body] : records) {
      // Seen before and gone now: it was taken off this device.
      if (repo_.get(id) || taken_off(id) || removed(body) || id == home_.project_id) continue;
      // One that was never synced has its cards only on the device that has it.
      if (!text(body, "git_remote_url")) continue;
      attempt(id, [&] {
        open_here(id, body);
      });
    }
    move_pending_choices();
    return changes_;
  }

  void take_over(ProjectList other) {
    read_seen();
    other.read_seen();
    const auto listed = list_home_records(home_, kProjectRecords);
    const auto theirs = list_home_records(other.home_, kProjectRecords);
    if (!theirs.unreadable.empty())
      throw holder::privacy::PrivacyError(
          holder::privacy::PrivacyErrorCode::EnvelopeInvalid,
          "this device's Home has records that can't be read"
      );
    for (const auto& record : theirs.records) {
      if (record.id == home_.project_id) continue;
      const auto project = repo_.get(record.id);
      const auto dest = std::ranges::find(listed.records, record.id, &HomeRecord::id);
      const bool unreadable = std::ranges::binary_search(listed.unreadable, record.id);
      // A decision or explicit clear in the destination takes precedence.
      if (dest != listed.records.end() || project) {
        const bool choices = record.body.contains(kMyIdentity) || record.body.contains(kSaveAuthor);
        if (choices && (unreadable || text(record.body, "project_id") != record.id))
          throw holder::privacy::PrivacyError(
              holder::privacy::PrivacyErrorCode::EnvelopeInvalid,
              "can't move private project choices"
          );
        if (dest != listed.records.end()) {
          auto body = dest->body;
          copy_choices(record.body, body);
          if (add_from_other_home(body, record.body) || body != dest->body) {
            body["updated_at"] = now_;
            put_home_record(git_, home_, kProjectRecords, record.id, std::move(body));
          }
        } else if (choices && !is_any_home(*project)) {
          if (record.body.contains(kMyIdentity)) (void)chosen_person(record.body);
          auto body = json::object();
          fill_project(*project, body);
          copy_choices(record.body, body);
          write_choice(git_, home_, *project, std::move(body), now_);
        }
      }
      if (project) continue;
      if (dest == listed.records.end() && !unreadable)
        put_home_record(git_, home_, kProjectRecords, record.id, record.body);
      if (const auto seen = other.seen_.find(record.id);
          seen != other.seen_.end() && !seen_.contains(record.id))
        seen_[record.id] = *seen;
    }
    if (const auto servers = other.seen_.find(kSeenServers); servers != other.seen_.end()) {
      auto known = *servers;
      if (const auto mine = seen_.find(kSeenServers); mine != seen_.end()) known.update(*mine);
      seen_[kSeenServers] = std::move(known);
    }
    write_seen();
    // Only carry the private choices, never the other Home's mark or project ID.
    const auto from = home_mark(other.home_);
    auto to = home_mark(home_);
    const auto before = to;
    copy_choices(from, to);
    if (to != before) {
      if (to.contains(kMyIdentity)) (void)chosen_person(to);
      write_choice(git_, home_, home_, std::move(to), now_);
    }
  }

  bool trusted_before(const json& server, const std::string& key) {
    read_seen();
    const auto keys = seen_keys(server);
    return std::ranges::find(keys, key) != keys.end();
  }

  // Whether the project may also be somewhere else than at the address it has here.
  std::optional<OtherAddress> other_address(const Project& project, bool ask_again) {
    read_seen();
    const auto here = address_of(project);
    const auto record = readable_record(project.project_id);
    if (!here || !record || removed(*record)) return std::nullopt;
    const auto listed = text(*record, "git_remote_url");
    if (!seen_.value(project.project_id, json::object()).contains("name")) {
      if (!listed || same_address(here, listed)) return std::nullopt;
      trust_listed_server(listed, *record);
      return OtherAddress{*here, *listed, true};
    }
    for (const auto& [field, server] : record->items()) {
      if (!field.starts_with(kAddressField)) continue;
      const auto address = field.substr(std::string(kAddressField).size());
      if (address.empty() || same_address(address, here)) continue;
      auto& asked = seen_[kAsked];
      if (!asked.is_object()) asked = json::object();
      const auto last = asked.value(address, json());
      if (!ask_again && last.is_number_integer() && now_ - last.get<long long>() < kAskAgain)
        continue;
      asked[address] = now_;
      write_seen();
      trust_listed_server(address, {{kServer, server}});
      return OtherAddress{*here, address, false};
    }
    return std::nullopt;
  }

  // From here until one of the next two, the project is as one that this device had at [address]
  // before it had the list. So it can be stopped at any point.
  void visit(const Project& project, const std::string& address) {
    read_seen();
    seen_[project.project_id] = json::object();
    write_seen();
    follow(project, address);
  }

  void use_listed(const Project& project, const OtherAddress& other) {
    read_seen();
    follow(project, other.address);
    settle_address(project, other.address, [&](json& record) {
      if (!record.contains(kAddressField + other.here)) note_address(record, other.here, record);
    });
  }

  void brought_from(const Project& project, const std::string& address) {
    read_seen();
    settle_address(project, *address_of(project), [&](json& record) {
      // Some device may only see that one, so what it adds there is fetched now and then.
      if (!was_not_found(record, address)) record.erase(kAddressField + address);
    });
  }

  void list_here(const Project& project, const OtherAddress& other) {
    read_seen();
    // Another device can't find this one. Each may be allowed to see only its own, and would list
    // that for ever, so the list stays as it is.
    const auto record = readable_record(project.project_id);
    if (record && was_not_found(*record, other.here)) return;
    settle_address(project, other.here, [&](json& record) {
      note_address(record, other.address, record);
      mark_not_found(record[kAddressField + other.address]);
      record.erase(kAddressField + other.here);
      record["git_remote_url"] = other.here;
      (void)list_server(other.here, true, record);
    });
  }

  void is_removed(const Project& project) {
    read_seen();
    auto& entry = seen_[project.project_id];
    if (!entry.is_object()) entry = {{"name", project.name}};
    entry.erase(kWaiting);
    entry[kLastFolder] = project.root_path;
    write_seen();
  }

 private:
  void move_pending_choices() {
    // Until Home was ready the device kept its choices in its own secret store. Look only
    // at the index first, so an ordinary settlement never asks the keyring about people.
    auto pending = holder::privacy::make_default_secret_store(db_.path().parent_path());
    for (const auto& item : pending->list(kPendingIdentity)) {
      attempt(item.account, [&] {
        const auto project = repo_.get(item.account);
        if (!project || awaiting_adoption(home_, *project)) return;
        auto operation = git_.lock_operation(path_from_utf8(home_.root_path));
        auto record = project_record(home_, *project);
        if (!record.contains(kMyIdentity)) {
          const auto local = pending->get(kPendingIdentity, item.account);
          if (!local) return;
          remember(git_, home_, *project, std::move(record), local->secret, now_);
          ++changes_.recorded;
        } else {
          (void)chosen_person(record);
        }
        pending->remove(kPendingIdentity, item.account);
      });
    }
  }

  bool taken_off(const std::string& id) const {
    const auto entry = seen_.find(id);
    return entry != seen_.end() && !(entry->is_object() && entry->contains(kWaiting));
  }

  template <class Body> bool attempt(const std::string& id, const Body& body) {
    try {
      body();
      return true;
    } catch (const std::exception& error) {
      spdlog::warn("Can't bring project {} into line with Home yet: {}", id, error.what());
      return false;
    }
  }

  void read_seen() {
    std::ifstream input(seen_path_, std::ios::binary);
    if (!input) return;
    const std::string raw{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    auto body = json::parse(raw, nullptr, false);
    if (body.is_object()) seen_ = std::move(body);
  }

  // After the change it describes. Interrupted between the two, the next run finds them the same.
  // What is here, not what is listed: a name changed on another device arrives with the project.
  void saw(
      const std::string& id,
      const std::string& name,
      const std::optional<std::string>& address,
      bool waiting
  ) {
    json now = {{"name", name}};
    if (address) now["git_remote_url"] = *address;
    if (waiting) now[kWaiting] = true;
    const auto before = seen_.value(id, json());
    if (before.is_object() && before.contains(kKeysNotSaved)) now[kKeysNotSaved] = true;
    if (before == now) return;
    seen_[id] = std::move(now);
    write_seen();
  }

  void write_seen() const { holder::core::RealFs().write_file(seen_path_, seen_.dump(2) + '\n'); }

  // Trusts the project's server as the person's other devices do, unless this one ever had a key
  // for it: then the person decides here.
  void trust_listed_server(const std::optional<std::string>& address, const json& record) {
    const auto server = server_at(address);
    if (!server || !seen_keys(*server).empty()) return;
    const auto listed = keys_for(record, *server);
    const auto here = keys_here(*server);
    if (listed.empty() || !here || !here->empty()) return;
    try {
      holder::git::trust_new_server(
          holder::git::known_servers_file(),
          (*server)["host"].get<std::string>(),
          (*server)["port"].get<int>(),
          listed
      );
      if (const auto now = keys_here(*server); now && !now->empty()) saw_keys(*server, *now);
    } catch (const std::exception& error) {
      // The project can still wait here: syncing it asks about the server.
      spdlog::warn("Can't trust a project's server as Home does: {}", error.what());
    }
  }

  // Lists the keys this device has for the server, if the list has none, or they changed here.
  // False when this device has none to list, or can't read them.
  bool list_server(const std::optional<std::string>& address, bool not_saved, json& record) {
    auto server = server_at(address);
    // Another device may use another address, whose server this one doesn't know.
    if (!server || holder::git::ssh_server(text(record, "git_remote_url").value_or("")) !=
                       holder::git::ssh_server(*address))
      return true;
    const auto here = keys_here(*server);
    if (!here || here->empty()) return false;
    const auto last = seen_keys(*server);
    if (last != *here) keys_to_note_.emplace_back(*server, *here);
    const bool changed = not_saved || (!last.empty() && last != *here);
    if (!keys_for(record, *server).empty() && !changed) return true;
    (*server)["keys"] = *here;
    record[kServer] = std::move(*server);
    return true;
  }

  // The server's other projects may be done, and then its new keys are noted as seen. This one
  // still has to list them.
  void keys_not_saved(const Project& project) {
    const auto server = server_at(address_of(project));
    const auto entry = seen_.find(project.project_id);
    if (!server || entry == seen_.end() || !entry->is_object()) return;
    const auto here = keys_here(*server);
    const auto last = seen_keys(*server);
    if (!here || here->empty() || last.empty() || last == *here) return;
    (*entry)[kKeysNotSaved] = true;
    write_seen();
  }

  static std::string name_of(const json& server) {
    return server["host"].get<std::string>() + " " + std::to_string(server["port"].get<int>());
  }

  std::vector<std::string> seen_keys(const json& server) const {
    const auto servers = seen_.find(kSeenServers);
    if (servers == seen_.end() || !servers->is_object()) return {};
    return strings_in(servers->value(name_of(server), json()));
  }

  void saw_keys(const json& server, const std::vector<std::string>& keys) {
    auto& servers = seen_[kSeenServers];
    if (!servers.is_object()) servers = json::object();
    servers[name_of(server)] = keys;
    write_seen();
  }

  // Home's record has the key as it was when the project was made or came here. Only a key that is
  // known to be gone is put back: a keyring that can't be read may still have it.
  void unlock(const Project& project, const json& record) {
    if (!encrypted(project) || !project.project_key_id) return;
    const auto listed = text(record, kKeyField + *project.project_key_id);
    if (!listed) return;
    try {
      (void)holder::privacy::load_project_key_bytes(project.project_id, *project.project_key_id);
      return;
    } catch (const holder::privacy::PrivacyError& error) {
      if (error.code() != holder::privacy::PrivacyErrorCode::KeyMaterialMissing) return;
    }
    holder::privacy::import_project_key(project.project_id, *project.project_key_id, *listed);
    ++changes_.unlocked;
  }

  void settle_one(const Project& project, json record) {
    unlock(project, record);
    const auto before = record;
    const auto seen = seen_.value(project.project_id, json::object());
    // Without what was last seen, only what the list lacks is news.
    const auto listed_name = text(record, "name");
    if (!listed_name || (seen.contains("name") && json(project.name) != seen["name"]))
      record["name"] = project.name;

    auto here = address_of(project);
    const auto listed = text(record, "git_remote_url");
    const auto last = text(seen, "git_remote_url");
    bool settled = true;
    if (!here && listed && is_restored(project, record) && (!last || is_to_become_real(project))) {
      const auto real = described(project.project_id, record);
      store_key(real, record);
      trust_listed_server(listed, record);
      become_later(project, real);
      follow(project, *listed);
      here = listed;
    }
    if (here && here != listed) {
      // One changed here is written as it is now: the old one may have stopped working, even if it
      // was for the same repository.
      if (!listed || (seen.contains("name") && here != last)) {
        record["git_remote_url"] = *here;
        // Somebody who sets up sync for it still wants it, and now it can come to the others.
        if (!listed) record.erase(kRemovedAt);
      } else if (same_address(here, listed)) {
        // Another device connects to it in its own way.
      } else if (seen.contains("name")) {
        follow(project, *listed);
        here = listed;
      } else {
        // This device had the project before it had the list. Either address may be the right one.
        spdlog::warn("Home lists another address for project {}", project.project_id);
        settled = false;
      }
    }

    // It came back, as from a file. On a device that only kept it, it stays removed.
    if (removed(record) && (!seen.contains("name") || seen.contains(kLastFolder)))
      record.erase(kRemovedAt);

    trust_listed_server(here, record);
    const bool listed_keys = list_server(here, seen.contains(kKeysNotSaved), record);

    describe_project(project, record);
    if (record != before) {
      record["updated_at"] = now_;
      put_home_record(git_, home_, kProjectRecords, project.project_id, record);
      ++changes_.recorded;
    }
    if (listed_keys && seen.contains(kKeysNotSaved)) {
      seen_[project.project_id].erase(kKeysNotSaved);
      write_seen();
    }
    if (!settled) return;
    const bool waiting = waits_for_first_sync(project);
    if (waiting && here &&
        holder::project::pending_recovery_id(path_from_utf8(project.root_path)) !=
            project.project_id)
      holder::project::mark_pending_recovery(path_from_utf8(project.root_path), project.project_id);
    saw(project.project_id, project.name, here, waiting && here);
  }

  // Whether it came from a backup of the project that is listed, and has the kind of history it
  // has.
  static bool is_restored(const Project& project, const json& record) {
    if (text(record, "privacy_mode") != project.privacy_mode) return false;
    if (encrypted(project) && text(record, "project_key_id") == project.project_key_id)
      return false;
    return std::ranges::any_of(holder::project::restored_backups(project), [&](const auto& backup) {
      return backup.project_id == project.project_id;
    });
  }

  template <class Change>
  void settle_address(const Project& project, const std::string& address, const Change& change) {
    if (auto record = readable_record(project.project_id)) {
      const auto before = *record;
      change(*record);
      if (*record != before) {
        (*record)["updated_at"] = now_;
        put_home_record(git_, home_, kProjectRecords, project.project_id, std::move(*record));
      }
    }
    saw(project.project_id, project.name, address, waits_for_first_sync(project));
  }

  // Another device moved the project to a new address.
  void follow(const Project& project, const std::string& address) {
    auto operation = git_.lock_operation(path_from_utf8(project.root_path));
    const auto current = repo_.get(project.project_id);
    if (!current || current->git_remote_url != project.git_remote_url)
      throw std::runtime_error("its address is being changed");
    git_.open_for_writing(path_from_utf8(project.root_path));
    git_.set_remote("origin", address);
    repo_.update_git_remote(project.project_id, address, now_);
    // What was recorded about the old address isn't true of the new one.
    holder::project::ProjectSyncRepo(db_).forget_remote(project.project_id, now_);
    ++changes_.moved;
  }

  // The project a record describes, without a folder.
  Project described(const std::string& id, const json& record) const {
    Project project;
    project.project_id = id;
    if (text(record, "project_id") != id) throw std::runtime_error("its record names another one");
    project.name = text(record, "name").value_or("Recovered Project");
    project.git_remote_url = text(record, "git_remote_url");
    project.git_provider = text(record, "git_provider");
    project.privacy_mode = text(record, "privacy_mode").value_or("");
    if (project.privacy_mode != "encrypted_git" && project.privacy_mode != "plain")
      throw std::runtime_error("its record has an unknown privacy mode");
    const auto scheme = holder::model::id_scheme_from_string(text(record, "id_scheme").value_or("")
    );
    if (!scheme) throw std::runtime_error("its record has an unknown ID scheme");
    project.id_scheme = *scheme;
    project.created_at = project.updated_at = now_;
    if (encrypted(project)) {
      project.project_key_id = text(record, "project_key_id");
      if (!project.project_key_id || !text(record, kKeyField + *project.project_key_id))
        throw std::runtime_error("its record has no key");
    }
    return project;
  }

  static void store_key(const Project& project, const json& record) {
    if (!encrypted(project)) return;
    holder::privacy::import_project_key(
        project.project_id,
        *project.project_key_id,
        *text(record, kKeyField + *project.project_key_id)
    );
  }

  Project open_here(const std::string& id, const json& record) {
    auto project = described(id, record);
    store_key(project, record);
    trust_listed_server(project.git_remote_url, record);
    // Beside Home, which is where this device keeps its projects.
    const auto folder = waiting_folder(id);
    project.root_path = folder ? path_to_utf8(*folder)
                               : holder::core::unique_project_root(
                                     path_from_utf8(home_.root_path).parent_path(),
                                     holder::core::slugify(project.name),
                                     repo_.list()
                                 );
    auto operation = git_.lock_operation(path_from_utf8(project.root_path));
    git_.open_or_init(path_from_utf8(project.root_path));
    // The mark comes before the project: without it, a commit made here would start a history
    // unrelated to the one on the server.
    holder::project::mark_pending_recovery(path_from_utf8(project.root_path), id);
    git_.set_remote("origin", *project.git_remote_url);
    inherit_author(project, record);
    repo_.create(project);
    if (folder) {
      // Cards may have been written there while it waited.
      holder::index::FtsIndexer fts(db_);
      try {
        holder::sync::reconcile_index_after_pull(db_, &fts, project);
      } catch (...) {
        repo_.remove(id);
        throw;
      }
    }
    ++changes_.opened;
    saw(id, project.name, project.git_remote_url, true);
    return project;
  }

  // Where the project was already waiting, before it was interrupted or the database was lost.
  std::optional<fs::path> waiting_folder(const std::string& id) {
    const auto projects = repo_.list();
    for (const auto& folder : beside_home(id)) {
      if (holder::project::pending_recovery_id(folder) != id) continue;
      const bool in_use = std::ranges::any_of(projects, [&](const Project& project) {
        std::error_code ignored;
        return fs::equivalent(path_from_utf8(project.root_path), folder, ignored);
      });
      if (!in_use) return folder;
    }
    return std::nullopt;
  }

  // Every folder where this device keeps its projects, the one this project had last coming first.
  std::vector<fs::path> beside_home(const std::string& id) const {
    std::vector<fs::path> out;
    for (const auto& entry : fs::directory_iterator(path_from_utf8(home_.root_path).parent_path()))
      if (!entry.is_symlink() && entry.is_directory()) out.push_back(entry.path());
    std::ranges::sort(out);
    if (const auto last = last_folder(id)) out.insert(out.begin(), *last);
    return out;
  }

  std::optional<fs::path> last_folder(const std::string& id) const {
    const auto folder = text(seen_.value(id, json::object()), kLastFolder);
    if (!folder || !fs::is_directory(path_from_utf8(*folder))) return std::nullopt;
    return path_from_utf8(*folder);
  }

  struct Kept {
    std::optional<Project> project;
    bool locked = false; // There is one, but its key has gone from this device.
  };

  // The folder a project had here still holds it: cards that never reached a server are only there.
  // It can have left several, when it was opened from a file after it was taken off. The one it had
  // last has the newest cards; for a project taken off before that was noted, the latest change
  // decides.
  Kept kept_project(const Project& listed, const KeptFolders& elsewhere) const {
    Kept out;
    const auto last = last_folder(listed.project_id);
    if (last) out.project = kept_in(*last, listed, out.locked);
    if (out.project || out.locked) return out;
    auto folders = beside_home(listed.project_id);
    std::ranges::move(elsewhere(listed.project_id), std::back_inserter(folders));
    std::optional<long long> newest;
    for (const auto& folder : folders) {
      auto kept = kept_in(folder, listed, out.locked);
      if (!kept) continue;
      const auto changed = last_change(folder);
      if (newest && changed <= *newest) continue;
      newest = changed;
      out.project = std::move(kept);
    }
    return out;
  }

  static std::optional<Project> kept_in(
      const fs::path& folder,
      const Project& listed,
      bool& locked
  ) {
    // Looked at before anything is decrypted, as most folders are other projects.
    if (!holder::project::has_project_manifest(folder) ||
        !holder::project::may_be_project(folder, listed.project_id))
      return std::nullopt;
    try {
      auto kept = holder::project::read_project_manifest(folder);
      if (kept.project_id != listed.project_id || kept.privacy_mode != listed.privacy_mode ||
          kept.project_key_id != listed.project_key_id)
        return std::nullopt;
      kept.root_path = path_to_utf8(folder);
      return kept;
    } catch (const holder::privacy::PrivacyError& error) {
      if (error.code() == holder::privacy::PrivacyErrorCode::KeyMaterialMissing) locked = true;
      spdlog::warn("Can't use the folder project {} had: {}", listed.project_id, error.what());
    } catch (const std::exception& error) {
      spdlog::warn("Can't use the folder project {} had: {}", listed.project_id, error.what());
    }
    return std::nullopt;
  }

  static long long last_change(const fs::path& folder) {
    try {
      holder::git::GitRepo repo;
      repo.open_or_init(folder);
      const auto history = repo.history_all(1, std::nullopt);
      return history.commits.empty() ? 0 : history.commits.front().committed_at;
    } catch (const std::exception&) {
      return 0;
    }
  }

  // Taken off this device with nothing in it, and no server to fetch it from: there is nothing to
  // bring back. The apps leave one behind when they refuse the file of a Home that doesn't sync.
  bool left_nothing(const std::string& id, const json& record, const KeptFolders& folders) const {
    if (!taken_off(id) || text(record, "git_remote_url")) return false;
    try {
      const auto kept = kept_project(described(id, record), folders).project;
      return kept && !holds_anything(path_from_utf8(kept->root_path));
    } catch (const std::exception&) {
      return false; // It is listed, with what is wrong.
    }
  }

  // Whether a project's folder has more than what Holder puts in every one.
  static bool holds_anything(const fs::path& root) {
    for (auto entry = fs::recursive_directory_iterator(root);
         entry != fs::recursive_directory_iterator();
         ++entry) {
      const auto path = path_to_generic_utf8(entry->path().lexically_relative(root));
      if (path == ".git") {
        entry.disable_recursion_pending();
      } else if (!entry->is_directory() && path != ".holder/README.md" &&
                 path != holder::project::kProjectBootstrapPath &&
                 path != holder::project::kProjectManifestPath &&
                 !holder::privacy::never_committed(path_to_utf8(entry->path().filename()))) {
        return true;
      }
    }
    return false;
  }

  Project reopen(
      holder::index::FtsIndexer* fts,
      const Project& listed,
      Project project,
      const json& record
  ) {
    // The list knows where the project lives now; the folder knows where it did.
    if (listed.git_remote_url && !same_address(project.git_remote_url, listed.git_remote_url))
      project.git_remote_url = listed.git_remote_url;
    trust_listed_server(project.git_remote_url, record);
    auto operation = git_.lock_operation(path_from_utf8(project.root_path));
    git_.open_for_writing(path_from_utf8(project.root_path));
    if (project.git_remote_url) git_.set_remote("origin", *project.git_remote_url);
    inherit_author(project, record);
    repo_.create(project);
    try {
      holder::sync::reconcile_index_after_pull(db_, fts, project);
    } catch (...) {
      repo_.remove(project.project_id);
      throw;
    }
    saw(project.project_id, project.name, address_of(project), waits_for_first_sync(project));
    return *repo_.get(project.project_id);
  }

 public:
  json record_of(const Project& project) {
    read_seen();
    json record = {{"name", project.name}, {"updated_at", now_}};
    describe_project(project, record);
    const auto address = address_of(project);
    if (address) record["git_remote_url"] = *address;
    (void)list_server(address, true, record);
    return record;
  }

  Project open_one(const std::string& id, const json& record) {
    read_seen();
    if (!text(record, "git_remote_url")) throw std::runtime_error("its record has no address");
    return open_here(id, record);
  }

  // Whether [project] could be opened from its record, and if not, why.
  MissingProject missing(const std::string& id, const json& record, const KeptFolders& folders) {
    MissingProject out{id, text(record, "name"), MissingReason::CannotOpen, false, std::nullopt};
    const bool removed = taken_off(id);
    if (removed) out.reason = MissingReason::RemovedHere;
    try {
      const auto listed = described(id, record);
      if (listed.git_remote_url) {
        out.can_be_opened = true;
      } else if (removed) {
        // Opening it takes the key from Home first.
        const auto kept = kept_project(listed, folders);
        out.can_be_opened = kept.project || kept.locked;
      }
      if (!removed && !listed.git_remote_url) out.reason = MissingReason::NeverSynced;
    } catch (const std::exception& error) {
      out.error = error.what();
    }
    return out;
  }

  std::vector<MissingProject> missing(const KeptFolders& folders, bool those_removed) {
    read_seen();
    std::vector<MissingProject> out;
    const auto listed = list_home_records(home_, kProjectRecords);
    for (const auto& record : listed.records)
      if (record.id != home_.project_id && !repo_.get(record.id) &&
          removed(record.body) == those_removed && !left_nothing(record.id, record.body, folders))
        out.push_back(missing(record.id, record.body, folders));
    for (const auto& id : listed.unreadable) {
      if (those_removed || repo_.get(id)) continue;
      // What it was called here, if it ever was.
      const auto seen = seen_.value(id, json::object());
      out.push_back(
          {id,
           text(seen, "name"),
           taken_off(id) ? MissingReason::RemovedHere : MissingReason::CannotOpen,
           false,
           "its record can't be read"}
      );
    }
    return out;
  }

  // None when it isn't listed.
  std::optional<json> readable_record(const std::string& id) const {
    auto records = list_home_records(home_, kProjectRecords);
    const auto record = std::ranges::find(records.records, id, &HomeRecord::id);
    if (record != records.records.end()) return std::move(record->body);
    if (std::ranges::binary_search(records.unreadable, id))
      throw holder::model::ConflictError("Home's record of this project can't be read");
    return std::nullopt;
  }

  std::optional<MissingProject> remove(const std::string& id, const KeptFolders& folders) {
    read_seen();
    auto operation = git_.lock_operation(path_from_utf8(home_.root_path));
    auto record = readable_record(id);
    if (!record || id == home_.project_id) return std::nullopt;
    if (!removed(*record)) {
      (*record)[kRemovedAt] = now_;
      (*record)["updated_at"] = now_;
      put_home_record(git_, home_, kProjectRecords, id, *record);
    }
    return missing(id, *record, folders);
  }

  std::optional<Project> open(
      holder::index::FtsIndexer* fts,
      const std::string& id,
      const KeptFolders& folders
  ) {
    auto record = readable_record(id);
    if (!record) return std::nullopt;
    if (removed(*record)) {
      // First, as nothing would take it off later: a device that only kept it leaves it removed.
      auto operation = git_.lock_operation(path_from_utf8(home_.root_path));
      record = readable_record(id);
      if (!record) return std::nullopt;
      record->erase(kRemovedAt);
      (*record)["updated_at"] = now_;
      put_home_record(git_, home_, kProjectRecords, id, *record);
    }
    return open(fts, id, *record, folders);
  }

 private:
  Project open(
      holder::index::FtsIndexer* fts,
      const std::string& id,
      const json& record,
      const KeptFolders& folders
  ) {
    read_seen();
    Project listed;
    try {
      listed = described(id, record);
    } catch (const std::exception& error) {
      throw holder::model::ConflictError(
          std::string("this project can't be opened here: ") + error.what()
      );
    }
    // Reading the folder needs the key, which the keyring may have lost since.
    store_key(listed, record);
    // The folder it had last may never have had its first sync, and be newer than another.
    const auto last = last_folder(id);
    const bool last_waits = last && holder::project::pending_recovery_id(*last) == id &&
                            !holder::project::has_project_manifest(*last);
    if (!last_waits || !listed.git_remote_url)
      if (auto kept = kept_project(listed, folders).project)
        return reopen(fts, listed, std::move(*kept), record);
    if (!listed.git_remote_url)
      throw holder::model::ConflictError(
          "this project has never synced, so only the device that has it can sync it"
      );
    return open_here(id, record);
  }

  holder::platform::Db& db_;
  holder::project::ProjectRepo repo_;
  holder::git::GitOps& git_;
  const Project& home_;
  long long now_;
  fs::path seen_path_;
  json seen_ = json::object();
  std::vector<std::pair<json, std::vector<std::string>>> keys_to_note_;
  ProjectListChanges changes_;
};

// Two at once would each open the same project.
std::mutex& one_at_a_time() {
  static std::mutex mutex;
  return mutex;
}

// This device's Home, once its list has arrived.
std::optional<Project> listed_home(const std::vector<Project>& projects) {
  const auto home = std::ranges::find_if(projects, is_home);
  if (home == projects.end() || waits_for_first_sync(*home)) return std::nullopt;
  return *home;
}

} // namespace

std::optional<std::string> author_for_restore(
    holder::platform::Db& db,
    const std::string& project_id
) {
  const auto home = listed_home(holder::project::ProjectRepo(db).list());
  if (!home) return std::nullopt;
  std::optional<json> record;
  try {
    record = get_home_record(*home, kProjectRecords, project_id);
  } catch (const holder::privacy::PrivacyError&) {
    // Recovery must still work if the encrypted record is damaged. Use
    // anonymous credit until Home can supply a readable choice.
    return "";
  }
  if (!record || !record->contains(kSaveAuthor)) return std::nullopt;
  if (text(*record, "project_id") != project_id)
    throw holder::model::ConflictError("Home record names another project");
  return text(*record, kSaveAuthor).value_or("");
}

void prepare_home_author(const Project& chosen, const Project* from) {
  auto record = home_mark(chosen);
  if (!record.contains(kSaveAuthor) && from) copy_choices(home_mark(*from), record);
  inherit_author(chosen, record);
}

void save_author_changed(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& id,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  try {
    const auto projects = holder::project::ProjectRepo(db).list();
    const auto home = listed_home(projects);
    const auto project = std::ranges::find(projects, id, &Project::project_id);
    if (!home || project == projects.end() || awaiting_adoption(*home, *project)) return;
    ProjectList(db, git, *home, now).author_changed(*project);
  } catch (const std::exception& error) {
    // The local choice still applies. Settling the list will retry.
    spdlog::warn("Can't record Git author choice for {} in Home yet: {}", id, error.what());
  }
}

std::optional<std::string> my_identity(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& project,
    long long now,
    const std::optional<IdentityChange>& change
) {
  const auto home = listed_home(holder::project::ProjectRepo(db).list());
  const auto check = [&](const std::optional<std::string>& current) {
    if (change && change->expected != current)
      throw holder::model::ConflictError("your choice of person changed");
    return change && change->selected != current;
  };
  auto pending = holder::privacy::make_default_secret_store(db.path().parent_path());
  const auto local_choice = [&]() -> std::optional<std::string> {
    const auto local = pending->get(kPendingIdentity, project.project_id);
    if (local) return local->secret;
    return std::nullopt;
  };
  if (!home || awaiting_adoption(*home, project)) {
    const auto current = local_choice();
    if (!check(current)) return current;
    if (change->selected)
      pending->set(kPendingIdentity, project.project_id, *change->selected, "", now, now);
    else
      pending->remove(kPendingIdentity, project.project_id);
    return change->selected;
  }
  auto operation = git.lock_operation(path_from_utf8(home->root_path));
  auto record = project_record(*home, project);
  const auto current = record.contains(kMyIdentity) ? chosen_person(record) : local_choice();
  if (!check(current)) return current;
  remember(git, *home, project, std::move(record), change->selected, now);
  return change->selected;
}

ProjectListChanges settle_project_list(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  try {
    const auto projects = holder::project::ProjectRepo(db).list();
    const auto home = listed_home(projects);
    if (!home) return {};
    std::ranges::for_each(projects, settle_home_keys);
    const auto changes = ProjectList(db, git, *home, now).settle();
    list_this_device(git, *home, db.path().parent_path(), now);
    return changes;
  } catch (const std::exception& error) {
    spdlog::warn("Can't read Home's list of projects yet: {}", error.what());
    return {};
  }
}

bool trusted_on_another_device(holder::platform::Db& db, const holder::git::ServerKey& server) {
  try {
    const auto home = listed_home(holder::project::ProjectRepo(db).list());
    if (!home) return false;
    const json asked = {{"host", server.host}, {"port", server.port}};
    // One this device trusted itself, and no longer does, may be in Home only because of that.
    holder::git::RealGitOps unused;
    if (ProjectList(db, unused, *home, 0).trusted_before(asked, server.key)) return false;
    return std::ranges::any_of(
        list_home_records(*home, kProjectRecords).records,
        [&](const HomeRecord& record) {
          const auto keys = keys_for(record.body, asked);
          return std::ranges::find(keys, server.key) != keys.end();
        }
    );
  } catch (const std::exception& error) {
    spdlog::warn("Can't ask Home about a server: {}", error.what());
    return false;
  }
}

std::unique_lock<std::mutex> project_is_removed(
    holder::platform::Db& db,
    const std::string& project_id
) {
  std::unique_lock lock(one_at_a_time());
  try {
    const auto projects = holder::project::ProjectRepo(db).list();
    const auto home = listed_home(projects);
    const auto project = std::ranges::find(projects, project_id, &Project::project_id);
    holder::git::RealGitOps unused;
    if (home && project != projects.end() && project_id != home->project_id)
      ProjectList(db, unused, *home, 0).is_removed(*project);
  } catch (const std::exception& error) {
    spdlog::warn("Can't note that project {} was removed: {}", project_id, error.what());
  }
  return lock;
}

json record_for_other_devices(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& home,
    const Project& project,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  return ProjectList(db, git, home, now).record_of(project);
}

Project open_from_record(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& home,
    const std::string& id,
    const json& record,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  return ProjectList(db, git, home, now).open_one(id, record);
}

namespace {

// Calls use(list, project) for a project here that Home lists, unless it moved on from [here].
template <class Use>
bool with_listed(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    long long now,
    const std::optional<std::string>& here,
    const Use& use
) {
  const std::lock_guard lock(one_at_a_time());
  const auto projects = holder::project::ProjectRepo(db).list();
  const auto home = listed_home(projects);
  const auto project = std::ranges::find(projects, project_id, &Project::project_id);
  if (!home || project == projects.end() || is_any_home(*project)) return false;
  if (here && address_of(*project) != here) return false;
  ProjectList list(db, git, *home, now);
  use(list, *project);
  return true;
}

} // namespace

std::optional<OtherAddress> other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    bool ask_again,
    long long now
) {
  std::optional<OtherAddress> out;
  with_listed(db, git, project_id, now, std::nullopt, [&](ProjectList& list, const Project& it) {
    out = list.other_address(it, ask_again);
  });
  return out;
}

bool visit_other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
) {
  return with_listed(
      db,
      git,
      project_id,
      now,
      other.here,
      [&](ProjectList& list, const Project& it) {
        list.visit(it, other.address);
      }
  );
}

bool use_listed_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
) {
  return with_listed(
      db,
      git,
      project_id,
      now,
      other.here,
      [&](ProjectList& list, const Project& it) {
        list.use_listed(it, other);
      }
  );
}

bool brought_from_other_address(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& listed,
    long long now
) {
  return with_listed(
      db,
      git,
      project_id,
      now,
      listed.address,
      [&](ProjectList& list, const Project& it) {
        list.brought_from(it, listed.here);
      }
  );
}

bool list_address_here(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const OtherAddress& other,
    long long now
) {
  return with_listed(
      db,
      git,
      project_id,
      now,
      other.here,
      [&](ProjectList& list, const Project& it) {
        list.list_here(it, other);
      }
  );
}

std::unique_lock<std::mutex> hold_project_list() {
  return std::unique_lock<std::mutex>(one_at_a_time());
}

void carry_over_project_list(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const Project& from,
    const Project& to,
    long long now
) {
  ProjectList(db, git, to, now).take_over(ProjectList(db, git, from, now));
}

std::vector<MissingProject> missing_projects(
    holder::platform::Db& db,
    const KeptFolders& kept_folders,
    bool removed
) {
  const std::lock_guard lock(one_at_a_time());
  const auto projects = holder::project::ProjectRepo(db).list();
  std::vector<MissingProject> out;
  if (const auto home = listed_home(projects)) {
    require_key(*home);
    holder::git::RealGitOps unused;
    out = ProjectList(db, unused, *home, 0).missing(kept_folders, removed);
  }
  for (const auto& project : projects) {
    if (removed || !waits_for_first_sync(project)) continue;
    const auto sync = holder::project::ProjectSyncRepo(db).get(project.project_id);
    out.push_back(
        {project.project_id,
         project.name,
         MissingReason::NotFetched,
         false,
         sync ? sync->last_sync_error : std::nullopt}
    );
  }
  std::ranges::sort(out, [](const MissingProject& a, const MissingProject& b) {
    return std::tie(a.name, a.project_id) < std::tie(b.name, b.project_id);
  });
  return out;
}

std::optional<Project> open_missing_project(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps& git,
    const std::string& project_id,
    const KeptFolders& kept_folders,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  const auto projects = holder::project::ProjectRepo(db).list();
  if (std::ranges::find(projects, project_id, &Project::project_id) != projects.end())
    throw holder::model::ConflictError("this project is already on this device");
  const auto home = listed_home(projects);
  if (!home) return std::nullopt;
  require_key(*home);
  return ProjectList(db, git, *home, now).open(fts, project_id, kept_folders);
}

std::optional<MissingProject> remove_missing_project(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const KeptFolders& kept_folders,
    long long now
) {
  const std::lock_guard lock(one_at_a_time());
  const auto projects = holder::project::ProjectRepo(db).list();
  if (std::ranges::find(projects, project_id, &Project::project_id) != projects.end())
    throw holder::model::ConflictError("this project is on this device, so take it off here first");
  const auto home = listed_home(projects);
  if (!home) return std::nullopt;
  require_key(*home);
  return ProjectList(db, git, *home, now).remove(project_id, kept_folders);
}

} // namespace holder::home
