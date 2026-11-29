#include "api/McpAssets.h"

#include "api/AssetContent.h"
#include "api/AssetImportRead.h"
#include "api/AssetImportWrite.h"
#include "api/Contract.h"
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
constexpr std::size_t filename_limit = 128;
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
  if (name.empty() || name.size() > filename_limit || name.front() == '.' || name.front() == ' ' ||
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

} // namespace

void apply_asset_transfer_limits(json& tool) {
  const auto& name = tool.at("name").get_ref<const std::string&>();
  if (name == upload_tool) {
    auto& properties = tool.at("inputSchema").at("properties");
    properties.at("filename")["maxLength"] = filename_limit;
    properties.at("content_base64")["maxLength"] = encoded_size(upload_limit);
  } else if (name == download_tool) {
    auto& properties = tool.at("outputSchema").at("properties").at("data").at("properties");
    properties.at("byte_size")["maximum"] = download_limit;
    properties.at("content_base64")["maxLength"] = encoded_size(download_limit);
  }
}

nlohmann::json invoke_asset_tool(
    std::string_view name,
    const json& arguments,
    const json& input_schema,
    std::string_view project,
    holder::platform::Db& db,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops,
    AssetImportFinished finished
) {
  if (!arguments.is_object()) throw std::invalid_argument("Tool arguments must be an object.");
  const auto& properties = input_schema.at("properties");
  for (auto field = arguments.begin(); field != arguments.end(); ++field) {
    if (!properties.contains(field.key()))
      throw std::invalid_argument("Unknown attachment argument.");
  }
  if (name == status_tool) {
    try {
      const auto job = get_import_job(text(arguments, "job_id"), project);
      return {{"data", asset_import_job_json(job.data)}};
    } catch (const AssetImportJobNotFound&) {
      throw holder::contract::NotFound("MCP import not found");
    }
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
  if (name != upload_tool) throw std::invalid_argument("Unknown attachment tool.");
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
