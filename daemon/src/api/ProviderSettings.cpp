#include "api/ProviderSettings.h"
#include "api/AiTagAssignments.h"

#include "ai/AiProviderSettingRepo.h"
#include "api/support/ProviderUtils.h"
#include "api/support/Time.h"
#include "platform/DeviceConfigStore.h"
#include "project/ProjectRepo.h"

#include <optional>
#include <stdexcept>
#include <utility>

namespace holder::api {

AiProjectAccessResponse get_ai_project_access(holder::platform::Db&) {
  const auto access = holder::core::cloud_access();
  AiCloudAccess data{access.allowed, {}};
  for (const auto& [project, allowed] : access.projects)
    data.projects.push_back({project, allowed});
  return {true, std::move(data)};
}

AiProjectAccessResponse set_ai_project_access(
    holder::platform::Db& db,
    TagAssignments* tag_assignments,
    AiProjectAccessUpdate request
) {
  if (request.project_id) {
    const auto project = holder::project::ProjectRepo(db).get(*request.project_id);
    if (!project || project->project_id != *request.project_id)
      throw std::invalid_argument("Unknown project.");
  }
  if (tag_assignments)
    tag_assignments->set_cloud_allowed(db, request.project_id, request.cloud_allowed);
  else
    holder::core::set_cloud_ai_allowed(db, request.project_id, request.cloud_allowed);
  return get_ai_project_access(db);
}

AiProviderSettingsResponse list_provider_settings(holder::platform::Db& db) {
  AiProviderSettingsData data;
  for (const auto& setting : holder::ai::AiProviderSettingRepo(db).list()) {
    data.providers.push_back({setting.provider, setting.enabled, setting.updated_at});
  }
  return {true, std::move(data)};
}

AiProviderSettingResponse set_provider_setting(
    holder::platform::Db& db,
    AiProviderSettingUpdateRequest request
) {
  auto provider = support::normalize_provider_name(request.provider);
  if (provider.empty()) {
    throw std::invalid_argument("provider must be alphanumeric and may include '-', '_' or '.'.");
  }
  const long long updated_at =
      request.updated_at.value_or(std::nullopt).value_or(support::now_epoch_seconds());
  holder::ai::AiProviderSettingRepo(db).upsert(provider, request.enabled, updated_at);
  holder::core::persist_device_config(db);
  return {true, {std::move(provider), request.enabled, updated_at}};
}

AiProviderSettingDeleteResponse delete_provider_setting(
    holder::platform::Db& db,
    std::string provider
) {
  provider = support::normalize_provider_name(provider);
  if (provider.empty()) throw std::invalid_argument("Invalid provider.");
  holder::ai::AiProviderSettingRepo(db).remove(provider);
  holder::core::persist_device_config(db);
  return {true, {std::move(provider)}};
}

} // namespace holder::api
