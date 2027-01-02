#include "api/McpEndpoint.h"

#include "McpToolsJson.h"
#include "api/McpAssets.h"
#include "api/McpConnections.h"
#include "api/McpCreation.h"
#include "api/generated/McpBindings.h"
#include "api/support/AssetImportJobs.h"
#include "api/support/HttpResponses.h"
#include "api/support/Time.h"
#include "capi/Context.h"
#include "identity/Uuid.h"
#include "index/FtsIndexer.h"
#include "platform/Paths.h"
#include "project/ProjectRepo.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <optional>
#include <string_view>

namespace holder::api::mcp {
namespace {

namespace http = boost::beast::http;
using nlohmann::json;
constexpr std::string_view version = "2026-07-28";
constexpr auto max_request_bytes = 64 * 1024;
constexpr auto max_result_bytes = 256 * 1024;

struct ProjectDenied {};

GeneratedResponse error(http::status status, const json& id, int code, std::string_view message) {
  return support::json_response(
      status,
      {{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}}
  );
}

std::string_view header(const GeneratedRequest& request, std::string_view name) {
  const boost::beast::string_view key(name.data(), name.size());
  if (request.count(key) != 1) return {};
  const auto value = request[key];
  return {value.data(), value.size()};
}

bool valid_host(const GeneratedRequest& request, boost::asio::ip::tcp::socket& socket) {
  boost::system::error_code ec;
  const auto local = socket.local_endpoint(ec);
  if (ec || !local.address().is_loopback()) return false;
  const auto remote = socket.remote_endpoint(ec);
  if (ec || !remote.address().is_loopback()) return false;
  const auto address = local.address().to_string();
  const auto host = local.address().is_v6() ? "[" + address + "]" : address;
  const auto port = ":" + std::to_string(local.port());
  const auto authority = header(request, "Host");
  return authority == host + port || authority == "localhost" + port ||
         (local.port() == 80 && (authority == host || authority == "localhost"));
}

std::optional<Access> authorize(const GeneratedRequest& request, const Access& endpoint) {
  auto bearer = header(request, "Authorization");
  if (!bearer.starts_with("Bearer ") || endpoint.token.empty()) return {};
  bearer.remove_prefix(7);
  if (bearer.size() == endpoint.token.size() &&
      CRYPTO_memcmp(bearer.data(), endpoint.token.data(), bearer.size()) == 0)
    return endpoint;
  if (!endpoint.select_project || !endpoint.connections) return {};
  try {
    const auto grant = endpoint.connections->authenticate(bearer);
    if (!grant) return {};
    // Start with the permissions of a dedicated read-only token. In particular, never
    // inherit the local bridge's ability to select a different project.
    return Access{
        .token = {},
        .project_id = grant->project_id,
        .server_version = endpoint.server_version,
        .agent_name = grant->name
    };
  } catch (const std::exception&) {
    return {};
  }
}

} // namespace

bool name_matches(std::string_view field, std::string_view name) {
  if (field.empty()) return false;
  if (!field.starts_with("=?base64?") || !field.ends_with("?=")) return field == name;
  field.remove_prefix(9);
  field.remove_suffix(2);
  if (field.empty() || field.size() % 4 != 0) return false;
  std::string decoded(field.size(), '\0');
  const auto bytes = EVP_DecodeBlock(
      reinterpret_cast<unsigned char*>(decoded.data()),
      reinterpret_cast<const unsigned char*>(field.data()),
      static_cast<int>(field.size())
  );
  if (bytes < 0) return false;
  const auto padding = field.ends_with("==") ? 2 : field.ends_with("=") ? 1 : 0;
  decoded.resize(static_cast<std::size_t>(bytes - padding));
  return decoded == name;
}

namespace {

const json& tools() {
  static const auto catalog = [] {
    auto generated = json::parse(holder::generated::mcp_tools_json());
    auto& combined = generated.at("tools");
    for (auto& tool : generated.at("attachmentTools"))
      combined.push_back(std::move(tool));
    return std::move(combined);
  }();
  return catalog;
}

bool permits_tool(const Access& access, std::string_view name) {
  return (access.full_project_access || !requires_full_project_access(name)) &&
         (access.allow_writes || (!is_write_tool(name) && !asset_tool_requires_write(name)));
}

json text_content(std::string_view text) {
  return json::array({{{"type", "text"}, {"text", text}}});
}

json tool_error(std::string_view message) {
  return {{"isError", true}, {"content", text_content(message)}};
}

json tool_result(json data, bool write) {
  const auto text = data.dump();
  if (text.size() > max_result_bytes)
    return tool_error(
        write ? "Write succeeded, but the result exceeds the response size limit."
              : "Tool result exceeds the response size limit."
    );
  return {
      {"structuredContent", std::move(data)},
      {"content", text_content(text)},
      {"isError", false}
  };
}

// Record the configured credential identity. MCP clientInfo is supplied by the caller.
struct WriteAudit {
  std::filesystem::path path;
  std::string id;
  std::string agent;
  std::string project;
  std::string tool;

  void append(std::string_view phase, const json& ids = json::object()) const {
    const json entry = {
        {"audit_id", id},
        {"timestamp", support::now_epoch_seconds()},
        {"agent", agent},
        {"project_id", project},
        {"tool", tool},
        {"phase", phase},
        {"ids", ids}
    };
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    std::ofstream output(path, std::ios::app | std::ios::binary);
    output << entry.dump() << '\n';
    output.close();
    if (!output) throw std::runtime_error("Could not append the MCP audit log.");
  }

  void append_outcome(std::string_view phase, const json& ids = json::object()) const {
    try {
      append(phase, ids);
    } catch (const std::exception&) {
      spdlog::warn("Could not record the outcome of MCP write {}", id);
    }
  }
};

// Keep identifiers useful for correlation without recording free-text content or file paths.
void add_audit_ids(json& ids, const json& source) {
  if (!source.is_object()) return;
  for (const auto* key : {"card_id", "resource_id", "milestone_id", "asset_id", "job_id"}) {
    const auto value = source.find(key);
    if (value == source.end() || !value->is_string()) continue;
    const auto& id = value->get_ref<const std::string&>();
    if (!id.empty() && id.size() <= 128 &&
        id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") ==
            std::string::npos) {
      ids[key] = id;
    }
  }
}

// The generated catalog puts project_id either on the arguments or on a request record.
// The two attachment reads normally take their project only from the configured grant.
std::string selected_project(holder::platform::Db& db, const json& tool, json& arguments) {
  if (!arguments.is_object()) throw std::invalid_argument("Tool arguments must be an object.");
  const auto& properties = tool.at("inputSchema").at("properties");
  const auto asset = is_asset_tool(tool.at("name").get_ref<const std::string&>());
  const json* fields = &arguments;
  if (!asset && !properties.contains("project_id")) {
    const auto request = properties.find("request");
    if (request == properties.end() || !request->contains("properties") ||
        !request->at("properties").contains("project_id"))
      return {}; // A context-free tool.
    if (!arguments.contains("request")) throw std::invalid_argument("request is required.");
    fields = &arguments.at("request");
  }
  if (const auto id = fields->find("project_id"); id != fields->end()) {
    if (!id->is_string() || id->get_ref<const std::string&>().empty() ||
        id->get_ref<const std::string&>().find('\0') != std::string::npos)
      throw std::invalid_argument("Invalid project_id.");
    auto project = id->get<std::string>();
    if (asset) arguments.erase("project_id");
    return project;
  }
  const auto projects = holder::project::ProjectRepo(db).list();
  if (projects.size() != 1)
    throw std::invalid_argument("Specify project_id when more than one project is available.");
  return projects.front().project_id;
}

json call_tool(
    const json& params,
    const json& tool,
    const Access& access,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops
) {
  const auto& name = params.at("name").get_ref<const std::string&>();
  const bool write = is_write_tool(name) || asset_tool_requires_write(name);
  const auto paths = holder::core::Paths::resolve("holder");
  std::optional<WriteAudit> audit;
  if (write) {
    try {
      audit.emplace(WriteAudit{
          paths.log_dir() / "mcp-audit.jsonl",
          holder::identity::uuid_v4(),
          access.agent_name,
          access.project_id,
          name
      });
      audit->append("started");
    } catch (const std::exception&) {
      return tool_error("MCP writes require an available audit log.");
    }
  }
  const auto failed = [&audit](std::string_view message) {
    if (audit) audit->append_outcome("error");
    return tool_error(message);
  };
  try {
    std::optional<holder::index::FtsIndexer> own_fts;
    holder_context core(db, fts != nullptr ? *fts : own_fts.emplace(db), git_ops);
    core.secret_store = secret_store;
    core.projects_root = holder::core::default_projects_root();
    core.registry_path = paths.project_registry_path();
    auto arguments = params.value("arguments", json::object());
    const auto project = access.select_project ? selected_project(db, tool, arguments)
                                               : access.project_id;
    std::optional<Creation> creation;
    const auto receipt_fields = creation_receipt_fields(name);
    if (!receipt_fields.empty() && arguments.is_object() && arguments.contains("idempotency_key")) {
      const auto key = arguments.at("idempotency_key");
      if (!key.is_string()) throw std::invalid_argument("Invalid idempotency key.");
      const auto& value = key.get_ref<const std::string&>();
      if (value.empty() || value.size() > 128 ||
          value.find_first_not_of(
              "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-"
          ) != std::string::npos)
        throw std::invalid_argument("Invalid idempotency key.");
      arguments.erase("idempotency_key");
      if (arguments.value("project_id", json(access.project_id)) != access.project_id)
        throw ProjectDenied{};
      arguments["project_id"] = access.project_id;
      creation.emplace(
          paths.server_dir() / "mcp-creations.db",
          access.agent_name,
          access.project_id,
          name,
          value,
          arguments
      );
      if (const auto& previous = creation->previous()) {
        audit->append_outcome("replayed");
        return tool_result(*previous, true);
      }
    }
    AssetImportFinished finished;
    if (audit && asset_tool_requires_write(name)) {
      finished = [entry = *audit](const support::ImportJob& job) {
        json ids = json::object();
        add_audit_ids(
            ids,
            {{"job_id", job.job_id}, {"resource_id", job.resource_id}, {"asset_id", job.asset_id}}
        );
        entry.append_outcome(job.status == "completed" ? "import_completed" : "import_failed", ids);
      };
    }
    auto data = is_asset_tool(name) ? invoke_asset_tool(
                                          name,
                                          arguments,
                                          tool.at("inputSchema"),
                                          project,
                                          db,
                                          secret_store,
                                          git_ops,
                                          std::move(finished)
                                      )
                                    : invoke_tool(
                                          core,
                                          name,
                                          arguments,
                                          project,
                                          [&project](std::string_view project_id) {
                                            if (project_id != project) throw ProjectDenied{};
                                          },
                                          access.allow_writes,
                                          access.full_project_access
                                      );
    if (audit) {
      json ids = json::object();
      add_audit_ids(ids, arguments);
      add_audit_ids(ids, data.at("data"));
      audit->append_outcome(asset_tool_requires_write(name) ? "queued" : "succeeded", ids);
      audit.reset();
    }
    if (creation) {
      try {
        creation->complete(data, receipt_fields, max_result_bytes);
      } catch (const std::exception&) {
        spdlog::warn("Could not save an MCP creation receipt. Its reservation remains in effect.");
      }
    }
    return tool_result(std::move(data), write);
  } catch (const ProjectDenied&) {
    return failed("Access to this project was not granted.");
  } catch (const std::invalid_argument& ex) {
    return failed(ex.what());
  } catch (const holder::contract::InvalidArgument&) {
    return failed("Holder rejected the tool arguments.");
  } catch (const holder::contract::NotFound&) {
    return failed("The requested Holder item was not found.");
  } catch (const std::exception&) {
    return failed("Holder could not return a tool result.");
  }
}

} // namespace

GeneratedResponse handle(
    const GeneratedRequest& request,
    boost::asio::ip::tcp::socket& socket,
    const Access& endpoint,
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::privacy::SecretStore* secret_store,
    holder::git::GitOps* git_ops
) {
  if (!valid_host(request, socket) || request.count(http::field::origin) != 0) {
    return error(http::status::forbidden, nullptr, -32600, "MCP requires a local client.");
  }
  const auto authorized = authorize(request, endpoint);
  if (!authorized) {
    auto response =
        error(http::status::unauthorized, nullptr, -32600, "Missing or invalid MCP token.");
    response.set(http::field::www_authenticate, "Bearer");
    return response;
  }
  const auto& access = *authorized;
  if (request.method() != http::verb::post) {
    auto response = error(http::status::method_not_allowed, nullptr, -32600, "Use POST for MCP.");
    response.set(http::field::allow, "POST");
    return response;
  }
  if (request.body().size() > max_request_bytes) {
    return error(
        http::status::payload_too_large,
        nullptr,
        -32600,
        "MCP request exceeds the size limit."
    );
  }
  const auto content_type = header(request, "Content-Type");
  if (!boost::beast::iequals(content_type.substr(0, content_type.find(';')), "application/json")) {
    return error(http::status::unsupported_media_type, nullptr, -32600, "Send application/json.");
  }
  json request_body;
  try {
    request_body = json::parse(request.body(), [](int depth, json::parse_event_t, json&) {
      if (depth > 32) throw std::invalid_argument("MCP request exceeds the nesting limit.");
      return true;
    });
  } catch (const json::parse_error&) {
    return error(http::status::bad_request, nullptr, -32700, "Invalid JSON.");
  } catch (const std::invalid_argument&) {
    return error(
        http::status::bad_request,
        nullptr,
        -32600,
        "MCP request exceeds the nesting limit."
    );
  } catch (const json::exception&) {
    return error(http::status::bad_request, nullptr, -32600, "Invalid JSON value.");
  }
  if (!request_body.is_object() || request_body.value("jsonrpc", json()) != "2.0" ||
      !request_body.contains("method") || !request_body.at("method").is_string()) {
    return error(http::status::bad_request, nullptr, -32600, "Invalid JSON-RPC request.");
  }
  const auto id = request_body.value("id", json());
  if (!id.is_string() && !id.is_number_integer()) {
    return error(
        http::status::bad_request,
        nullptr,
        -32600,
        "MCP requests require a string or integer ID."
    );
  }

  const auto requested_version = header(request, "MCP-Protocol-Version");
  const auto& method = request_body.at("method").get_ref<const std::string&>();
  const auto params = request_body.value("params", json::object());
  if (!params.is_object()) {
    return error(http::status::bad_request, id, -32602, "MCP params must be an object.");
  }
  const auto meta = params.value("_meta", json::object());
  const auto body_version = meta.find("io.modelcontextprotocol/protocolVersion");
  if (requested_version.empty() || header(request, "Mcp-Method") != method ||
      body_version == meta.end() || !body_version->is_string() ||
      std::string_view(body_version->get_ref<const std::string&>()) != requested_version) {
    return error(
        http::status::bad_request,
        id,
        -32020,
        "Required MCP headers must match the request body."
    );
  }

  if (requested_version != version) {
    return support::json_response(
        http::status::bad_request,
        {{"jsonrpc", "2.0"},
         {"id", id},
         {"error",
          {{"code", -32022},
           {"message", "Unsupported protocol version"},
           {"data", {{"supported", json::array({version})}, {"requested", requested_version}}}}}}
    );
  }
  if (!meta.value("io.modelcontextprotocol/clientCapabilities", json()).is_object()) {
    return error(http::status::bad_request, id, -32602, "MCP client capabilities are required.");
  }

  json result;
  if (method == "server/discover") {
    result = {
        {"supportedVersions", json::array({version})},
        {"capabilities", {{"tools", json::object()}}}
    };
  } else if (method == "tools/list") {
    auto visible = json::array();
    for (const auto& tool : tools()) {
      const auto& name = tool.at("name").get_ref<const std::string&>();
      if (permits_tool(access, name)) {
        auto entry = tool;
        if (access.select_project) {
          auto& properties = entry.at("inputSchema").at("properties");
          if (is_asset_tool(name)) properties["project_id"] = {{"type", "string"}};
          auto& fields = properties.contains("request") &&
                                 properties["request"].contains("properties")
                             ? properties["request"]["properties"]
                             : properties;
          if (fields.contains("project_id"))
            fields["project_id"]["description"] = "Required unless there is only one project.";
        }
        if (!access.full_project_access) {
          for (const auto field : full_project_arguments(name)) {
            entry.at("inputSchema").at("properties").erase(std::string(field));
          }
        }
        visible.push_back(std::move(entry));
      }
    }
    result = {{"tools", std::move(visible)}};
  } else if (method == "tools/call") {
    const auto name = params.value("name", json());
    if (!name.is_string() ||
        !name_matches(header(request, "Mcp-Name"), name.get_ref<const std::string&>())) {
      return error(http::status::bad_request, id, -32020, "Mcp-Name must match the tool name.");
    }
    const auto& catalog = tools();
    const auto found = std::find_if(catalog.begin(), catalog.end(), [&name](const json& tool) {
      return tool.at("name") == name;
    });
    if (found == catalog.end())
      return error(http::status::bad_request, id, -32602, "Unknown MCP tool.");
    const auto& tool_name = name.get_ref<const std::string&>();
    if (!permits_tool(access, tool_name)) {
      return error(http::status::bad_request, id, -32602, "Unknown MCP tool.");
    }
    result = call_tool(params, *found, access, db, fts, secret_store, git_ops);
  } else {
    return error(http::status::not_found, id, -32601, "Method not found.");
  }
  if (method == "server/discover" || method == "tools/list") {
    result["ttlMs"] = 0;
    result["cacheScope"] = "private";
  }
  result["resultType"] = "complete";
  result["_meta"]["io.modelcontextprotocol/serverInfo"] = {
      {"name", "holderd"},
      {"version", access.server_version}
  };
  auto response = support::json_response(
      http::status::ok,
      {{"jsonrpc", "2.0"}, {"id", id}, {"result", result}}
  );
  response.set(http::field::cache_control, "no-store");
  return response;
}

} // namespace holder::api::mcp
