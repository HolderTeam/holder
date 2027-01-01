// The contract's operations for a device that joins its person's Home (contract/interface/home/).
#include "api/CardAccess.h"
#include "api/Contract.h"
#include "api/CoreErrors.h"
#include "capi/Context.h"
#include "git/GitOps.h"
#include "git/RemoteAddress.h"
#include "git/SshAgentAndFileCredentialProvider.h"
#include "home/Home.h"
#include "home/ShareHome.h"
#include "home/UseHome.h"
#include "identity/Uuid.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace holder::contract {
namespace {

using holder::home::HomeJoining;

std::shared_ptr<HomeJoining> read(const std::string& code) {
  try {
    return std::make_shared<HomeJoining>(code);
  } catch (const std::invalid_argument& error) {
    throw InvalidArgument(error.what());
  }
}

// Now rather than once the other device has sent Home's key.
void check_home_can_go(holder_context& context, const std::string& address) {
  const auto projects = holder::project::ProjectRepo(context.db).list();
  const auto home = std::ranges::find_if(projects, holder::home::is_home);
  if (home != projects.end() && home->git_remote_url &&
      holder::git::same_repository(*home->git_remote_url, address) &&
      holder::home::home_stays(context.db))
    throw Conflict("this device already has this Home");
  if (holder::home::home_stays(context.db))
    throw Conflict(
        "this device's Home syncs somewhere of its own, so it can't become part of another"
    );
}

void stop(holder_context& context) { context.home_joining.reset(); }

} // namespace

HomeToJoin read_home_code(holder_context& context, std::string code) {
  return with_contract_errors([&] {
    const auto joining = read(code);
    check_home_can_go(context, joining->home().address);
    auto home = holder::home::to_compare(joining->home());
    return HomeToJoin{
        std::move(home.address),
        std::move(home.server),
        std::move(home.account),
        std::move(home.computer),
        std::move(home.home_code),
    };
  });
}

void ask_to_join_home(holder_context& context, std::string code, std::string device_name) {
  with_contract_errors([&] {
    if (!context.home_joining || !context.home_joining->is_for(code)) {
      auto joining = read(code);
      stop(context);
      context.home_joining = std::move(joining);
    }
    check_home_can_go(context, context.home_joining->home().address);
    // One from before Holder was stopped would only be in the way.
    const auto folders = context.data_dir / "joining-home";
    std::error_code ignored;
    std::filesystem::remove_all(folders, ignored);
    std::filesystem::create_directories(folders);
    auto credentials = holder::capi::git_credentials(context);
    if (!credentials)
      credentials = std::make_shared<holder::git::SshAgentAndFileCredentialProvider>();
    context.home_joining->ask(
        {.credentials = std::move(credentials)},
        folders / holder::identity::uuid_v4().substr(0, 8), // Short, for Windows' limit on paths.
        device_name,
        now_epoch_seconds()
    );
  });
}

HomeJoinProgress check_joining_home(holder_context& context, bool confirmed) {
  return with_contract_errors([&] {
    if (!context.home_joining) throw Conflict("this device isn't joining a Home");
    std::optional<holder::git::RealGitOps> own;
    auto& git = context.git != nullptr ? *context.git : own.emplace();
    const auto number = context.home_joining->number();
    if (context.home_joining->has_arrived() && !confirmed &&
        holder::home::has_own_content(context.db))
      return HomeJoinProgress{number, true, std::nullopt};
    const auto home = context.home_joining->receive(
        context.db,
        git,
        context.projects_root,
        context.registry_path,
        now_epoch_seconds()
    );
    HomeJoinProgress out{number, false, std::nullopt};
    if (home) {
      out.project = get_project(context, home->project_id);
      stop(context);
    }
    return out;
  });
}

void stop_joining_home(holder_context& context) { stop(context); }

} // namespace holder::contract
