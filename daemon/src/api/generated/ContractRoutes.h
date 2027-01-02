// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The daemon's HTTP routes for the contract's operations;
// contract/generators/daemon/contract_routes.py says how they behave.
#pragma once
#include "api/generated/ContractJson.h"
#include "api/support/UrlQuery.h"
#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace contract_http {
using json = nlohmann::json;
struct response {
  int status;
  json body;
  // The operation that answered, for logs.
  std::string_view operation;
};
inline response success(int status, json data, std::string_view operation) {
  return {status, json{{"ok", true}, {"data", std::move(data)}}, operation};
}
inline response failure(
    int status,
    std::string_view code,
    const std::string& message,
    std::string_view operation
) {
  return {
      status,
      json{{"ok", false}, {"error", {{"code", code}, {"message", message}}}},
      operation
  };
}
using holder::api::support::decode_query;
using holder::api::support::decode_uri_component;
// A query parameter the operation does not have is refused, so that a caller who sends one learns
// it was not used, as the JSON codec does for a record's fields.
inline void check_query_names(
    const std::map<std::string, std::string>& values,
    std::initializer_list<std::string_view> names
) {
  for (const auto& [key, value] : values) {
    if (std::find(names.begin(), names.end(), key) == names.end())
      throw std::invalid_argument("there is no query parameter " + key);
  }
}
template <typename T> T decode_integer(std::string_view input, const char* name) {
  T value;
  const auto [end, error] = std::from_chars(input.data(), input.data() + input.size(), value);
  if (error != std::errc{} || end != input.data() + input.size())
    throw std::invalid_argument(std::string(name) + " must be an integer in range");
  return value;
}
inline bool decode_bool(std::string_view input, const char* name) {
  if (input == "true" || input == "1") return true;
  if (input == "false" || input == "0") return false;
  throw std::invalid_argument(std::string(name) + " must be true or false");
}
// The body's JSON. A syntax error's message quotes the bytes the parser stopped at, which need not
// be UTF-8, so it says only where; any other quotes a number, such as one too large.
// A body whose record has only fields that may be left out may itself be left out, as {}.
inline json decode_body(const std::string& body, bool optional = false) {
  if (body.empty() && optional) return json::object();
  if (body.empty()) throw std::invalid_argument("a request body is required");
  try {
    return json::parse(body);
  } catch (const json::parse_error& error) {
    throw std::invalid_argument(
        "the request body is not JSON, at byte " + std::to_string(error.byte)
    );
  } catch (const json::exception& error) {
    throw std::invalid_argument(std::string("the request body is not JSON: ") + error.what());
  }
}
// The response for a request the contract has an operation for; nothing otherwise.
// The request's method, path and body are all strings, named as such at every call.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
inline std::optional<response> dispatch(
    const std::string& method,
    const std::string& path,
    const std::string& body,
    holder_context& context
) {
  // NOLINTEND(bugprone-easily-swappable-parameters)
  const auto query_start = path.find('?');
  const auto route_path = path.substr(0, query_start);
  const auto query_string = query_start == std::string::npos
                                ? std::string_view{}
                                : std::string_view(path).substr(query_start + 1);
  std::smatch match;
  (void)body;
  (void)context;
  if (static const std::regex route("^/locations$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::NewStorageLocation request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::NewStorageLocation>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_storage_location");
    }
    try {
      auto result = holder::contract::create_storage_location(context, request);
      return success(201, contract_json::encode(result), "create_storage_location");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "create_storage_location");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_storage_location");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_storage_location");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_storage_location");
    }
  }
  if (static const std::regex route("^/link\\-kinds$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      check_query_names(decode_query(query_string), {});
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_link_kinds");
    }
    try {
      auto result = holder::contract::list_link_kinds(context);
      return success(200, contract_json::encode(result), "list_link_kinds");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_link_kinds");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_link_kinds");
    }
  }
  if (static const std::regex route("^/projects$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::optional<std::string> name{};
    std::optional<long long> updated_after{};
    std::optional<long long> updated_before{};
    std::optional<holder::contract::ListProjectsOrder> order{};
    std::int32_t limit{};
    std::int32_t offset{};
    bool include_card_counts{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(
          query_values,
          {"name",
           "updated_after",
           "updated_before",
           "order",
           "limit",
           "offset",
           "include_card_counts"}
      );
      const auto query_name = query_values.find("name");
      if (query_name != query_values.end()) {
        const auto& text = query_name->second;
        name = contract_json::check_text(text, "name", 1, std::numeric_limits<std::size_t>::max());
      }
      const auto query_updated_after = query_values.find("updated_after");
      if (query_updated_after != query_values.end()) {
        const auto& text = query_updated_after->second;
        updated_after = decode_integer<long long>(text, "updated_after");
      }
      const auto query_updated_before = query_values.find("updated_before");
      if (query_updated_before != query_values.end()) {
        const auto& text = query_updated_before->second;
        updated_before = decode_integer<long long>(text, "updated_before");
      }
      const auto query_order = query_values.find("order");
      if (query_order != query_values.end()) {
        const auto& text = query_order->second;
        if (text == "updated_at_desc")
          order = holder::contract::ListProjectsOrder::UpdatedAtDesc;
        else if (text == "updated_at_asc")
          order = holder::contract::ListProjectsOrder::UpdatedAtAsc;
        else if (text == "created_at_desc")
          order = holder::contract::ListProjectsOrder::CreatedAtDesc;
        else if (text == "created_at_asc")
          order = holder::contract::ListProjectsOrder::CreatedAtAsc;
        else if (text == "name_desc")
          order = holder::contract::ListProjectsOrder::NameDesc;
        else if (text == "name_asc")
          order = holder::contract::ListProjectsOrder::NameAsc;
        else
          throw std::invalid_argument(
              "order must be one of updated_at_desc, updated_at_asc, created_at_desc, created_at_asc, name_desc, name_asc"
          );
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_offset = query_values.find("offset");
      if (query_offset != query_values.end()) {
        const auto& text = query_offset->second;
        offset = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "offset"),
            "offset",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        offset = 0;
      }
      const auto query_include_card_counts = query_values.find("include_card_counts");
      if (query_include_card_counts != query_values.end()) {
        const auto& text = query_include_card_counts->second;
        include_card_counts = decode_bool(text, "include_card_counts");
      } else {
        include_card_counts = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_projects");
    }
    try {
      auto result = holder::contract::list_projects(
          context,
          std::move(name),
          updated_after,
          updated_before,
          order,
          limit,
          offset,
          include_card_counts
      );
      return success(200, contract_json::encode(result), "list_projects");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_projects");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_projects");
    }
  }
  if (static const std::regex route("^/project\\-activity$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      check_query_names(decode_query(query_string), {});
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_activity");
    }
    try {
      auto result = holder::contract::list_project_activity(context);
      return success(200, contract_json::encode(result), "list_project_activity");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_activity");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_project_activity");
    }
  }
  if (static const std::regex route("^/missing\\-projects$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    bool removed{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"removed"});
      const auto query_removed = query_values.find("removed");
      if (query_removed != query_values.end()) {
        const auto& text = query_removed->second;
        removed = decode_bool(text, "removed");
      } else {
        removed = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_missing_projects");
    }
    try {
      auto result = holder::contract::list_missing_projects(context, removed);
      return success(200, contract_json::encode(result), "list_missing_projects");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_missing_projects");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_missing_projects");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_missing_projects");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_missing_projects");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_missing_projects");
    }
  }
  if (static const std::regex route("^/projects$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::NewProject project{};
    try {
      check_query_names(decode_query(query_string), {});
      project = contract_json::decode<holder::contract::NewProject>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_project");
    }
    try {
      auto result = holder::contract::create_project(context, project);
      return success(201, contract_json::encode(result), "create_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "create_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "create_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "create_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "create_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_project");
    }
  }
  if (static const std::regex route("^/rebuild$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::RebuildRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::RebuildRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "rebuild_project");
    }
    try {
      auto result = holder::contract::rebuild_project(context, request);
      return success(200, contract_json::encode(result), "rebuild_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "rebuild_project");
    } catch (const holder::contract::RebuildFailed& error) {
      return failure(400, "rebuild_failed", error.what(), "rebuild_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "rebuild_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "rebuild_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "rebuild_project");
    }
  }
  if (static const std::regex route("^/reindex$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      check_query_names(decode_query(query_string), {});
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "reindex_search");
    }
    try {
      auto result = holder::contract::reindex_search(context);
      return success(200, contract_json::encode(result), "reindex_search");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "reindex_search");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "reindex_search");
    }
  }
  if (static const std::regex route("^/trash$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::optional<std::string> type{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "type"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_type = query_values.find("type");
      if (query_type != query_values.end()) {
        const auto& text = query_type->second;
        type = contract_json::check_text(text, "type", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_trash");
    }
    try {
      auto result = holder::contract::list_trash(context, std::move(project_id), std::move(type));
      return success(200, contract_json::encode(result), "list_trash");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_trash");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_trash");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_trash");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_trash");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_trash");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_trash");
    }
  }
  if (static const std::regex route("^/trash$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::EmptyTrashType type{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "type"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_type = query_values.find("type");
      if (query_type != query_values.end()) {
        const auto& text = query_type->second;
        if (text == "card")
          type = holder::contract::EmptyTrashType::Card;
        else if (text == "ai_message")
          type = holder::contract::EmptyTrashType::AiMessage;
        else if (text == "all")
          type = holder::contract::EmptyTrashType::All;
        else
          throw std::invalid_argument("type must be one of card, ai_message, all");
      } else {
        type = holder::contract::EmptyTrashType::All;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "empty_trash");
    }
    try {
      auto result = holder::contract::empty_trash(context, std::move(project_id), type);
      return success(200, contract_json::encode(result), "empty_trash");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "empty_trash");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "empty_trash");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "empty_trash");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "empty_trash");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "empty_trash");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "empty_trash");
    }
  }
  if (static const std::regex route("^/text/tokenize$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::TokenizeRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::TokenizeRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "tokenize");
    }
    try {
      auto result = holder::contract::tokenize(request);
      return success(200, contract_json::encode(result), "tokenize");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "tokenize");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "tokenize");
    }
  }
  if (static const std::regex route("^/text/segment$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::SegmentRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::SegmentRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "segment");
    }
    try {
      auto result = holder::contract::segment(request);
      return success(200, contract_json::encode(result), "segment");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "segment");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "segment");
    }
  }
  if (static const std::regex route("^/text/merge$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::MergeTextRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::MergeTextRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "merge_text");
    }
    try {
      auto result = holder::contract::merge_text(request);
      return success(200, contract_json::encode(result), "merge_text");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "merge_text");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "merge_text");
    }
  }
  if (static const std::regex route("^/text/keyphrases$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::KeyphraseRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::KeyphraseRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "extract_keyphrases");
    }
    try {
      auto result = holder::contract::extract_keyphrases(request);
      return success(200, contract_json::encode(result), "extract_keyphrases");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "extract_keyphrases");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "extract_keyphrases");
    }
  }
  if (static const std::regex route("^/card\\-references/resolve$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::CardReferenceResolveRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::CardReferenceResolveRequest>(
          decode_body(body)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_card_reference");
    }
    try {
      auto result = holder::contract::resolve_card_reference(context, request);
      return success(200, contract_json::encode(result), "resolve_card_reference");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "resolve_card_reference");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_card_reference");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "resolve_card_reference");
    }
  }
  if (static const std::regex route("^/card\\-references/candidates$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::CardReferenceCandidatesRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::CardReferenceCandidatesRequest>(
          decode_body(body)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_reference_candidates");
    }
    try {
      auto result = holder::contract::list_card_reference_candidates(context, request);
      return success(200, contract_json::encode(result), "list_card_reference_candidates");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_reference_candidates");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_reference_candidates");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_reference_candidates");
    }
  }
  if (static const std::regex route("^/passwords/generate$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      check_query_names(decode_query(query_string), {});
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "generate_password");
    }
    try {
      auto result = holder::contract::generate_password();
      return success(200, contract_json::encode(result), "generate_password");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "generate_password");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "generate_password");
    }
  }
  if (static const std::regex route("^/recovery\\-token/import$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::RecoveryTokenImportRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::RecoveryTokenImportRequest>(decode_body(body
      ));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "import_recovery_token_global");
    }
    try {
      auto result = holder::contract::import_recovery_token_global(context, request);
      return success(
          result.project_created ? 201 : 200,
          contract_json::encode(result),
          "import_recovery_token_global"
      );
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "import_recovery_token_global");
    } catch (const holder::contract::RecoveryTokenInvalid& error) {
      return failure(400, "recovery_token_invalid", error.what(), "import_recovery_token_global");
    } catch (const holder::contract::RecoveryTokenFromAnotherVersion& error) {
      return failure(
          400,
          "recovery_token_from_another_version",
          error.what(),
          "import_recovery_token_global"
      );
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "import_recovery_token_global");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "import_recovery_token_global");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "import_recovery_token_global");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "import_recovery_token_global");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "import_recovery_token_global");
    }
  }
  if (static const std::regex route("^/messages/read$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::HolderMessageRead request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::HolderMessageRead>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "read_holder_message");
    }
    try {
      auto result = holder::contract::read_holder_message(context, request);
      return success(200, contract_json::encode(result), "read_holder_message");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "read_holder_message");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "read_holder_message");
    }
  }
  if (static const std::regex route("^/messages/device\\-request$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::DeviceRequestMessageRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::DeviceRequestMessageRequest>(
          decode_body(body)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "write_device_request_message");
    }
    try {
      auto result = holder::contract::write_device_request_message(context, request);
      return success(200, contract_json::encode(result), "write_device_request_message");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "write_device_request_message");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "write_device_request_message");
    }
  }
  if (static const std::regex route("^/search/identities$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string q{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "q", "limit", "cursor"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_q = query_values.find("q");
      if (query_q != query_values.end()) {
        const auto& text = query_q->second;
        q = contract_json::check_text(text, "q", 1, 256);
      } else {
        throw std::invalid_argument("the query parameter q is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            100
        );
      } else {
        limit = 20;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "search_identities");
    }
    try {
      auto result = holder::contract::search_identities(
          context,
          std::move(project_id),
          std::move(q),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "search_identities");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "search_identities");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "search_identities");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "search_identities");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "search_identities");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "search_identities");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "search_identities");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "search_identities");
    }
  }
  if (static const std::regex route("^/search/cards$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string q{};
    std::int32_t limit{};
    std::int32_t offset{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "q", "limit", "offset"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_q = query_values.find("q");
      if (query_q != query_values.end()) {
        const auto& text = query_q->second;
        q = contract_json::check_text(text, "q", 1, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter q is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        limit = 20;
      }
      const auto query_offset = query_values.find("offset");
      if (query_offset != query_values.end()) {
        const auto& text = query_offset->second;
        offset = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "offset"),
            "offset",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        offset = 0;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "search_cards");
    }
    try {
      auto result = holder::contract::search_cards(
          context,
          std::move(project_id),
          std::move(q),
          limit,
          offset
      );
      return success(200, contract_json::encode(result), "search_cards");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "search_cards");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "search_cards");
    }
  }
  if (static const std::regex route("^/search/ai$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string q{};
    std::int32_t limit{};
    std::int32_t offset{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "q", "limit", "offset"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_q = query_values.find("q");
      if (query_q != query_values.end()) {
        const auto& text = query_q->second;
        q = contract_json::check_text(text, "q", 1, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter q is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        limit = 20;
      }
      const auto query_offset = query_values.find("offset");
      if (query_offset != query_values.end()) {
        const auto& text = query_offset->second;
        offset = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "offset"),
            "offset",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        offset = 0;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "search_ai_messages");
    }
    try {
      auto result = holder::contract::search_ai_messages(
          context,
          std::move(project_id),
          std::move(q),
          limit,
          offset
      );
      return success(200, contract_json::encode(result), "search_ai_messages");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "search_ai_messages");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "search_ai_messages");
    }
  }
  if (static const std::regex route("^/search/resources$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string q{};
    std::int32_t limit{};
    std::int32_t offset{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "q", "limit", "offset"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_q = query_values.find("q");
      if (query_q != query_values.end()) {
        const auto& text = query_q->second;
        q = contract_json::check_text(text, "q", 1, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter q is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        limit = 20;
      }
      const auto query_offset = query_values.find("offset");
      if (query_offset != query_values.end()) {
        const auto& text = query_offset->second;
        offset = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "offset"),
            "offset",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        offset = 0;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "search_resources");
    }
    try {
      auto result = holder::contract::search_resources(
          context,
          std::move(project_id),
          std::move(q),
          limit,
          offset
      );
      return success(200, contract_json::encode(result), "search_resources");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "search_resources");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "search_resources");
    }
  }
  if (static const std::regex route("^/search/pdf\\-pages$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string q{};
    std::int32_t limit{};
    std::int32_t offset{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"project_id", "q", "limit", "offset"});
      const auto query_project_id = query_values.find("project_id");
      if (query_project_id != query_values.end()) {
        const auto& text = query_project_id->second;
        project_id = contract_json::check_text(
            text,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter project_id is required");
      }
      const auto query_q = query_values.find("q");
      if (query_q != query_values.end()) {
        const auto& text = query_q->second;
        q = contract_json::check_text(text, "q", 1, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter q is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        limit = 20;
      }
      const auto query_offset = query_values.find("offset");
      if (query_offset != query_values.end()) {
        const auto& text = query_offset->second;
        offset = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "offset"),
            "offset",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        offset = 0;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "search_pdf_pages");
    }
    try {
      auto result = holder::contract::search_pdf_pages(
          context,
          std::move(project_id),
          std::move(q),
          limit,
          offset
      );
      return success(200, contract_json::encode(result), "search_pdf_pages");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "search_pdf_pages");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "search_pdf_pages");
    }
  }
  if (static const std::regex route("^/search/term\\-statistics$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::TermStatisticsRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::TermStatisticsRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_term_statistics");
    }
    try {
      auto result = holder::contract::get_term_statistics(context, request);
      return success(200, contract_json::encode(result), "get_term_statistics");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_term_statistics");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_term_statistics");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_term_statistics");
    }
  }
  if (static const std::regex route("^/search/card\\-keyphrases$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::CardKeyphrasesRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::CardKeyphrasesRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_keyphrases");
    }
    try {
      auto result = holder::contract::get_card_keyphrases(context, request);
      return success(200, contract_json::encode(result), "get_card_keyphrases");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card_keyphrases");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_keyphrases");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card_keyphrases");
    }
  }
  if (static const std::regex route("^/search/similar\\-cards$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::SimilarCardsRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::SimilarCardsRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "find_similar_cards");
    }
    try {
      auto result = holder::contract::find_similar_cards(context, request);
      return success(200, contract_json::encode(result), "find_similar_cards");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "find_similar_cards");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "find_similar_cards");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "find_similar_cards");
    }
  }
  if (static const std::regex route("^/search/card\\-connections$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    holder::contract::CardConnectionsRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      request = contract_json::decode<holder::contract::CardConnectionsRequest>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "suggest_card_connections");
    }
    try {
      auto result = holder::contract::suggest_card_connections(context, request);
      return success(200, contract_json::encode(result), "suggest_card_connections");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "suggest_card_connections");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "suggest_card_connections");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "suggest_card_connections");
    }
  }
  if (static const std::regex route("^/home/devices$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      check_query_names(decode_query(query_string), {});
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_home_devices");
    }
    try {
      auto result = holder::contract::list_home_devices(context);
      return success(200, contract_json::encode(result), "list_home_devices");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_home_devices");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_home_devices");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_home_devices");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_home_devices");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_home_devices");
    }
  }
  if (static const std::regex route("^/home/devices/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string device_id{};
    try {
      check_query_names(decode_query(query_string), {});
      device_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "device_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_home_device");
    }
    try {
      auto result = holder::contract::remove_home_device(context, std::move(device_id));
      return success(200, contract_json::encode(result), "remove_home_device");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "remove_home_device");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "remove_home_device");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "remove_home_device");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "remove_home_device");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "remove_home_device");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "remove_home_device");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_home_device");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "remove_home_device");
    }
  }
  if (static const std::regex route("^/home/devices/([^/]+)/restore$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string device_id{};
    try {
      check_query_names(decode_query(query_string), {});
      device_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "device_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_home_device");
    }
    try {
      auto result = holder::contract::restore_home_device(context, std::move(device_id));
      return success(200, contract_json::encode(result), "restore_home_device");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "restore_home_device");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "restore_home_device");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "restore_home_device");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "restore_home_device");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "restore_home_device");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_home_device");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "restore_home_device");
    }
  }
  if (static const std::regex route("^/locations/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string location_id{};
    try {
      check_query_names(decode_query(query_string), {});
      location_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "location_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_storage_location");
    }
    try {
      auto result = holder::contract::get_storage_location(context, std::move(location_id));
      return success(200, contract_json::encode(result), "get_storage_location");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_storage_location");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_storage_location");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_storage_location");
    }
  }
  if (static const std::regex route("^/locations/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string location_id{};
    holder::contract::StorageLocationUpdate request{};
    try {
      check_query_names(decode_query(query_string), {});
      location_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "location_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      request = contract_json::decode<holder::contract::StorageLocationUpdate>(
          decode_body(body, true)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_storage_location");
    }
    try {
      auto result =
          holder::contract::update_storage_location(context, std::move(location_id), request);
      return success(200, contract_json::encode(result), "update_storage_location");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_storage_location");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_storage_location");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_storage_location");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_storage_location");
    }
  }
  if (static const std::regex route("^/locations/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string location_id{};
    try {
      check_query_names(decode_query(query_string), {});
      location_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "location_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_storage_location");
    }
    try {
      auto result = holder::contract::delete_storage_location(context, std::move(location_id));
      return success(200, contract_json::encode(result), "delete_storage_location");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "delete_storage_location");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "delete_storage_location");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "delete_storage_location");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_storage_location");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "delete_storage_location");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project");
    }
    try {
      auto result = holder::contract::get_project(context, std::move(project_id));
      return success(200, contract_json::encode(result), "get_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::ProjectUpdate update{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      update = contract_json::decode<holder::contract::ProjectUpdate>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_project");
    }
    try {
      auto result = holder::contract::update_project(context, std::move(project_id), update);
      return success(200, contract_json::encode(result), "update_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "update_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "update_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "update_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "update_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_project");
    }
    try {
      auto result = holder::contract::delete_project(context, std::move(project_id));
      return success(200, contract_json::encode(result), "delete_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "delete_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "delete_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "delete_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "delete_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::optional<holder::contract::ListCardsParent> parent{};
    std::optional<std::string> tag{};
    holder::contract::ListCardsOrder order{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    bool include_content{};
    bool include_child_count{};
    std::optional<holder::contract::ListCardsCardType> card_type{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(
          query_values,
          {"parent",
           "tag",
           "order",
           "limit",
           "cursor",
           "include_content",
           "include_child_count",
           "card_type"}
      );
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_parent = query_values.find("parent");
      if (query_parent != query_values.end()) {
        const auto& text = query_parent->second;
        if (text == "roots")
          parent = holder::contract::ListCardsParent{holder::contract::ListCardsParentRoots{}};
        else
          parent = holder::contract::ListCardsParent{
              contract_json::check_text(text, "parent", 1, std::numeric_limits<std::size_t>::max())
          };
      }
      const auto query_tag = query_values.find("tag");
      if (query_tag != query_values.end()) {
        const auto& text = query_tag->second;
        tag = contract_json::check_text(text, "tag", 1, std::numeric_limits<std::size_t>::max());
      }
      const auto query_order = query_values.find("order");
      if (query_order != query_values.end()) {
        const auto& text = query_order->second;
        if (text == "card_id_asc")
          order = holder::contract::ListCardsOrder::CardIdAsc;
        else if (text == "updated_desc")
          order = holder::contract::ListCardsOrder::UpdatedDesc;
        else if (text == "sort_key_asc")
          order = holder::contract::ListCardsOrder::SortKeyAsc;
        else if (text == "created_desc")
          order = holder::contract::ListCardsOrder::CreatedDesc;
        else if (text == "title_asc")
          order = holder::contract::ListCardsOrder::TitleAsc;
        else
          throw std::invalid_argument(
              "order must be one of card_id_asc, updated_desc, sort_key_asc, created_desc, title_asc"
          );
      } else {
        order = holder::contract::ListCardsOrder::CardIdAsc;
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            5000
        );
      } else {
        limit = 200;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor = contract_json::check_text(text, "cursor", 1, 8192);
      }
      const auto query_include_content = query_values.find("include_content");
      if (query_include_content != query_values.end()) {
        const auto& text = query_include_content->second;
        include_content = decode_bool(text, "include_content");
      } else {
        include_content = false;
      }
      const auto query_include_child_count = query_values.find("include_child_count");
      if (query_include_child_count != query_values.end()) {
        const auto& text = query_include_child_count->second;
        include_child_count = decode_bool(text, "include_child_count");
      } else {
        include_child_count = false;
      }
      const auto query_card_type = query_values.find("card_type");
      if (query_card_type != query_values.end()) {
        const auto& text = query_card_type->second;
        if (text == "any")
          card_type = holder::contract::ListCardsCardType::Any;
        else if (text == "ai")
          card_type = holder::contract::ListCardsCardType::Ai;
        else if (text == "thread")
          card_type = holder::contract::ListCardsCardType::Thread;
        else if (text == "script")
          card_type = holder::contract::ListCardsCardType::Script;
        else
          throw std::invalid_argument("card_type must be one of any, ai, thread, script");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_cards");
    }
    try {
      auto result = holder::contract::list_cards(
          context,
          std::move(project_id),
          std::move(parent),
          std::move(tag),
          order,
          limit,
          std::move(cursor),
          include_content,
          include_child_count,
          card_type
      );
      return success(200, contract_json::encode(result), "list_cards");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_cards");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_cards");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_cards");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_cards");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_cards");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_cards");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_cards");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::NewCard card{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card = contract_json::decode<holder::contract::NewCard>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_card");
    }
    try {
      auto result = holder::contract::create_card(context, std::move(project_id), card);
      return success(201, contract_json::encode(result), "create_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "create_card");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "create_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "create_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "create_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "create_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/tags$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_tags");
    }
    try {
      auto result = holder::contract::list_project_tags(context, std::move(project_id));
      return success(200, contract_json::encode(result), "list_project_tags");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_project_tags");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_project_tags");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_project_tags");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_project_tags");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_project_tags");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_tags");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_project_tags");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/calendar$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string first_day{};
    std::string last_day{};
    std::optional<std::string> time_zone{};
    bool include_cards{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"first_day", "last_day", "time_zone", "include_cards"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_first_day = query_values.find("first_day");
      if (query_first_day != query_values.end()) {
        const auto& text = query_first_day->second;
        first_day = contract_json::check_text(text, "first_day", 10, 10);
      } else {
        throw std::invalid_argument("the query parameter first_day is required");
      }
      const auto query_last_day = query_values.find("last_day");
      if (query_last_day != query_values.end()) {
        const auto& text = query_last_day->second;
        last_day = contract_json::check_text(text, "last_day", 10, 10);
      } else {
        throw std::invalid_argument("the query parameter last_day is required");
      }
      const auto query_time_zone = query_values.find("time_zone");
      if (query_time_zone != query_values.end()) {
        const auto& text = query_time_zone->second;
        time_zone = contract_json::check_text(
            text,
            "time_zone",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
      const auto query_include_cards = query_values.find("include_cards");
      if (query_include_cards != query_values.end()) {
        const auto& text = query_include_cards->second;
        include_cards = decode_bool(text, "include_cards");
      } else {
        include_cards = true;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_calendar");
    }
    try {
      auto result = holder::contract::get_calendar(
          context,
          std::move(project_id),
          std::move(first_day),
          std::move(last_day),
          std::move(time_zone),
          include_cards
      );
      return success(200, contract_json::encode(result), "get_calendar");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_calendar");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_calendar");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_calendar");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_calendar");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_calendar");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_calendar");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_calendar");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resources");
    }
    try {
      auto result = holder::contract::list_resources(context, std::move(project_id));
      return success(200, contract_json::encode(result), "list_resources");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_resources");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_resources");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_resources");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_resources");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_resources");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resources");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_resources");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::NewResource resource{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource = contract_json::decode<holder::contract::NewResource>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_resource");
    }
    try {
      auto result = holder::contract::create_resource(context, std::move(project_id), resource);
      return success(201, contract_json::encode(result), "create_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "create_resource");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "create_resource");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "create_resource");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "create_resource");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "create_resource");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/translations$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::NewTranslation translation{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      translation = contract_json::decode<holder::contract::NewTranslation>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_translation");
    }
    try {
      auto result =
          holder::contract::create_translation(context, std::move(project_id), translation);
      return success(201, contract_json::encode(result), "create_translation");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "create_translation");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "create_translation");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "create_translation");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "create_translation");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_translation");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_translation");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_translation");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/translations$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string extraction_id{};
    std::string target_language{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"extraction_id", "target_language"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_extraction_id = query_values.find("extraction_id");
      if (query_extraction_id != query_values.end()) {
        const auto& text = query_extraction_id->second;
        extraction_id = contract_json::check_text(
            text,
            "extraction_id",
            4,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter extraction_id is required");
      }
      const auto query_target_language = query_values.find("target_language");
      if (query_target_language != query_values.end()) {
        const auto& text = query_target_language->second;
        target_language = contract_json::check_text(
            text,
            "target_language",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter target_language is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_extraction_translations");
    }
    try {
      auto result = holder::contract::list_extraction_translations(
          context,
          std::move(project_id),
          std::move(extraction_id),
          std::move(target_language)
      );
      return success(200, contract_json::encode(result), "list_extraction_translations");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_extraction_translations");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_extraction_translations");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_extraction_translations");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/extractions$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string asset_id{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"asset_id"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_asset_id = query_values.find("asset_id");
      if (query_asset_id != query_values.end()) {
        const auto& text = query_asset_id->second;
        asset_id =
            contract_json::check_text(text, "asset_id", 1, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter asset_id is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_asset_extractions");
    }
    try {
      auto result = holder::contract::list_asset_extractions(
          context,
          std::move(project_id),
          std::move(asset_id)
      );
      return success(200, contract_json::encode(result), "list_asset_extractions");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_asset_extractions");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_asset_extractions");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_asset_extractions");
    }
  }
  if (static const std::regex route("^/missing\\-projects/([^/]+)/open$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "open_missing_project");
    }
    try {
      auto result = holder::contract::open_missing_project(context, std::move(project_id));
      return success(200, contract_json::encode(result), "open_missing_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "open_missing_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "open_missing_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "open_missing_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "open_missing_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "open_missing_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "open_missing_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "open_missing_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "open_missing_project");
    }
  }
  if (static const std::regex route("^/missing\\-projects/([^/]+)/remove$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_missing_project");
    }
    try {
      auto result = holder::contract::remove_missing_project(context, std::move(project_id));
      return success(200, contract_json::encode(result), "remove_missing_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "remove_missing_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "remove_missing_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "remove_missing_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "remove_missing_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "remove_missing_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "remove_missing_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_missing_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "remove_missing_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/use\\-as\\-home$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "use_project_as_home");
    }
    try {
      auto result = holder::contract::use_project_as_home(context, std::move(project_id));
      return success(200, contract_json::encode(result), "use_project_as_home");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "use_project_as_home");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "use_project_as_home");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "use_project_as_home");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "use_project_as_home");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "use_project_as_home");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "use_project_as_home");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "use_project_as_home");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "use_project_as_home");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/settings$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project_settings");
    }
    try {
      auto result = holder::contract::get_project_settings(context, std::move(project_id));
      return success(200, contract_json::encode(result), "get_project_settings");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_project_settings");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "get_project_settings");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_project_settings");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_project_settings");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_project_settings");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project_settings");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_project_settings");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/settings$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::ProjectSettingsUpdate update{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      update = contract_json::decode<holder::contract::ProjectSettingsUpdate>(
          decode_body(body, true)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_project_settings");
    }
    try {
      auto result =
          holder::contract::update_project_settings(context, std::move(project_id), update);
      return success(200, contract_json::encode(result), "update_project_settings");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_project_settings");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "update_project_settings");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "update_project_settings");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "update_project_settings");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "update_project_settings");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_project_settings");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_project_settings");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_project_settings");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/encryption\\-check$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "check_project_encryption");
    }
    try {
      auto result = holder::contract::check_project_encryption(context, std::move(project_id));
      return success(200, contract_json::encode(result), "check_project_encryption");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "check_project_encryption");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "check_project_encryption");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "check_project_encryption");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/repair\\-hierarchy$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::HierarchyRepairRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      request = contract_json::decode<holder::contract::HierarchyRepairRequest>(
          decode_body(body, true)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "repair_project_hierarchy");
    }
    try {
      auto result =
          holder::contract::repair_project_hierarchy(context, std::move(project_id), request);
      return success(200, contract_json::encode(result), "repair_project_hierarchy");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "repair_project_hierarchy");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "repair_project_hierarchy");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "repair_project_hierarchy");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "repair_project_hierarchy");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "repair_project_hierarchy");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "repair_project_hierarchy");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "repair_project_hierarchy");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    std::optional<holder::contract::ListProjectHistoryKind> kind{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"limit", "cursor", "kind"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            200
        );
      } else {
        limit = 50;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
      const auto query_kind = query_values.find("kind");
      if (query_kind != query_values.end()) {
        const auto& text = query_kind->second;
        if (text == "card")
          kind = holder::contract::ListProjectHistoryKind::Card;
        else if (text == "resource")
          kind = holder::contract::ListProjectHistoryKind::Resource;
        else if (text == "location")
          kind = holder::contract::ListProjectHistoryKind::Location;
        else if (text == "ai_data")
          kind = holder::contract::ListProjectHistoryKind::AiData;
        else if (text == "project_settings")
          kind = holder::contract::ListProjectHistoryKind::ProjectSettings;
        else if (text == "unknown")
          kind = holder::contract::ListProjectHistoryKind::Unknown;
        else
          throw std::invalid_argument(
              "kind must be one of card, resource, location, ai_data, project_settings, unknown"
          );
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_history");
    }
    try {
      auto result = holder::contract::list_project_history(
          context,
          std::move(project_id),
          limit,
          std::move(cursor),
          kind
      );
      return success(200, contract_json::encode(result), "list_project_history");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_project_history");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "list_project_history");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(413, "history_response_too_large", error.what(), "list_project_history");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "list_project_history");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_project_history");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_project_history");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/my\\-identity$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_my_identity");
    }
    try {
      auto result = holder::contract::get_my_identity(context, std::move(project_id));
      return success(200, contract_json::encode(result), "get_my_identity");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_my_identity");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_my_identity");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_my_identity");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_my_identity");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_my_identity");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_my_identity");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_my_identity");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/my\\-identity$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::MyIdentityChoice choice{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      choice = contract_json::decode<holder::contract::MyIdentityChoice>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "set_my_identity");
    }
    try {
      auto result = holder::contract::set_my_identity(context, std::move(project_id), choice);
      return success(200, contract_json::encode(result), "set_my_identity");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "set_my_identity");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "set_my_identity");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "set_my_identity");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "set_my_identity");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "set_my_identity");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "set_my_identity");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "set_my_identity");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "set_my_identity");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/my\\-commit\\-author$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::GetMyCommitAuthorPreview preview{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"preview"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_preview = query_values.find("preview");
      if (query_preview != query_values.end()) {
        const auto& text = query_preview->second;
        if (text == "current")
          preview = holder::contract::GetMyCommitAuthorPreview::Current;
        else if (text == "automatic")
          preview = holder::contract::GetMyCommitAuthorPreview::Automatic;
        else if (text == "anonymous")
          preview = holder::contract::GetMyCommitAuthorPreview::Anonymous;
        else if (text == "git")
          preview = holder::contract::GetMyCommitAuthorPreview::Git;
        else if (text == "github")
          preview = holder::contract::GetMyCommitAuthorPreview::Github;
        else if (text == "pseudonym")
          preview = holder::contract::GetMyCommitAuthorPreview::Pseudonym;
        else
          throw std::invalid_argument(
              "preview must be one of current, automatic, anonymous, git, github, pseudonym"
          );
      } else {
        preview = holder::contract::GetMyCommitAuthorPreview::Current;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_my_commit_author");
    }
    try {
      auto result = holder::contract::get_my_commit_author(context, std::move(project_id), preview);
      return success(200, contract_json::encode(result), "get_my_commit_author");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_my_commit_author");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_my_commit_author");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_my_commit_author");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_my_commit_author");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_my_commit_author");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "get_my_commit_author");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_my_commit_author");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_my_commit_author");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/my\\-commit\\-author$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::MyCommitAuthorChoice choice{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      choice = contract_json::decode<holder::contract::MyCommitAuthorChoice>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "set_my_commit_author");
    }
    try {
      auto result = holder::contract::set_my_commit_author(context, std::move(project_id), choice);
      return success(200, contract_json::encode(result), "set_my_commit_author");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "set_my_commit_author");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "set_my_commit_author");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "set_my_commit_author");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "set_my_commit_author");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "set_my_commit_author");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "set_my_commit_author");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "set_my_commit_author");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "set_my_commit_author");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "set_my_commit_author");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "create_identity");
    }
    try {
      auto result = holder::contract::create_identity(context, std::move(project_id));
      return success(200, contract_json::encode(result), "create_identity");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "create_identity");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "create_identity");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "create_identity");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "create_identity");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "create_identity");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "create_identity");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "create_identity");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "create_identity");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::optional<std::string> name{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"name", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_name = query_values.find("name");
      if (query_name != query_values.end()) {
        const auto& text = query_name->second;
        name = contract_json::check_text(text, "name", 0, std::numeric_limits<std::size_t>::max());
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identities");
    }
    try {
      auto result = holder::contract::list_identities(
          context,
          std::move(project_id),
          std::move(name),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_identities");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_identities");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_identities");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_identities");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_identities");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_identities");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identities");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_identities");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/claims$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::NewClaim claim{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      claim = contract_json::decode<holder::contract::NewClaim>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "add_claim");
    }
    try {
      auto result = holder::contract::add_claim(context, std::move(project_id), claim);
      return success(200, contract_json::encode(result), "add_claim");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "add_claim");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "add_claim");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "add_claim");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "add_claim");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "add_claim");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "add_claim");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "add_claim");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "add_claim");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/claims$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::ListClaimsObjectType object_type{};
    std::string object_id{};
    holder::contract::ListClaimsScope scope{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"object_type", "object_id", "scope", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_object_type = query_values.find("object_type");
      if (query_object_type != query_values.end()) {
        const auto& text = query_object_type->second;
        if (text == "identity")
          object_type = holder::contract::ListClaimsObjectType::Identity;
        else if (text == "card")
          object_type = holder::contract::ListClaimsObjectType::Card;
        else if (text == "resource")
          object_type = holder::contract::ListClaimsObjectType::Resource;
        else if (text == "claim")
          object_type = holder::contract::ListClaimsObjectType::Claim;
        else
          throw std::invalid_argument("object_type must be one of identity, card, resource, claim");
      } else {
        throw std::invalid_argument("the query parameter object_type is required");
      }
      const auto query_object_id = query_values.find("object_id");
      if (query_object_id != query_values.end()) {
        const auto& text = query_object_id->second;
        object_id = contract_json::check_text(
            text,
            "object_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter object_id is required");
      }
      const auto query_scope = query_values.find("scope");
      if (query_scope != query_values.end()) {
        const auto& text = query_scope->second;
        if (text == "about")
          scope = holder::contract::ListClaimsScope::About;
        else if (text == "incoming")
          scope = holder::contract::ListClaimsScope::Incoming;
        else if (text == "relationships")
          scope = holder::contract::ListClaimsScope::Relationships;
        else
          throw std::invalid_argument("scope must be one of about, incoming, relationships");
      } else {
        scope = holder::contract::ListClaimsScope::About;
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_claims");
    }
    try {
      auto result = holder::contract::list_claims(
          context,
          std::move(project_id),
          object_type,
          std::move(object_id),
          scope,
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_claims");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_claims");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_claims");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_claims");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_claims");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_claims");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_claims");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_claims");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            200
        );
      } else {
        limit = 50;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_authors");
    }
    try {
      auto result = holder::contract::list_git_authors(
          context,
          std::move(project_id),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_git_authors");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_git_authors");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_git_authors");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_git_authors");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_git_authors");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_git_authors");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "list_git_authors");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_authors");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_git_authors");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-contributors$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            200
        );
      } else {
        limit = 200;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_contributors");
    }
    try {
      auto result = holder::contract::list_git_contributors(
          context,
          std::move(project_id),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_git_contributors");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_git_contributors");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_git_contributors");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_git_contributors");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_git_contributors");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_git_contributors");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "list_git_contributors");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_contributors");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_git_contributors");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/contributor\\-accounts$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    long long as_of{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"as_of", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_as_of = query_values.find("as_of");
      if (query_as_of != query_values.end()) {
        const auto& text = query_as_of->second;
        as_of = decode_integer<long long>(text, "as_of");
      } else {
        throw std::invalid_argument("the query parameter as_of is required");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_contributor_accounts");
    }
    try {
      auto result = holder::contract::list_contributor_accounts(
          context,
          std::move(project_id),
          as_of,
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_contributor_accounts");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_contributor_accounts");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_contributor_accounts");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_contributor_accounts");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_contributor_accounts");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_contributor_accounts");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_contributor_accounts");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_contributor_accounts");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/milestones/days$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string first_day{};
    std::string last_day{};
    std::optional<std::string> role{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"first_day", "last_day", "role"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_first_day = query_values.find("first_day");
      if (query_first_day != query_values.end()) {
        const auto& text = query_first_day->second;
        first_day = contract_json::check_text(text, "first_day", 10, 10);
      } else {
        throw std::invalid_argument("the query parameter first_day is required");
      }
      const auto query_last_day = query_values.find("last_day");
      if (query_last_day != query_values.end()) {
        const auto& text = query_last_day->second;
        last_day = contract_json::check_text(text, "last_day", 10, 10);
      } else {
        throw std::invalid_argument("the query parameter last_day is required");
      }
      const auto query_role = query_values.find("role");
      if (query_role != query_values.end()) {
        const auto& text = query_role->second;
        role = contract_json::check_text(text, "role", 1, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_milestones_by_day");
    }
    try {
      auto result = holder::contract::list_milestones_by_day(
          context,
          std::move(project_id),
          std::move(first_day),
          std::move(last_day),
          std::move(role)
      );
      return success(200, contract_json::encode(result), "list_milestones_by_day");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_milestones_by_day");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_milestones_by_day");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_milestones_by_day");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_milestones_by_day");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_milestones_by_day");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_milestones_by_day");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_milestones_by_day");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/milestones/instants$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    long long first_instant{};
    long long last_instant{};
    std::optional<std::string> role{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"first_instant", "last_instant", "role"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_first_instant = query_values.find("first_instant");
      if (query_first_instant != query_values.end()) {
        const auto& text = query_first_instant->second;
        first_instant = decode_integer<long long>(text, "first_instant");
      } else {
        throw std::invalid_argument("the query parameter first_instant is required");
      }
      const auto query_last_instant = query_values.find("last_instant");
      if (query_last_instant != query_values.end()) {
        const auto& text = query_last_instant->second;
        last_instant = decode_integer<long long>(text, "last_instant");
      } else {
        throw std::invalid_argument("the query parameter last_instant is required");
      }
      const auto query_role = query_values.find("role");
      if (query_role != query_values.end()) {
        const auto& text = query_role->second;
        role = contract_json::check_text(text, "role", 1, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_milestones_by_instant");
    }
    try {
      auto result = holder::contract::list_milestones_by_instant(
          context,
          std::move(project_id),
          first_instant,
          last_instant,
          std::move(role)
      );
      return success(200, contract_json::encode(result), "list_milestones_by_instant");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_milestones_by_instant");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_milestones_by_instant");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_milestones_by_instant");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_milestones_by_instant");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_milestones_by_instant");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_milestones_by_instant");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_milestones_by_instant");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-token/export$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::RecoveryTokenExportRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      request = contract_json::decode<holder::contract::RecoveryTokenExportRequest>(decode_body(body
      ));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "export_project_recovery_token");
    }
    try {
      auto result =
          holder::contract::export_project_recovery_token(context, std::move(project_id), request);
      return success(200, contract_json::encode(result), "export_project_recovery_token");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "export_project_recovery_token");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "export_project_recovery_token");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "export_project_recovery_token");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "export_project_recovery_token");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "export_project_recovery_token");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "export_project_recovery_token");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "export_project_recovery_token");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-token/import$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::RecoveryTokenImportRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      request = contract_json::decode<holder::contract::RecoveryTokenImportRequest>(decode_body(body
      ));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "import_project_recovery_token");
    }
    try {
      auto result =
          holder::contract::import_project_recovery_token(context, std::move(project_id), request);
      return success(200, contract_json::encode(result), "import_project_recovery_token");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "import_project_recovery_token");
    } catch (const holder::contract::RecoveryTokenInvalid& error) {
      return failure(400, "recovery_token_invalid", error.what(), "import_project_recovery_token");
    } catch (const holder::contract::RecoveryTokenFromAnotherVersion& error) {
      return failure(
          400,
          "recovery_token_from_another_version",
          error.what(),
          "import_project_recovery_token"
      );
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "import_project_recovery_token");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "import_project_recovery_token");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "import_project_recovery_token");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "import_project_recovery_token");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "import_project_recovery_token");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/sync\\-status$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project_sync_state");
    }
    try {
      auto result = holder::contract::get_project_sync_state(context, std::move(project_id));
      return success(200, contract_json::encode(result), "get_project_sync_state");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_project_sync_state");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_project_sync_state");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_project_sync_state");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/pull$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "pull_project");
    }
    try {
      auto result = holder::contract::pull_project(context, std::move(project_id));
      return success(200, contract_json::encode(result), "pull_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "pull_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "pull_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "pull_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "pull_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "pull_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "pull_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/push$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::PushOptions options{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      options = contract_json::decode<holder::contract::PushOptions>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "push_project");
    }
    try {
      auto result = holder::contract::push_project(context, std::move(project_id), options);
      return success(200, contract_json::encode(result), "push_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "push_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "push_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "push_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "push_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "push_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "push_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/sync$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::PushOptions options{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      options = contract_json::decode<holder::contract::PushOptions>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "sync_project");
    }
    try {
      auto result = holder::contract::sync_project(context, std::move(project_id), options);
      return success(200, contract_json::encode(result), "sync_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "sync_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "sync_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "sync_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "sync_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "sync_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "sync_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/sync\\-if\\-due$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::int32_t push_interval_seconds{};
    std::int32_t pull_interval_seconds{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"push_interval_seconds", "pull_interval_seconds"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_push_interval_seconds = query_values.find("push_interval_seconds");
      if (query_push_interval_seconds != query_values.end()) {
        const auto& text = query_push_interval_seconds->second;
        push_interval_seconds = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "push_interval_seconds"),
            "push_interval_seconds",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        push_interval_seconds = 0;
      }
      const auto query_pull_interval_seconds = query_values.find("pull_interval_seconds");
      if (query_pull_interval_seconds != query_values.end()) {
        const auto& text = query_pull_interval_seconds->second;
        pull_interval_seconds = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "pull_interval_seconds"),
            "pull_interval_seconds",
            0,
            std::numeric_limits<std::int32_t>::max()
        );
      } else {
        pull_interval_seconds = 0;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "sync_project_if_due");
    }
    try {
      auto result = holder::contract::sync_project_if_due(
          context,
          std::move(project_id),
          push_interval_seconds,
          pull_interval_seconds
      );
      return success(200, contract_json::encode(result), "sync_project_if_due");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "sync_project_if_due");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "sync_project_if_due");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "sync_project_if_due");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "sync_project_if_due");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "sync_project_if_due");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "sync_project_if_due");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/clear\\-locks$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "clear_git_locks");
    }
    try {
      auto result = holder::contract::clear_git_locks(context, std::move(project_id));
      return success(200, contract_json::encode(result), "clear_git_locks");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "clear_git_locks");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "clear_git_locks");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "clear_git_locks");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "clear_git_locks");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/test\\-remote$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::RemoteTest remote{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      remote = contract_json::decode<holder::contract::RemoteTest>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "test_project_remote");
    }
    try {
      auto result = holder::contract::test_project_remote(context, std::move(project_id), remote);
      return success(200, contract_json::encode(result), "test_project_remote");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "test_project_remote");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "test_project_remote");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "test_project_remote");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/claims$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::GitAuthorConfirmation confirmation{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      confirmation = contract_json::decode<holder::contract::GitAuthorConfirmation>(decode_body(body
      ));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "confirm_git_author");
    }
    try {
      auto result =
          holder::contract::confirm_git_author(context, std::move(project_id), confirmation);
      return success(200, contract_json::encode(result), "confirm_git_author");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "confirm_git_author");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "confirm_git_author");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "confirm_git_author");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "confirm_git_author");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "confirm_git_author");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "confirm_git_author");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "confirm_git_author");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "confirm_git_author");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/review$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::GitAuthorReview review{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      review = contract_json::decode<holder::contract::GitAuthorReview>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "apply_git_author_review");
    }
    try {
      auto result =
          holder::contract::apply_git_author_review(context, std::move(project_id), review);
      return success(200, contract_json::encode(result), "apply_git_author_review");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "apply_git_author_review");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "apply_git_author_review");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "apply_git_author_review");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "apply_git_author_review");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "apply_git_author_review");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "apply_git_author_review");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "apply_git_author_review");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "apply_git_author_review");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "apply_git_author_review");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/claims$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::optional<std::string> identity_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"identity_id", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_identity_id = query_values.find("identity_id");
      if (query_identity_id != query_values.end()) {
        const auto& text = query_identity_id->second;
        identity_id = contract_json::check_text(
            text,
            "identity_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_author_claims");
    }
    try {
      auto result = holder::contract::list_git_author_claims(
          context,
          std::move(project_id),
          std::move(identity_id),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_git_author_claims");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_git_author_claims");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_git_author_claims");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_git_author_claims");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_git_author_claims");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_git_author_claims");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_git_author_claims");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_git_author_claims");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/resolve$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string name{};
    std::string email{};
    long long authored_at{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"name", "email", "authored_at"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_name = query_values.find("name");
      if (query_name != query_values.end()) {
        const auto& text = query_name->second;
        name = contract_json::check_text(text, "name", 0, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter name is required");
      }
      const auto query_email = query_values.find("email");
      if (query_email != query_values.end()) {
        const auto& text = query_email->second;
        email =
            contract_json::check_text(text, "email", 0, std::numeric_limits<std::size_t>::max());
      } else {
        throw std::invalid_argument("the query parameter email is required");
      }
      const auto query_authored_at = query_values.find("authored_at");
      if (query_authored_at != query_values.end()) {
        const auto& text = query_authored_at->second;
        authored_at = decode_integer<long long>(text, "authored_at");
      } else {
        throw std::invalid_argument("the query parameter authored_at is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_git_author");
    }
    try {
      auto result = holder::contract::resolve_git_author(
          context,
          std::move(project_id),
          std::move(name),
          std::move(email),
          authored_at
      );
      return success(200, contract_json::encode(result), "resolve_git_author");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "resolve_git_author");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "resolve_git_author");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "resolve_git_author");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "resolve_git_author");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "resolve_git_author");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_git_author");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "resolve_git_author");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            200
        );
      } else {
        limit = 50;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_history");
    }
    try {
      auto result = holder::contract::list_card_history(
          context,
          std::move(project_id),
          std::move(card_id),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_card_history");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_history");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "list_card_history");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(413, "history_response_too_large", error.what(), "list_card_history");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "list_card_history");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_history");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_history");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            200
        );
      } else {
        limit = 50;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_history");
    }
    try {
      auto result = holder::contract::list_resource_history(
          context,
          std::move(project_id),
          std::move(resource_id),
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_resource_history");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_resource_history");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "list_resource_history");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(413, "history_response_too_large", error.what(), "list_resource_history");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "list_resource_history");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_history");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_resource_history");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/comparison$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string copy_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      copy_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "copy_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "compare_conflict_copy");
    }
    try {
      auto result = holder::contract::compare_conflict_copy(
          context,
          std::move(project_id),
          std::move(copy_id)
      );
      return success(200, contract_json::encode(result), "compare_conflict_copy");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "compare_conflict_copy");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "compare_conflict_copy");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "compare_conflict_copy");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/resolution$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string copy_id{};
    holder::contract::ConflictResolution resolution{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      copy_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "copy_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resolution = contract_json::decode<holder::contract::ConflictResolution>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_conflict_copy");
    }
    try {
      auto result = holder::contract::resolve_conflict_copy(
          context,
          std::move(project_id),
          std::move(copy_id),
          resolution
      );
      return success(200, contract_json::encode(result), "resolve_conflict_copy");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "resolve_conflict_copy");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "resolve_conflict_copy");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "resolve_conflict_copy");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/separation$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string copy_id{};
    holder::contract::SeparateConflictCopyRequest request{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      copy_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "copy_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      request = contract_json::decode<holder::contract::SeparateConflictCopyRequest>(
          decode_body(body)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "separate_conflict_copy");
    }
    try {
      auto result = holder::contract::separate_conflict_copy(
          context,
          std::move(project_id),
          std::move(copy_id),
          request
      );
      return success(200, contract_json::encode(result), "separate_conflict_copy");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "separate_conflict_copy");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "separate_conflict_copy");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "separate_conflict_copy");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/trash$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string copy_id{};
    holder::contract::TrashConflictCopyRequest confirmation{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      copy_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "copy_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      confirmation = contract_json::decode<holder::contract::TrashConflictCopyRequest>(
          decode_body(body)
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "trash_conflict_copy");
    }
    try {
      auto result = holder::contract::trash_conflict_copy(
          context,
          std::move(project_id),
          std::move(copy_id),
          confirmation
      );
      return success(200, contract_json::encode(result), "trash_conflict_copy");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "trash_conflict_copy");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "trash_conflict_copy");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "trash_conflict_copy");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/compare$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string to_oid{};
    std::optional<std::string> from_oid{};
    holder::contract::CompareCardHistoryMode mode{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"to_oid", "from_oid", "mode"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_to_oid = query_values.find("to_oid");
      if (query_to_oid != query_values.end()) {
        const auto& text = query_to_oid->second;
        to_oid = contract_json::check_text(text, "to_oid", 8, 40);
      } else {
        throw std::invalid_argument("the query parameter to_oid is required");
      }
      const auto query_from_oid = query_values.find("from_oid");
      if (query_from_oid != query_values.end()) {
        const auto& text = query_from_oid->second;
        from_oid = contract_json::check_text(text, "from_oid", 8, 40);
      }
      const auto query_mode = query_values.find("mode");
      if (query_mode != query_values.end()) {
        const auto& text = query_mode->second;
        if (text == "since")
          mode = holder::contract::CompareCardHistoryMode::Since;
        else if (text == "change")
          mode = holder::contract::CompareCardHistoryMode::Change;
        else
          throw std::invalid_argument("mode must be one of since, change");
      } else {
        mode = holder::contract::CompareCardHistoryMode::Since;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "compare_card_history");
    }
    try {
      auto result = holder::contract::compare_card_history(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(to_oid),
          std::move(from_oid),
          mode
      );
      return success(200, contract_json::encode(result), "compare_card_history");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "compare_card_history");
    } catch (const holder::contract::RevisionAmbiguous& error) {
      return failure(409, "revision_ambiguous", error.what(), "compare_card_history");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "compare_card_history");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(413, "history_response_too_large", error.what(), "compare_card_history");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "compare_card_history");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "compare_card_history");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "compare_card_history");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/snapshot$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string oid{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"oid"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_oid = query_values.find("oid");
      if (query_oid != query_values.end()) {
        const auto& text = query_oid->second;
        oid = contract_json::check_text(text, "oid", 8, 40);
      } else {
        throw std::invalid_argument("the query parameter oid is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_history_snapshot");
    }
    try {
      auto result = holder::contract::get_card_history_snapshot(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(oid)
      );
      return success(200, contract_json::encode(result), "get_card_history_snapshot");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card_history_snapshot");
    } catch (const holder::contract::RevisionAmbiguous& error) {
      return failure(409, "revision_ambiguous", error.what(), "get_card_history_snapshot");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "get_card_history_snapshot");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(413, "history_response_too_large", error.what(), "get_card_history_snapshot");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "get_card_history_snapshot");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_history_snapshot");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card_history_snapshot");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/restore$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string oid{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"oid"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_oid = query_values.find("oid");
      if (query_oid != query_values.end()) {
        const auto& text = query_oid->second;
        oid = contract_json::check_text(text, "oid", 8, 40);
      } else {
        throw std::invalid_argument("the query parameter oid is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_card_history_snapshot");
    }
    try {
      auto result = holder::contract::restore_card_history_snapshot(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(oid)
      );
      return success(200, contract_json::encode(result), "restore_card_history_snapshot");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::RevisionAmbiguous& error) {
      return failure(409, "revision_ambiguous", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "restore_card_history_snapshot");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_card_history_snapshot");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "restore_card_history_snapshot");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)/snapshot$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    std::string oid{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"oid"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_oid = query_values.find("oid");
      if (query_oid != query_values.end()) {
        const auto& text = query_oid->second;
        oid = contract_json::check_text(text, "oid", 8, 40);
      } else {
        throw std::invalid_argument("the query parameter oid is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_resource_history_snapshot");
    }
    try {
      auto result = holder::contract::get_resource_history_snapshot(
          context,
          std::move(project_id),
          std::move(resource_id),
          std::move(oid)
      );
      return success(200, contract_json::encode(result), "get_resource_history_snapshot");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_resource_history_snapshot");
    } catch (const holder::contract::RevisionAmbiguous& error) {
      return failure(409, "revision_ambiguous", error.what(), "get_resource_history_snapshot");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(409, "history_key_unavailable", error.what(), "get_resource_history_snapshot");
    } catch (const holder::contract::HistoryResponseTooLarge& error) {
      return failure(
          413,
          "history_response_too_large",
          error.what(),
          "get_resource_history_snapshot"
      );
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "get_resource_history_snapshot");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_resource_history_snapshot");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_resource_history_snapshot");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)/restore$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    std::string oid{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"oid"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_oid = query_values.find("oid");
      if (query_oid != query_values.end()) {
        const auto& text = query_oid->second;
        oid = contract_json::check_text(text, "oid", 8, 40);
      } else {
        throw std::invalid_argument("the query parameter oid is required");
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_resource_history_snapshot");
    }
    try {
      auto result = holder::contract::restore_resource_history_snapshot(
          context,
          std::move(project_id),
          std::move(resource_id),
          std::move(oid)
      );
      return success(200, contract_json::encode(result), "restore_resource_history_snapshot");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "restore_resource_history_snapshot");
    } catch (const holder::contract::RevisionAmbiguous& error) {
      return failure(409, "revision_ambiguous", error.what(), "restore_resource_history_snapshot");
    } catch (const holder::contract::HistoryKeyUnavailable& error) {
      return failure(
          409,
          "history_key_unavailable",
          error.what(),
          "restore_resource_history_snapshot"
      );
    } catch (const holder::contract::HistoryUnavailable& error) {
      return failure(503, "history_unavailable", error.what(), "restore_resource_history_snapshot");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "restore_resource_history_snapshot");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_resource_history_snapshot");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "restore_resource_history_snapshot");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card");
    }
    try {
      auto result = holder::contract::get_card(context, std::move(project_id), std::move(card_id));
      return success(200, contract_json::encode(result), "get_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::CardUpdate update{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      update = contract_json::decode<holder::contract::CardUpdate>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_card");
    }
    try {
      auto result =
          holder::contract::update_card(context, std::move(project_id), std::move(card_id), update);
      return success(200, contract_json::encode(result), "update_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_card");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "update_card");
    } catch (const holder::contract::InvalidMove& error) {
      return failure(422, "invalid_move", error.what(), "update_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "update_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "update_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "update_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::TrashCardChildren children{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"children"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_children = query_values.find("children");
      if (query_children != query_values.end()) {
        const auto& text = query_children->second;
        if (text == "promote")
          children = holder::contract::TrashCardChildren::Promote;
        else if (text == "trash_subtree")
          children = holder::contract::TrashCardChildren::TrashSubtree;
        else
          throw std::invalid_argument("children must be one of promote, trash_subtree");
      } else {
        children = holder::contract::TrashCardChildren::Promote;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "trash_card");
    }
    try {
      auto result = holder::contract::trash_card(
          context,
          std::move(project_id),
          std::move(card_id),
          children
      );
      return success(200, contract_json::encode(result), "trash_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "trash_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "trash_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "trash_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "trash_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "trash_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "trash_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "trash_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_resource");
    }
    try {
      auto result =
          holder::contract::get_resource(context, std::move(project_id), std::move(resource_id));
      return success(200, contract_json::encode(result), "get_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    holder::contract::ResourceUpdate update{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      update = contract_json::decode<holder::contract::ResourceUpdate>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_resource");
    }
    try {
      auto result = holder::contract::update_resource(
          context,
          std::move(project_id),
          std::move(resource_id),
          update
      );
      return success(200, contract_json::encode(result), "update_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_resource");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "update_resource");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "update_resource");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "update_resource");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_resource");
    }
    try {
      auto result =
          holder::contract::delete_resource(context, std::move(project_id), std::move(resource_id));
      return success(200, contract_json::encode(result), "delete_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "delete_resource");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "delete_resource");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "delete_resource");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "delete_resource");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "delete_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "delete_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/translations/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_translation");
    }
    try {
      auto result =
          holder::contract::get_translation(context, std::move(project_id), std::move(resource_id));
      return success(200, contract_json::encode(result), "get_translation");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_translation");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_translation");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_translation");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_translation");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity");
    }
    try {
      auto result =
          holder::contract::get_identity(context, std::move(project_id), std::move(identity_id));
      return success(200, contract_json::encode(result), "get_identity");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_identity");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_identity");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_identity");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_identity");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_identity");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_identity");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string claim_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      claim_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "claim_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_claim");
    }
    try {
      auto result =
          holder::contract::get_claim(context, std::move(project_id), std::move(claim_id));
      return success(200, contract_json::encode(result), "get_claim");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_claim");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_claim");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_claim");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_claim");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_claim");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_claim");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_claim");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/metadata$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_metadata");
    }
    try {
      auto result =
          holder::contract::get_card_metadata(context, std::move(project_id), std::move(card_id));
      return success(200, contract_json::encode(result), "get_card_metadata");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card_metadata");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_metadata");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card_metadata");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/breadcrumbs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_breadcrumbs");
    }
    try {
      auto result = holder::contract::get_card_breadcrumbs(
          context,
          std::move(project_id),
          std::move(card_id)
      );
      return success(200, contract_json::encode(result), "get_card_breadcrumbs");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card_breadcrumbs");
    } catch (const holder::contract::HierarchyInvalid& error) {
      return failure(409, "hierarchy_invalid", error.what(), "get_card_breadcrumbs");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_breadcrumbs");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card_breadcrumbs");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/neighbours$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_neighbours");
    }
    try {
      auto result =
          holder::contract::get_card_neighbours(context, std::move(project_id), std::move(card_id));
      return success(200, contract_json::encode(result), "get_card_neighbours");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_card_neighbours");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_card_neighbours");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_card_neighbours");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/keep\\-both$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::CardVersionToKeep version{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      version = contract_json::decode<holder::contract::CardVersionToKeep>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "keep_both_card_versions");
    }
    try {
      auto result = holder::contract::keep_both_card_versions(
          context,
          std::move(project_id),
          std::move(card_id),
          version
      );
      return success(200, contract_json::encode(result), "keep_both_card_versions");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "keep_both_card_versions");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "keep_both_card_versions");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "keep_both_card_versions");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/restore$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_card");
    }
    try {
      auto result =
          holder::contract::restore_card(context, std::move(project_id), std::move(card_id));
      return success(200, contract_json::encode(result), "restore_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "restore_card");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "restore_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "restore_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "restore_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "restore_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "restore_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "restore_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "restore_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/move$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::CardMove move{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      move = contract_json::decode<holder::contract::CardMove>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "move_card");
    }
    try {
      auto result =
          holder::contract::move_card(context, std::move(project_id), std::move(card_id), move);
      return success(200, contract_json::encode(result), "move_card");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "move_card");
    } catch (const holder::contract::InvalidMove& error) {
      return failure(422, "invalid_move", error.what(), "move_card");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "move_card");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "move_card");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "move_card");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "move_card");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "move_card");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "move_card");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/move\\-to\\-project$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::CardMoveToProject destination{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      destination = contract_json::decode<holder::contract::CardMoveToProject>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "move_card_to_project");
    }
    try {
      auto result = holder::contract::move_card_to_project(
          context,
          std::move(project_id),
          std::move(card_id),
          destination
      );
      return success(200, contract_json::encode(result), "move_card_to_project");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "move_card_to_project");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "move_card_to_project");
    } catch (const holder::contract::InvalidMove& error) {
      return failure(422, "invalid_move", error.what(), "move_card_to_project");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "move_card_to_project");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "move_card_to_project");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "move_card_to_project");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "move_card_to_project");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "move_card_to_project");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "move_card_to_project");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/links$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    bool include_deleted{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"include_deleted"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_include_deleted = query_values.find("include_deleted");
      if (query_include_deleted != query_values.end()) {
        const auto& text = query_include_deleted->second;
        include_deleted = decode_bool(text, "include_deleted");
      } else {
        include_deleted = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_links");
    }
    try {
      auto result = holder::contract::list_card_links(
          context,
          std::move(project_id),
          std::move(card_id),
          include_deleted
      );
      return success(200, contract_json::encode(result), "list_card_links");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_links");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_links");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_links");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/backlinks$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::ListCardBacklinksScope scope{};
    bool include_deleted{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"scope", "include_deleted"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_scope = query_values.find("scope");
      if (query_scope != query_values.end()) {
        const auto& text = query_scope->second;
        if (text == "local")
          scope = holder::contract::ListCardBacklinksScope::Local;
        else if (text == "external")
          scope = holder::contract::ListCardBacklinksScope::External;
        else if (text == "all_available")
          scope = holder::contract::ListCardBacklinksScope::AllAvailable;
        else
          throw std::invalid_argument("scope must be one of local, external, all_available");
      } else {
        scope = holder::contract::ListCardBacklinksScope::Local;
      }
      const auto query_include_deleted = query_values.find("include_deleted");
      if (query_include_deleted != query_values.end()) {
        const auto& text = query_include_deleted->second;
        include_deleted = decode_bool(text, "include_deleted");
      } else {
        include_deleted = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_backlinks");
    }
    try {
      auto result = holder::contract::list_card_backlinks(
          context,
          std::move(project_id),
          std::move(card_id),
          scope,
          include_deleted
      );
      return success(200, contract_json::encode(result), "list_card_backlinks");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_backlinks");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_backlinks");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_backlinks");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/links$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::NewLink link{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      link = contract_json::decode<holder::contract::NewLink>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_link");
    }
    try {
      auto result =
          holder::contract::add_card_link(context, std::move(project_id), std::move(card_id), link);
      return success(200, contract_json::encode(result), "add_card_link");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "add_card_link");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "add_card_link");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "add_card_link");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "add_card_link");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "add_card_link");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_link");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "add_card_link");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/links$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::RemoveCardLinkTargetType target_type{};
    std::string target_id{};
    std::string kind{};
    std::optional<std::string> target_project_id{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"target_type", "target_id", "kind", "target_project_id"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_target_type = query_values.find("target_type");
      if (query_target_type != query_values.end()) {
        const auto& text = query_target_type->second;
        if (text == "card")
          target_type = holder::contract::RemoveCardLinkTargetType::Card;
        else if (text == "ai_message")
          target_type = holder::contract::RemoveCardLinkTargetType::AiMessage;
        else if (text == "ai_thread")
          target_type = holder::contract::RemoveCardLinkTargetType::AiThread;
        else if (text == "resource")
          target_type = holder::contract::RemoveCardLinkTargetType::Resource;
        else if (text == "identity")
          target_type = holder::contract::RemoveCardLinkTargetType::Identity;
        else
          throw std::invalid_argument(
              "target_type must be one of card, ai_message, ai_thread, resource, identity"
          );
      } else {
        throw std::invalid_argument("the query parameter target_type is required");
      }
      const auto query_target_id = query_values.find("target_id");
      if (query_target_id != query_values.end()) {
        const auto& text = query_target_id->second;
        target_id = contract_json::check_text(
            text,
            "target_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      } else {
        throw std::invalid_argument("the query parameter target_id is required");
      }
      const auto query_kind = query_values.find("kind");
      if (query_kind != query_values.end()) {
        const auto& text = query_kind->second;
        kind = contract_json::check_text(text, "kind", 1, std::numeric_limits<std::size_t>::max());
      } else {
        kind = "ref";
      }
      const auto query_target_project_id = query_values.find("target_project_id");
      if (query_target_project_id != query_values.end()) {
        const auto& text = query_target_project_id->second;
        target_project_id = contract_json::check_text(
            text,
            "target_project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_link");
    }
    try {
      auto result = holder::contract::remove_card_link(
          context,
          std::move(project_id),
          std::move(card_id),
          target_type,
          std::move(target_id),
          std::move(kind),
          std::move(target_project_id)
      );
      return success(200, contract_json::encode(result), "remove_card_link");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "remove_card_link");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "remove_card_link");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "remove_card_link");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "remove_card_link");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "remove_card_link");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_link");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "remove_card_link");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_milestones");
    }
    try {
      auto result = holder::contract::list_card_milestones(
          context,
          std::move(project_id),
          std::move(card_id)
      );
      return success(200, contract_json::encode(result), "list_card_milestones");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_milestones");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_milestones");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_milestones");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    holder::contract::NewMilestone milestone{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      milestone = contract_json::decode<holder::contract::NewMilestone>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_milestone");
    }
    try {
      auto result = holder::contract::add_card_milestone(
          context,
          std::move(project_id),
          std::move(card_id),
          milestone
      );
      return success(201, contract_json::encode(result), "add_card_milestone");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "add_card_milestone");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "add_card_milestone");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "add_card_milestone");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "add_card_milestone");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "add_card_milestone");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_milestone");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "add_card_milestone");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/milestones$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    holder::contract::ListIdentityMilestonesRole role{};
    std::optional<std::string> counterpart_id{};
    holder::contract::ListIdentityMilestonesOutcome outcome{};
    std::optional<std::string> kind{};
    std::optional<std::string> date_role{};
    std::optional<std::string> first_day{};
    std::optional<std::string> last_day{};
    std::optional<long long> first_instant{};
    std::optional<long long> last_instant{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(
          query_values,
          {"role",
           "counterpart_id",
           "outcome",
           "kind",
           "date_role",
           "first_day",
           "last_day",
           "first_instant",
           "last_instant",
           "limit",
           "cursor"}
      );
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_role = query_values.find("role");
      if (query_role != query_values.end()) {
        const auto& text = query_role->second;
        if (text == "any")
          role = holder::contract::ListIdentityMilestonesRole::Any;
        else if (text == "participant")
          role = holder::contract::ListIdentityMilestonesRole::Participant;
        else if (text == "responsible")
          role = holder::contract::ListIdentityMilestonesRole::Responsible;
        else if (text == "promised_to")
          role = holder::contract::ListIdentityMilestonesRole::PromisedTo;
        else
          throw std::invalid_argument(
              "role must be one of any, participant, responsible, promised_to"
          );
      } else {
        role = holder::contract::ListIdentityMilestonesRole::Any;
      }
      const auto query_counterpart_id = query_values.find("counterpart_id");
      if (query_counterpart_id != query_values.end()) {
        const auto& text = query_counterpart_id->second;
        counterpart_id = contract_json::check_text(
            text,
            "counterpart_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
      const auto query_outcome = query_values.find("outcome");
      if (query_outcome != query_values.end()) {
        const auto& text = query_outcome->second;
        if (text == "any")
          outcome = holder::contract::ListIdentityMilestonesOutcome::Any;
        else if (text == "outstanding")
          outcome = holder::contract::ListIdentityMilestonesOutcome::Outstanding;
        else if (text == "completed")
          outcome = holder::contract::ListIdentityMilestonesOutcome::Completed;
        else if (text == "cancelled")
          outcome = holder::contract::ListIdentityMilestonesOutcome::Cancelled;
        else if (text == "skipped")
          outcome = holder::contract::ListIdentityMilestonesOutcome::Skipped;
        else
          throw std::invalid_argument(
              "outcome must be one of any, outstanding, completed, cancelled, skipped"
          );
      } else {
        outcome = holder::contract::ListIdentityMilestonesOutcome::Any;
      }
      const auto query_kind = query_values.find("kind");
      if (query_kind != query_values.end()) {
        const auto& text = query_kind->second;
        kind = contract_json::check_text(text, "kind", 1, std::numeric_limits<std::size_t>::max());
      }
      const auto query_date_role = query_values.find("date_role");
      if (query_date_role != query_values.end()) {
        const auto& text = query_date_role->second;
        date_role = contract_json::check_text(
            text,
            "date_role",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
      const auto query_first_day = query_values.find("first_day");
      if (query_first_day != query_values.end()) {
        const auto& text = query_first_day->second;
        first_day = contract_json::check_text(text, "first_day", 10, 10);
      }
      const auto query_last_day = query_values.find("last_day");
      if (query_last_day != query_values.end()) {
        const auto& text = query_last_day->second;
        last_day = contract_json::check_text(text, "last_day", 10, 10);
      }
      const auto query_first_instant = query_values.find("first_instant");
      if (query_first_instant != query_values.end()) {
        const auto& text = query_first_instant->second;
        first_instant = decode_integer<long long>(text, "first_instant");
      }
      const auto query_last_instant = query_values.find("last_instant");
      if (query_last_instant != query_values.end()) {
        const auto& text = query_last_instant->second;
        last_instant = decode_integer<long long>(text, "last_instant");
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_milestones");
    }
    try {
      auto result = holder::contract::list_identity_milestones(
          context,
          std::move(project_id),
          std::move(identity_id),
          role,
          std::move(counterpart_id),
          outcome,
          std::move(kind),
          std::move(date_role),
          std::move(first_day),
          std::move(last_day),
          first_instant,
          last_instant,
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_identity_milestones");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_identity_milestones");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_identity_milestones");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_identity_milestones");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_identity_milestones");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_identity_milestones");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_milestones");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_identity_milestones");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)/backlinks$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    bool include_deleted{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"include_deleted"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_include_deleted = query_values.find("include_deleted");
      if (query_include_deleted != query_values.end()) {
        const auto& text = query_include_deleted->second;
        include_deleted = decode_bool(text, "include_deleted");
      } else {
        include_deleted = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_backlinks");
    }
    try {
      auto result = holder::contract::list_resource_backlinks(
          context,
          std::move(project_id),
          std::move(resource_id),
          include_deleted
      );
      return success(200, contract_json::encode(result), "list_resource_backlinks");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_resource_backlinks");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_backlinks");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_resource_backlinks");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/resources$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_resources");
    }
    try {
      auto result =
          holder::contract::list_card_resources(context, std::move(project_id), std::move(card_id));
      return success(200, contract_json::encode(result), "list_card_resources");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_resources");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_resources");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_resources");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/attachments$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_attachments");
    }
    try {
      auto result = holder::contract::list_card_attachments(
          context,
          std::move(project_id),
          std::move(card_id)
      );
      return success(200, contract_json::encode(result), "list_card_attachments");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_card_attachments");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_card_attachments");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_card_attachments");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_card_attachments");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_card_attachments");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_card_attachments");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/extractions/([^/]+)/ocr$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_extraction_ocr");
    }
    try {
      auto result = holder::contract::get_extraction_ocr(
          context,
          std::move(project_id),
          std::move(resource_id)
      );
      return success(200, contract_json::encode(result), "get_extraction_ocr");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_extraction_ocr");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_extraction_ocr");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_extraction_ocr");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_extraction_ocr");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/briefing$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    std::string since{};
    std::string as_of{};
    std::string until{};
    std::optional<std::string> viewer_id{};
    std::int32_t limit{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"since", "as_of", "until", "viewer_id", "limit"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_since = query_values.find("since");
      if (query_since != query_values.end()) {
        const auto& text = query_since->second;
        since = contract_json::check_text(text, "since", 20, 25);
      } else {
        throw std::invalid_argument("the query parameter since is required");
      }
      const auto query_as_of = query_values.find("as_of");
      if (query_as_of != query_values.end()) {
        const auto& text = query_as_of->second;
        as_of = contract_json::check_text(text, "as_of", 20, 25);
      } else {
        throw std::invalid_argument("the query parameter as_of is required");
      }
      const auto query_until = query_values.find("until");
      if (query_until != query_values.end()) {
        const auto& text = query_until->second;
        until = contract_json::check_text(text, "until", 20, 25);
      } else {
        throw std::invalid_argument("the query parameter until is required");
      }
      const auto query_viewer_id = query_values.find("viewer_id");
      if (query_viewer_id != query_values.end()) {
        const auto& text = query_viewer_id->second;
        viewer_id = contract_json::check_text(
            text,
            "viewer_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            20
        );
      } else {
        limit = 5;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity_briefing");
    }
    try {
      auto result = holder::contract::get_identity_briefing(
          context,
          std::move(project_id),
          std::move(identity_id),
          std::move(since),
          std::move(as_of),
          std::move(until),
          std::move(viewer_id),
          limit
      );
      return success(200, contract_json::encode(result), "get_identity_briefing");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_identity_briefing");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_identity_briefing");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_identity_briefing");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_identity_briefing");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_identity_briefing");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity_briefing");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_identity_briefing");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/backlinks$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    bool include_deleted{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"include_deleted"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_include_deleted = query_values.find("include_deleted");
      if (query_include_deleted != query_values.end()) {
        const auto& text = query_include_deleted->second;
        include_deleted = decode_bool(text, "include_deleted");
      } else {
        include_deleted = false;
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_backlinks");
    }
    try {
      auto result = holder::contract::list_identity_backlinks(
          context,
          std::move(project_id),
          std::move(identity_id),
          include_deleted
      );
      return success(200, contract_json::encode(result), "list_identity_backlinks");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_identity_backlinks");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_identity_backlinks");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_identity_backlinks");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_identity_backlinks");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_identity_backlinks");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_backlinks");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_identity_backlinks");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/preferred\\-name$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    holder::contract::PreferredName choice{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      choice = contract_json::decode<holder::contract::PreferredName>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "set_preferred_name");
    }
    try {
      auto result = holder::contract::set_preferred_name(
          context,
          std::move(project_id),
          std::move(identity_id),
          choice
      );
      return success(200, contract_json::encode(result), "set_preferred_name");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "set_preferred_name");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "set_preferred_name");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "set_preferred_name");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "set_preferred_name");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "set_preferred_name");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "set_preferred_name");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "set_preferred_name");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "set_preferred_name");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/matches$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    holder::contract::IdentityMatchProposal proposal{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      proposal = contract_json::decode<holder::contract::IdentityMatchProposal>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "propose_identity_match");
    }
    try {
      auto result = holder::contract::propose_identity_match(
          context,
          std::move(project_id),
          std::move(identity_id),
          proposal
      );
      return success(200, contract_json::encode(result), "propose_identity_match");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "propose_identity_match");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "propose_identity_match");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "propose_identity_match");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "propose_identity_match");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "propose_identity_match");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "propose_identity_match");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "propose_identity_match");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "propose_identity_match");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)/decision$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string claim_id{};
    holder::contract::IdentityMatchReview review{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      claim_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "claim_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      review = contract_json::decode<holder::contract::IdentityMatchReview>(decode_body(body));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "decide_identity_match");
    }
    try {
      auto result = holder::contract::decide_identity_match(
          context,
          std::move(project_id),
          std::move(claim_id),
          review
      );
      return success(200, contract_json::encode(result), "decide_identity_match");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "decide_identity_match");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "decide_identity_match");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "decide_identity_match");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "decide_identity_match");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "decide_identity_match");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "decide_identity_match");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "decide_identity_match");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "decide_identity_match");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/group$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity_group");
    }
    try {
      auto result = holder::contract::get_identity_group(
          context,
          std::move(project_id),
          std::move(identity_id)
      );
      return success(200, contract_json::encode(result), "get_identity_group");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "get_identity_group");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "get_identity_group");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "get_identity_group");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "get_identity_group");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "get_identity_group");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "get_identity_group");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "get_identity_group");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)/attributions$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    holder::contract::NewResourceAttribution attribution{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      attribution = contract_json::decode<holder::contract::NewResourceAttribution>(decode_body(body
      ));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "add_resource_attribution");
    }
    try {
      auto result = holder::contract::add_resource_attribution(
          context,
          std::move(project_id),
          std::move(resource_id),
          attribution
      );
      return success(200, contract_json::encode(result), "add_resource_attribution");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "add_resource_attribution");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "add_resource_attribution");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "add_resource_attribution");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "add_resource_attribution");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "add_resource_attribution");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "add_resource_attribution");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "add_resource_attribution");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "add_resource_attribution");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)/attributions$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string resource_id{};
    std::optional<holder::contract::ListResourceAttributionsRole> role{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"role", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_role = query_values.find("role");
      if (query_role != query_values.end()) {
        const auto& text = query_role->second;
        if (text == "creator")
          role = holder::contract::ListResourceAttributionsRole::Creator;
        else if (text == "sender")
          role = holder::contract::ListResourceAttributionsRole::Sender;
        else if (text == "recipient")
          role = holder::contract::ListResourceAttributionsRole::Recipient;
        else if (text == "depicted_person")
          role = holder::contract::ListResourceAttributionsRole::DepictedPerson;
        else
          throw std::invalid_argument(
              "role must be one of creator, sender, recipient, depicted_person"
          );
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_attributions");
    }
    try {
      auto result = holder::contract::list_resource_attributions(
          context,
          std::move(project_id),
          std::move(resource_id),
          role,
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_resource_attributions");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_resource_attributions");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_resource_attributions");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_resource_attributions");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_resource_attributions");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_resource_attributions");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_resource_attributions");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_resource_attributions");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/attributions$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string identity_id{};
    std::optional<holder::contract::ListIdentityAttributionsRole> role{};
    std::int32_t limit{};
    std::optional<std::string> cursor{};
    try {
      const auto query_values = decode_query(query_string);
      check_query_names(query_values, {"role", "limit", "cursor"});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      identity_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "identity_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto query_role = query_values.find("role");
      if (query_role != query_values.end()) {
        const auto& text = query_role->second;
        if (text == "creator")
          role = holder::contract::ListIdentityAttributionsRole::Creator;
        else if (text == "sender")
          role = holder::contract::ListIdentityAttributionsRole::Sender;
        else if (text == "recipient")
          role = holder::contract::ListIdentityAttributionsRole::Recipient;
        else if (text == "depicted_person")
          role = holder::contract::ListIdentityAttributionsRole::DepictedPerson;
        else
          throw std::invalid_argument(
              "role must be one of creator, sender, recipient, depicted_person"
          );
      }
      const auto query_limit = query_values.find("limit");
      if (query_limit != query_values.end()) {
        const auto& text = query_limit->second;
        limit = contract_json::check_range<std::int32_t>(
            decode_integer<std::int32_t>(text, "limit"),
            "limit",
            1,
            1000
        );
      } else {
        limit = 100;
      }
      const auto query_cursor = query_values.find("cursor");
      if (query_cursor != query_values.end()) {
        const auto& text = query_cursor->second;
        cursor =
            contract_json::check_text(text, "cursor", 0, std::numeric_limits<std::size_t>::max());
      }
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_attributions");
    }
    try {
      auto result = holder::contract::list_identity_attributions(
          context,
          std::move(project_id),
          std::move(identity_id),
          role,
          limit,
          std::move(cursor)
      );
      return success(200, contract_json::encode(result), "list_identity_attributions");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "list_identity_attributions");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "list_identity_attributions");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "list_identity_attributions");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "list_identity_attributions");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "list_identity_attributions");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "list_identity_attributions");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "list_identity_attributions");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)/withdraw$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string claim_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      claim_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "claim_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "withdraw_claim");
    }
    try {
      auto result =
          holder::contract::withdraw_claim(context, std::move(project_id), std::move(claim_id));
      return success(200, contract_json::encode(result), "withdraw_claim");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "withdraw_claim");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "withdraw_claim");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "withdraw_claim");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "withdraw_claim");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "withdraw_claim");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "withdraw_claim");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "withdraw_claim");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "withdraw_claim");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/tags/([^/]+)$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string tag{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      tag = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "tag",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_tag");
    }
    try {
      auto result = holder::contract::add_card_tag(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(tag)
      );
      return success(200, contract_json::encode(result), "add_card_tag");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "add_card_tag");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "add_card_tag");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "add_card_tag");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "add_card_tag");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "add_card_tag");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "add_card_tag");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "add_card_tag");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/tags/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string tag{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      tag = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "tag",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_tag");
    }
    try {
      auto result = holder::contract::remove_card_tag(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(tag)
      );
      return success(200, contract_json::encode(result), "remove_card_tag");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "remove_card_tag");
    } catch (const holder::contract::Conflict& error) {
      return failure(409, "conflict", error.what(), "remove_card_tag");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "remove_card_tag");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "remove_card_tag");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "remove_card_tag");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "remove_card_tag");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_tag");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "remove_card_tag");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string milestone_id{};
    holder::contract::MilestoneUpdate update{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      milestone_id = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "milestone_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      update = contract_json::decode<holder::contract::MilestoneUpdate>(decode_body(body, true));
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "update_card_milestone");
    }
    try {
      auto result = holder::contract::update_card_milestone(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(milestone_id),
          update
      );
      return success(200, contract_json::encode(result), "update_card_milestone");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "update_card_milestone");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "update_card_milestone");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "update_card_milestone");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "update_card_milestone");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "update_card_milestone");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "update_card_milestone");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "update_card_milestone");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string milestone_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      milestone_id = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "milestone_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_milestone");
    }
    try {
      auto result = holder::contract::remove_card_milestone(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(milestone_id)
      );
      return success(200, contract_json::encode(result), "remove_card_milestone");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "remove_card_milestone");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "remove_card_milestone");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "remove_card_milestone");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "remove_card_milestone");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "remove_card_milestone");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "remove_card_milestone");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "remove_card_milestone");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/resources/([^/]+)$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "attach_card_resource");
    }
    try {
      auto result = holder::contract::attach_card_resource(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(resource_id)
      );
      return success(200, contract_json::encode(result), "attach_card_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "attach_card_resource");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "attach_card_resource");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "attach_card_resource");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "attach_card_resource");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "attach_card_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "attach_card_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "attach_card_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/resources/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    std::string card_id{};
    std::string resource_id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      card_id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "card_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      resource_id = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "detach_card_resource");
    }
    try {
      auto result = holder::contract::detach_card_resource(
          context,
          std::move(project_id),
          std::move(card_id),
          std::move(resource_id)
      );
      return success(200, contract_json::encode(result), "detach_card_resource");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "detach_card_resource");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "detach_card_resource");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "detach_card_resource");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "detach_card_resource");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "detach_card_resource");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "detach_card_resource");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "detach_card_resource");
    }
  }
  if (static const std::regex route("^/projects/([^/]+)/trash/([^/]+)/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    std::string project_id{};
    holder::contract::DeleteProjectTrashItemType type{};
    std::string id{};
    try {
      check_query_names(decode_query(query_string), {});
      project_id = contract_json::check_text(
          decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto type_text = decode_uri_component(match[2].str(), false);
      if (type_text == "card")
        type = holder::contract::DeleteProjectTrashItemType::Card;
      else if (type_text == "ai_message")
        type = holder::contract::DeleteProjectTrashItemType::AiMessage;
      else
        throw std::invalid_argument("type must be one of card, ai_message");
      id = contract_json::check_text(
          decode_uri_component(match[3].str(), false),
          "id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_project_trash_item");
    }
    try {
      auto result = holder::contract::delete_project_trash_item(
          context,
          std::move(project_id),
          type,
          std::move(id)
      );
      return success(200, contract_json::encode(result), "delete_project_trash_item");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::NotTrashed& error) {
      return failure(409, "not_trashed", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "delete_project_trash_item");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_project_trash_item");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "delete_project_trash_item");
    }
  }
  if (static const std::regex route("^/trash/([^/]+)/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    holder::contract::DeleteTrashItemType type{};
    std::string id{};
    try {
      check_query_names(decode_query(query_string), {});
      const auto type_text = decode_uri_component(match[1].str(), false);
      if (type_text == "card")
        type = holder::contract::DeleteTrashItemType::Card;
      else if (type_text == "ai_message")
        type = holder::contract::DeleteTrashItemType::AiMessage;
      else
        throw std::invalid_argument("type must be one of card, ai_message");
      id = contract_json::check_text(
          decode_uri_component(match[2].str(), false),
          "id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    } catch (const std::invalid_argument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_trash_item");
    }
    try {
      auto result = holder::contract::delete_trash_item(context, type, std::move(id));
      return success(200, contract_json::encode(result), "delete_trash_item");
    } catch (const holder::contract::NotFound& error) {
      return failure(404, "not_found", error.what(), "delete_trash_item");
    } catch (const holder::contract::NotTrashed& error) {
      return failure(409, "not_trashed", error.what(), "delete_trash_item");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, "keyring_unavailable", error.what(), "delete_trash_item");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, "key_missing", error.what(), "delete_trash_item");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, "data_corrupted", error.what(), "delete_trash_item");
    } catch (const holder::contract::RepositoryLocked& error) {
      return failure(409, "repository_locked", error.what(), "delete_trash_item");
    } catch (const holder::contract::InvalidArgument& error) {
      return failure(400, "invalid_argument", error.what(), "delete_trash_item");
    } catch (const std::exception& error) {
      return failure(500, "internal_error", error.what(), "delete_trash_item");
    }
  }
  return std::nullopt;
}

// The methods dispatch answers on this path, for a 405's Allow header.
inline std::set<std::string_view> allowed_methods(const std::string& path) {
  const auto route_path = path.substr(0, path.find('?'));
  std::set<std::string_view> methods;
  if (static const std::regex route("^/locations$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/link\\-kinds$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/imports$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ocr\\-packs$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/translation\\-packs$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/project\\-activity$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/missing\\-projects$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/rebuild$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/reindex$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/trash$"); std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/alive$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ping$"); std::regex_match(route_path, route)) return {"GET"};
  if (static const std::regex route("^/health$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/bye$"); std::regex_match(route_path, route)) return {"POST"};
  if (static const std::regex route("^/events$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/openapi\\.yaml$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/openapi\\.json$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai_catalog\\.yaml$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai_catalog\\.json$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/git_providers\\.yaml$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/git_providers\\.json$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/docs$"); std::regex_match(route_path, route)) return {"GET"};
  if (static const std::regex route("^/text/tokenize$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/text/segment$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/text/merge$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/text/keyphrases$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/locations/preferred$"); std::regex_match(route_path, route))
    return {"PUT"};
  if (static const std::regex route("^/card\\-references/resolve$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/card\\-references/candidates$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/translation/gpu$"); std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/translation/primary\\-language$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/scripts/python$"); std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/passwords/generate$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/recovery\\-token/import$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/messages/read$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/messages/device\\-request$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/search/identities$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/search/cards$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/search/ai$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/search/resources$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/search/pdf\\-pages$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/search/term\\-statistics$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/search/card\\-keyphrases$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/search/similar\\-cards$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/search/card\\-connections$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/events/cursor$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/messages$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/ai/nudges$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/runners$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/ai/assignments$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/tag\\-assignments$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/link\\-assignments$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/summary\\-assignments$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/runs$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/ai/capabilities$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/status$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/threads$"); std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/ai/project\\-access$"); std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/github/account$"); std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/github/sign\\-in$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/home/devices$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/home/invitations$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/scripts/python/install$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/scripts/python/cancel$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runner/pull$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/credentials$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/ai/local\\-models/config$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/ai/messages/capture$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/nudges/evaluate$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/catalog$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/tag\\-assignments/preview$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/link\\-assignments/preview$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/summary\\-assignments/preview$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/settings$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/ai/runner/pull/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/providers/credentials/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/ai/providers/settings/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/ai/runner/pull/([^/]+)/events$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/scripts/projects/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/scripts/runs/([^/]+)$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/messages/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/ai/runners/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/ai/runs/([^/]+)$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/threads/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/github/sign\\-in/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/home/devices/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/home/invitations/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/scripts/runs/([^/]+)/stop$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/([^/]+)/sign\\-in$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/messages/([^/]+)/links$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET", "POST"};
  if (static const std::regex route("^/ai/messages/([^/]+)/backlinks$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/messages/([^/]+)/restore$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/nudges/([^/]+)/dismiss$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runners/([^/]+)/retry$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runs/([^/]+)/cards$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/tag\\-assignments/([^/]+)/run$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/tag\\-assignments/([^/]+)/stop$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/link\\-assignments/([^/]+)/run$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/link\\-assignments/([^/]+)/stop$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/summary\\-assignments/([^/]+)/run$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/summary\\-assignments/([^/]+)/stop$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/assignments/([^/]+)/undo$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runs/([^/]+)/plan$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runs/([^/]+)/connections$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runs/([^/]+)/edit$"); std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/runs/([^/]+)/events$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/home/devices/([^/]+)/restore$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/home/invitations/([^/]+)/number$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/ai/providers/([^/]+)/plan/models$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/ai/providers/([^/]+)/sign\\-in/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts/([^/]+)/active$");
      std::regex_match(route_path, route))
    return {"PUT"};
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)/permission$");
      std::regex_match(route_path, route))
    return {"DELETE", "PUT"};
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)/runs$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/locations/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/imports/([^/]+)$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)$"); std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/docs/([^/]+)$"); std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/locations/([^/]+)/binding$");
      std::regex_match(route_path, route))
    return {"DELETE", "PUT"};
  if (static const std::regex route("^/locations/([^/]+)/test$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/tags$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/calendar$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/resources$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/ocr\\-packs/([^/]+)/install$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/translation\\-packs/([^/]+)/install$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/translation\\-language$");
      std::regex_match(route_path, route))
    return {"PUT"};
  if (static const std::regex route("^/projects/([^/]+)/translation\\-previews$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/translations$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/extractions$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/missing\\-projects/([^/]+)/open$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/missing\\-projects/([^/]+)/remove$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/use\\-as\\-home$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/settings$");
      std::regex_match(route_path, route))
    return {"GET", "PATCH"};
  if (static const std::regex route("^/projects/([^/]+)/encryption\\-check$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/repair\\-hierarchy$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-snapshot$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/history$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/my\\-identity$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/projects/([^/]+)/my\\-commit\\-author$");
      std::regex_match(route_path, route))
    return {"GET", "PUT"};
  if (static const std::regex route("^/projects/([^/]+)/identities$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/claims$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/git\\-contributors$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/contributor\\-accounts$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/github$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/milestones/days$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/milestones/instants$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/extractions/preview$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-token/export$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-token/import$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/sync\\-status$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/git/pull$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/push$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/sync$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/sync\\-if\\-due$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/clear\\-locks$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/test\\-remote$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/claims$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/review$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git\\-authors/resolve$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/github/contributors$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/github/invitations$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/github/repository$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/github/share\\-file$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/github/join$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/locations/([^/]+)/oauth/google\\-drive/authorize$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/locations/([^/]+)/oauth/google\\-drive/callback$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/extractions/preview/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/github/invitations/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/projects/([^/]+)/github/contributors/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/comparison$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/resolution$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/separation$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/git/conflict\\-copies/([^/]+)/trash$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/compare$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/snapshot$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/history/cards/([^/]+)/restore$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)/snapshot$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/history/resources/([^/]+)/restore$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET", "PATCH"};
  if (static const std::regex route("^/projects/([^/]+)/translation\\-previews/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET"};
  if (static const std::regex route("^/projects/([^/]+)/translations/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/metadata$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/breadcrumbs$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/neighbours$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/keep\\-both$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/restore$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/move$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/move\\-to\\-project$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/links$");
      std::regex_match(route_path, route))
    return {"DELETE", "GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/backlinks$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/milestones$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)/backlinks$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/resources$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/resources/([^/]+)/assets/([^/]+)/content$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/extractions/([^/]+)/translation\\-needs$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/attachments$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/extractions/([^/]+)/ocr$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/briefing$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/backlinks$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/preferred\\-name$");
      std::regex_match(route_path, route))
    return {"PUT"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/matches$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)/decision$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/group$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/resources/([^/]+)/attributions$");
      std::regex_match(route_path, route))
    return {"GET", "POST"};
  if (static const std::regex route("^/projects/([^/]+)/identities/([^/]+)/attributions$");
      std::regex_match(route_path, route))
    return {"GET"};
  if (static const std::regex route("^/projects/([^/]+)/claims/([^/]+)/withdraw$");
      std::regex_match(route_path, route))
    return {"POST"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/tags/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "PUT"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/milestones/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "PATCH"};
  if (static const std::regex route("^/projects/([^/]+)/cards/([^/]+)/resources/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE", "PUT"};
  if (static const std::regex route("^/projects/([^/]+)/trash/([^/]+)/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  if (static const std::regex route("^/trash/([^/]+)/([^/]+)$");
      std::regex_match(route_path, route))
    return {"DELETE"};
  return methods;
}
// Public routes do not require the daemon's bearer token.
inline bool is_public(const std::string& method, const std::string& path) {
  const auto route_path = path.substr(0, path.find('?'));
  if (static const std::regex route("^/locations/([^/]+)/oauth/google\\-drive/callback$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/alive$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/ping$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/openapi\\.yaml$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/openapi\\.json$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/ai_catalog\\.yaml$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/ai_catalog\\.json$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/git_providers\\.yaml$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/git_providers\\.json$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/docs$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  if (static const std::regex route("^/docs/([^/]+)$");
      method == "GET" && std::regex_match(route_path, route))
    return true;
  return false;
}
} // namespace contract_http
