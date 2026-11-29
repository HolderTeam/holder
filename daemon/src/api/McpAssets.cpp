#include "api/McpAssets.h"

#include "api/AssetContent.h"
#include "api/AssetImportWrite.h"
#include "api/Contract.h"
#include "api/support/AssetImportJobs.h"
#include "identity/Uuid.h"
#include "platform/Paths.h"

#include <openssl/evp.h>

#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

namespace holder::api::mcp {
namespace {

using nlohmann::json;
constexpr std::size_t upload_limit = 32 * 1024;
constexpr std::size_t download_limit = 128 * 1024;
constexpr std::size_t encoded_size(std::size_t bytes) { return ((bytes + 2) / 3) * 4; }
constexpr std::string_view upload_tool = "import_attachment";
constexpr std::string_view status_tool = "get_attachment_import";
constexpr std::string_view download_tool = "download_attachment";
std::atomic<unsigned> active_uploads{0};

struct StagedUpload {
  std::filesystem::path directory;
  StagedUpload() {
    if (active_uploads.fetch_add(1) >= 4) {
      --active_uploads;
      throw std::invalid_argument(
          "Too many pending MCP uploads. Try again after an import finishes."
      );
    }
  }
  ~StagedUpload() {
    std::error_code ignored;
    if (!directory.empty()) std::filesystem::remove_all(directory, ignored);
    --active_uploads;
  }
};

std::string encode(std::string_view bytes) {
  if (bytes.empty()) return {};
  std::string result(encoded_size(bytes.size()) + 1, '\0');
  EVP_EncodeBlock(
      reinterpret_cast<unsigned char*>(result.data()),
      reinterpret_cast<const unsigned char*>(bytes.data()),
      static_cast<int>(bytes.size())
  );
  result.pop_back();
  return result;
}

std::string decode(const std::string& text) {
  if (text.size() > encoded_size(upload_limit))
    throw std::invalid_argument("Attachment exceeds the MCP upload size limit.");
  if (text.empty()) return {};
  if (text.size() % 4 != 0) throw std::invalid_argument("Attachment needs standard base64.");
  std::string bytes(text.size(), '\0');
  const int decoded = EVP_DecodeBlock(
      reinterpret_cast<unsigned char*>(bytes.data()),
      reinterpret_cast<const unsigned char*>(text.data()),
      static_cast<int>(text.size())
  );
  if (decoded < 0) throw std::invalid_argument("Attachment needs standard base64.");
  const int padding = text.ends_with("==") ? 2 : text.ends_with("=") ? 1 : 0;
  bytes.resize(static_cast<std::size_t>(decoded - padding));
  if (bytes.size() > upload_limit || encode(bytes) != text)
    throw std::invalid_argument("Attachment needs standard base64 within the upload size limit.");
  return bytes;
}

bool portable_filename(std::string_view name) {
  constexpr std::string_view allowed =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_. ";
  if (name.empty() || name.size() > 128 || name.front() == '.' || name.front() == ' ' ||
      name.back() == '.' || name.back() == ' ' || name.find_first_not_of(allowed) != name.npos)
    return false;
  auto stem = std::string(name.substr(0, name.find('.')));
  while (stem.ends_with(' '))
    stem.pop_back();
  for (auto& ch : stem) {
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
  }
  return stem != "CON" && stem != "PRN" && stem != "AUX" && stem != "NUL" &&
         !(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) &&
           stem.back() >= '0' && stem.back() <= '9');
}

std::string text(const json& arguments, std::string_view name, bool empty = false) {
  const auto found = arguments.find(std::string(name));
  if (found == arguments.end() || !found->is_string() ||
      (!empty && found->get_ref<const std::string&>().empty()) ||
      found->get_ref<const std::string&>().find('\0') != std::string::npos)
    throw std::invalid_argument("Invalid attachment argument: " + std::string(name));
  return found->get<std::string>();
}

json nullable_text(const std::string& value) { return value.empty() ? json(nullptr) : json(value); }

struct AssetTool {
  std::string_view name;
  bool read_only;
  json schema;
};

json result_schema(json fields) {
  auto required = json::array();
  for (const auto& [name, field] : fields.items())
    required.push_back(name);
  return {
      {"type", "object"},
      {"properties",
       {{"data",
         {{"type", "object"},
          {"properties", std::move(fields)},
          {"required", std::move(required)},
          {"additionalProperties", false}}}}},
      {"required", json::array({"data"})},
      {"additionalProperties", false}
  };
}

AssetTool describe_tool(
    std::string_view name,
    std::string_view description,
    json properties,
    json required,
    json result_fields,
    bool read
) {
  return {
      name,
      read,
      {{"name", name},
       {"description", description},
       {"annotations",
        {{"readOnlyHint", read},
         {"destructiveHint", false},
         {"idempotentHint", read},
         {"openWorldHint", false}}},
       {"inputSchema",
        {{"type", "object"},
         {"properties", std::move(properties)},
         {"required", std::move(required)},
         {"additionalProperties", false}}},
       {"outputSchema", result_schema(std::move(result_fields))}}
  };
}

const std::array<AssetTool, 3>& asset_catalog() {
  static const auto catalog = [] {
    const json id = {{"type", "string"}, {"minLength", 1}};
    const json text = {{"type", "string"}};
    const json nullable = {{"type", json::array({"string", "null"})}};
    const json flag = {{"type", "boolean"}};
    return std::array{
        describe_tool(
            upload_tool,
            "Queue up to 32 KiB of inline file bytes for import and attach the resulting "
            "resource to a card. Poll get_attachment_import with the returned job ID.",
            {{"card_id", id},
             {"location_id", id},
             {"filename",
              {{"type", "string"},
               {"minLength", 1},
               {"maxLength", 128},
               {"description",
                "One ASCII filename with letters, digits, spaces, dots, hyphens or underscores."}}},
             {"content_base64", {{"type", "string"}, {"maxLength", encoded_size(upload_limit)}}}},
            {"card_id", "location_id", "filename", "content_base64"},
            {{"job_id", id}, {"status", {{"type", "string"}, {"const", "queued"}}}},
            false
        ),
        describe_tool(
            status_tool,
            "Check the status and result of an attachment import queued through MCP.",
            {{"job_id", id}},
            {"job_id"},
            {{"job_id", id},
             {"status",
              {{"type", "string"},
               {"enum", {"queued", "staging", "storing", "committing", "completed", "failed"}}}},
             {"resource_id", nullable},
             {"asset_id", nullable},
             {"duplicate_reused", flag},
             {"link_created", flag},
             {"error", nullable}},
            true
        ),
        describe_tool(
            download_tool,
            "Return up to 128 KiB of verified attachment bytes as standard base64.",
            {{"resource_id", id}, {"asset_id", id}, {"placement_id", id}},
            {"resource_id", "asset_id"},
            {{"filename", text},
             {"media_type", text},
             {"byte_size", {{"type", "integer"}, {"minimum", 0}, {"maximum", download_limit}}},
             {"content_base64", {{"type", "string"}, {"maxLength", encoded_size(download_limit)}}}},
            true
        )
    };
  }();
  return catalog;
}

const AssetTool* find_asset_tool(std::string_view name) {
  for (const auto& tool : asset_catalog()) {
    if (tool.name == name) return &tool;
  }
  return nullptr;
}

} // namespace

nlohmann::json asset_tools() {
  auto schemas = json::array();
  for (const auto& tool : asset_catalog())
    schemas.push_back(tool.schema);
  return schemas;
}

bool is_asset_tool(std::string_view name) { return find_asset_tool(name) != nullptr; }

bool asset_tool_requires_write(std::string_view name) {
  const auto* tool = find_asset_tool(name);
  return tool && !tool->read_only;
}

nlohmann::json invoke_asset_tool(
    std::string_view name,
    const json& arguments,
    std::string_view project,
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    AssetImportFinished finished
) {
  if (!arguments.is_object()) throw std::invalid_argument("Tool arguments must be an object.");
  const auto* tool = find_asset_tool(name);
  if (!tool) throw std::invalid_argument("Unknown attachment tool.");
  const auto& properties = tool->schema.at("inputSchema").at("properties");
  for (auto field = arguments.begin(); field != arguments.end(); ++field) {
    if (!properties.contains(field.key()))
      throw std::invalid_argument("Unknown attachment argument.");
  }
  if (name == status_tool) {
    const auto job = support::find_import_job(text(arguments, "job_id"));
    if (!job || job->mcp_project != project)
      throw holder::contract::NotFound("MCP import not found");
    return {
        {"data",
         {{"job_id", job->job_id},
          {"status", job->status},
          {"resource_id", nullable_text(job->resource_id)},
          {"asset_id", nullable_text(job->asset_id)},
          {"duplicate_reused", job->duplicate_reused},
          {"link_created", job->link_created},
          {"error", job->error.empty() ? json(nullptr) : json("Attachment import failed.")}}}
    };
  }
  if (name == download_tool) {
    auto placement = arguments.contains("placement_id")
                         ? std::optional<std::string>(text(arguments, "placement_id"))
                         : std::nullopt;
    std::shared_ptr<const RecoveredAsset> recovered;
    try {
      recovered = recover_asset_content(
          db,
          secret_store,
          git_ops,
          holder::identity::uuid_v4,
          text(arguments, "resource_id"),
          text(arguments, "asset_id"),
          placement,
          project,
          download_limit
      );
    } catch (const AssetContentNotFound&) {
      throw holder::contract::NotFound("MCP attachment not found");
    }
    std::ifstream input(recovered->path, std::ios::binary);
    std::array<char, download_limit + 1> bytes{};
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (input.bad() || !input.eof() || input.gcount() != recovered->asset.byte_size)
      throw std::runtime_error("Could not read the verified attachment.");
    return {
        {"data",
         {{"filename", recovered->asset.original_filename},
          {"media_type", recovered->asset.media_type},
          {"byte_size", recovered->asset.byte_size},
          {"content_base64", encode({bytes.data(), static_cast<std::size_t>(input.gcount())})}}}
    };
  }
  const auto card_id = text(arguments, "card_id");
  const auto location_id = text(arguments, "location_id");
  const auto filename = text(arguments, "filename");
  if (!portable_filename(filename))
    throw std::invalid_argument("Use a portable attachment filename.");
  const auto bytes = decode(text(arguments, "content_base64", true));
  auto source = std::make_shared<StagedUpload>();
  const auto directory = holder::core::Paths::resolve("holder").server_dir() /
                         ("mcp-upload-" + holder::identity::uuid_v4());
  if (!std::filesystem::create_directory(directory))
    throw std::runtime_error("Could not create the private upload directory.");
  source->directory = directory;
  const auto path = directory / filename;
  std::ofstream output(path, std::ios::binary);
  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  if (!output) throw std::runtime_error("Could not stage the attachment.");
  const auto path_bytes = path.u8string();
  const auto job = post_imports(
      db,
      secret_store,
      git_ops,
      holder::identity::uuid_v4,
      {std::string(project), card_id, location_id, std::string(path_bytes.begin(), path_bytes.end())
      },
      source,
      std::move(finished)
  );
  return {{"data", {{"job_id", job.data.job_id}, {"status", job.data.status}}}};
}

} // namespace holder::api::mcp
