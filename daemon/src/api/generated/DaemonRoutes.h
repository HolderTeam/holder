// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, git, history,
// links, locations, maintenance, milestones, pagination, projects, recovery, resources, runtime,
// search, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// Complete daemon request/response boundaries.
#pragma once
#include "api/AssetImportRead.h"
#include "api/AssetImportWrite.h"
#include "api/LocationRead.h"
#include "api/LocationWrite.h"
#include "api/generated/ContractRoutes.h"
#include "api/generated/DaemonJson.h"
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace daemon_http {
struct response {
  int status;
  nlohmann::json body;
};

inline response failure(int status, const std::exception& error) {
  const auto type = std::type_identity<holder::api::ErrorResponse>{};
  if (const auto* coded = dynamic_cast<const holder::api::CodedError*>(&error))
    return {status, daemon_json::encode(holder::api::api_error_body(type, status, *coded))};
  auto result = holder::api::api_error_body(type, status, error);
  if (status == 400) result.error.code = "invalid_argument";
  if (status == 500) result.error.code = "internal_error";
  return {status, daemon_json::encode(result)};
}

template <typename Context>
std::optional<response> dispatch(
    // Match the method/path/body signature shared by the generated dispatchers.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    const std::string& method,
    const std::string& path,
    const std::string& body,
    Context& context
) {
  const auto split = path.find('?');
  const auto route_path = path.substr(0, split);
  const auto query = split == std::string::npos ? std::string_view{}
                                                : std::string_view(path).substr(split + 1);
  std::smatch match;
  static const std::regex route_0("^/locations/([^/]+)/binding$");
  if (method == "PUT" && std::regex_match(route_path, match, route_0)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::LocationBindingRequest>(
          contract_http::decode_body(body)
      );
      const auto result = holder::api::put_locations_location_id_binding(
          context.db,
          context.secret_store,
          std::move(arg_location_id),
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::LocationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_1("^/locations$");
  if (method == "GET" && std::regex_match(route_path, match, route_1)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id"});
      const auto found_project_id = values.find("project_id");
      if (found_project_id == values.end())
        throw std::invalid_argument("missing query parameter: project_id");
      auto arg_project_id = daemon_json::check_text(
          found_project_id->second,
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto result =
          holder::api::get_locations(context.db, context.secret_store, std::move(arg_project_id));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_2("^/locations/preferred$");
  if (method == "PUT" && std::regex_match(route_path, match, route_2)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::PreferredLocationRequest>(
          contract_http::decode_body(body)
      );
      const auto result = holder::api::put_locations_preferred(
          context.db,
          context.secret_store,
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::LocationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_3("^/locations/([^/]+)/binding$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_3)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      const auto result = holder::api::delete_locations_location_id_binding(
          context.db,
          context.secret_store,
          std::move(arg_location_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::LocationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_4("^/locations/([^/]+)/test$");
  if (method == "POST" && std::regex_match(route_path, match, route_4)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      const auto result = holder::api::post_locations_location_id_test(
          context.db,
          context.secret_store,
          context.uuid_v4,
          std::move(arg_location_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::LocationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error);
    } catch (const holder::api::support::StorageBadRequest& error) {
      return failure(400, error);
    } catch (const holder::api::support::StorageConflict& error) {
      return failure(409, error);
    } catch (const holder::api::support::StorageBindingRequired& error) {
      return failure(409, error);
    } catch (const holder::api::support::StorageIntegrityFailed& error) {
      return failure(422, error);
    } catch (const holder::api::support::StorageGatewayFailure& error) {
      return failure(502, error);
    } catch (const holder::api::support::StorageUnavailable& error) {
      return failure(503, error);
    } catch (const holder::api::support::StorageCapacityExceeded& error) {
      return failure(507, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_5("^/imports$");
  if (method == "POST" && std::regex_match(route_path, match, route_5)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AssetImportRequest>(
          contract_http::decode_body(body)
      );
      const auto result = holder::api::post_imports(
          context.db,
          context.secret_store,
          context.git_ops,
          context.uuid_v4,
          std::move(arg_request)
      );
      return response{202, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::AssetImportLocationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::support::StorageBindingRequired& error) {
      return failure(409, error);
    } catch (const holder::api::AssetImportUnavailable& error) {
      return failure(501, error);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_6("^/imports/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_6)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "job_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      const auto result = holder::api::get_import_job(std::move(arg_job_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::AssetImportJobNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  return std::nullopt;
}
} // namespace daemon_http
