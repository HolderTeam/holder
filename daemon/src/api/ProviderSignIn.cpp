#include "api/ProviderSignIn.h"

#include "auth/chadjeopardy/SessionManager.h"

namespace holder::api {
namespace {

using auth::chadjeopardy::SessionManager;
using auth::chadjeopardy::SignInProgress;
using auth::chadjeopardy::SignInStatus;

SessionManager& require_manager(SessionManager* manager, const std::string& provider) {
  if (provider != "chadjeopardy") {
    throw ProviderSignInNotFound("This provider does not support browser sign-in.");
  }
  if (!manager) throw ProviderSignInUnavailable("Provider sign-in requires a local daemon.");
  return *manager;
}

const char* status_name(SignInStatus status) {
  switch (status) {
  case SignInStatus::Pending:
    return "pending";
  case SignInStatus::Connected:
    return "connected";
  case SignInStatus::Cancelled:
    return "cancelled";
  case SignInStatus::Expired:
    return "expired";
  case SignInStatus::Failed:
    return "failed";
  }
  throw std::logic_error("Unknown provider sign-in status");
}

std::optional<std::string> value_if_present(std::string value) {
  if (value.empty()) return std::nullopt;
  return value;
}

AiProviderSignInResponse sign_in_response(SignInProgress progress) {
  return {
      true,
      {std::move(progress.id),
       status_name(progress.status),
       value_if_present(std::move(progress.authorization_url)),
       value_if_present(std::move(progress.message))}
  };
}

AiProviderAccountsResponse accounts_response(SessionManager& manager) {
  AiProviderAccountsResponse response{true, {}};
  for (auto& account : manager.accounts()) {
    response.data.push_back(
        {std::move(account.client_id),
         std::move(account.email),
         account.active,
         account.allows_plan_use}
    );
  }
  return response;
}

} // namespace

AiProviderSignInResponse start_provider_sign_in(
    SessionManager* sessions,
    std::string provider,
    std::optional<std::string> account
) {
  auto& manager = require_manager(sessions, provider);
  try {
    return sign_in_response(manager.start(account));
  } catch (const std::invalid_argument&) {
    throw ProviderSignInNotFound("Unknown provider account.");
  } catch (const std::exception&) {
    throw ProviderSignInUnavailable("Could not start the provider sign-in.");
  }
}

AiProviderSignInResponse get_provider_sign_in(
    SessionManager* sessions,
    std::string provider,
    std::string attempt
) {
  const auto progress = require_manager(sessions, provider).progress(attempt);
  if (!progress) throw ProviderSignInNotFound("Unknown sign-in attempt.");
  return sign_in_response(*progress);
}

AiProviderSignInResponse cancel_provider_sign_in(
    SessionManager* sessions,
    std::string provider,
    std::string attempt
) {
  auto& manager = require_manager(sessions, provider);
  manager.cancel(attempt);
  return get_provider_sign_in(sessions, provider, attempt);
}

AiProviderAccountsResponse list_provider_accounts(SessionManager* sessions, std::string provider) {
  auto& manager = require_manager(sessions, provider);
  try {
    return accounts_response(manager);
  } catch (const std::exception&) {
    throw ProviderSignInUnavailable("Could not read connected provider accounts.");
  }
}

AiProviderPlanModelsResponse list_provider_plan_models(
    SessionManager* sessions,
    std::string provider
) {
  auto& manager = require_manager(sessions, provider);
  AiProviderPlanModelsResponse response{true, {}};
  try {
    for (auto& model : manager.plan_client().models(manager.access_token())) {
      response.data.push_back({std::move(model.id), std::move(model.display_name)});
    }
  } catch (const auth::chadjeopardy::PlanError& error) {
    throw ProviderPlanUnavailable(error.code, error.what());
  } catch (const std::exception&) {
    throw ProviderSignInUnavailable("Connect an account with provider plan permission first.");
  }
  return response;
}

AiProviderAccountsResponse select_provider_account(
    SessionManager* sessions,
    std::string provider,
    std::string account
) {
  auto& manager = require_manager(sessions, provider);
  try {
    if (manager.select(account)) return accounts_response(manager);
  } catch (const std::exception&) {
    throw ProviderSignInUnavailable("Could not select the provider account.");
  }
  throw ProviderSignInNotFound("Unknown provider account.");
}

AiProviderAccountsResponse disconnect_provider_account(
    SessionManager* sessions,
    std::string provider,
    std::string account
) {
  auto& manager = require_manager(sessions, provider);
  try {
    if (manager.disconnect(account)) return accounts_response(manager);
  } catch (const std::exception&) {
    throw ProviderSignInUnavailable("Could not disconnect the provider account.");
  }
  throw ProviderSignInNotFound("Unknown provider account.");
}

} // namespace holder::api
