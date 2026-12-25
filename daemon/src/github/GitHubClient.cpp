#include "github/GitHubClient.h"

#include "message/DeviceRequestText.h"
#include "message/HolderMessage.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace holder::github {
namespace {

using nlohmann::json;

constexpr std::size_t kPageSize = 100;

bool succeeded(const HttpResponse& response) {
  return response.status >= 200 && response.status < 300;
}

GitHubError error_from(const HttpResponse& response) {
  auto kind = ErrorKind::Unexpected;
  // GitHub answers 403 as well as 429 once a limit is used up, sometimes saying so only in words.
  if (response.status == 429 ||
      (response.status == 403 && (response.rate_limit_used_up || response.retry_after_seconds ||
                                  response.body.find("rate limit") != std::string::npos))) {
    kind = ErrorKind::RateLimited;
  } else if (response.status == 401) {
    kind = ErrorKind::Unauthorized;
  } else if (response.status == 403) {
    kind = ErrorKind::Forbidden;
  } else if (response.status == 404) {
    kind = ErrorKind::NotFound;
  }
  GitHubError error(kind, "GitHub answered HTTP " + std::to_string(response.status));
  error.status = response.status;
  error.retry_after_seconds = response.retry_after_seconds;
  return error;
}

// Where a redirect within the API points, or nothing.
std::optional<std::string> redirect_in(const HttpResponse& response, const std::string& from) {
  if (response.status != 301 && response.status != 302 && response.status != 307 &&
      response.status != 308)
    return std::nullopt;
  constexpr std::string_view kApi = "https://api.github.com";
  std::string_view to = response.location;
  if (to.starts_with(kApi)) to.remove_prefix(kApi.size());
  const bool plain = std::ranges::all_of(to, [](char c) {
    return c > ' ' && c < '\x7f';
  });
  if (!to.starts_with('/') || to.starts_with("//") || !plain) return std::nullopt;
  std::string target(to);
  // Without its query, every page of a list would be the first.
  if (const auto query = from.find('?');
      query != std::string::npos && target.find('?') == std::string::npos)
    target += from.substr(query);
  return target;
}

// What [read] makes of the response's JSON; an answer without what it needs is Unexpected.
template <class Read> auto read_json(const HttpResponse& response, Read read) {
  try {
    return read(json::parse(response.body));
  } catch (const json::exception&) {
    GitHubError error(ErrorKind::Unexpected, "GitHub's answer couldn't be read");
    error.status = response.status;
    throw error;
  }
}

std::string repo_path(const std::string& repository) {
  if (!holder::message::is_repository(repository))
    throw std::invalid_argument("The repository must be owner/repo.");
  return "/repos/" + repository;
}

const std::string& checked_login(const std::string& login) {
  if (!holder::message::is_login(login))
    throw std::invalid_argument("That can't be a GitHub username.");
  return login;
}

std::string query_value(const std::string& text) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') {
      out += ch;
    } else {
      out += {'%', kHex[c >> 4U], kHex[c & 0x0FU]};
    }
  }
  return out;
}

Account account_in(const json& user) {
  return {user.at("id").get<long long>(), user.at("login").get<std::string>()};
}

OwnRepository own_repository_in(const json& repo) {
  return {repo.at("full_name").get<std::string>(), repo.at("private").get<bool>()};
}

DeployKey key_in(const json& key) {
  return {
      key.at("id").get<long long>(),
      key.at("title").get<std::string>(),
      key.at("key").get<std::string>(),
      key.value("read_only", false),
  };
}

Issue issue_in(const json& item) {
  Issue issue;
  issue.number = item.at("number").get<std::int32_t>();
  // Null when GitHub has no account to show. No request matches an ID of 0.
  if (const auto& user = item.at("user"); !user.is_null()) issue.author = account_in(user);
  issue.open = item.at("state") == "open";
  const auto reason = item.find("state_reason");
  issue.completed = !issue.open && reason != item.end() && *reason == "completed";
  issue.pull_request = item.contains("pull_request");
  for (const auto& label : item.at("labels"))
    issue.labels.push_back(label.at("name").get<std::string>());
  if (const auto body = item.find("body"); body != item.end() && body->is_string())
    issue.body = body->get<std::string>();
  return issue;
}

// Every entry of a list, read a page at a time until one comes back short.
template <class Send, class Read> auto all_pages(Send send, const std::string& list, Read read) {
  std::vector<decltype(read(json()))> all;
  const auto separator = list.find('?') == std::string::npos ? "?" : "&";
  for (int page = 1;; ++page) {
    const auto response = send(HttpRequest{
        "GET",
        list + separator + "per_page=" + std::to_string(kPageSize) +
            "&page=" + std::to_string(page),
        {},
    });
    const auto count = read_json(response, [&](const json& items) {
      for (const auto& item : items)
        all.push_back(read(item));
      return items.size();
    });
    if (count < kPageSize) return all;
  }
}

// "type base64", without the comment a key may carry.
std::string without_comment(const std::string& key) {
  return key.substr(0, key.find(' ', key.find(' ') + 1));
}

} // namespace

std::string lower(std::string_view name) {
  std::string out(name);
  std::ranges::transform(out, out.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return out;
}

bool same_name(std::string_view a, std::string_view b) { return lower(a) == lower(b); }

bool same_key(const std::string& a, const std::string& b) {
  return without_comment(a) == without_comment(b);
}

bool stops_everything(ErrorKind kind) {
  return kind == ErrorKind::Unauthorized || kind == ErrorKind::RateLimited ||
         kind == ErrorKind::Offline || kind == ErrorKind::KeyringUnavailable;
}

GitHubClient::GitHubClient(
    Transport transport,
    std::function<std::string()> access_token,
    std::function<bool(const std::string&, bool)> token_refused,
    std::function<void()> before_each
)
    : transport_(std::move(transport)),
      access_token_(std::move(access_token)),
      token_refused_(std::move(token_refused)),
      before_each_(std::move(before_each)) {}

HttpResponse GitHubClient::send_as_account(const HttpRequest& request) {
  for (bool second = false;; second = true) {
    if (before_each_ && !held_token_) before_each_();
    const auto token = held_token_ && !second ? *held_token_ : access_token_();
    HttpResponse response;
    try {
      response = transport_(request, token);
    } catch (const TransportError& error) {
      throw GitHubError(ErrorKind::Offline, error.what());
    }
    if (response.status != 401 || !token_refused_ || !token_refused_(token, second) || second)
      return response;
  }
}

HttpResponse GitHubClient::send(HttpRequest request) {
  constexpr int kMaxRedirects = 3;
  for (int redirects = 0;; ++redirects) {
    auto response = send_as_account(request);
    // GitHub sends a renamed or moved repository's old name on to where it is now.
    auto target = redirect_in(response, request.target);
    if (!target || redirects == kMaxRedirects) return response;
    request.target = std::move(*target);
  }
}

HttpResponse GitHubClient::send_ok(const HttpRequest& request) {
  auto response = send(request);
  if (!succeeded(response)) throw error_from(response);
  return response;
}

Account GitHubClient::authenticated_user() {
  return read_json(send_ok({"GET", "/user", {}}), account_in);
}

RepositoryInfo GitHubClient::repository_info(const std::string& repository) {
  const auto response = send({"GET", repo_path(repository), {}});
  if (response.status == 404) return {repository, RepositoryAccess::NotVisible};
  if (!succeeded(response)) throw error_from(response);
  return read_json(response, [&](const json& repo) {
    RepositoryInfo info{repo.value("full_name", repository), RepositoryAccess::Unknown};
    if (!holder::message::is_repository(info.name)) info.name = repository;
    if (!repo.contains("permissions")) return info;
    const auto& can = repo.at("permissions");
    info.access = can.value("admin", false)  ? RepositoryAccess::Admin
                  : can.value("push", false) ? RepositoryAccess::Write
                                             : RepositoryAccess::Read;
    return info;
  });
}

bool GitHubClient::same_repository(const std::string& a, const std::string& b) {
  if (same_name(a, b)) return true;
  if (!holder::message::is_repository(a) || !holder::message::is_repository(b)) return false;
  const auto name = repository_info(a).name;
  return same_name(name, repository_info(b).name);
}

Account GitHubClient::repository_owner(const std::string& repository) {
  return read_json(send_ok({"GET", repo_path(repository), {}}), [](const json& repo) {
    return account_in(repo.at("owner"));
  });
}

std::optional<Installation> GitHubClient::own_installation(long long account_id) {
  for (int page = 1;; ++page) {
    const auto response = send_ok(
        {"GET",
         "/user/installations?per_page=" + std::to_string(kPageSize) +
             "&page=" + std::to_string(page),
         {}}
    );
    std::optional<Installation> found;
    const auto count = read_json(response, [&](const json& answer) {
      const auto& installations = answer.at("installations");
      for (const auto& item : installations) {
        const auto& account = item.at("account");
        if (account.is_null() || account.at("id").get<long long>() != account_id) continue;
        const auto suspended = item.find("suspended_at");
        if (suspended != item.end() && !suspended->is_null()) continue;
        found = Installation{item.at("id").get<long long>()};
      }
      return installations.size();
    });
    if (found || count < kPageSize) return found;
  }
}

std::optional<OwnRepository> GitHubClient::create_repository(
    const std::string& name,
    const std::string& description
) {
  const auto response = send({
      "POST",
      "/user/repos",
      json{{"name", name}, {"description", description}, {"private", true}}.dump(),
  });
  if (response.status == 422 && response.body.find("name already exists") != std::string::npos)
    return std::nullopt;
  if (!succeeded(response)) throw error_from(response);
  return read_json(response, own_repository_in);
}

std::optional<OwnRepository> GitHubClient::own_repository(const std::string& repository) {
  const auto response = send({"GET", repo_path(repository), {}});
  if (response.status == 404) return std::nullopt;
  if (!succeeded(response)) throw error_from(response);
  return read_json(response, own_repository_in);
}

std::vector<Account> GitHubClient::collaborators(const std::string& repository) {
  return all_pages(
      [this](const HttpRequest& request) {
        return send_ok(request);
      },
      repo_path(repository) + "/collaborators?affiliation=direct",
      account_in
  );
}

std::string GitHubClient::permission(const std::string& repository, const std::string& login) {
  const auto path = repo_path(repository) + "/collaborators/" + checked_login(login) +
                    "/permission";
  return read_json(send_ok({"GET", path, {}}), [](const json& answer) {
    return answer.at("permission").get<std::string>();
  });
}

std::optional<std::string> GitHubClient::login_for(long long account_id) {
  const auto response = send({"GET", "/user/" + std::to_string(account_id), {}});
  if (response.status == 404) return std::nullopt;
  if (!succeeded(response)) throw error_from(response);
  return read_json(response, account_in).login;
}

AccountAccess GitHubClient::account_access(const std::string& repository, long long account_id) {
  AccountAccess access{login_for(account_id), "none"};
  if (access.login && holder::message::is_login(*access.login))
    access.permission = permission(repository, *access.login);
  return access;
}

bool GitHubClient::account_exists(const std::string& login) {
  const auto response = send({"GET", "/users/" + checked_login(login), {}});
  if (response.status == 404) return false;
  if (!succeeded(response)) throw error_from(response);
  return true;
}

InviteResult GitHubClient::invite(const std::string& repository, const std::string& login) {
  const auto response = send_ok({
      "PUT",
      repo_path(repository) + "/collaborators/" + checked_login(login),
      json{{"permission", "push"}}.dump(),
  });
  return response.status == 201 ? InviteResult::Invited : InviteResult::AlreadyHasAccess;
}

std::vector<Invitation> GitHubClient::invitations(const std::string& repository) {
  auto all = all_pages(
      [this](const HttpRequest& request) {
        return send_ok(request);
      },
      repo_path(repository) + "/invitations",
      [](const json& item) {
        Invitation invitation;
        invitation.id = item.at("id").get<long long>();
        invitation.expired = item.value("expired", false);
        // Null for an invitation sent to an email address.
        if (const auto invitee = item.find("invitee"); invitee != item.end() && !invitee->is_null())
          invitation.login = invitee->at("login").get<std::string>();
        return invitation;
      }
  );
  std::erase_if(all, [](const Invitation& invitation) {
    return invitation.login.empty();
  });
  return all;
}

std::optional<Invitation> GitHubClient::my_invitation(const std::string& repository) {
  struct Mine {
    std::string repository;
    Invitation invitation;
  };
  const auto all = all_pages(
      [this](const HttpRequest& request) {
        return send_ok(request);
      },
      "/user/repository_invitations",
      [](const json& item) {
        Mine mine;
        mine.repository = lower(item.at("repository").at("full_name").get<std::string>());
        mine.invitation.id = item.at("id").get<long long>();
        mine.invitation.expired = item.value("expired", false);
        return mine;
      }
  );
  // One that can still be accepted, if there's also an old one.
  std::optional<Invitation> found;
  for (const auto& mine : all)
    if (mine.repository == lower(repository) && (!found || found->expired)) found = mine.invitation;
  return found;
}

bool GitHubClient::accept_invitation(long long invitation_id) {
  const auto response = send(
      {"PATCH", "/user/repository_invitations/" + std::to_string(invitation_id), {}}
  );
  if (response.status == 404) return false;
  if (!succeeded(response) && response.status != 304) throw error_from(response);
  return true;
}

void GitHubClient::remove_collaborator(const std::string& repository, const std::string& login) {
  const auto response = send(
      {"DELETE", repo_path(repository) + "/collaborators/" + checked_login(login), {}}
  );
  if (!succeeded(response) && response.status != 404) throw error_from(response);
}

void GitHubClient::cancel_invitation(const std::string& repository, long long invitation_id) {
  const auto response = send(
      {"DELETE", repo_path(repository) + "/invitations/" + std::to_string(invitation_id), {}}
  );
  if (!succeeded(response) && response.status != 404) throw error_from(response);
}

std::vector<DeployKey> GitHubClient::deploy_keys(const std::string& repository) {
  return all_pages(
      [this](const HttpRequest& request) {
        return send_ok(request);
      },
      repo_path(repository) + "/keys",
      key_in
  );
}

AddedKey GitHubClient::add_deploy_key(
    const std::string& repository,
    const std::string& title,
    const std::string& public_key
) {
  const auto response = send({
      "POST",
      repo_path(repository) + "/keys",
      json{{"title", title}, {"key", public_key}, {"read_only", false}}.dump(),
  });
  if (succeeded(response)) return {read_json(response, key_in).id, std::nullopt};
  if (response.status != 422 || response.body.find("already in use") == std::string::npos)
    throw error_from(response);
  // GitHub says the same whether the key is on this repository or somewhere else.
  for (auto& key : deploy_keys(repository)) {
    if (!same_key(key.key, public_key)) continue;
    const auto id = key.id;
    return {id, std::move(key)};
  }
  GitHubError error(ErrorKind::KeyInUse, "That key is already in use elsewhere on GitHub");
  error.status = response.status;
  throw error;
}

AddedKey GitHubClient::replace_deploy_key(
    const std::string& repository,
    long long key_id,
    const std::string& title,
    const std::string& public_key
) {
  if (before_each_) before_each_();
  struct Release {
    std::optional<std::string>& token;
    ~Release() { token.reset(); }
  } release{held_token_};
  held_token_ = access_token_();
  delete_deploy_key(repository, key_id);
  return add_deploy_key(repository, title, public_key);
}

bool GitHubClient::delete_deploy_key(const std::string& repository, long long key_id) {
  const auto response = send(
      {"DELETE", repo_path(repository) + "/keys/" + std::to_string(key_id), {}}
  );
  if (response.status == 404) return false;
  if (!succeeded(response)) throw error_from(response);
  return true;
}

std::int32_t GitHubClient::create_issue(
    const std::string& repository,
    const std::string& title,
    const std::string& body,
    const std::string& label
) {
  const json issue{{"title", title}, {"body", body}, {"labels", json::array({label})}};
  return read_json(
      send_ok({"POST", repo_path(repository) + "/issues", issue.dump()}),
      [](const json& created) {
        return created.at("number").get<std::int32_t>();
      }
  );
}

std::vector<Issue> GitHubClient::open_issues(
    const std::string& repository,
    const std::string& label
) {
  auto issues = all_pages(
      [this](const HttpRequest& request) {
        return send_ok(request);
      },
      repo_path(repository) + "/issues?state=open&labels=" + query_value(label),
      issue_in
  );
  std::erase_if(issues, [](const Issue& issue) {
    return issue.pull_request;
  });
  return issues;
}

Issue GitHubClient::issue(const std::string& repository, std::int32_t number) {
  return read_json(
      send_ok({"GET", repo_path(repository) + "/issues/" + std::to_string(number), {}}),
      issue_in
  );
}

std::optional<bool> GitHubClient::issue_edited(const std::string& repository, std::int32_t number) {
  (void)repo_path(repository);
  const auto slash = repository.find('/');
  const json query{
      {"query",
       "query($owner:String!,$repo:String!,$number:Int!){repository(owner:$owner,name:$repo)"
       "{issue(number:$number){lastEditedAt}}}"},
      {"variables",
       {{"owner", repository.substr(0, slash)},
        {"repo", repository.substr(slash + 1)},
        {"number", number}}},
  };
  const auto response = send_ok({"POST", "/graphql", query.dump()});
  return read_json(response, [](const json& answer) -> std::optional<bool> {
    // Unedited only for an explicit null in an answer without errors.
    if (const auto errors = answer.find("errors"); errors != answer.end() && !errors->empty())
      return std::nullopt;
    static const json::json_pointer kEdited("/data/repository/issue/lastEditedAt");
    if (!answer.contains(kEdited)) return std::nullopt;
    return !answer.at(kEdited).is_null();
  });
}

void GitHubClient::close_issue(
    const std::string& repository,
    std::int32_t number,
    const std::string& comment,
    bool completed
) {
  const auto path = repo_path(repository) + "/issues/" + std::to_string(number);
  const json close{
      {"state", "closed"},
      {"state_reason", completed ? "completed" : "not_planned"},
  };
  send_ok({"PATCH", path, close.dump()});
  try {
    send_ok({"POST", path + "/comments", json{{"body", comment}}.dump()});
  } catch (const GitHubError& error) {
    spdlog::warn("closed a device request without a comment: {}", error.what());
  }
}

} // namespace holder::github
