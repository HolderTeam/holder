#include "api/AssetImportRead.h"

#include "api/support/AssetImportJobs.h"

#include <optional>
#include <string>
#include <utility>

namespace holder::api {
namespace {

std::optional<std::string> unless_empty(const std::string& value) {
  return value.empty() ? std::nullopt : std::optional<std::string>(value);
}

} // namespace

AssetImportJob get_import_job(std::string job_id) { return get_import_job(job_id, std::nullopt); }

AssetImportJob get_import_job(
    const std::string& job_id,
    std::optional<std::string_view> mcp_project
) {
  const auto job = support::find_import_job(job_id);
  if (!job || (mcp_project && job->mcp_project != *mcp_project)) throw AssetImportJobNotFound{};
  auto error = unless_empty(job->error);
  if (mcp_project && error) error = "Attachment import failed.";
  return {
      job->job_id,
      job->status,
      unless_empty(job->resource_id),
      unless_empty(job->asset_id),
      job->duplicate_reused,
      job->link_created,
      std::move(error)
  };
}

} // namespace holder::api
