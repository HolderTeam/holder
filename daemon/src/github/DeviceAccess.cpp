#include "github/DeviceAccess.h"

#include <spdlog/spdlog.h>

namespace holder::github {
namespace {

AccessStatus status_of(const Issue& issue) {
  if (issue.open) return AccessStatus::Waiting;
  return issue.completed ? AccessStatus::Added : AccessStatus::Declined;
}

} // namespace

AccessRequest access_request(
    const std::function<GitHubClient()>& client,
    const std::string& repository,
    const DeviceKeys& keys
) {
  const auto number = keys.asked(repository);
  if (keys.accepted(repository)) return {AccessStatus::Accepted, number};
  if (!number) return {};
  return {status_of(client().issue(repository, *number)), number};
}

holder::contract::DeviceRequest device_request_for(
    const std::string& repository,
    const std::string& device_name,
    DeviceKeys& keys
) {
  holder::contract::DeviceRequest request{keys.ensure(repository), std::nullopt, repository};
  if (!device_name.empty()) request.device_name = device_name;
  return request;
}

AccessRequest request_access(
    GitHubClient& client,
    const std::string& repository,
    const std::string& device_name,
    DeviceKeys& keys
) {
  const auto request = device_request_for(repository, device_name, keys);
  const auto issue = holder::contract::write_device_request_issue(request);
  const auto me = client.authenticated_user().id;
  std::optional<std::int32_t> number;
  for (const auto& open : client.open_issues(repository, issue.label)) {
    if (open.author.id != me) continue;
    const auto asked = holder::contract::read_device_request_text({open.body}).request;
    if (asked && same_key(asked->public_key, request.public_key)) number = open.number;
  }
  if (!number) number = client.create_issue(repository, issue.title, issue.body, issue.label);
  try {
    keys.set_asked(repository, *number);
  } catch (const std::exception& error) {
    // It was sent. Asking again finds it, as long as it's open.
    spdlog::warn("couldn't save which request this device sent: {}", error.what());
  }
  return {AccessStatus::Waiting, number};
}

} // namespace holder::github
