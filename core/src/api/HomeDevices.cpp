// The contract's operations for the list of devices that use Home (contract/interface/home/).
#include "home/HomeDevices.h"

#include "api/CardAccess.h"
#include "api/Contract.h"
#include "api/CoreErrors.h"
#include "capi/Context.h"
#include "git/GitOps.h"
#include "home/Home.h"
#include "home/ProjectList.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

std::optional<holder::model::Project> this_devices_home(holder_context& context) {
  const auto projects = holder::project::ProjectRepo(context.db).list();
  const auto home = std::ranges::find_if(projects, holder::home::is_home);
  if (home == projects.end()) return std::nullopt;
  return *home;
}

std::vector<HomeDevice> devices_of(const holder::model::Project& home) {
  std::vector<HomeDevice> out;
  for (auto& device : holder::home::list_home_devices(home)) {
    out.push_back(
        {std::move(device.id),
         std::move(device.name),
         device.added_at,
         device.joined_at,
         device.ssh_key.empty() ? std::nullopt : std::optional(std::move(device.ssh_key)),
         device.this_device}
    );
  }
  return out;
}

std::vector<HomeDevice> change(
    holder_context& context,
    const std::string& device_id,
    decltype(holder::home::remove_home_device)& operation
) {
  return with_contract_errors([&] {
    // A Home that takes this one's place carries nothing over from the list.
    const auto lock = holder::home::hold_project_list();
    const auto home = this_devices_home(context);
    std::optional<holder::git::RealGitOps> own_git;
    auto& git = context.git != nullptr ? *context.git : own_git.emplace();
    if (!home || !operation(git, *home, device_id, now_epoch_seconds()))
      throw NotFound("no such device in Home's list");
    return devices_of(*home);
  });
}

} // namespace

std::vector<HomeDevice> list_home_devices(holder_context& context) {
  return with_contract_errors([&] {
    const auto home = this_devices_home(context);
    return home ? devices_of(*home) : std::vector<HomeDevice>{};
  });
}

std::vector<HomeDevice> remove_home_device(holder_context& context, std::string device_id) {
  return change(context, device_id, holder::home::remove_home_device);
}

std::vector<HomeDevice> restore_home_device(holder_context& context, std::string device_id) {
  return change(context, device_id, holder::home::restore_home_device);
}

void name_this_device(
    holder_context& context,
    std::string name,
    std::optional<std::string> ssh_key
) {
  with_contract_errors([&] {
    holder::home::name_this_device(
        context.db.path().parent_path(),
        {std::move(name), std::move(ssh_key).value_or("")}
    );
  });
}

} // namespace holder::contract
