#include "api/GitHubSharing.h"

#include "api/generated/DaemonTypes.h"
#include "capi/Context.h"
#include "github/Contributors.h"
#include "github/DeviceAccess.h"
#include "github/GitHubSharing.h"
#include "index/FtsIndexer.h"
#include "message/HolderMessage.h"
#include "platform/Db.h"
#include "platform/Paths.h"
#include "project/ProjectRepo.h"

#include <boost/asio/ip/host_name.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <charconv>
#include <concepts>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace holder::api {
namespace {

using github::ErrorKind;
using github::GitHubError;
using github::GitHubSharing;
using github::RepositoryAccess;

const char* code_of(ErrorKind kind) {
  switch (kind) {
  case ErrorKind::Unauthorized:
    return "github_sign_in_required";
  case ErrorKind::Forbidden:
    return "github_forbidden";
  case ErrorKind::NotFound:
    return "github_not_found";
  case ErrorKind::RateLimited:
    return "github_rate_limited";
  case ErrorKind::Offline:
    return "github_offline";
  case ErrorKind::KeyInUse:
    return "github_key_in_use";
  case ErrorKind::KeyringUnavailable:
    return "keyring_unavailable";
  case ErrorKind::Unexpected:
    break;
  }
  return "github_error";
}

std::optional<std::string> code_of(const std::optional<GitHubError>& error) {
  if (!error) return std::nullopt;
  return code_of(error->kind);
}

[[noreturn]] void fail(const GitHubError& error) {
  const std::string code = code_of(error.kind);
  switch (error.kind) {
  case ErrorKind::Unauthorized:
    throw GitHubConflict(code, "Sign in to GitHub to continue.");
  case ErrorKind::Forbidden:
    // Without a status it isn't an answer about a repository, and says what it is about.
    throw GitHubForbidden(
        code,
        error.status == 0 ? error.what() : "GitHub doesn't let the signed-in account do that."
    );
  case ErrorKind::NotFound:
    throw GitHubNotFound(
        code,
        "GitHub doesn't show that to the signed-in account. If the repository is yours, install "
        "Holder's GitHub App on it."
    );
  case ErrorKind::KeyInUse:
    throw GitHubConflict(
        code,
        "That device's key is already in use elsewhere on GitHub, so it can't be added here."
    );
  case ErrorKind::RateLimited: {
    const auto minutes = (error.retry_after_seconds.value_or(0) + 59) / 60;
    throw GitHubUnavailable(
        code,
        "GitHub is limiting requests. Try again " +
            (minutes > 1 ? "in " + std::to_string(minutes) + " minutes." : "in a minute.")
    );
  }
  case ErrorKind::Offline:
    throw GitHubUnavailable(
        code,
        "GitHub couldn't be reached. Check the connection and try again."
    );
  case ErrorKind::KeyringUnavailable:
    throw GitHubUnavailable(
        code,
        "This device's keyring, which keeps the GitHub sign-in, couldn't be used."
    );
  case ErrorKind::Unexpected:
    break;
  }
  throw GitHubFailed(code, "GitHub gave an unexpected answer. Try again later.");
}

// What [use] does, with a failure as the route's error.
template <class Use> auto on_github(GitHubSharing* sharing, Use use) {
  if (!sharing) throw GitHubUnavailable("github_offline", "This daemon can't use GitHub.");
  try {
    return use(*sharing);
  } catch (const GitHubError& error) {
    fail(error);
  } catch (const holder::contract::InvalidArgument& error) {
    throw std::invalid_argument(error.what());
  }
}

github::GitHubClient client_of(GitHubSharing& sharing) {
  auto client = sharing.sign_in.client(sharing.before_each);
  if (!client) fail({ErrorKind::Unauthorized, "signed out"});
  return std::move(client->client);
}

std::optional<std::string> repository_of(holder::platform::Db& db, const std::string& project_id) {
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project) throw GitHubNotFound("not_found", "Project not found.");
  if (!project->git_remote_url) return std::nullopt;
  return github::github_repository(*project->git_remote_url);
}

std::string required_repository(holder::platform::Db& db, const std::string& project_id) {
  auto repository = repository_of(db, project_id);
  if (!repository)
    throw GitHubConflict("not_on_github", "This project's remote isn't a GitHub repository.");
  return std::move(*repository);
}

// The repository, when a key of this device's own could sync it.
std::string ssh_repository(holder::platform::Db& db, const std::string& project_id) {
  auto repository = required_repository(db, project_id);
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (github::lower(project->git_remote_url->substr(0, 8)) == "https://")
    throw GitHubConflict(
        "github_ssh_needed",
        "This project syncs over HTTPS, which can't use a key for this device. Change its remote "
        "to git@github.com:" +
            repository + ".git first."
    );
  return repository;
}

// What a project's own repository is called: GitHub's names can't hold every project's.
std::string repository_name(const std::string& project_name, const std::string& project_id) {
  constexpr std::size_t kMaxSlug = 40;
  std::string slug;
  for (const char c : github::lower(project_name)) {
    const bool kept = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    if (kept) {
      slug += c;
    } else if (!slug.empty() && slug.back() != '-') {
      slug += '-';
    }
  }
  slug.resize(std::min(slug.size(), kMaxSlug));
  if (!slug.empty() && slug.back() == '-') slug.pop_back();
  return "holder-" + (slug.empty() ? "" : slug + "-") + project_id;
}

// Where a project's file names the invitation of whoever it was made for.
constexpr const char* kInvitationField = "github_invitation_id";

std::optional<long long> invitation_in(const std::string& file) {
  try {
    const auto message = holder::message::read(file);
    const auto found = message.payload.find(kInvitationField);
    if (found != message.payload.end() && found->is_number_integer() && found->get<long long>() > 0)
      return found->get<long long>();
  } catch (const holder::message::MessageInvalid&) {
    // Not a file of ours, so it names none.
  }
  return std::nullopt;
}

template <std::integral Number> Number positive_number(const std::string& text, const char* name) {
  Number number = 0;
  const auto* end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, number);
  if (parsed.ec != std::errc{} || parsed.ptr != end || number < 1)
    throw std::invalid_argument(std::string(name) + " must be a positive number");
  return number;
}

// The project's records of its devices, through Core's operations on this worker's database.
class ProjectRecords {
 public:
  ProjectRecords(
      holder::platform::Db& db,
      holder::index::FtsIndexer* fts,
      holder::git::GitOps* git,
      std::string project_id
  )
      : core_(db, fts ? *fts : own_fts_.emplace(db), git),
        project_id_(std::move(project_id)) {}

  github::DeviceRecords records() {
    return {
        [this] {
          return holder::contract::list_project_devices(core_, project_id_);
        },
        [this](long long deploy_key_id) {
          holder::contract::remove_project_device(core_, project_id_, deploy_key_id);
        },
    };
  }

 private:
  std::optional<holder::index::FtsIndexer> own_fts_;
  holder_context core_;
  std::string project_id_;
};

GitHubAccountStatus account_status(GitHubSharing& sharing) {
  const auto signed_in = sharing.sign_in.account();
  if (!signed_in) return {std::nullopt, false};
  return {
      GitHubAccount{signed_in->account.id, signed_in->account.login},
      signed_in->needs_sign_in,
  };
}

const char* name_of(github::SignInStatus status) {
  switch (status) {
  case github::SignInStatus::Pending:
    return "pending";
  case github::SignInStatus::Connected:
    return "connected";
  case github::SignInStatus::Cancelled:
    return "cancelled";
  case github::SignInStatus::Declined:
    return "declined";
  case github::SignInStatus::Expired:
    return "expired";
  case github::SignInStatus::Failed:
    break;
  }
  return "failed";
}

std::optional<std::string> unless_empty(std::string text) {
  if (text.empty()) return std::nullopt;
  return text;
}

GitHubSignIn sign_in_result(github::SignInProgress progress) {
  return {
      std::move(progress.id),
      name_of(progress.status),
      unless_empty(std::move(progress.user_code)),
      std::move(progress.verification_url),
      progress.expires_at,
      unless_empty(std::move(progress.message)),
  };
}

GitHubSignIn latest_sign_in(GitHubSharing& sharing, const std::string& attempt_id) {
  auto progress = sharing.sign_in.progress(attempt_id);
  if (!progress) throw GitHubNotFound("not_found", "That isn't the latest GitHub sign-in.");
  return sign_in_result(std::move(*progress));
}

GitHubPendingRequest pending_request(github::PendingRequest request) {
  std::optional<std::string> fingerprint;
  if (request.request)
    fingerprint = holder::contract::describe_device_key(
                      {*request.request, request.repository, std::nullopt}
    )
                      .key_fingerprint;
  return {
      std::move(request.project_id),
      std::move(request.repository),
      request.issue_number,
      {request.author.id, std::move(request.author.login)},
      std::move(request.request),
      std::move(fingerprint),
      request.has_access,
  };
}

GitHubDeviceRequests device_requests(
    GitHubSharing& sharing,
    const std::optional<std::string>& project_id = std::nullopt
) {
  const auto account = sharing.sign_in.account();
  auto found = sharing.requests.requests();
  // Until the next check, what's known can still be the last account's.
  if (!account || found.account_id != account->account.id) found = {};
  if (!account || account->needs_sign_in) found.problem = ErrorKind::Unauthorized;

  GitHubDeviceRequests result;
  const auto wanted = [&](const auto& item) {
    return !project_id || item.project_id == *project_id;
  };
  for (auto& request : found.pending)
    if (wanted(request)) result.pending.push_back(pending_request(std::move(request)));
  for (auto& device : found.added)
    if (wanted(device))
      result.added.push_back({
          std::move(device.project_id),
          std::move(device.repository),
          device.issue_number,
          std::move(device.login),
          std::move(device.device_name),
          device.added_at,
      });
  for (auto& device : found.removed)
    if (wanted(device))
      result.removed.push_back({
          std::move(device.project_id),
          std::move(device.repository),
          std::move(device.login),
          std::move(device.device_name),
          device.removed_at,
      });
  for (auto& hidden : found.hidden)
    if (wanted(hidden))
      result.hidden.push_back({std::move(hidden.project_id), std::move(hidden.repository)});
  result.checked_at = found.checked_at;
  if (found.problem) result.problem = code_of(*found.problem);
  return result;
}

const char* name_of(github::RepositoryAccess access) {
  switch (access) {
  case github::RepositoryAccess::Admin:
    return "admin";
  case github::RepositoryAccess::Write:
    return "write";
  case github::RepositoryAccess::Read:
    return "read";
  case github::RepositoryAccess::NotVisible:
    return "not_visible";
  case github::RepositoryAccess::Unknown:
    break;
  }
  return "unknown";
}

const char* name_of(github::InviteOutcome outcome) {
  switch (outcome) {
  case github::InviteOutcome::Invited:
    return "invited";
  case github::InviteOutcome::AlreadyInvited:
    return "already_invited";
  case github::InviteOutcome::AlreadyContributor:
    return "already_contributor";
  case github::InviteOutcome::GrantedPush:
    return "granted_push";
  case github::InviteOutcome::NoSuchAccount:
    break;
  }
  return "no_such_account";
}

const char* name_of(github::CancelOutcome outcome) {
  switch (outcome) {
  case github::CancelOutcome::Cancelled:
    return "cancelled";
  case github::CancelOutcome::AcceptedFirst:
    return "accepted_first";
  case github::CancelOutcome::StillThere:
    return "still_there";
  case github::CancelOutcome::Unconfirmed:
    break;
  }
  return "unconfirmed";
}

const char* name_of(github::RemovalStatus status) {
  switch (status) {
  case github::RemovalStatus::Removed:
    return "removed";
  case github::RemovalStatus::IsOwner:
    return "is_owner";
  case github::RemovalStatus::IsYourself:
    return "is_yourself";
  case github::RemovalStatus::StillThere:
    return "still_there";
  case github::RemovalStatus::AccessElsewhere:
    return "access_elsewhere";
  case github::RemovalStatus::Unconfirmed:
    break;
  }
  return "unconfirmed";
}

const char* name_of(github::DeviceRemoval outcome) {
  switch (outcome) {
  case github::DeviceRemoval::Removed:
    return "removed";
  case github::DeviceRemoval::NotForgotten:
    return "not_forgotten";
  case github::DeviceRemoval::StillThere:
    break;
  }
  return "still_there";
}

const char* name_of(github::LeftoverRemoval outcome) {
  switch (outcome) {
  case github::LeftoverRemoval::Removed:
    return "removed";
  case github::LeftoverRemoval::NotForgotten:
    return "not_forgotten";
  case github::LeftoverRemoval::Kept:
    return "kept";
  case github::LeftoverRemoval::Gone:
    return "gone";
  case github::LeftoverRemoval::StillThere:
    break;
  }
  return "still_there";
}

const char* name_of(github::ApprovalStatus status) {
  switch (status) {
  case github::ApprovalStatus::Added:
    return "added";
  case github::ApprovalStatus::NotAdded:
    return "not_added";
  case github::ApprovalStatus::KeyConflict:
    return "key_conflict";
  case github::ApprovalStatus::AddedNotRecorded:
    return "added_not_recorded";
  case github::ApprovalStatus::AddedNotClosed:
    break;
  }
  return "added_not_closed";
}

const char* name_of(holder::contract::DeviceRequestVerdictDecision decision) {
  using enum holder::contract::DeviceRequestVerdictDecision;
  switch (decision) {
  case Approve:
    return "approve";
  case Unreadable:
    return "unreadable";
  case Changed:
    return "changed";
  case Edited:
    return "edited";
  case NotAllowed:
    return "not_allowed";
  case Unconfirmed:
    break;
  }
  return "unconfirmed";
}

const char* name_of(github::AccessStatus status) {
  switch (status) {
  case github::AccessStatus::Waiting:
    return "waiting";
  case github::AccessStatus::Added:
    return "added";
  case github::AccessStatus::Declined:
    return "declined";
  case github::AccessStatus::Accepted:
    return "accepted";
  case github::AccessStatus::NotAsked:
    break;
  }
  return "not_asked";
}

// What the owner is told this device is called.
std::string device_name() {
  boost::system::error_code error;
  auto name = boost::asio::ip::host_name(error);
  return error ? std::string() : name;
}

GitHubDeviceAccess device_access(
    const GitHubSharing& github,
    const std::string& repository,
    const github::AccessRequest& request
) {
  GitHubDeviceAccess result{name_of(request.status), request.issue_number, std::nullopt};
  if (const auto key = github.keys.public_key(repository))
    result.key_fingerprint = holder::contract::describe_device_key(
                                 {{*key, std::nullopt, std::nullopt}, repository, std::nullopt}
    )
                                 .key_fingerprint;
  return result;
}

GitHubDeviceApprovalResult approval_result(github::Approval approval) {
  return {
      name_of(approval.status),
      name_of(approval.decision),
      unless_empty(std::move(approval.login)),
      unless_empty(std::move(approval.error)),
  };
}

const char* name_of(github::DeclineOutcome outcome) {
  switch (outcome) {
  case github::DeclineOutcome::Declined:
    return "declined";
  case github::DeclineOutcome::NotOpen:
    return "not_open";
  case github::DeclineOutcome::HasAccess:
    break;
  }
  return "has_access";
}

} // namespace

GitHubAccountStatus get_github_account(GitHubSharing* sharing) {
  return on_github(sharing, account_status);
}

GitHubAccountStatus sign_out_of_github(GitHubSharing* sharing) {
  return on_github(sharing, [](GitHubSharing& github) {
    github.sign_in.sign_out();
    return account_status(github);
  });
}

GitHubSignIn start_github_sign_in(GitHubSharing* sharing) {
  return on_github(sharing, [](GitHubSharing& github) {
    return sign_in_result(github.sign_in.start());
  });
}

GitHubSignIn get_github_sign_in(GitHubSharing* sharing, std::string attempt_id) {
  return on_github(sharing, [&](GitHubSharing& github) {
    return latest_sign_in(github, attempt_id);
  });
}

GitHubSignIn cancel_github_sign_in(GitHubSharing* sharing, std::string attempt_id) {
  return on_github(sharing, [&](GitHubSharing& github) {
    github.sign_in.cancel(attempt_id);
    return latest_sign_in(github, attempt_id);
  });
}

GitHubDeviceRequests list_github_device_requests(
    GitHubSharing* sharing,
    std::optional<std::string> project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    return device_requests(github, project_id);
  });
}

GitHubDeviceRequests check_github_device_requests(GitHubSharing* sharing) {
  return on_github(sharing, [](GitHubSharing& github) {
    github.requests.check();
    return device_requests(github);
  });
}

GitHubProjectSharing get_project_github_sharing(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    GitHubProjectSharing result{repository_of(db, project_id), std::nullopt, false};
    if (!result.repository) return result;
    result.automatic_approval = github.settings.automatic_approval(project_id, *result.repository);
    const auto account = github.sign_in.account();
    if (!account || account->needs_sign_in) return result;
    auto info = client_of(github).repository_info(*result.repository);
    result.repository = std::move(info.name);
    result.access = name_of(info.access);
    return result;
  });
}

GitHubAutomaticApproval set_github_automatic_approval(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    GitHubAutomaticApproval request
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto repository = required_repository(db, project_id);
    github.settings.set_automatic_approval(project_id, repository, request.enabled);
    return request;
  });
}

GitHubContributors list_github_contributors(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    GitHubContributors result;
    auto people = github::list_contributors(client, repository);
    for (auto& member : people.members)
      result.members.push_back({member.account.id, std::move(member.account.login), member.owner});
    for (auto& invitation : people.invited)
      result.invitations.push_back({invitation.id, std::move(invitation.login), invitation.expired}
      );
    result.devices_still_syncing = github::devices_still_syncing(client, repository);
    return result;
  });
}

GitHubInvitationResult invite_github_contributor(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    GitHubInvitationRequest request
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubInvitationResult {
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    const auto outcome = github::invite_contributor(client, repository, request.login);
    std::optional<std::int64_t> invitation_id;
    if (outcome == github::InviteOutcome::Invited ||
        outcome == github::InviteOutcome::AlreadyInvited) {
      try {
        for (const auto& invitation : client.invitations(repository))
          if (github::lower(invitation.login) == github::lower(request.login))
            invitation_id = invitation.id;
      } catch (const GitHubError& error) {
        // They're invited all the same, and can accept it on GitHub.
        spdlog::warn("couldn't find the invitation that was sent: {}", error.what());
      }
    }
    return {name_of(outcome), invitation_id};
  });
}

GitHubCancellationResult cancel_github_invitation(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    std::string invitation_id,
    std::string login
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubCancellationResult {
    const auto id = positive_number<long long>(invitation_id, "invitation_id");
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    return {name_of(github::cancel_invitation(client, repository, {id, std::move(login)}))};
  });
}

GitHubContributorRemoval remove_github_contributor(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git,
    std::string project_id,
    std::string account_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto id = positive_number<long long>(account_id, "account_id");
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    ProjectRecords records(db, fts, git, project_id);
    const auto removal = github::remove_contributor(client, repository, id, records.records());
    GitHubContributorRemoval result{
        name_of(removal.status),
        removal.account_gone,
        {},
        removal.records_unread,
        code_of(removal.error),
    };
    const auto add = [&](const std::vector<long long>& devices, const char* outcome) {
      for (const auto device : devices)
        result.devices.push_back({device, outcome});
    };
    // One that isn't forgotten can be listed as removed too: it's named once, by what's left to do.
    std::vector<long long> finished;
    std::ranges::copy_if(removal.devices_removed, std::back_inserter(finished), [&](auto device) {
      return std::ranges::find(removal.devices_not_forgotten, device) ==
             removal.devices_not_forgotten.end();
    });
    add(finished, "removed");
    add(removal.devices_not_forgotten, "not_forgotten");
    add(removal.devices_left, "still_there");
    add(removal.devices_unsure, "unsure");
    return result;
  });
}

GitHubDevices list_github_devices(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    ProjectRecords project(db, fts, git, project_id);
    auto found = github::list_devices(client, repository, project.records());
    GitHubDevices result;
    result.records_unread = found.records_unread;
    for (auto& device : found.devices)
      result.devices.push_back({
          device.deploy_key_id,
          std::move(device.title),
          std::move(device.key_fingerprint),
          std::move(device.login),
          std::move(device.device_name),
          device.added_at,
      });
    return result;
  });
}

GitHubDeviceRemoval remove_github_device(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git,
    std::string project_id,
    std::string deploy_key_id,
    bool only_if_left_over
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubDeviceRemoval {
    const auto id = positive_number<long long>(deploy_key_id, "deploy_key_id");
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    ProjectRecords project(db, fts, git, project_id);
    const auto records = project.records();
    return {
        id,
        only_if_left_over ? name_of(github::remove_leftover_device(client, repository, id, records))
                          : name_of(github::remove_device(client, repository, id, records)),
    };
  });
}

GitHubSentRequest read_github_sent_request(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string project_id,
    GitHubSentRequestText request
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubSentRequest {
    const auto repository = required_repository(db, project_id);
    std::optional<holder::contract::DeviceRequest> asked;
    const auto start = request.text.find_first_not_of(" \t\r\n");
    // Judged by what it claims to be: a damaged file must not pass for a bare key, which would
    // lose the repository it names.
    if (start != std::string::npos && request.text[start] == '{') {
      std::optional<holder::index::FtsIndexer> own_fts;
      holder_context core(db, fts ? *fts : own_fts.emplace(db));
      asked = holder::contract::read_holder_message(core, {request.text}).device_request;
    } else {
      asked = holder::contract::read_device_request_text({request.text}).request;
    }
    if (!asked)
      throw std::invalid_argument("That isn't one complete device request. Ask for it again.");
    if (asked->repository && !client_of(github).same_repository(*asked->repository, repository))
      throw GitHubConflict(
          "github_other_repository",
          "That request is for " + *asked->repository + ", but this project is on " + repository +
              "."
      );
    auto fingerprint =
        holder::contract::describe_device_key({*asked, repository, std::nullopt}).key_fingerprint;
    return {std::move(*asked), std::move(fingerprint)};
  });
}

GitHubDeviceApprovalResult add_github_sent_device(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    GitHubSentDevice request
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    return approval_result(github.requests.add_sent(
        project_id,
        required_repository(db, project_id),
        request.request,
        request.account_id
    ));
  });
}

GitHubSetupResult set_up_github_repository(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::git::GitOps* git,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubSetupResult {
    if (const auto known = repository_of(db, project_id)) return {"ready", *known, std::nullopt};
    const auto project = holder::project::ProjectRepo(db).get(project_id);
    if (project->git_remote_url && !project->git_remote_url->empty())
      throw GitHubConflict("not_on_github", "This project already syncs somewhere else.");

    auto client = client_of(github);
    const auto account = client.authenticated_user();
    const auto installation = client.own_installation(account.id);
    if (!installation) return {"app_needed", std::nullopt, github::github_app_url()};

    // Android gives it the same name, so either finds what the other made.
    const auto name = repository_name(project->name, project_id);
    auto repository = client.create_repository(name, project->name);
    if (!repository) repository = client.own_repository(account.login + "/" + name);
    // It's there, but only the repositories picked for the app can be used.
    if (!repository || client.repository_info(repository->name).access != RepositoryAccess::Admin)
      return {
          "app_needed",
          account.login + "/" + name,
          "https://github.com/settings/installations/" + std::to_string(installation->id)
      };
    // Never put a project that's meant to be private in it.
    if (!repository->is_private)
      return {
          "repository_public",
          repository->name,
          "https://github.com/" + repository->name + "/settings"
      };

    std::optional<holder::index::FtsIndexer> own_fts;
    holder_context core(db, fts ? *fts : own_fts.emplace(db), git);
    core.registry_path = holder::core::Paths::resolve("holder").project_registry_path();
    holder::contract::ProjectUpdate update;
    update.git_remote_url = std::optional<std::string>(
        "git@github.com:" + repository->name + ".git"
    );
    update.git_provider = std::optional<std::string>("github");
    holder::contract::update_project(core, project_id, update);
    return {"ready", repository->name, std::nullopt};
  });
}

GitHubShareFile write_github_share_file(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string project_id,
    GitHubShareFileRequest request
) {
  return on_github(sharing, [&](GitHubSharing&) -> GitHubShareFile {
    (void)required_repository(db, project_id);
    std::optional<holder::index::FtsIndexer> own_fts;
    holder_context core(db, fts ? *fts : own_fts.emplace(db));
    auto file = holder::contract::export_project_recovery_token(core, project_id, {request.pin})
                    .recovery_token;
    if (!request.invitation_id) return {std::move(file)};
    // Outside the encryption, as nobody else can use it.
    auto message = holder::message::read(file);
    message.payload[kInvitationField] = *request.invitation_id;
    return {holder::message::write(std::move(message))};
  });
}

GitHubJoinResult join_github_project(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    GitHubJoinRequest request
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubJoinResult {
    const auto repository = required_repository(db, project_id);
    auto client = client_of(github);
    const auto access = [&] {
      return client.repository_info(repository).access;
    };
    const auto can_push = [](github::RepositoryAccess now) {
      return now == github::RepositoryAccess::Admin || now == github::RepositoryAccess::Write;
    };
    const auto now = access();
    if (can_push(now)) return {"already_in"};
    // Someone who can only read it, such as a public one, may have been invited to do more.
    if (const auto id = request.file ? invitation_in(*request.file) : std::nullopt) {
      if (client.accept_invitation(*id)) return {"joined"};
      if (can_push(access())) return {"already_in"};
    }
    const auto invitation = client.my_invitation(repository);
    if (invitation && !invitation->expired) {
      if (client.accept_invitation(invitation->id)) return {"joined"};
      // Dealt with meanwhile, on GitHub or on another device.
      if (can_push(access())) return {"already_in"};
      return {"not_invited"};
    }
    if (invitation) return {"invitation_expired"};
    return {now == github::RepositoryAccess::Read ? "read_only" : "not_invited"};
  });
}

GitHubDeviceAccess get_github_device_access(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto repository = ssh_repository(db, project_id);
    return device_access(
        github,
        repository,
        github::access_request(
            [&] {
              return client_of(github);
            },
            repository,
            github.keys
        )
    );
  });
}

GitHubDeviceAccess request_github_device_access(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    const auto repository = ssh_repository(db, project_id);
    auto client = client_of(github);
    const auto asked = github::request_access(client, repository, device_name(), github.keys);
    return device_access(github, repository, asked);
  });
}

GitHubDeviceAccessMessage write_github_device_access_message(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubDeviceAccessMessage {
    const auto repository = ssh_repository(db, project_id);
    const auto request = github::device_request_for(repository, device_name(), github.keys);
    std::optional<holder::index::FtsIndexer> own_fts;
    holder_context core(db, fts ? *fts : own_fts.emplace(db));
    const auto project = holder::project::ProjectRepo(db).get(project_id);
    auto file = holder::contract::write_device_request_message(
        core,
        {request, project_id, project ? std::optional(project->name) : std::nullopt}
    );
    return {
        std::move(file.file_name),
        std::move(file.message),
        holder::contract::write_device_request_issue(request).text,
    };
  });
}

GitHubDeviceApprovalResult approve_github_device_request(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    std::string issue_number,
    GitHubDeviceApproval request
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubDeviceApprovalResult {
    return approval_result(github.requests.approve(
        project_id,
        {required_repository(db, project_id),
         positive_number<std::int32_t>(issue_number, "issue_number"),
         request.author_id,
         std::move(request.request)}
    ));
  });
}

GitHubDeviceDeclineResult decline_github_device_request(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id,
    std::string issue_number,
    GitHubDeviceDecline request
) {
  return on_github(sharing, [&](GitHubSharing& github) -> GitHubDeviceDeclineResult {
    return {name_of(github.requests.decline(
        project_id,
        required_repository(db, project_id),
        positive_number<std::int32_t>(issue_number, "issue_number"),
        request.request
    ))};
  });
}

} // namespace holder::api
