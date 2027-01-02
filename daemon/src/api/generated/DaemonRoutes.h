// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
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
#include "api/HomeInvitations.h"
#include "api/LocationRead.h"
#include "api/LocationWrite.h"
#include "api/OcrPacks.h"
#include "api/Ping.h"
#include "api/ProviderCredentials.h"
#include "api/ProviderSignIn.h"
#include "api/RunnerPull.h"
#include "api/ScriptPythonRoutes.h"
#include "api/ScriptRoutes.h"
#include "api/StaticFiles.h"
#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractRoutes.h"
#include "api/generated/DaemonJson.h"
#include "model/GitLockedError.h"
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
  if (static const std::regex route("^/home/invitations$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::start_home_invitation(context.device_invitations);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::HomeInvitationsUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/home/invitations/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_invitation_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "invitation_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_home_invitation(
          context.device_invitations,
          std::move(arg_invitation_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::HomeInvitationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::HomeInvitationsUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/home/invitations/([^/]+)/number$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_invitation_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "invitation_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::HomeInvitationNumber>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::type_home_invitation_number(
          context.device_invitations,
          std::move(arg_invitation_id),
          std::move(arg_request)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::HomeInvitationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::HomeInvitationConflict& error) {
      return failure(409, error);
    } catch (const holder::api::HomeInvitationsUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/home/invitations/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_invitation_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "invitation_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::cancel_home_invitation(
          context.device_invitations,
          std::move(arg_invitation_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::api::HomeInvitationNotFound& error) {
      return failure(404, error);
    } catch (const holder::api::HomeInvitationsUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/github/account$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/github/account$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/github/sign\\-in$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/github/sign\\-in/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/github/sign\\-in/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/contributors$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/invitations$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/invitations/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/contributors/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/repository$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/share\\-file$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/github/join$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/([^/]+)/sign\\-in$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"account", "mode"});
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
      std::optional<std::string> arg_mode;
      if (const auto found = values.find("mode"); found != values.end())
        arg_mode = daemon_json::check_text(
            found->second,
            "mode",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::start_provider_sign_in(
          context.provider_sessions,
          std::move(arg_provider),
          std::move(arg_account),
          std::move(arg_mode)
      );
      return response{200, daemon_json::encode(result)};
    } catch (const holder::api::ProviderSignInNotFound& error) {
      return failure(404, error, false);
    } catch (const holder::api::ProviderSignInUnavailable& error) {
      return failure(503, error, false);
    } catch (const holder::api::ProviderSignInConflict& error) {
      return failure(409, error, false);
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/providers/([^/]+)/sign\\-in/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/([^/]+)/sign\\-in/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/([^/]+)/plan/models$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_provider = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "provider",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::list_provider_plan_models(
          context.db,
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
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts/([^/]+)/active$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/([^/]+)/accounts/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/local\\-models/config$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/local\\-models/config$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/project\\-access$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_project_access(context.db);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/ai/project\\-access$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AiProjectAccessUpdate>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::set_ai_project_access(
          context.db,
          context.tag_assignments,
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
  if (static const std::regex route("^/ai/providers/settings$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/settings$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/settings/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/credentials$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/credentials$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/credentials/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/providers/catalog$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/nudges$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
      auto result =
          holder::api::get_ai_nudges(context.db, std::move(arg_project_id), std::move(arg_card_id));
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/nudges/evaluate$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_candidate = decode_required_ai_body<holder::api::AiNudgeCandidate>(body);
      auto result = holder::api::post_ai_nudges_evaluate(
          context.db,
          context.nudge_wording,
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
  if (static const std::regex route("^/ai/nudges/([^/]+)/dismiss$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_nudge_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "nudge_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::post_ai_nudges_nudge_id_dismiss(context.db, std::move(arg_nudge_id));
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
  if (static const std::regex route("^/ai/runner/pull/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runner/pull$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runner/pull/([^/]+)/events$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runners/([^/]+)/retry$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/status$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/capabilities$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/threads$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, error, true, "key_missing");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, error, true, "keyring_unavailable");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, error, true, "data_corrupted");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/threads/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/threads$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = decode_required_ai_body<holder::api::AiThreadCreateRequest>(body);
      auto result =
          holder::api::post_ai_threads(context.db, context.uuid_v4, std::move(arg_request));
      return response{201, daemon_json::encode(result)};
    } catch (const holder::model::ConflictError& error) {
      return failure(409, error, false);
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, error, true, "key_missing");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, error, true, "keyring_unavailable");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, error, true, "data_corrupted");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/threads/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/threads/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/messages/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/messages/([^/]+)/links$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/messages/([^/]+)/backlinks$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/messages$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/([^/]+)$");
      method == "PATCH" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/([^/]+)/restore$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/capture$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/([^/]+)/links$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/messages/([^/]+)/links$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
    } catch (const std::invalid_argument& error) {
      return failure(400, error, false);
    } catch (const std::out_of_range& error) {
      return failure(500, error, false);
    } catch (const std::exception& error) {
      return failure(500, error, false);
    }
  }
  if (static const std::regex route("^/ai/tag\\-assignments/preview$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AiTagSelection>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::preview_ai_tags(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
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
  if (static const std::regex route("^/ai/tag\\-assignments$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_tags(context.db, context.tag_assignments);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/ai/tag\\-assignments/([^/]+)/run$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagConfirmation>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::run_ai_tags(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/tag\\-assignments/([^/]+)/stop$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagStop>(contract_http::decode_body(body
      ));
      auto result = holder::api::stop_ai_tags(
          context.db,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/link\\-assignments/preview$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AiLinkSelection>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::preview_ai_links(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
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
  if (static const std::regex route("^/ai/link\\-assignments$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_links(context.db, context.tag_assignments);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/ai/link\\-assignments/([^/]+)/run$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagConfirmation>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::run_ai_links(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/link\\-assignments/([^/]+)/stop$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagStop>(contract_http::decode_body(body
      ));
      auto result = holder::api::stop_ai_links(
          context.db,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/summary\\-assignments/preview$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::AiSummarySelection>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::preview_ai_summaries(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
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
  if (static const std::regex route("^/ai/summary\\-assignments$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_ai_summaries(context.db, context.tag_assignments);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/ai/summary\\-assignments/([^/]+)/run$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagConfirmation>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::run_ai_summaries(
          context.db,
          context.fts,
          context.git_ops,
          context.registry,
          context.secret_store,
          context.provider_sessions,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/summary\\-assignments/([^/]+)/stop$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiTagStop>(contract_http::decode_body(body
      ));
      auto result = holder::api::stop_ai_summaries(
          context.db,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/assignments$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      const auto values = contract_http::decode_query(query);
      contract_http::check_query_names(values, {"project_id", "cursor"});
      const auto found_project_id = values.find("project_id");
      if (found_project_id == values.end())
        throw std::invalid_argument("missing query parameter: project_id");
      auto arg_project_id = daemon_json::check_text(
          found_project_id->second,
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      std::optional<std::string> arg_cursor;
      if (const auto found = values.find("cursor"); found != values.end())
        arg_cursor = daemon_json::check_text(
            found->second,
            "cursor",
            0,
            std::numeric_limits<std::size_t>::max()
        );
      auto result = holder::api::get_ai_assignments(
          context.db,
          context.tag_assignments,
          std::move(arg_project_id),
          std::move(arg_cursor)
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
  if (static const std::regex route("^/ai/assignments/([^/]+)/undo$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_assignment_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "assignment_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiAssignmentUndoRequest>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::undo_ai_assignment(
          context.db,
          context.fts,
          context.git_ops,
          context.tag_assignments,
          std::move(arg_assignment_id),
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
  if (static const std::regex route("^/ai/runs/([^/]+)/plan$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiPlanDecision>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::decide_ai_plan(
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_run_id),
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
  if (static const std::regex route("^/ai/runs/([^/]+)/connections$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiConnectionDecision>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::decide_ai_connections(
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_run_id),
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
  if (static const std::regex route("^/ai/runs/([^/]+)/edit$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiCardEditDecision>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::decide_ai_edit(
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_run_id),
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
  if (static const std::regex route("^/ai/runs/([^/]+)/cards$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::AiCardDecision>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::decide_ai_cards(
          context.db,
          context.fts,
          context.git_ops,
          std::move(arg_run_id),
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
  if (static const std::regex route("^/ai/runs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runs/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai/runs$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::model::GitLockedError& error) {
      return failure(409, error, true, "repository_locked");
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
  if (static const std::regex route("^/ai/runs/([^/]+)/events$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/openapi\\.yaml$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/openapi\\.json$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai_catalog\\.yaml$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ai_catalog\\.json$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/git_providers\\.yaml$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/git_providers\\.json$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/docs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/docs/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/alive$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ping$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/health$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/bye$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations/([^/]+)/oauth/google\\-drive/authorize$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations/([^/]+)/oauth/google\\-drive/callback$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/resources/([^/]+)/assets/([^/]+)/content$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/recovery\\-snapshot$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations/([^/]+)/binding$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
    } catch (const holder::contract::KeyMissing& error) {
      return failure(409, error, true, "key_missing");
    } catch (const holder::contract::KeyringUnavailable& error) {
      return failure(503, error, true, "keyring_unavailable");
    } catch (const holder::contract::DataCorrupted& error) {
      return failure(500, error, true, "data_corrupted");
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/locations/preferred$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations/([^/]+)/binding$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/locations/([^/]+)/test$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/events/cursor$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/events$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/imports$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/imports/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/scripts/python$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_script_python(context.scripts);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/python/install$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::install_script_python(context.scripts);
      return response{202, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::PythonUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/python/cancel$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::cancel_script_python_install(context.scripts);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/python$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::remove_script_python(context.scripts);
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::PythonBusy& error) {
      return failure(409, error);
    } catch (const holder::scripts::PythonUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/projects/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result =
          holder::api::list_scripts(context.db, context.scripts, std::move(arg_project_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const holder::scripts::ScriptUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_card_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "card_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_script(
          context.db,
          context.scripts,
          std::move(arg_project_id),
          std::move(arg_card_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const holder::scripts::ScriptUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)/permission$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_card_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "card_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_permission = daemon_json::decode<holder::api::ScriptPermission>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::allow_script(
          context.db,
          context.scripts,
          std::move(arg_project_id),
          std::move(arg_card_id),
          std::move(arg_permission)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const holder::scripts::ScriptBusy& error) {
      return failure(409, error);
    } catch (const holder::scripts::ScriptUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)/permission$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_card_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "card_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::forbid_script(
          context.db,
          context.scripts,
          std::move(arg_project_id),
          std::move(arg_card_id)
      );
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const holder::scripts::ScriptUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/projects/([^/]+)/([^/]+)/runs$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_card_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[2].str(), false),
          "card_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::run_script(
          context.db,
          context.scripts,
          std::move(arg_project_id),
          std::move(arg_card_id)
      );
      return response{202, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotAllowed& error) {
      return failure(403, error);
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const holder::scripts::ScriptBusy& error) {
      return failure(409, error);
    } catch (const holder::scripts::ScriptUnavailable& error) {
      return failure(503, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/runs/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::get_script_run(context.scripts, std::move(arg_run_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/scripts/runs/([^/]+)/stop$");
      method == "POST" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_run_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "run_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
      auto result = holder::api::stop_script_run(context.scripts, std::move(arg_run_id));
      return response{200, nlohmann::json{{"ok", true}, {"data", daemon_json::encode(result)}}};
    } catch (const holder::scripts::ScriptNotFound& error) {
      return failure(404, error);
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/ocr\\-packs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/ocr\\-packs/([^/]+)/install$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/translation\\-packs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/translation\\-packs/([^/]+)/install$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/translation/gpu$");
      method == "GET" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto result = holder::api::get_translation_gpu_settings(context.translation_jobs);
      return response{200, daemon_json::encode(result)};
    } catch (const std::invalid_argument& error) {
      return failure(400, error);
    } catch (const std::out_of_range& error) {
      return failure(400, error);
    } catch (const std::exception& error) {
      return failure(500, error);
    }
  }
  if (static const std::regex route("^/translation/gpu$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_request = daemon_json::decode<holder::api::TranslationGpuPreference>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::set_translation_gpu_enabled(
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
  if (static const std::regex route("^/translation/primary\\-language$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/translation/primary\\-language$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/translation\\-language$");
      method == "PUT" && std::regex_match(route_path, match, route)) {
    try {
      contract_http::check_query_names(contract_http::decode_query(query), {});
      auto arg_project_id = daemon_json::check_text(
          contract_http::decode_uri_component(match[1].str(), false),
          "project_id",
          1,
          std::numeric_limits<std::size_t>::max()
      );
      auto arg_request = daemon_json::decode<holder::api::ProjectTranslationLanguage>(
          contract_http::decode_body(body)
      );
      auto result = holder::api::set_project_translation_language(
          context.db,
          context.translation_jobs,
          std::move(arg_project_id),
          std::move(arg_request)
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
  if (static const std::regex route("^/projects/([^/]+)/extractions/([^/]+)/translation\\-needs$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/translation\\-previews$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/translation\\-previews/([^/]+)$");
      method == "GET" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/translation\\-previews/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/extractions/preview$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/extractions/preview/([^/]+)$");
      method == "POST" && std::regex_match(route_path, match, route)) {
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
  if (static const std::regex route("^/projects/([^/]+)/extractions/preview/([^/]+)$");
      method == "DELETE" && std::regex_match(route_path, match, route)) {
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
