#include "api/GitHubSharing.h"

#include "api/generated/DaemonTypes.h"
#include "capi/Context.h"
#include "github/Contributors.h"
#include "github/GitHubSharing.h"
#include "home/Home.h"
#include "index/FtsIndexer.h"
#include "message/HolderMessage.h"
#include "platform/Db.h"
#include "platform/Paths.h"
#include "project/ProjectRepo.h"

#include <chrono>
#include <spdlog/spdlog.h>
#include <thread>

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

void require_can_be_shared(holder::platform::Db& db, const std::string& project_id) {
  const auto project = holder::project::ProjectRepo(db).get(project_id);
  if (!project) throw GitHubNotFound("not_found", "Project not found.");
  if (holder::home::is_any_home(*project))
    throw GitHubConflict("home_is_private", std::string(holder::contract::HOME_IS_PRIVATE));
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

// Who only the project's own records still know, as when removing them stopped halfway.
void add_still_listed(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& repository,
    GitHubContributors& found
) {
  std::vector<holder::contract::ProjectDevice> recorded;
  try {
    ProjectRecords records(db, nullptr, nullptr, project_id);
    recorded = records.records().list();
  } catch (const std::exception& error) {
    spdlog::warn("couldn't read a project's devices: {}", error.what());
    return;
  }
  for (const auto& device : recorded) {
    if (!device.host_user_id || !device.host_login) continue;
    if (device.repository && github::lower(*device.repository) != github::lower(repository))
      continue;
    const auto id = *device.host_user_id;
    const auto is_them = [&](const auto& other) {
      return other.account_id == id;
    };
    if (std::ranges::any_of(found.members, is_them) ||
        std::ranges::any_of(found.devices_still_syncing, is_them) ||
        std::ranges::any_of(found.still_listed, is_them))
      continue;
    found.still_listed.push_back({id, *device.host_login});
  }
}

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

GitHubProjectSharing get_project_github_sharing(
    GitHubSharing* sharing,
    holder::platform::Db& db,
    std::string project_id
) {
  return on_github(sharing, [&](GitHubSharing& github) {
    GitHubProjectSharing result{repository_of(db, project_id), std::nullopt};
    if (!result.repository) return result;
    const auto account = github.sign_in.account();
    if (!account || account->needs_sign_in) return result;
    auto info = client_of(github).repository_info(*result.repository);
    result.repository = std::move(info.name);
    result.access = name_of(info.access);
    return result;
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
    result.repository = repository;
    auto people = github::list_contributors(client, repository);
    for (auto& member : people.members)
      result.members.push_back(
          {member.account.id, std::move(member.account.login), member.owner, member.account.can_push
          }
      );
    for (auto& invitation : people.invited)
      result.invitations.push_back(
          {invitation.id, std::move(invitation.login), invitation.expired, invitation.account_id}
      );
    auto devices = github::list_device_access(client, repository);
    result.devices = std::move(devices.approved);
    result.devices_still_syncing = std::move(devices.still_syncing);
    add_still_listed(db, project_id, repository, result);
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
    require_can_be_shared(db, project_id);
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
    const auto settings = "https://github.com/settings/installations/" +
                          std::to_string(installation->id);
    if (!installation->allows_syncing) return {"permissions_needed", std::nullopt, settings};

    // Android gives it the same name, so either finds what the other made.
    const auto name = repository_name(project->name, project_id);
    auto repository = client.create_repository(name, project->name);
    if (!repository) repository = client.own_repository(account.login + "/" + name);
    // It's there, but only the repositories picked for the app can be used.
    if (!repository || client.repository_info(repository->name).access != RepositoryAccess::Admin)
      return {"app_needed", account.login + "/" + name, settings};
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
    require_can_be_shared(db, project_id);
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
      const bool accepted = client.accept_invitation(*id);
      // The file can be another project's, so what counts is whether this one opened up. GitHub
      // can take a moment to say so.
      for (int tries = accepted ? 3 : 1; tries > 0; --tries) {
        if (can_push(access())) return {accepted ? "joined" : "already_in"};
        if (tries > 1) std::this_thread::sleep_for(std::chrono::seconds(1));
      }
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

} // namespace holder::api
