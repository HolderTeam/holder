#include "commands/People.h"

#include <algorithm>
#include <ctime>
#include <map>
#include <set>
#include <string>

namespace holder::cli::people {
namespace {

using Json = nlohmann::json;
using Verb = boost::beast::http::verb;

template <typename Visit>
void claims(const Project& project, const std::string& query, Visit visit) {
  std::string cursor;
  do {
    const auto page = project.request(Verb::get, query + cursor);
    for (const auto& claim : page.at("items"))
      visit(claim, json_string(claim.at("subject"), "object_id"));
    const auto next = json_string(page, "next_cursor");
    cursor = next.empty() ? "" : "&cursor=" + url_encode_component(next);
  } while (!cursor.empty());
}

// GitHub currently reports only github.com repositories. Do not fall back to
// a login, a commit address, a deploy key ID or an invitation ID.
std::string github_id(const Json& claim) {
  const auto& value = claim.at("value");
  if (lower_ascii(json_string(value, "service")) != "github" ||
      lower_ascii(json_string(value, "host")) != "github.com" ||
      json_string(value, "identifier_type") != "id")
    return {};
  return json_string(value, "identifier");
}

struct Associations {
  std::map<std::string, std::set<std::string>> people;
  std::map<std::string, std::size_t> rows;
};

void read_access(const Project& project, Json& data, const Associations& links, bool filtered) {
  auto& access = data.at("access");
  Json found;
  try {
    found = project.request(Verb::get, "/github/contributors");
  } catch (const CliError& error) {
    // A failed check says nothing about who has access. Keep the local report usable.
    access["status"] = error.code() == "not_on_github" ? "unsupported" : "unavailable";
    access["reason"] = error.code();
    return;
  } catch (const std::exception&) {
    access["status"] = "unavailable";
    return;
  }
  if (json_string(found, "repository").empty() || !found.contains("devices")) {
    access["status"] = "unsupported";
    return;
  }
  access["status"] = "checked";
  access["checked_at"] = std::time(nullptr);
  access["service"] = "github";
  access["host"] = "github.com";
  access["repository"] = found.at("repository");
  access["unlinked"] = Json::array();
  const auto attach = [&](const char* kind, Json record) {
    record["kind"] = kind;
    const auto& id = record.at("account_id");
    const auto owners = links.people.find(id.dump());
    if (id.is_number_integer() && id > 0 && owners != links.people.end()) {
      if (owners->second.size() == 1) {
        const auto row = links.rows.find(*owners->second.begin());
        if (row != links.rows.end())
          data.at("items").at(row->second).at("access").push_back(std::move(record));
        return;
      }
      record["competing_claims"] = true;
    }
    if (!filtered) access.at("unlinked").push_back(std::move(record));
  };
  for (const auto& member : found.at("members"))
    attach("member", member);
  for (const auto& invitation : found.at("invitations"))
    attach("invitation", invitation);
  std::set<long long> left;
  for (const auto& device : found.at("devices_still_syncing"))
    left.insert(device.at("deploy_key_id").get<long long>());
  for (auto device : found.at("devices")) {
    // Absence from the subset is inconclusive when GitHub cannot check an account.
    device["account_can_push"] = left.contains(device.at("deploy_key_id").get<long long>())
                                     ? Json(false)
                                     : Json(nullptr);
    attach("device", std::move(device));
  }
  // still_listed is local bookkeeping. A project record can outlive its key
  // or refer to a previous host. It cannot prove current or former membership.
}

} // namespace

void add_access(const Project& project, Json& data, const std::string& selected, bool offline) {
  const auto now = std::time(nullptr);
  auto& items = data.at("items");
  if (!selected.empty())
    items.erase(
        std::remove_if(
            items.begin(),
            items.end(),
            [&](const Json& item) {
              return json_string(item, "identity_id") != selected;
            }
        ),
        items.end()
    );

  Associations links;
  const auto initialise = [](Json& row) {
    row["account_claims"] = Json::array();
    row["git_author_claims"] = Json::array();
    row["access"] = Json::array();
  };
  for (std::size_t i = 0; i < items.size(); ++i) {
    auto& row = items.at(i);
    if (row.at("state") != "resolved") continue;
    links.rows.emplace(json_string(row, "identity_id"), i);
    initialise(row);
  }
  // People can be associated with an account before their first recorded save.
  const auto person = [&](const std::string& id) -> Json& {
    auto [it, added] = links.rows.try_emplace(id, items.size());
    if (added) {
      const auto identity = project.request(Verb::get, "/identities/" + url_encode_component(id));
      const auto name = identity_name(project.paths, project.base, identity);
      items.push_back(
          {{"state", "resolved"},
           {"identity_id", id},
           {"display_name", name.empty() ? Json(nullptr) : Json(name)},
           {"commit_count", 0},
           {"authors", Json::array()},
           {"first_authored_at", nullptr},
           {"last_authored_at", nullptr}}
      );
      initialise(items.back());
    }
    return items.at(it->second);
  };
  if (!selected.empty()) person(selected);
  std::string authors = "/git-authors/claims?limit=1000";
  if (!selected.empty()) authors += "&identity_id=" + url_encode_component(selected);
  claims(project, authors, [&](const Json& claim, const std::string& id) {
    if (selected.empty() || selected == id) person(id)["git_author_claims"].push_back(claim);
  });
  // Even a single-person view must check for another person's competing claim.
  claims(
      project,
      "/contributor-accounts?limit=1000&as_of=" + std::to_string(now),
      [&](const Json& claim, const std::string& id) {
        const auto key = github_id(claim);
        if (!key.empty()) links.people[key].insert(id);
        if (selected.empty() || selected == id) person(id)["account_claims"].push_back(claim);
      }
  );
  if (project.request(Verb::get, "/git-contributors?limit=1").at("head_oid") != data.at("head_oid"))
    throw CliError("conflict", "Git history changed. Restart the contributor listing.");
  data["accounts_as_of"] = now;
  data["access"] = {{"status", "offline"}, {"checked_at", nullptr}};
  if (!offline) read_access(project, data, links, !selected.empty());
}

} // namespace holder::cli::people
