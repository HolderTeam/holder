#include "api/AssetImportRead.h"

#include "api/support/AssetImportJobs.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>
#include <utility>

namespace holder::api {
namespace {

std::optional<std::string> unless_empty(const std::string& value) {
  return value.empty() ? std::nullopt : std::optional<std::string>(value);
}

} // namespace

AssetImportJobResponse get_import_job(
    const std::string& job_id,
    std::optional<std::string_view> mcp_project
) {
  const auto job = support::find_import_job(job_id);
  if (!job || (mcp_project && job->mcp_project != *mcp_project)) throw AssetImportJobNotFound{};
  auto error = unless_empty(job->error);
  if (mcp_project && error) error = "Attachment import failed.";
  return {
      true,
      {job->job_id,
       job->status,
       unless_empty(job->resource_id),
       unless_empty(job->asset_id),
       job->duplicate_reused,
       job->link_created,
       std::move(error)}
  };
}

nlohmann::json asset_import_job_json(const AssetImportJob& job) {
  const auto optional_string = [](const std::optional<std::string>& value) -> nlohmann::json {
    return value ? nlohmann::json(*value) : nlohmann::json(nullptr);
  };
  return {
      {"job_id", job.job_id},
      {"status", job.status},
      {"resource_id", optional_string(job.resource_id)},
      {"asset_id", optional_string(job.asset_id)},
      {"duplicate_reused", job.duplicate_reused},
      {"link_created", job.link_created},
      {"error", optional_string(job.error)}
  };
}

} // namespace holder::api
