// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, language, links, locations, maintenance, messages, milestones, pagination,
// planning, projects, recovery, resources, runtime, search, text, titles, trash) by compiler. Do
// not edit; change the contract, then run make -C contract update.
//
// Complete daemon request/response boundaries.
#pragma once
#include "api/AiLocalModelConfig.h"
#include "api/AiMessageRead.h"
#include "api/AiMessageWrite.h"
#include "api/AiNudges.h"
#include "api/AiProviderCatalog.h"
#include "api/AiRunnerRead.h"
#include "api/AiRunnerWrite.h"
#include "api/AiRuns.h"
#include "api/AiThreadRead.h"
#include "api/AiThreadWrite.h"
#include "api/Alive.h"
#include "api/AssetContent.h"
#include "api/AssetImportRead.h"
#include "api/AssetImportWrite.h"
#include "api/Bye.h"
#include "api/EventCursor.h"
#include "api/ExtractionPreview.h"
#include "api/GitHubSharing.h"
#include "api/GoogleDriveOAuth.h"
#include "api/Health.h"
#include "api/LocationRead.h"
#include "api/LocationWrite.h"
#include "api/OcrPacks.h"
#include "api/Ping.h"
#include "api/ProviderCredentials.h"
#include "api/ProviderSignIn.h"
#include "api/RunnerPull.h"
#include "api/StaticFiles.h"
#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractRoutes.h"
#include "api/generated/DaemonJson.h"
#include "privacy/PrivacyError.h"
#include <charconv>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace daemon_http {
struct text_body {
  const char* media_type;
  std::string value;
};
struct response {
  int status;
  nlohmann::json body;
  std::any hosted{};
  std::optional<text_body> text{};
};

// JSON's parser converts negative integers outside int64 to floating point. Check their raw
// tokens first, so an underflow cannot round back into the contract's accepted range.
inline void check_negative_integer_tokens(std::string_view body) {
  bool quoted = false, escaped = false;
  for (std::size_t i = 0; i < body.size(); ++i) {
    const char c = body[i];
    if (quoted) {
      if (escaped)
        escaped = false;
      else if (c == '\\')
        escaped = true;
      else if (c == '"')
        quoted = false;
      continue;
    }
    if (c == '"') {
      quoted = true;
      continue;
    }
    if (c != '-' || i + 1 >= body.size() || body[i + 1] < '0' || body[i + 1] > '9') continue;
    std::size_t end = i + 2;
    while (end < body.size() && body[end] >= '0' && body[end] <= '9')
      ++end;
    if (end < body.size() && (body[end] == '.' || body[end] == 'e' || body[end] == 'E')) {
      i = end - 1;
      continue;
    }
    long long number;
    const auto [last, error] = std::from_chars(body.data() + i, body.data() + end, number);
    if (error == std::errc::result_out_of_range)
      throw std::invalid_argument("integer outside int64 range");
    (void)last;
    i = end - 1;
  }
}

template <typename T> T decode_required_ai_body(const std::string& body) {
  check_negative_integer_tokens(body);
  return daemon_json::decode<T>(contract_http::decode_body(body));
}
using header_lookup = std::function<std::optional<std::string>(std::string_view)>;

inline response failure(
    int status,
    const std::exception& error,
    bool rewrite_error_codes = true,
    const char* declared_code = nullptr
) {
  const auto type = std::type_identity<holder::api::ErrorResponse>{};
  if (const auto* privacy = dynamic_cast<const holder::privacy::PrivacyError*>(&error))
    return {status, daemon_json::encode(holder::api::api_error_body(type, status, *privacy))};
  if (const auto* coded = dynamic_cast<const holder::api::CodedError*>(&error))
    return {status, daemon_json::encode(holder::api::api_error_body(type, status, *coded))};
  auto result = holder::api::api_error_body(type, status, error);
  if (status == 400 && rewrite_error_codes) result.error.code = "invalid_argument";
  if (status == 500 && rewrite_error_codes) result.error.code = "internal_error";
  if (declared_code != nullptr) result.error.code = declared_code;
  return {status, daemon_json::encode(result)};
}

template <typename Context>
std::optional<response> dispatch(
    // Match the method/path/body signature shared by the generated dispatchers.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    const std::string& method,
    const std::string& path,
    const std::string& body,
    Context& context,
    const header_lookup& header = {}
) {
  const auto split = path.find('?');
  const auto route_path = path.substr(0, split);
  const auto query = split == std::string::npos ? std::string_view{}
                                                : std::string_view(path).substr(split + 1);
  std::smatch match;
  static const std::regex route_0("^/github/account$");
  if (method == "GET" && std::regex_match(route_path, match, route_0)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_github_account(context.github_sharing);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_1("^/github/account$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_1)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::sign_out_of_github(context.github_sharing);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_2("^/github/sign\\-in$");
  if (method == "POST" && std::regex_match(route_path, match, route_2)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::start_github_sign_in(context.github_sharing);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_3("^/github/sign\\-in/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_3)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_attempt_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "attempt_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::get_github_sign_in(context.github_sharing, std::move(arg_attempt_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_4("^/github/sign\\-in/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_4)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_attempt_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "attempt_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::cancel_github_sign_in(context.github_sharing, std::move(arg_attempt_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_5("^/github/device\\-requests$");
  if (method == "GET" && std::regex_match(route_path, match, route_5)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id"});
      std::optional<std::string> arg_project_id;
      if (const auto found = values.find("project_id"); found != values.end())
        arg_project_id = daemon_json::check_text(
            found->second,
            "project_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::list_github_device_requests(
          context.github_sharing,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_6("^/github/device\\-requests/check$");
  if (method == "POST" && std::regex_match(route_path, match, route_6)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::check_github_device_requests(context.github_sharing);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_7("^/projects/([^/]+)/github$");
  if (method == "GET" && std::regex_match(route_path, match, route_7)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_project_github_sharing(
          context.github_sharing,
          context.db,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_8("^/projects/([^/]+)/github/automatic\\-approval$");
  if (method == "PUT" && std::regex_match(route_path, match, route_8)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubAutomaticApproval>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::set_github_automatic_approval(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_9("^/projects/([^/]+)/github/contributors$");
  if (method == "GET" && std::regex_match(route_path, match, route_9)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::list_github_contributors(
          context.github_sharing,
          context.db,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_10("^/projects/([^/]+)/github/invitations$");
  if (method == "POST" && std::regex_match(route_path, match, route_10)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubInvitationRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::invite_github_contributor(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_11("^/projects/([^/]+)/github/invitations/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_11)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"login"});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_invitation_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "invitation_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      const auto found_login = values.find("login");
      if (found_login == values.end())
        throw std::invalid_argument("missing query parameter: login");
      auto arg_login = daemon_json::check_text(
          found_login->second,
          "login",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::cancel_github_invitation(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_invitation_id),
          std::move(arg_login)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_12("^/projects/([^/]+)/github/contributors/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_12)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_account_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "account_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::remove_github_contributor(
          context.github_sharing,
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_project_id),
          std::move(arg_account_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_13("^/projects/([^/]+)/github/devices$");
  if (method == "GET" && std::regex_match(route_path, match, route_13)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::list_github_devices(
          context.github_sharing,
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_14("^/projects/([^/]+)/github/devices/read$");
  if (method == "POST" && std::regex_match(route_path, match, route_14)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubSentRequestText>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::read_github_sent_request(
          context.github_sharing,
          context.db,
          context.fts,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_15("^/projects/([^/]+)/github/devices$");
  if (method == "POST" && std::regex_match(route_path, match, route_15)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubSentDevice>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::add_github_sent_device(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_16("^/projects/([^/]+)/github/devices/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_16)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"only_if_left_over"});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_deploy_key_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "deploy_key_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      const auto found_only_if_left_over = values.find("only_if_left_over");
      const bool arg_only_if_left_over =
          found_only_if_left_over == values.end()
              ? false
              : contract_http::decode_bool(found_only_if_left_over->second, "only_if_left_over");
      auto result = holder::api::remove_github_device(
          context.github_sharing,
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_project_id),
          std::move(arg_deploy_key_id),
          std::move(arg_only_if_left_over)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_17("^/projects/([^/]+)/github/repository$");
  if (method == "POST" && std::regex_match(route_path, match, route_17)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::set_up_github_repository(
          context.github_sharing,
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_18("^/projects/([^/]+)/github/share\\-file$");
  if (method == "POST" && std::regex_match(route_path, match, route_18)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubShareFileRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::write_github_share_file(
          context.github_sharing,
          context.db,
          context.fts,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_19("^/projects/([^/]+)/github/join$");
  if (method == "POST" && std::regex_match(route_path, match, route_19)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubJoinRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::join_github_project(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_20("^/projects/([^/]+)/github/device\\-access$");
  if (method == "GET" && std::regex_match(route_path, match, route_20)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_github_device_access(
          context.github_sharing,
          context.db,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_21("^/projects/([^/]+)/github/device\\-access/request$");
  if (method == "POST" && std::regex_match(route_path, match, route_21)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::request_github_device_access(
          context.github_sharing,
          context.db,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_22("^/projects/([^/]+)/github/device\\-access/message$");
  if (method == "POST" && std::regex_match(route_path, match, route_22)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::write_github_device_access_message(
          context.github_sharing,
          context.db,
          context.fts,
          std::move(arg_project_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_23("^/projects/([^/]+)/github/device\\-requests/([^/]+)/approve$");
  if (method == "POST" && std::regex_match(route_path, match, route_23)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_issue_number = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "issue_number",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubDeviceApproval>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::approve_github_device_request(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_issue_number),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_24("^/projects/([^/]+)/github/device\\-requests/([^/]+)/decline$");
  if (method == "POST" && std::regex_match(route_path, match, route_24)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_issue_number = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "issue_number",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::GitHubDeviceDecline>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::decline_github_device_request(
          context.github_sharing,
          context.db,
          std::move(arg_project_id),
          std::move(arg_issue_number),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::GitHubForbidden& error) {
      return failure(403, error);
    } catch (const holder::api::GitHubNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::GitHubConflict& error) {
      return failure(409, error);
    } catch (const holder::api::GitHubFailed& error) {
      return failure(502, error);
    } catch (const holder::api::GitHubUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_25("^/ai/providers/([^/]+)/sign\\-in$");
  if (method == "POST" && std::regex_match(route_path, match, route_25)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"account"});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_account;
      if (const auto found = values.find("account"); found != values.end())
        arg_account = daemon_json::check_text(
            found->second,
            "account",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::start_provider_sign_in(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_account)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_26("^/ai/providers/([^/]+)/sign\\-in/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_26)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_attempt = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "attempt",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_provider_sign_in(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_attempt)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_27("^/ai/providers/([^/]+)/sign\\-in/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_27)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_attempt = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "attempt",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::cancel_provider_sign_in(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_attempt)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_28("^/ai/providers/([^/]+)/accounts$");
  if (method == "GET" && std::regex_match(route_path, match, route_28)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::list_provider_accounts(context.provider_sessions, std::move(arg_provider));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_29("^/ai/providers/([^/]+)/plan/models$");
  if (method == "GET" && std::regex_match(route_path, match, route_29)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::list_provider_plan_models(
          context.provider_sessions,
          std::move(arg_provider)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const holder::api::ProviderPlanUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_30("^/ai/providers/([^/]+)/accounts/([^/]+)/active$");
  if (method == "PUT" && std::regex_match(route_path, match, route_30)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_account = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "account",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::select_provider_account(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_account)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_31("^/ai/providers/([^/]+)/accounts/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_31)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_account = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "account",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::disconnect_provider_account(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_account)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_32("^/ai/local\\-models/config$");
  if (method == "GET" && std::regex_match(route_path, match, route_32)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_local_model_config(context.db);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_33("^/ai/local\\-models/config$");
  if (method == "PUT" && std::regex_match(route_path, match, route_33)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiLocalModelConfigUpdateRequest>(body
      );
      auto result = holder::api::put_local_model_config(context.db, std::move(arg_request));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_34("^/ai/providers/settings$");
  if (method == "GET" && std::regex_match(route_path, match, route_34)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::list_provider_settings(context.db);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_35("^/ai/providers/settings$");
  if (method == "PUT" && std::regex_match(route_path, match, route_35)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiProviderSettingUpdateRequest>(body);
      auto result = holder::api::set_provider_setting(context.db, std::move(arg_request));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_36("^/ai/providers/settings/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_36)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_provider_setting(context.db, std::move(arg_provider));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_37("^/ai/providers/credentials$");
  if (method == "GET" && std::regex_match(route_path, match, route_37)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::list_provider_credentials(context.db);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_38("^/ai/providers/credentials$");
  if (method == "PUT" && std::regex_match(route_path, match, route_38)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiProviderCredentialUpsertRequest>(
          body
      );
      auto result = holder::api::upsert_provider_credential(
          context.db,
          context.secret_store,
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderCredentialSecretFailure& error) {
      return failure(503, error, false);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_39("^/ai/providers/credentials/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_39)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_provider_credential(
          context.db,
          context.secret_store,
          std::move(arg_provider)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderCredentialSecretFailure& error) {
      return failure(503, error, false);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_40("^/ai/providers/catalog$");
  if (method == "GET" && std::regex_match(route_path, match, route_40)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_provider_catalog(context.db);
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiProviderCatalogMissing& error) {
      return failure(400, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_41("^/ai/nudges$");
  if (method == "GET" && std::regex_match(route_path, match, route_41)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id", "card_id"});
      const auto found_project_id = values.find("project_id");
      if (found_project_id == values.end())
        throw std::invalid_argument("missing query parameter: project_id");
      auto arg_project_id = daemon_json::check_text(
          found_project_id->second,
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_card_id;
      if (const auto found = values.find("card_id"); found != values.end())
        arg_card_id = daemon_json::check_text(
            found->second,
            "card_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::get_ai_nudges(
          context.db,
          context.registry,
          std::move(arg_project_id),
          std::move(arg_card_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_42("^/ai/nudges/evaluate$");
  if (method == "POST" && std::regex_match(route_path, match, route_42)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_candidate = decode_required_ai_body<holder::api::AiNudgeCandidate>(body);
      auto result = holder::api::post_ai_nudges_evaluate(
          context.db,
          context.registry,
          std::move(arg_candidate)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_43("^/ai/nudges/([^/]+)/dismiss$");
  if (method == "POST" && std::regex_match(route_path, match, route_43)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_nudge_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "nudge_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::post_ai_nudges_nudge_id_dismiss(
          context.db,
          context.registry,
          std::move(arg_nudge_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiNudgeNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_44("^/ai/runner/pull/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_44)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"runner_id"});
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "job_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_runner_id;
      if (const auto found = values.find("runner_id"); found != values.end())
        arg_runner_id = daemon_json::check_text(
            found->second,
            "runner_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::get_pull_status(
          context.registry,
          std::move(arg_runner_id),
          std::move(arg_job_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::RunnerNotConfigured& error) {
      return failure(404, error, false);
    } catch (const holder::api::PullJobNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_45("^/ai/runner/pull$");
  if (method == "POST" && std::regex_match(route_path, match, route_45)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::PostAiRunnerPullRequest>(body);
      auto result = holder::api::post_ai_runner_pull(context.registry, std::move(arg_request));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::RunnerNotConfigured& error) {
      return failure(404, error, false);
    } catch (const holder::api::RunnerUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_46("^/ai/runner/pull/([^/]+)/events$");
  if (method == "GET" && std::regex_match(route_path, match, route_46)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"runner_id"});
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "job_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_runner_id;
      if (const auto found = values.find("runner_id"); found != values.end())
        arg_runner_id = daemon_json::check_text(
            found->second,
            "runner_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto arg_last_event_id = header ? header("Last-Event-ID") : std::nullopt;
      auto result = holder::api::get_ai_runner_pull_job_id_events(
          context.registry,
          context.events,
          std::move(arg_runner_id),
          std::move(arg_last_event_id),
          std::move(arg_job_id)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::RunnerNotConfigured& error) {
      return failure(404, error, false);
    } catch (const holder::api::PullJobNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_47("^/ai/runners$");
  if (method == "GET" && std::regex_match(route_path, match, route_47)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_runners(context.registry);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_48("^/ai/runners/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_48)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_runner_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "runner_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_ai_runner(context.registry, std::move(arg_runner_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiRunnerNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_49("^/ai/runners$");
  if (method == "POST" && std::regex_match(route_path, match, route_49)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiRunnerCreateRequest>(body);
      auto result = holder::api::post_ai_runners(
          context.db,
          context.registry,
          context.uuid_v4,
          std::move(arg_request)
      );
      return response{201, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_50("^/ai/runners/([^/]+)$");
  if (method == "PATCH" && std::regex_match(route_path, match, route_50)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_runner_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "runner_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = decode_required_ai_body<holder::api::AiRunnerUpdateRequest>(body);
      auto result = holder::api::patch_ai_runners_runner_id(
          context.db,
          context.registry,
          std::move(arg_runner_id),
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiRunnerNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_51("^/ai/runners/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_51)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_runner_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "runner_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_ai_runners_runner_id(
          context.db,
          context.registry,
          std::move(arg_runner_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiRunnerNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_52("^/ai/runners/([^/]+)/retry$");
  if (method == "POST" && std::regex_match(route_path, match, route_52)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_runner_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "runner_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::post_ai_runners_runner_id_retry(context.registry, std::move(arg_runner_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiRunnerNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::AiRunnerNotConfigured& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_53("^/ai/status$");
  if (method == "GET" && std::regex_match(route_path, match, route_53)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_status(context.db, context.registry);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_54("^/ai/capabilities$");
  if (method == "GET" && std::regex_match(route_path, match, route_54)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"runner_id"});
      std::optional<std::string> arg_runner_id;
      if (const auto found = values.find("runner_id"); found != values.end())
        arg_runner_id = daemon_json::check_text(
            found->second,
            "runner_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result =
          holder::api::get_ai_capabilities(context.db, context.registry, std::move(arg_runner_id));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_55("^/ai/threads$");
  if (method == "GET" && std::regex_match(route_path, match, route_55)) {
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
      auto result = holder::api::get_ai_threads(context.db, std::move(arg_project_id));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_56("^/ai/threads/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_56)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_thread_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "thread_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_ai_thread(context.db, std::move(arg_thread_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiThreadNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_57("^/ai/threads$");
  if (method == "POST" && std::regex_match(route_path, match, route_57)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiThreadCreateRequest>(body);
      auto result =
          holder::api::post_ai_threads(context.db, context.uuid_v4, std::move(arg_request));
      return response{201, daemon_json::encode(result)};
    } catch (const holder::model::ConflictError& error) {
      return failure(409, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_58("^/ai/threads/([^/]+)$");
  if (method == "PATCH" && std::regex_match(route_path, match, route_58)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_thread_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "thread_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = decode_required_ai_body<holder::api::AiThreadUpdateRequest>(body);
      auto result = holder::api::patch_ai_threads_thread_id(
          context.db,
          std::move(arg_thread_id),
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiThreadNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_59("^/ai/threads/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_59)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_thread_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "thread_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_ai_threads_thread_id(context.db, std::move(arg_thread_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiThreadNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_60("^/ai/messages$");
  if (method == "GET" && std::regex_match(route_path, match, route_60)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"thread_id", "include_deleted"});
      const auto found_thread_id = values.find("thread_id");
      if (found_thread_id == values.end()) throw std::invalid_argument("missing thread_id");
      auto arg_thread_id = daemon_json::check_text(
          found_thread_id->second,
          "thread_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<int> arg_include_deleted;
      if (const auto found = values.find("include_deleted"); found != values.end()) {
        const auto decoded = contract_http::decode_integer<int>(found->second, "include_deleted");
        if (decoded != 0 && decoded != 1) throw std::invalid_argument("invalid include_deleted");
        arg_include_deleted = decoded;
      }
      auto result = holder::api::get_ai_messages(
          context.db,
          context.fts,
          std::move(arg_thread_id),
          std::move(arg_include_deleted)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_61("^/ai/messages/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_61)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_ai_message(context.db, context.fts, std::move(arg_message_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_62("^/ai/messages/([^/]+)/links$");
  if (method == "GET" && std::regex_match(route_path, match, route_62)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"include_deleted"});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<int> arg_include_deleted;
      if (const auto found = values.find("include_deleted"); found != values.end()) {
        const auto decoded = contract_http::decode_integer<int>(found->second, "include_deleted");
        if (decoded != 0 && decoded != 1) throw std::invalid_argument("invalid include_deleted");
        arg_include_deleted = decoded;
      }
      auto result = holder::api::get_ai_message_links(
          context.db,
          context.fts,
          std::move(arg_message_id),
          std::move(arg_include_deleted)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_63("^/ai/messages/([^/]+)/backlinks$");
  if (method == "GET" && std::regex_match(route_path, match, route_63)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"include_deleted"});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<int> arg_include_deleted;
      if (const auto found = values.find("include_deleted"); found != values.end()) {
        const auto decoded = contract_http::decode_integer<int>(found->second, "include_deleted");
        if (decoded != 0 && decoded != 1) throw std::invalid_argument("invalid include_deleted");
        arg_include_deleted = decoded;
      }
      auto result = holder::api::get_ai_message_backlinks(
          context.db,
          context.fts,
          std::move(arg_message_id),
          std::move(arg_include_deleted)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_64("^/ai/messages$");
  if (method == "POST" && std::regex_match(route_path, match, route_64)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiMessageCreateRequest>(body);
      auto result = holder::api::post_ai_messages(
          context.db,
          context.fts,
          context.uuid_v4,
          std::move(arg_request)
      );
      return response{201, daemon_json::encode(result)};
    } catch (const holder::model::ConflictError& error) {
      return failure(409, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_65("^/ai/messages/([^/]+)$");
  if (method == "PATCH" && std::regex_match(route_path, match, route_65)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = decode_required_ai_body<holder::api::AiMessageUpdateRequest>(body);
      auto result = holder::api::patch_ai_messages_message_id(
          context.db,
          context.fts,
          std::move(arg_message_id),
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_66("^/ai/messages/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_66)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_ai_messages_message_id(
          context.db,
          context.fts,
          std::move(arg_message_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_67("^/ai/messages/([^/]+)/restore$");
  if (method == "POST" && std::regex_match(route_path, match, route_67)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::post_ai_messages_message_id_restore(
          context.db,
          context.fts,
          std::move(arg_message_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_68("^/ai/messages/capture$");
  if (method == "POST" && std::regex_match(route_path, match, route_68)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiMessageCaptureRequest>(body);
      auto result = holder::api::post_ai_messages_capture(
          context.db,
          context.fts,
          context.uuid_v4,
          std::move(arg_request)
      );
      return response{201, daemon_json::encode(result)};
    } catch (const holder::api::AiCaptureNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::model::ConflictError& error) {
      return failure(409, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_69("^/ai/messages/([^/]+)/links$");
  if (method == "POST" && std::regex_match(route_path, match, route_69)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = decode_required_ai_body<holder::api::CardLinkCreateRequest>(body);
      auto result = holder::api::post_ai_messages_message_id_links(
          context.db,
          context.fts,
          std::move(arg_message_id),
          std::move(arg_request)
      );
      return response{201, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_70("^/ai/messages/([^/]+)/links$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_70)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_message_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "message_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = body.empty()
                             ? holder::api::CardLinkDeleteRequest{}
                             : decode_required_ai_body<holder::api::CardLinkDeleteRequest>(body);
      auto result = holder::api::delete_ai_messages_message_id_links(
          context.db,
          context.fts,
          std::move(arg_message_id),
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiMessageNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_71("^/ai/runs$");
  if (method == "GET" && std::regex_match(route_path, match, route_71)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id", "thread_id"});
      std::optional<std::string> arg_project_id;
      if (const auto found = values.find("project_id"); found != values.end())
        arg_project_id = daemon_json::check_text(
            found->second,
            "project_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      std::optional<std::string> arg_thread_id;
      if (const auto found = values.find("thread_id"); found != values.end())
        arg_thread_id = daemon_json::check_text(
            found->second,
            "thread_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result =
          holder::api::get_ai_runs(context.db, std::move(arg_project_id), std::move(arg_thread_id));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_72("^/ai/runs/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_72)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_ai_run(context.db, std::move(arg_run_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::AiRunNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_73("^/ai/runs$");
  if (method == "POST" && std::regex_match(route_path, match, route_73)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiRunCreateRequest>(body);
      auto result = holder::api::post_ai_runs(
          context.socket,
          context.db,
          context.fts,
          context.secret_store,
          context.registry,
          context.uuid_v4,
          context.events,
          context.provider_sessions,
          std::move(arg_request)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::AiRunUnavailable& error) {
      return failure(503, error, false);
    } catch (const holder::api::SecretStoreUnavailable& error) {
      return failure(503, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_74("^/ai/runs/([^/]+)/events$");
  if (method == "GET" && std::regex_match(route_path, match, route_74)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_last_event_id = header ? header("Last-Event-ID") : std::nullopt;
      auto result = holder::api::get_ai_runs_run_id_events(
          context.db,
          context.events,
          std::move(arg_last_event_id),
          std::move(arg_run_id)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::AiRunNotFound& error) {
      return failure(404, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  static const std::regex route_75("^/openapi\\.yaml$");
  if (method == "GET" && std::regex_match(route_path, match, route_75)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_openapi_yaml();
      return response{200, {}, {}, text_body{"application/yaml", std::move(result)}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_76("^/openapi\\.json$");
  if (method == "GET" && std::regex_match(route_path, match, route_76)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_openapi_json();
      return response{200, std::move(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_77("^/ai_catalog\\.yaml$");
  if (method == "GET" && std::regex_match(route_path, match, route_77)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_ai_catalog_yaml();
      return response{200, {}, {}, text_body{"application/yaml", std::move(result)}};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_78("^/ai_catalog\\.json$");
  if (method == "GET" && std::regex_match(route_path, match, route_78)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_ai_catalog_json();
      return response{200, std::move(result)};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_79("^/git_providers\\.yaml$");
  if (method == "GET" && std::regex_match(route_path, match, route_79)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_git_providers_yaml();
      return response{200, {}, {}, text_body{"application/yaml", std::move(result)}};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_80("^/git_providers\\.json$");
  if (method == "GET" && std::regex_match(route_path, match, route_80)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::download_git_providers_json();
      return response{200, std::move(result)};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_81("^/docs$");
  if (method == "GET" && std::regex_match(route_path, match, route_81)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_docs();
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_82("^/docs/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_82)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_file = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "file",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_docs_file(std::move(arg_file));
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::StaticFileNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_83("^/alive$");
  if (method == "GET" && std::regex_match(route_path, match, route_83)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::check_alive();
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_84("^/ping$");
  if (method == "GET" && std::regex_match(route_path, match, route_84)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ping();
      result = daemon_json::check_literal(std::move(result), "response", {"pong"});
      return response{200, {}, {}, text_body{"text/plain", std::move(result)}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_85("^/health$");
  if (method == "GET" && std::regex_match(route_path, match, route_85)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_health(context.db, context.started_at);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_86("^/bye$");
  if (method == "POST" && std::regex_match(route_path, match, route_86)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::say_goodbye();
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_87("^/locations/([^/]+)/oauth/google\\-drive/authorize$");
  if (method == "POST" && std::regex_match(route_path, match, route_87)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::post_locations_location_id_oauth_google_drive_authorize(
          context.db,
          context.host,
          std::move(arg_location_id)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const std::runtime_error& error) {
      return failure(400, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_88("^/locations/([^/]+)/oauth/google\\-drive/callback$");
  if (method == "GET" && std::regex_match(route_path, match, route_88)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"code", "state", "error"});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_code;
      if (const auto found = values.find("code"); found != values.end())
        arg_code = daemon_json::check_text(
            found->second,
            "code",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      std::optional<std::string> arg_state;
      if (const auto found = values.find("state"); found != values.end())
        arg_state = daemon_json::check_text(
            found->second,
            "state",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      std::optional<std::string> arg_error;
      if (const auto found = values.find("error"); found != values.end())
        arg_error = daemon_json::check_text(
            found->second,
            "error",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::get_locations_location_id_oauth_google_drive_callback(
          context.db,
          context.secret_store,
          context.git_ops,
          context.host,
          std::move(arg_location_id),
          std::move(arg_code),
          std::move(arg_state),
          std::move(arg_error)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_89("^/resources/([^/]+)/assets/([^/]+)/content$");
  if (method == "GET" && std::regex_match(route_path, match, route_89)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"placement_id"});
      auto arg_resource_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "resource_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_asset_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "asset_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_placement_id;
      if (const auto found = values.find("placement_id"); found != values.end())
        arg_placement_id = daemon_json::check_text(
            found->second,
            "placement_id",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::get_resources_resource_id_assets_asset_id_content(
          context.db,
          context.secret_store,
          context.git_ops,
          context.uuid_v4,
          std::move(arg_resource_id),
          std::move(arg_asset_id),
          std::move(arg_placement_id)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::support::StorageBadRequest& error) {
      return failure(400, error);
    } catch (const holder::api::AssetContentNotFound& error) {
      return failure(404, error);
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
      return failure(400, error, false);
    } catch (const std::exception& error) {
      return failure(400, error, false);
    }
  }
  static const std::regex route_90("^/projects/([^/]+)/recovery\\-snapshot$");
  if (method == "GET" && std::regex_match(route_path, match, route_90)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"stream"});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto found_stream = values.find("stream");
      const bool arg_stream = found_stream == values.end()
                                  ? false
                                  : contract_http::decode_bool(found_stream->second, "stream");
      auto result = holder::api::download_recovery_snapshot(
          context.db,
          context.fts,
          context.secret_store,
          context.git_ops,
          context.uuid_v4,
          std::move(arg_project_id),
          std::move(arg_stream)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::contract::NotFound& error) {
      return failure(404, error);
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, error, true, "key_missing");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, error, true, "keyring_unavailable");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, error, true, "data_corrupted");
    } catch (const std::length_error& error) {
      return failure(413, error, true, "snapshot_too_large");
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_91("^/locations/([^/]+)/binding$");
  if (method == "PUT" && std::regex_match(route_path, match, route_91)) {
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
      auto result = holder::api::put_locations_location_id_binding(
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
  static const std::regex route_92("^/locations$");
  if (method == "GET" && std::regex_match(route_path, match, route_92)) {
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
      auto result =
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
  static const std::regex route_93("^/locations/preferred$");
  if (method == "PUT" && std::regex_match(route_path, match, route_93)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::PreferredLocationRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::put_locations_preferred(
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
  static const std::regex route_94("^/locations/([^/]+)/binding$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_94)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::delete_locations_location_id_binding(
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
  static const std::regex route_95("^/locations/([^/]+)/test$");
  if (method == "POST" && std::regex_match(route_path, match, route_95)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_location_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::post_locations_location_id_test(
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
  static const std::regex route_96("^/events/cursor$");
  if (method == "GET" && std::regex_match(route_path, match, route_96)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id"});
      std::optional<std::string> arg_project_id;
      if (const auto found = values.find("project_id"); found != values.end())
        arg_project_id = daemon_json::check_text(
            found->second,
            "project_id",
            1,
            std::numeric_limits<std::size_t>::max()
        );
      auto result =
          holder::api::get_events_cursor(context.db, context.events, std::move(arg_project_id));
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::EventCursorProjectNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::ChangeFeedUnavailable& error) {
      return failure(503, error);
    } catch (const holder::api::ProjectUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_97("^/events$");
  if (method == "GET" && std::regex_match(route_path, match, route_97)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id", "last_revision"});
      std::optional<std::string> arg_project_id;
      if (const auto found = values.find("project_id"); found != values.end()) {
        if (found->second.empty()) throw std::invalid_argument("project_id must not be empty");
        arg_project_id = found->second;
      }
      std::optional<std::string> arg_last_revision;
      if (const auto found = values.find("last_revision"); found != values.end())
        arg_last_revision = daemon_json::check_text(
            found->second,
            "last_revision",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      static const std::regex pattern_last_revision("^[0-9a-f]{40}$");
      if (arg_last_revision && !std::regex_match(*arg_last_revision, pattern_last_revision))
        throw std::invalid_argument("invalid last_revision");
      auto arg_last_event_id = header ? header("Last-Event-ID") : std::nullopt;
      auto result = holder::api::get_events(
          context.db,
          context.events,
          std::move(arg_project_id),
          std::move(arg_last_revision),
          std::move(arg_last_event_id)
      );
      return response{result.status, {}, std::move(result.value)};
    } catch (const holder::api::EventCursorProjectNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::ChangeFeedUnavailable& error) {
      return failure(503, error);
    } catch (const holder::api::ProjectUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_98("^/imports$");
  if (method == "POST" && std::regex_match(route_path, match, route_98)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AssetImportRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::post_imports(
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
  static const std::regex route_99("^/imports/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_99)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "job_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_import_job(std::move(arg_job_id));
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
  static const std::regex route_100("^/ocr\\-packs$");
  if (method == "GET" && std::regex_match(route_path, match, route_100)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::list_ocr_packs();
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_101("^/ocr\\-packs/([^/]+)/install$");
  if (method == "POST" && std::regex_match(route_path, match, route_101)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_pack_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "pack_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::install_ocr_pack(std::move(arg_pack_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::OcrPackNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::OcrPackConflict& error) {
      return failure(409, error);
    } catch (const holder::api::OcrPackUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_102("^/translation\\-packs$");
  if (method == "GET" && std::regex_match(route_path, match, route_102)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::list_translation_packs(context.translation_jobs);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_103("^/translation\\-packs/([^/]+)/install$");
  if (method == "POST" && std::regex_match(route_path, match, route_103)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_pack_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "pack_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::install_translation_pack(context.translation_jobs, std::move(arg_pack_id));
      return response{202, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::TranslationPreviewNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::TranslationPreviewUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_104("^/translation/primary\\-language$");
  if (method == "GET" && std::regex_match(route_path, match, route_104)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_primary_translation_language(context.translation_jobs);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_105("^/translation/primary\\-language$");
  if (method == "PUT" && std::regex_match(route_path, match, route_105)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::PrimaryTranslationLanguage>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::set_primary_translation_language(
          context.db,
          context.translation_jobs,
          std::move(arg_request)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_106("^/projects/([^/]+)/extractions/([^/]+)/translation\\-needs$");
  if (method == "GET" && std::regex_match(route_path, match, route_106)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_extraction_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "extraction_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_automatic_pdf_translation_needs(
          context.db,
          context.translation_jobs,
          std::move(arg_project_id),
          std::move(arg_extraction_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::TranslationPreviewNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_107("^/projects/([^/]+)/translation\\-previews$");
  if (method == "POST" && std::regex_match(route_path, match, route_107)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::TranslationPreviewRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::start_translation_preview(
          context.db,
          context.translation_jobs,
          std::move(arg_project_id),
          std::move(arg_request)
      );
      return response{202, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::TranslationPreviewNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::TranslationPreviewUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_108("^/projects/([^/]+)/translation\\-previews/([^/]+)$");
  if (method == "GET" && std::regex_match(route_path, match, route_108)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "job_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_translation_preview_job(
          context.translation_jobs,
          std::move(arg_project_id),
          std::move(arg_job_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::TranslationPreviewNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_109("^/projects/([^/]+)/translation\\-previews/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_109)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_job_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "job_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::discard_translation_preview(
          context.translation_jobs,
          std::move(arg_project_id),
          std::move(arg_job_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_110("^/projects/([^/]+)/extractions/preview$");
  if (method == "POST" && std::regex_match(route_path, match, route_110)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(
          values,
          {"resource_id", "asset_id", "extraction_id", "ocr_language"}
      );
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      const auto found_resource_id = values.find("resource_id");
      if (found_resource_id == values.end())
        throw std::invalid_argument("missing query parameter: resource_id");
      auto arg_resource_id = daemon_json::check_text(
          found_resource_id->second,
          "resource_id",
          4,
          std::numeric_limits<std::size_t>::max()
      );
      const auto found_asset_id = values.find("asset_id");
      if (found_asset_id == values.end())
        throw std::invalid_argument("missing query parameter: asset_id");
      auto arg_asset_id = daemon_json::check_text(
          found_asset_id->second,
          "asset_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_extraction_id;
      if (const auto found = values.find("extraction_id"); found != values.end())
        arg_extraction_id = daemon_json::check_text(
            found->second,
            "extraction_id",
            4,
            std::numeric_limits<std::size_t>::max()
        );
      std::optional<std::string> arg_ocr_language;
      if (const auto found = values.find("ocr_language"); found != values.end())
        arg_ocr_language = daemon_json::check_text(found->second, "ocr_language", 1, 32);
      static const std::regex pattern_ocr_language("^[A-Za-z][A-Za-z0-9_]*$");
      if (arg_ocr_language && !std::regex_match(*arg_ocr_language, pattern_ocr_language))
        throw std::invalid_argument("invalid ocr_language");
      auto result = holder::api::preview_pdf_extraction(
          context.db,
          context.secret_store,
          context.git_ops,
          context.uuid_v4,
          std::move(arg_project_id),
          std::move(arg_resource_id),
          std::move(arg_asset_id),
          std::move(arg_extraction_id),
          std::move(arg_ocr_language)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::ExtractionNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::ExtractionConflict& error) {
      return failure(409, error);
    } catch (const holder::api::ExtractionUnprocessable& error) {
      return failure(422, error);
    } catch (const holder::api::ExtractionUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_111("^/projects/([^/]+)/extractions/preview/([^/]+)$");
  if (method == "POST" && std::regex_match(route_path, match, route_111)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_preview_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "preview_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_decision = daemon_json::decode<holder::api::ExtractionDecision>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::save_pdf_extraction_preview(
          context.db,
          context.git_ops,
          std::move(arg_project_id),
          std::move(arg_preview_id),
          std::move(arg_decision)
      );
      return response{201, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::ExtractionNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::ExtractionConflict& error) {
      return failure(409, error);
    } catch (const holder::api::ExtractionUnprocessable& error) {
      return failure(422, error);
    } catch (const holder::api::ExtractionUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  static const std::regex route_112("^/projects/([^/]+)/extractions/preview/([^/]+)$");
  if (method == "DELETE" && std::regex_match(route_path, match, route_112)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_preview_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "preview_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::discard_pdf_extraction_preview(
          std::move(arg_project_id),
          std::move(arg_preview_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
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
