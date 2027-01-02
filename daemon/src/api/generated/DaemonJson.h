// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// Complete daemon boundary JSON codecs.
#pragma once
#include "api/HttpError.h"
#include "api/generated/ContractJson.h"
#include "api/generated/DaemonTypes.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace daemon_json {
using json = nlohmann::json;
template <typename T> struct codec;

// The number of characters in text, or nothing when it is not well-formed UTF-8.
inline std::optional<std::size_t> utf8_length(std::string_view text) {
  std::size_t count = 0;
  for (std::size_t i = 0; i < text.size(); ++count) {
    const unsigned int lead = static_cast<unsigned char>(text[i]);
    std::size_t size = 1;
    std::uint32_t point = lead;
    if (lead >= 0xC2 && lead <= 0xDF) {
      size = 2, point = lead & 0x1FU;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      size = 3, point = lead & 0x0FU;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      size = 4, point = lead & 0x07U;
    } else if (lead >= 0x80) {
      return std::nullopt;
    }
    if (text.size() - i < size) return std::nullopt;
    for (std::size_t k = 1; k < size; ++k) {
      const unsigned int next = static_cast<unsigned char>(text[i + k]);
      if ((next & 0xC0U) != 0x80) return std::nullopt;
      point = (point << 6U) | (next & 0x3FU);
    }
    if ((size == 3 && (point < 0x800 || (point >= 0xD800 && point <= 0xDFFF))) ||
        (size == 4 && (point < 0x10000 || point > 0x10FFFF)))
      return std::nullopt;
    i += size;
  }
  return count;
}

// Text the contract accepts: UTF-8 without U+0000, its length in characters within bounds.
inline void validate_text(
    std::string_view value,
    const char* name,
    std::size_t minimum,
    std::size_t maximum
) {
  const auto length = utf8_length(value);
  if (!length) throw std::invalid_argument(std::string(name) + " must be UTF-8");
  if (value.find('\0') != std::string_view::npos)
    throw std::invalid_argument(std::string(name) + " must not contain U+0000");
  if (*length < minimum)
    throw std::invalid_argument(
        std::string(name) + (minimum == 1
                                 ? " must not be empty"
                                 : " must be at least " + std::to_string(minimum) + " characters")
    );
  if (*length > maximum)
    throw std::invalid_argument(
        std::string(name) + " must be at most " + std::to_string(maximum) + " characters"
    );
}

inline std::string check_text(
    std::string value,
    const char* name,
    std::size_t minimum,
    std::size_t maximum
) {
  validate_text(value, name, minimum, maximum);
  return value;
}

// Lists and maps of text: every item, key and value is text the contract accepts, of any length.
inline std::vector<std::string> check_text_items(std::vector<std::string> items, const char* name) {
  for (const auto& text : items)
    validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  return items;
}

inline std::map<std::string, std::string> check_text_entries(
    std::map<std::string, std::string> entries,
    const char* name
) {
  const auto key_name = std::string(name) + " key";
  for (const auto& [key, text] : entries) {
    validate_text(key, key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
    validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  }
  return entries;
}

inline std::map<std::string, std::vector<std::string>> check_text_entries(
    std::map<std::string, std::vector<std::string>> entries,
    const char* name
) {
  const auto key_name = std::string(name) + " key";
  for (const auto& [key, values] : entries) {
    validate_text(key, key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
    for (const auto& text : values)
      validate_text(text, name, 0, std::numeric_limits<std::size_t>::max());
  }
  return entries;
}

template <typename T> T check_range(T value, const char* name, T minimum, T maximum) {
  if (value < minimum || value > maximum)
    throw std::invalid_argument(
        std::string(name) + " must be from " + std::to_string(minimum) + " to " +
        std::to_string(maximum)
    );
  return value;
}

inline double check_finite(double value, const char* name) {
  if (!std::isfinite(value))
    throw std::invalid_argument(std::string(name) + " must be a finite number");
  return value;
}

// A field's value, with the field's name on any complaint about it.
template <typename T> T decode_field(const json& value, const char* name) {
  try {
    return codec<T>::decode(value);
  } catch (const std::invalid_argument& error) {
    throw std::invalid_argument(std::string(name) + " " + error.what());
  }
}

// An integer of type T. JSON has one kind of number, so an integer may be written with a fraction
// or an exponent, such as 691.0 or 1e3, as JSON Schema allows; it must be whole and in range.
template <typename T> T decode_integer(const json& value) {
  constexpr auto minimum = std::numeric_limits<T>::min();
  constexpr auto maximum = std::numeric_limits<T>::max();
  if (value.is_number_unsigned()) {
    if (value.get<std::uint64_t>() > static_cast<std::uint64_t>(maximum))
      throw std::invalid_argument("is out of range");
    return static_cast<T>(value.get<std::uint64_t>());
  }
  if (value.is_number_integer()) {
    const auto number = value.get<std::int64_t>();
    if (number < minimum || number > maximum) throw std::invalid_argument("is out of range");
    return static_cast<T>(number);
  }
  if (!value.is_number_float() || std::trunc(value.get<double>()) != value.get<double>())
    throw std::invalid_argument("must be an integer");
  // -minimum, a power of two, is the first double past maximum.
  const auto number = value.get<double>();
  if (number < static_cast<double>(minimum) || number >= -static_cast<double>(minimum))
    throw std::invalid_argument("is out of range");
  return static_cast<T>(number);
}

template <> struct codec<std::int32_t> {
  static json encode(std::int32_t value) { return value; }
  static std::int32_t decode(const json& value) { return decode_integer<std::int32_t>(value); }
};
template <> struct codec<bool> {
  static json encode(bool value) { return value; }
  static bool decode(const json& value) {
    if (!value.is_boolean()) throw std::invalid_argument("must be a boolean");
    return value.get<bool>();
  }
};
template <> struct codec<long long> {
  static json encode(long long value) { return value; }
  static long long decode(const json& value) { return decode_integer<long long>(value); }
};
template <> struct codec<double> {
  static json encode(double value) { return value; }
  static double decode(const json& value) {
    if (!value.is_number()) throw std::invalid_argument("must be a number");
    const double number = value.get<double>();
    if (!std::isfinite(number)) throw std::invalid_argument("must be a finite number");
    return number;
  }
};
template <> struct codec<std::string> {
  static json encode(const std::string& value) { return value; }
  static std::string decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    return value.get<std::string>();
  }
};
template <typename T> struct codec<std::vector<T>> {
  static json encode(const std::vector<T>& value) {
    json result = json::array();
    for (const auto& item : value)
      result.push_back(codec<T>::encode(item));
    return result;
  }
  static std::vector<T> decode(const json& value) {
    if (!value.is_array()) throw std::invalid_argument("must be an array");
    std::vector<T> result;
    for (const auto& item : value)
      result.push_back(codec<T>::decode(item));
    return result;
  }
};
// A map is a JSON object; JSON names its keys, so each is text and appears once.
template <typename T> struct codec<std::map<std::string, T>> {
  static json encode(const std::map<std::string, T>& value) {
    json result = json::object();
    for (const auto& [key, item] : value)
      result[key] = codec<T>::encode(item);
    return result;
  }
  static std::map<std::string, T> decode(const json& value) {
    if (!value.is_object()) throw std::invalid_argument("must be an object");
    std::map<std::string, T> result;
    for (auto it = value.begin(); it != value.end(); ++it) {
      try {
        result.emplace(it.key(), codec<T>::decode(it.value()));
      } catch (const std::invalid_argument& error) {
        throw std::invalid_argument("has " + it.key() + ", which " + error.what());
      }
    }
    return result;
  }
};

template <> struct codec<json> {
  static json encode(const json& value) { return value; }
  static json decode(const json& value) { return value; }
};

inline json decode_json_object(const json& value, const char* name) {
  if (!value.is_object()) throw std::invalid_argument(std::string(name) + " must be an object");
  return value;
}

template <typename T> struct codec<std::optional<T>> {
  static json encode(const std::optional<T>& value) {
    return value ? codec<T>::encode(*value) : json(nullptr);
  }
};

template <typename T = std::string>
std::map<std::string, T> decode_text_map(
    const json& value,
    const char* name,
    const char* value_error,
    std::size_t minimum,
    std::size_t maximum
) {
  if (!value.is_object()) throw std::invalid_argument(std::string(name) + " must be an object");
  std::map<std::string, T> result;
  for (auto it = value.begin(); it != value.end(); ++it) {

    const auto key_name = std::string(name) + " key";
    const auto key =
        check_text(it.key(), key_name.c_str(), 0, std::numeric_limits<std::size_t>::max());
    if constexpr (std::is_same_v<T, std::optional<std::string>>) {
      if (it.value().is_null()) {
        result.emplace(key, std::nullopt);
        continue;
      }
    }
    if (!it.value().is_string()) throw std::invalid_argument(value_error);
    result.emplace(
        key,
        check_text(it.value().get_ref<const std::string&>(), name, minimum, maximum)
    );
  }
  return result;
}

inline std::string check_literal(
    std::string value,
    const char* name,
    std::initializer_list<std::string_view> allowed,
    const char* error = nullptr
) {
  if (std::find(allowed.begin(), allowed.end(), value) == allowed.end())
    throw std::invalid_argument(error ? error : std::string(name) + " has an unknown value");
  return value;
}

template <>
struct codec<holder::contract::DeviceKeyOwner>
    : contract_json::codec<holder::contract::DeviceKeyOwner> {};

template <>
struct codec<holder::contract::DeviceRequest>
    : contract_json::codec<holder::contract::DeviceRequest> {};

template <>
struct codec<holder::contract::Extraction> : contract_json::codec<holder::contract::Extraction> {};

template <>
struct codec<holder::contract::NewTranslation>
    : contract_json::codec<holder::contract::NewTranslation> {};

template <>
struct codec<holder::contract::ProjectStorageLocation>
    : contract_json::codec<holder::contract::ProjectStorageLocation> {};

template <> struct codec<holder::api::Error> {
  static json encode(const holder::api::Error& value);
  static holder::api::Error decode(const json& value);
};
template <> struct codec<holder::api::ErrorResponse> {
  static json encode(const holder::api::ErrorResponse& value);
  static holder::api::ErrorResponse decode(const json& value);
};
template <> struct codec<holder::api::HomeToJoin> {
  static json encode(const holder::api::HomeToJoin& value);
  static holder::api::HomeToJoin decode(const json& value);
};
template <> struct codec<holder::api::HomeInvitation> {
  static json encode(const holder::api::HomeInvitation& value);
  static holder::api::HomeInvitation decode(const json& value);
};
template <> struct codec<holder::api::HomeInvitationNumber> {
  static json encode(const holder::api::HomeInvitationNumber& value);
  static holder::api::HomeInvitationNumber decode(const json& value);
};
template <> struct codec<holder::api::GitHubAccount> {
  static json encode(const holder::api::GitHubAccount& value);
  static holder::api::GitHubAccount decode(const json& value);
};
template <> struct codec<holder::api::GitHubAccountStatus> {
  static json encode(const holder::api::GitHubAccountStatus& value);
  static holder::api::GitHubAccountStatus decode(const json& value);
};
template <> struct codec<holder::api::GitHubSignIn> {
  static json encode(const holder::api::GitHubSignIn& value);
  static holder::api::GitHubSignIn decode(const json& value);
};
template <> struct codec<holder::api::GitHubProjectSharing> {
  static json encode(const holder::api::GitHubProjectSharing& value);
  static holder::api::GitHubProjectSharing decode(const json& value);
};
template <> struct codec<holder::api::GitHubContributor> {
  static json encode(const holder::api::GitHubContributor& value);
  static holder::api::GitHubContributor decode(const json& value);
};
template <> struct codec<holder::api::GitHubInvitation> {
  static json encode(const holder::api::GitHubInvitation& value);
  static holder::api::GitHubInvitation decode(const json& value);
};
template <> struct codec<holder::api::GitHubContributors> {
  static json encode(const holder::api::GitHubContributors& value);
  static holder::api::GitHubContributors decode(const json& value);
};
template <> struct codec<holder::api::GitHubInvitationRequest> {
  static json encode(const holder::api::GitHubInvitationRequest& value);
  static holder::api::GitHubInvitationRequest decode(const json& value);
};
template <> struct codec<holder::api::GitHubInvitationResult> {
  static json encode(const holder::api::GitHubInvitationResult& value);
  static holder::api::GitHubInvitationResult decode(const json& value);
};
template <> struct codec<holder::api::GitHubCancellationResult> {
  static json encode(const holder::api::GitHubCancellationResult& value);
  static holder::api::GitHubCancellationResult decode(const json& value);
};
template <> struct codec<holder::api::GitHubDeviceRemoval> {
  static json encode(const holder::api::GitHubDeviceRemoval& value);
  static holder::api::GitHubDeviceRemoval decode(const json& value);
};
template <> struct codec<holder::api::GitHubContributorRemoval> {
  static json encode(const holder::api::GitHubContributorRemoval& value);
  static holder::api::GitHubContributorRemoval decode(const json& value);
};
template <> struct codec<holder::api::GitHubSetupResult> {
  static json encode(const holder::api::GitHubSetupResult& value);
  static holder::api::GitHubSetupResult decode(const json& value);
};
template <> struct codec<holder::api::GitHubShareFileRequest> {
  static json encode(const holder::api::GitHubShareFileRequest& value);
  static holder::api::GitHubShareFileRequest decode(const json& value);
};
template <> struct codec<holder::api::GitHubShareFile> {
  static json encode(const holder::api::GitHubShareFile& value);
  static holder::api::GitHubShareFile decode(const json& value);
};
template <> struct codec<holder::api::GitHubJoinRequest> {
  static json encode(const holder::api::GitHubJoinRequest& value);
  static holder::api::GitHubJoinRequest decode(const json& value);
};
template <> struct codec<holder::api::GitHubJoinResult> {
  static json encode(const holder::api::GitHubJoinResult& value);
  static holder::api::GitHubJoinResult decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSignIn> {
  static json encode(const holder::api::AiProviderSignIn& value);
  static holder::api::AiProviderSignIn decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSignInResponse> {
  static json encode(const holder::api::AiProviderSignInResponse& value);
  static holder::api::AiProviderSignInResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderAccount> {
  static json encode(const holder::api::AiProviderAccount& value);
  static holder::api::AiProviderAccount decode(const json& value);
};
template <> struct codec<holder::api::AiProviderAccountsResponse> {
  static json encode(const holder::api::AiProviderAccountsResponse& value);
  static holder::api::AiProviderAccountsResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderPlanModel> {
  static json encode(const holder::api::AiProviderPlanModel& value);
  static holder::api::AiProviderPlanModel decode(const json& value);
};
template <> struct codec<holder::api::AiProviderPlanModelsResponse> {
  static json encode(const holder::api::AiProviderPlanModelsResponse& value);
  static holder::api::AiProviderPlanModelsResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderDisconnect> {
  static json encode(const holder::api::AiProviderDisconnect& value);
  static holder::api::AiProviderDisconnect decode(const json& value);
};
template <> struct codec<holder::api::AiProviderDisconnectResponse> {
  static json encode(const holder::api::AiProviderDisconnectResponse& value);
  static holder::api::AiProviderDisconnectResponse decode(const json& value);
};
template <> struct codec<holder::api::AiLocalModelConfigData> {
  static json encode(const holder::api::AiLocalModelConfigData& value);
  static holder::api::AiLocalModelConfigData decode(const json& value);
};
template <> struct codec<holder::api::AiLocalModelConfigResponse> {
  static json encode(const holder::api::AiLocalModelConfigResponse& value);
  static holder::api::AiLocalModelConfigResponse decode(const json& value);
};
template <> struct codec<holder::api::AiLocalModelConfigUpdateRequest> {
  static json encode(const holder::api::AiLocalModelConfigUpdateRequest& value);
  static holder::api::AiLocalModelConfigUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiProjectCloudAccess> {
  static json encode(const holder::api::AiProjectCloudAccess& value);
  static holder::api::AiProjectCloudAccess decode(const json& value);
};
template <> struct codec<holder::api::AiCloudAccess> {
  static json encode(const holder::api::AiCloudAccess& value);
  static holder::api::AiCloudAccess decode(const json& value);
};
template <> struct codec<holder::api::AiProjectAccessResponse> {
  static json encode(const holder::api::AiProjectAccessResponse& value);
  static holder::api::AiProjectAccessResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProjectAccessUpdate> {
  static json encode(const holder::api::AiProjectAccessUpdate& value);
  static holder::api::AiProjectAccessUpdate decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSetting> {
  static json encode(const holder::api::AiProviderSetting& value);
  static holder::api::AiProviderSetting decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingsData> {
  static json encode(const holder::api::AiProviderSettingsData& value);
  static holder::api::AiProviderSettingsData decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingsResponse> {
  static json encode(const holder::api::AiProviderSettingsResponse& value);
  static holder::api::AiProviderSettingsResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingUpdateRequest> {
  static json encode(const holder::api::AiProviderSettingUpdateRequest& value);
  static holder::api::AiProviderSettingUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingResponse> {
  static json encode(const holder::api::AiProviderSettingResponse& value);
  static holder::api::AiProviderSettingResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingDeleteData> {
  static json encode(const holder::api::AiProviderSettingDeleteData& value);
  static holder::api::AiProviderSettingDeleteData decode(const json& value);
};
template <> struct codec<holder::api::AiProviderSettingDeleteResponse> {
  static json encode(const holder::api::AiProviderSettingDeleteResponse& value);
  static holder::api::AiProviderSettingDeleteResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredential> {
  static json encode(const holder::api::AiProviderCredential& value);
  static holder::api::AiProviderCredential decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialsListData> {
  static json encode(const holder::api::AiProviderCredentialsListData& value);
  static holder::api::AiProviderCredentialsListData decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialsListResponse> {
  static json encode(const holder::api::AiProviderCredentialsListResponse& value);
  static holder::api::AiProviderCredentialsListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialUpsertRequest> {
  static json encode(const holder::api::AiProviderCredentialUpsertRequest& value);
  static holder::api::AiProviderCredentialUpsertRequest decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialUpsertResponse> {
  static json encode(const holder::api::AiProviderCredentialUpsertResponse& value);
  static holder::api::AiProviderCredentialUpsertResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialDeleteResponseData> {
  static json encode(const holder::api::AiProviderCredentialDeleteResponseData& value);
  static holder::api::AiProviderCredentialDeleteResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCredentialDeleteResponse> {
  static json encode(const holder::api::AiProviderCredentialDeleteResponse& value);
  static holder::api::AiProviderCredentialDeleteResponse decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogApi> {
  static json encode(const holder::api::AiProviderCatalogApi& value);
  static holder::api::AiProviderCatalogApi decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogAuth> {
  static json encode(const holder::api::AiProviderCatalogAuth& value);
  static holder::api::AiProviderCatalogAuth decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogModelLimits> {
  static json encode(const holder::api::AiProviderCatalogModelLimits& value);
  static holder::api::AiProviderCatalogModelLimits decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogModel> {
  static json encode(const holder::api::AiProviderCatalogModel& value);
  static holder::api::AiProviderCatalogModel decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogProvider> {
  static json encode(const holder::api::AiProviderCatalogProvider& value);
  static holder::api::AiProviderCatalogProvider decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogResponseData> {
  static json encode(const holder::api::AiProviderCatalogResponseData& value);
  static holder::api::AiProviderCatalogResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiProviderCatalogResponse> {
  static json encode(const holder::api::AiProviderCatalogResponse& value);
  static holder::api::AiProviderCatalogResponse decode(const json& value);
};
template <> struct codec<holder::api::AiNudge> {
  static json encode(const holder::api::AiNudge& value);
  static holder::api::AiNudge decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeListData> {
  static json encode(const holder::api::AiNudgeListData& value);
  static holder::api::AiNudgeListData decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeListResponse> {
  static json encode(const holder::api::AiNudgeListResponse& value);
  static holder::api::AiNudgeListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeCandidate> {
  static json encode(const holder::api::AiNudgeCandidate& value);
  static holder::api::AiNudgeCandidate decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeEvaluateData> {
  static json encode(const holder::api::AiNudgeEvaluateData& value);
  static holder::api::AiNudgeEvaluateData decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeEvaluateResponse> {
  static json encode(const holder::api::AiNudgeEvaluateResponse& value);
  static holder::api::AiNudgeEvaluateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeDismissData> {
  static json encode(const holder::api::AiNudgeDismissData& value);
  static holder::api::AiNudgeDismissData decode(const json& value);
};
template <> struct codec<holder::api::AiNudgeDismissResponse> {
  static json encode(const holder::api::AiNudgeDismissResponse& value);
  static holder::api::AiNudgeDismissResponse decode(const json& value);
};
template <> struct codec<holder::api::RunnerPullProgress> {
  static json encode(const holder::api::RunnerPullProgress& value);
  static holder::api::RunnerPullProgress decode(const json& value);
};
template <> struct codec<holder::api::RunnerPullJob> {
  static json encode(const holder::api::RunnerPullJob& value);
  static holder::api::RunnerPullJob decode(const json& value);
};
template <> struct codec<holder::api::RunnerPullStatusResponse> {
  static json encode(const holder::api::RunnerPullStatusResponse& value);
  static holder::api::RunnerPullStatusResponse decode(const json& value);
};
template <> struct codec<holder::api::PostAiRunnerPullRequest> {
  static json encode(const holder::api::PostAiRunnerPullRequest& value);
  static holder::api::PostAiRunnerPullRequest decode(const json& value);
};
template <> struct codec<holder::api::RunnerPullStartResponseData> {
  static json encode(const holder::api::RunnerPullStartResponseData& value);
  static holder::api::RunnerPullStartResponseData decode(const json& value);
};
template <> struct codec<holder::api::RunnerPullStartResponse> {
  static json encode(const holder::api::RunnerPullStartResponse& value);
  static holder::api::RunnerPullStartResponse decode(const json& value);
};
template <> struct codec<holder::api::LocalModel> {
  static json encode(const holder::api::LocalModel& value);
  static holder::api::LocalModel decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerRuntime> {
  static json encode(const holder::api::AiRunnerRuntime& value);
  static holder::api::AiRunnerRuntime decode(const json& value);
};
template <> struct codec<holder::api::AiRunner> {
  static json encode(const holder::api::AiRunner& value);
  static holder::api::AiRunner decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerListResponseData> {
  static json encode(const holder::api::AiRunnerListResponseData& value);
  static holder::api::AiRunnerListResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerListResponse> {
  static json encode(const holder::api::AiRunnerListResponse& value);
  static holder::api::AiRunnerListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerResponse> {
  static json encode(const holder::api::AiRunnerResponse& value);
  static holder::api::AiRunnerResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerCreateRequest> {
  static json encode(const holder::api::AiRunnerCreateRequest& value);
  static holder::api::AiRunnerCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerUpdateRequest> {
  static json encode(const holder::api::AiRunnerUpdateRequest& value);
  static holder::api::AiRunnerUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerDeleteResponseData> {
  static json encode(const holder::api::AiRunnerDeleteResponseData& value);
  static holder::api::AiRunnerDeleteResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiRunnerDeleteResponse> {
  static json encode(const holder::api::AiRunnerDeleteResponse& value);
  static holder::api::AiRunnerDeleteResponse decode(const json& value);
};
template <> struct codec<holder::api::AiStatusData> {
  static json encode(const holder::api::AiStatusData& value);
  static holder::api::AiStatusData decode(const json& value);
};
template <> struct codec<holder::api::AiStatusResponse> {
  static json encode(const holder::api::AiStatusResponse& value);
  static holder::api::AiStatusResponse decode(const json& value);
};
template <> struct codec<holder::api::CasteInfo> {
  static json encode(const holder::api::CasteInfo& value);
  static holder::api::CasteInfo decode(const json& value);
};
template <> struct codec<holder::api::CasteRecommendedModel> {
  static json encode(const holder::api::CasteRecommendedModel& value);
  static holder::api::CasteRecommendedModel decode(const json& value);
};
template <> struct codec<holder::api::RunnerCapabilitiesData> {
  static json encode(const holder::api::RunnerCapabilitiesData& value);
  static holder::api::RunnerCapabilitiesData decode(const json& value);
};
template <> struct codec<holder::api::RunnerCapabilitiesResponse> {
  static json encode(const holder::api::RunnerCapabilitiesResponse& value);
  static holder::api::RunnerCapabilitiesResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThread> {
  static json encode(const holder::api::AiThread& value);
  static holder::api::AiThread decode(const json& value);
};
template <> struct codec<holder::api::AiThreadListResponse> {
  static json encode(const holder::api::AiThreadListResponse& value);
  static holder::api::AiThreadListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadGetResponse> {
  static json encode(const holder::api::AiThreadGetResponse& value);
  static holder::api::AiThreadGetResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateRequest> {
  static json encode(const holder::api::AiThreadCreateRequest& value);
  static holder::api::AiThreadCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateResponseData> {
  static json encode(const holder::api::AiThreadCreateResponseData& value);
  static holder::api::AiThreadCreateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiThreadCreateResponse> {
  static json encode(const holder::api::AiThreadCreateResponse& value);
  static holder::api::AiThreadCreateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiThreadUpdateRequest> {
  static json encode(const holder::api::AiThreadUpdateRequest& value);
  static holder::api::AiThreadUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiThreadPatchResponseData> {
  static json encode(const holder::api::AiThreadPatchResponseData& value);
  static holder::api::AiThreadPatchResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiThreadPatchResponse> {
  static json encode(const holder::api::AiThreadPatchResponse& value);
  static holder::api::AiThreadPatchResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessage> {
  static json encode(const holder::api::AiMessage& value);
  static holder::api::AiMessage decode(const json& value);
};
template <> struct codec<holder::api::AiMessageListResponse> {
  static json encode(const holder::api::AiMessageListResponse& value);
  static holder::api::AiMessageListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageGetResponse> {
  static json encode(const holder::api::AiMessageGetResponse& value);
  static holder::api::AiMessageGetResponse decode(const json& value);
};
template <> struct codec<holder::api::CardLink> {
  static json encode(const holder::api::CardLink& value);
  static holder::api::CardLink decode(const json& value);
};
template <> struct codec<holder::api::CardLinkListResponse> {
  static json encode(const holder::api::CardLinkListResponse& value);
  static holder::api::CardLinkListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateRequest> {
  static json encode(const holder::api::AiMessageCreateRequest& value);
  static holder::api::AiMessageCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateResponseData> {
  static json encode(const holder::api::AiMessageCreateResponseData& value);
  static holder::api::AiMessageCreateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCreateResponse> {
  static json encode(const holder::api::AiMessageCreateResponse& value);
  static holder::api::AiMessageCreateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateRequest> {
  static json encode(const holder::api::AiMessageUpdateRequest& value);
  static holder::api::AiMessageUpdateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateResponseData> {
  static json encode(const holder::api::AiMessageUpdateResponseData& value);
  static holder::api::AiMessageUpdateResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageUpdateResponse> {
  static json encode(const holder::api::AiMessageUpdateResponse& value);
  static holder::api::AiMessageUpdateResponse decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureRequest> {
  static json encode(const holder::api::AiMessageCaptureRequest& value);
  static holder::api::AiMessageCaptureRequest decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureResponseData> {
  static json encode(const holder::api::AiMessageCaptureResponseData& value);
  static holder::api::AiMessageCaptureResponseData decode(const json& value);
};
template <> struct codec<holder::api::AiMessageCaptureResponse> {
  static json encode(const holder::api::AiMessageCaptureResponse& value);
  static holder::api::AiMessageCaptureResponse decode(const json& value);
};
template <> struct codec<holder::api::CardLinkCreateRequest> {
  static json encode(const holder::api::CardLinkCreateRequest& value);
  static holder::api::CardLinkCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::CardLinkCreateResponse> {
  static json encode(const holder::api::CardLinkCreateResponse& value);
  static holder::api::CardLinkCreateResponse decode(const json& value);
};
template <> struct codec<holder::api::CardLinkDeleteRequest> {
  static json encode(const holder::api::CardLinkDeleteRequest& value);
  static holder::api::CardLinkDeleteRequest decode(const json& value);
};
template <> struct codec<holder::api::AiTagSelection> {
  static json encode(const holder::api::AiTagSelection& value);
  static holder::api::AiTagSelection decode(const json& value);
};
template <> struct codec<holder::api::AiTagPermission> {
  static json encode(const holder::api::AiTagPermission& value);
  static holder::api::AiTagPermission decode(const json& value);
};
template <> struct codec<holder::api::AiTagPermissions> {
  static json encode(const holder::api::AiTagPermissions& value);
  static holder::api::AiTagPermissions decode(const json& value);
};
template <> struct codec<holder::api::AiTagConfirmation> {
  static json encode(const holder::api::AiTagConfirmation& value);
  static holder::api::AiTagConfirmation decode(const json& value);
};
template <> struct codec<holder::api::AiTagStop> {
  static json encode(const holder::api::AiTagStop& value);
  static holder::api::AiTagStop decode(const json& value);
};
template <> struct codec<holder::api::AiLinkSelection> {
  static json encode(const holder::api::AiLinkSelection& value);
  static holder::api::AiLinkSelection decode(const json& value);
};
template <> struct codec<holder::api::AiLinkPermission> {
  static json encode(const holder::api::AiLinkPermission& value);
  static holder::api::AiLinkPermission decode(const json& value);
};
template <> struct codec<holder::api::AiLinkPermissions> {
  static json encode(const holder::api::AiLinkPermissions& value);
  static holder::api::AiLinkPermissions decode(const json& value);
};
template <> struct codec<holder::api::AiSummarySelection> {
  static json encode(const holder::api::AiSummarySelection& value);
  static holder::api::AiSummarySelection decode(const json& value);
};
template <> struct codec<holder::api::AiSummaryPermission> {
  static json encode(const holder::api::AiSummaryPermission& value);
  static holder::api::AiSummaryPermission decode(const json& value);
};
template <> struct codec<holder::api::AiSummaryPermissions> {
  static json encode(const holder::api::AiSummaryPermissions& value);
  static holder::api::AiSummaryPermissions decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentChange> {
  static json encode(const holder::api::AiAssignmentChange& value);
  static holder::api::AiAssignmentChange decode(const json& value);
};
template <> struct codec<holder::api::AiAssignment> {
  static json encode(const holder::api::AiAssignment& value);
  static holder::api::AiAssignment decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentPage> {
  static json encode(const holder::api::AiAssignmentPage& value);
  static holder::api::AiAssignmentPage decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentUndoRequest> {
  static json encode(const holder::api::AiAssignmentUndoRequest& value);
  static holder::api::AiAssignmentUndoRequest decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentUndoChange> {
  static json encode(const holder::api::AiAssignmentUndoChange& value);
  static holder::api::AiAssignmentUndoChange decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentUndo> {
  static json encode(const holder::api::AiAssignmentUndo& value);
  static holder::api::AiAssignmentUndo decode(const json& value);
};
template <> struct codec<holder::api::AiAssignmentUndoResponse> {
  static json encode(const holder::api::AiAssignmentUndoResponse& value);
  static holder::api::AiAssignmentUndoResponse decode(const json& value);
};
template <> struct codec<holder::api::AiPlanChange> {
  static json encode(const holder::api::AiPlanChange& value);
  static holder::api::AiPlanChange decode(const json& value);
};
template <> struct codec<holder::api::AiPlanDecision> {
  static json encode(const holder::api::AiPlanDecision& value);
  static holder::api::AiPlanDecision decode(const json& value);
};
template <> struct codec<holder::api::AiCardOutcome> {
  static json encode(const holder::api::AiCardOutcome& value);
  static holder::api::AiCardOutcome decode(const json& value);
};
template <> struct codec<holder::api::AiCardDecisionResponse> {
  static json encode(const holder::api::AiCardDecisionResponse& value);
  static holder::api::AiCardDecisionResponse decode(const json& value);
};
template <> struct codec<holder::api::AiConnectionAddition> {
  static json encode(const holder::api::AiConnectionAddition& value);
  static holder::api::AiConnectionAddition decode(const json& value);
};
template <> struct codec<holder::api::AiConnectionDecision> {
  static json encode(const holder::api::AiConnectionDecision& value);
  static holder::api::AiConnectionDecision decode(const json& value);
};
template <> struct codec<holder::api::AiCardEditDecision> {
  static json encode(const holder::api::AiCardEditDecision& value);
  static holder::api::AiCardEditDecision decode(const json& value);
};
template <> struct codec<holder::api::AiCardDraft> {
  static json encode(const holder::api::AiCardDraft& value);
  static holder::api::AiCardDraft decode(const json& value);
};
template <> struct codec<holder::api::AiCardDecision> {
  static json encode(const holder::api::AiCardDecision& value);
  static holder::api::AiCardDecision decode(const json& value);
};
template <> struct codec<holder::api::AiRunItem> {
  static json encode(const holder::api::AiRunItem& value);
  static holder::api::AiRunItem decode(const json& value);
};
template <> struct codec<holder::api::AiRunListResponse> {
  static json encode(const holder::api::AiRunListResponse& value);
  static holder::api::AiRunListResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunGetResponse> {
  static json encode(const holder::api::AiRunGetResponse& value);
  static holder::api::AiRunGetResponse decode(const json& value);
};
template <> struct codec<holder::api::AiRunCreateRequest> {
  static json encode(const holder::api::AiRunCreateRequest& value);
  static holder::api::AiRunCreateRequest decode(const json& value);
};
template <> struct codec<holder::api::AiRunEventData> {
  static json encode(const holder::api::AiRunEventData& value);
  static holder::api::AiRunEventData decode(const json& value);
};
template <> struct codec<holder::api::AiStreamResyncData> {
  static json encode(const holder::api::AiStreamResyncData& value);
  static holder::api::AiStreamResyncData decode(const json& value);
};
template <> struct codec<holder::api::AliveResponse> {
  static json encode(const holder::api::AliveResponse& value);
  static holder::api::AliveResponse decode(const json& value);
};
template <> struct codec<holder::api::HealthPrivacy> {
  static json encode(const holder::api::HealthPrivacy& value);
  static holder::api::HealthPrivacy decode(const json& value);
};
template <> struct codec<holder::api::HealthData> {
  static json encode(const holder::api::HealthData& value);
  static holder::api::HealthData decode(const json& value);
};
template <> struct codec<holder::api::HealthResponse> {
  static json encode(const holder::api::HealthResponse& value);
  static holder::api::HealthResponse decode(const json& value);
};
template <> struct codec<holder::api::ByeResponse> {
  static json encode(const holder::api::ByeResponse& value);
  static holder::api::ByeResponse decode(const json& value);
};
template <> struct codec<holder::api::GoogleDriveAuthorization> {
  static json encode(const holder::api::GoogleDriveAuthorization& value);
  static holder::api::GoogleDriveAuthorization decode(const json& value);
};
template <> struct codec<holder::api::GoogleDriveAuthorizeResponse> {
  static json encode(const holder::api::GoogleDriveAuthorizeResponse& value);
  static holder::api::GoogleDriveAuthorizeResponse decode(const json& value);
};
template <> struct codec<holder::api::LocationBindingRequest> {
  static json encode(const holder::api::LocationBindingRequest& value);
  static holder::api::LocationBindingRequest decode(const json& value);
};
template <> struct codec<holder::api::LocationAction> {
  static json encode(const holder::api::LocationAction& value);
  static holder::api::LocationAction decode(const json& value);
};
template <> struct codec<holder::api::LocationActionResponse> {
  static json encode(const holder::api::LocationActionResponse& value);
  static holder::api::LocationActionResponse decode(const json& value);
};
template <> struct codec<holder::api::StorageLocationListResponse> {
  static json encode(const holder::api::StorageLocationListResponse& value);
  static holder::api::StorageLocationListResponse decode(const json& value);
};
template <> struct codec<holder::api::PreferredLocationRequest> {
  static json encode(const holder::api::PreferredLocationRequest& value);
  static holder::api::PreferredLocationRequest decode(const json& value);
};
template <> struct codec<holder::api::LocationTest> {
  static json encode(const holder::api::LocationTest& value);
  static holder::api::LocationTest decode(const json& value);
};
template <> struct codec<holder::api::LocationTestResponse> {
  static json encode(const holder::api::LocationTestResponse& value);
  static holder::api::LocationTestResponse decode(const json& value);
};
template <> struct codec<holder::api::EventCheckpoint> {
  static json encode(const holder::api::EventCheckpoint& value);
  static holder::api::EventCheckpoint decode(const json& value);
};
template <> struct codec<holder::api::EventCheckpointResponse> {
  static json encode(const holder::api::EventCheckpointResponse& value);
  static holder::api::EventCheckpointResponse decode(const json& value);
};
template <> struct codec<holder::api::ChangeEventData> {
  static json encode(const holder::api::ChangeEventData& value);
  static holder::api::ChangeEventData decode(const json& value);
};
template <> struct codec<holder::api::EventResyncData> {
  static json encode(const holder::api::EventResyncData& value);
  static holder::api::EventResyncData decode(const json& value);
};
template <> struct codec<holder::api::AssetImportRequest> {
  static json encode(const holder::api::AssetImportRequest& value);
  static holder::api::AssetImportRequest decode(const json& value);
};
template <> struct codec<holder::api::AssetImportJob> {
  static json encode(const holder::api::AssetImportJob& value);
  static holder::api::AssetImportJob decode(const json& value);
};
template <> struct codec<holder::api::ScriptPython> {
  static json encode(const holder::api::ScriptPython& value);
  static holder::api::ScriptPython decode(const json& value);
};
template <> struct codec<holder::api::ScriptRun> {
  static json encode(const holder::api::ScriptRun& value);
  static holder::api::ScriptRun decode(const json& value);
};
template <> struct codec<holder::api::ScriptSummary> {
  static json encode(const holder::api::ScriptSummary& value);
  static holder::api::ScriptSummary decode(const json& value);
};
template <> struct codec<holder::api::ScriptList> {
  static json encode(const holder::api::ScriptList& value);
  static holder::api::ScriptList decode(const json& value);
};
template <> struct codec<holder::api::ScriptDetails> {
  static json encode(const holder::api::ScriptDetails& value);
  static holder::api::ScriptDetails decode(const json& value);
};
template <> struct codec<holder::api::ScriptPermission> {
  static json encode(const holder::api::ScriptPermission& value);
  static holder::api::ScriptPermission decode(const json& value);
};
template <> struct codec<holder::api::ScriptRunDetails> {
  static json encode(const holder::api::ScriptRunDetails& value);
  static holder::api::ScriptRunDetails decode(const json& value);
};
template <> struct codec<holder::api::OcrPack> {
  static json encode(const holder::api::OcrPack& value);
  static holder::api::OcrPack decode(const json& value);
};
template <> struct codec<holder::api::OcrPackCatalog> {
  static json encode(const holder::api::OcrPackCatalog& value);
  static holder::api::OcrPackCatalog decode(const json& value);
};
template <> struct codec<holder::api::TranslationPack> {
  static json encode(const holder::api::TranslationPack& value);
  static holder::api::TranslationPack decode(const json& value);
};
template <> struct codec<holder::api::TranslationPackCatalog> {
  static json encode(const holder::api::TranslationPackCatalog& value);
  static holder::api::TranslationPackCatalog decode(const json& value);
};
template <> struct codec<holder::api::TranslationGpuSettings> {
  static json encode(const holder::api::TranslationGpuSettings& value);
  static holder::api::TranslationGpuSettings decode(const json& value);
};
template <> struct codec<holder::api::TranslationGpuPreference> {
  static json encode(const holder::api::TranslationGpuPreference& value);
  static holder::api::TranslationGpuPreference decode(const json& value);
};
template <> struct codec<holder::api::ProjectTranslationTarget> {
  static json encode(const holder::api::ProjectTranslationTarget& value);
  static holder::api::ProjectTranslationTarget decode(const json& value);
};
template <> struct codec<holder::api::PrimaryTranslationSettings> {
  static json encode(const holder::api::PrimaryTranslationSettings& value);
  static holder::api::PrimaryTranslationSettings decode(const json& value);
};
template <> struct codec<holder::api::PrimaryTranslationLanguage> {
  static json encode(const holder::api::PrimaryTranslationLanguage& value);
  static holder::api::PrimaryTranslationLanguage decode(const json& value);
};
template <> struct codec<holder::api::ProjectTranslationLanguage> {
  static json encode(const holder::api::ProjectTranslationLanguage& value);
  static holder::api::ProjectTranslationLanguage decode(const json& value);
};
template <> struct codec<holder::api::AutomaticPdfTranslationNeeds> {
  static json encode(const holder::api::AutomaticPdfTranslationNeeds& value);
  static holder::api::AutomaticPdfTranslationNeeds decode(const json& value);
};
template <> struct codec<holder::api::TranslationPreviewRequest> {
  static json encode(const holder::api::TranslationPreviewRequest& value);
  static holder::api::TranslationPreviewRequest decode(const json& value);
};
template <> struct codec<holder::api::PlanningStep> {
  static json encode(const holder::api::PlanningStep& value);
  static holder::api::PlanningStep decode(const json& value);
};
template <> struct codec<holder::api::PlanningTrace> {
  static json encode(const holder::api::PlanningTrace& value);
  static holder::api::PlanningTrace decode(const json& value);
};
template <> struct codec<holder::api::TranslationPreviewJob> {
  static json encode(const holder::api::TranslationPreviewJob& value);
  static holder::api::TranslationPreviewJob decode(const json& value);
};
template <> struct codec<holder::api::TranslationPreviewDiscard> {
  static json encode(const holder::api::TranslationPreviewDiscard& value);
  static holder::api::TranslationPreviewDiscard decode(const json& value);
};
template <> struct codec<holder::api::ExtractionPreview> {
  static json encode(const holder::api::ExtractionPreview& value);
  static holder::api::ExtractionPreview decode(const json& value);
};
template <> struct codec<holder::api::ExtractionDecision> {
  static json encode(const holder::api::ExtractionDecision& value);
  static holder::api::ExtractionDecision decode(const json& value);
};
template <> struct codec<holder::api::ExtractionPreviewDiscard> {
  static json encode(const holder::api::ExtractionPreviewDiscard& value);
  static holder::api::ExtractionPreviewDiscard decode(const json& value);
};
inline json codec<holder::api::Error>::encode(const holder::api::Error& value) {
  json result = json::object();
  result["code"] = codec<std::string>::encode(value.code);
  result["message"] = codec<std::string>::encode(value.message);
  return result;
}
inline holder::api::Error codec<holder::api::Error>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "code" && it.key() != "message")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::Error result{};
  if (!value.contains("code")) throw std::invalid_argument("code must be a string");
  if (value.contains("code")) {
    result.code = check_text(
        decode_field<std::string>(value.at("code"), "code"),
        "code",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("message")) throw std::invalid_argument("message must be a string");
  if (value.contains("message")) {
    result.message = check_text(
        decode_field<std::string>(value.at("message"), "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::ErrorResponse>::encode(const holder::api::ErrorResponse& value) {
  json result = json::object();
  if (value.ok != false) throw std::logic_error("invalid error response constant");
  result["ok"] = codec<bool>::encode(value.ok);
  result["error"] = codec<holder::api::Error>::encode(value.error);
  return result;
}
inline holder::api::ErrorResponse codec<holder::api::ErrorResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "error")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ErrorResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("error")) throw std::invalid_argument("error must be an object");
  if (value.contains("error")) {
    result.error = decode_field<holder::api::Error>(value.at("error"), "error");
  }
  return result;
}

inline json codec<holder::api::HomeToJoin>::encode(const holder::api::HomeToJoin& value) {
  json result = json::object();
  result["address"] = codec<std::string>::encode(value.address);
  result["server"] = codec<std::string>::encode(value.server);
  result["account"] = value.account ? codec<std::string>::encode(*value.account) : json(nullptr);
  result["computer"] = value.computer ? codec<std::string>::encode(*value.computer) : json(nullptr);
  result["home_code"] = value.home_code ? codec<std::string>::encode(*value.home_code)
                                        : json(nullptr);
  return result;
}
inline holder::api::HomeToJoin codec<holder::api::HomeToJoin>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "address" && it.key() != "server" && it.key() != "account" &&
        it.key() != "computer" && it.key() != "home_code")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::HomeToJoin result{};
  if (!value.contains("address")) throw std::invalid_argument("address must be a string");
  if (value.contains("address")) {
    result.address = check_text(
        decode_field<std::string>(value.at("address"), "address"),
        "address",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("server")) throw std::invalid_argument("server must be a string");
  if (value.contains("server")) {
    result.server = check_text(
        decode_field<std::string>(value.at("server"), "server"),
        "server",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("account")) throw std::invalid_argument("account must be a string");
  if (value.contains("account")) {
    if (value.at("account").is_null()) {
      result.account.reset();
    } else {
      result.account = check_text(
          decode_field<std::string>(value.at("account"), "account"),
          "account",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("computer")) throw std::invalid_argument("computer must be a string");
  if (value.contains("computer")) {
    if (value.at("computer").is_null()) {
      result.computer.reset();
    } else {
      result.computer = check_text(
          decode_field<std::string>(value.at("computer"), "computer"),
          "computer",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("home_code")) throw std::invalid_argument("home_code must be a string");
  if (value.contains("home_code")) {
    if (value.at("home_code").is_null()) {
      result.home_code.reset();
    } else {
      result.home_code = check_text(
          decode_field<std::string>(value.at("home_code"), "home_code"),
          "home_code",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::HomeInvitation>::encode(const holder::api::HomeInvitation& value) {
  json result = json::object();
  result["invitation_id"] = codec<std::string>::encode(value.invitation_id);
  result["status"] = codec<std::string>::encode(value.status);
  result["code"] = value.code ? codec<std::string>::encode(*value.code) : json(nullptr);
  result["home"] = value.home ? codec<holder::api::HomeToJoin>::encode(*value.home) : json(nullptr);
  result["device_name"] = value.device_name ? codec<std::string>::encode(*value.device_name)
                                            : json(nullptr);
  result["wrong_number"] = codec<bool>::encode(value.wrong_number);
  result["expires_at"] = value.expires_at ? codec<long long>::encode(*value.expires_at)
                                          : json(nullptr);
  result["message"] = value.message ? codec<std::string>::encode(*value.message) : json(nullptr);
  return result;
}
inline holder::api::HomeInvitation codec<holder::api::HomeInvitation>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "invitation_id" && it.key() != "status" && it.key() != "code" &&
        it.key() != "home" && it.key() != "device_name" && it.key() != "wrong_number" &&
        it.key() != "expires_at" && it.key() != "message")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::HomeInvitation result{};
  if (!value.contains("invitation_id"))
    throw std::invalid_argument("invitation_id must be a string");
  if (value.contains("invitation_id")) {
    result.invitation_id = check_text(
        decode_field<std::string>(value.at("invitation_id"), "invitation_id"),
        "invitation_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"starting",
         "waiting_for_device",
         "waiting_for_number",
         "sending",
         "sent",
         "cancelled",
         "expired",
         "wrong_numbers",
         "two_devices",
         "failed"}
    );
  }
  if (!value.contains("code")) throw std::invalid_argument("code must be a string");
  if (value.contains("code")) {
    if (value.at("code").is_null()) {
      result.code.reset();
    } else {
      result.code = check_text(
          decode_field<std::string>(value.at("code"), "code"),
          "code",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("home")) throw std::invalid_argument("home must be an object");
  if (value.contains("home")) {
    if (value.at("home").is_null()) {
      result.home.reset();
    } else {
      result.home = decode_field<holder::api::HomeToJoin>(value.at("home"), "home");
    }
  }
  if (!value.contains("device_name")) throw std::invalid_argument("device_name must be a string");
  if (value.contains("device_name")) {
    if (value.at("device_name").is_null()) {
      result.device_name.reset();
    } else {
      result.device_name = check_text(
          decode_field<std::string>(value.at("device_name"), "device_name"),
          "device_name",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("wrong_number"))
    throw std::invalid_argument("wrong_number must be a boolean");
  if (value.contains("wrong_number")) {
    result.wrong_number = decode_field<bool>(value.at("wrong_number"), "wrong_number");
  }
  if (!value.contains("expires_at")) throw std::invalid_argument("expires_at must be an integer");
  if (value.contains("expires_at")) {
    if (value.at("expires_at").is_null()) {
      result.expires_at.reset();
    } else {
      result.expires_at = decode_field<long long>(value.at("expires_at"), "expires_at");
    }
  }
  if (!value.contains("message")) throw std::invalid_argument("message must be a string");
  if (value.contains("message")) {
    if (value.at("message").is_null()) {
      result.message.reset();
    } else {
      result.message = check_text(
          decode_field<std::string>(value.at("message"), "message"),
          "message",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::HomeInvitationNumber>::encode(
    const holder::api::HomeInvitationNumber& value
) {
  json result = json::object();
  result["number"] = codec<std::string>::encode(value.number);
  return result;
}
inline holder::api::HomeInvitationNumber codec<holder::api::HomeInvitationNumber>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "number") throw std::invalid_argument("there is no field " + it.key());
  holder::api::HomeInvitationNumber result{};
  if (!value.contains("number")) throw std::invalid_argument("number must be a string");
  if (value.contains("number")) {
    result.number = check_text(
        decode_field<std::string>(value.at("number"), "number"),
        "number",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::GitHubAccount>::encode(const holder::api::GitHubAccount& value) {
  json result = json::object();
  result["account_id"] = codec<long long>::encode(value.account_id);
  result["login"] = codec<std::string>::encode(value.login);
  return result;
}
inline holder::api::GitHubAccount codec<holder::api::GitHubAccount>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "account_id" && it.key() != "login")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubAccount result{};
  if (!value.contains("account_id")) throw std::invalid_argument("account_id must be an integer");
  if (value.contains("account_id")) {
    result.account_id = decode_field<long long>(value.at("account_id"), "account_id");
  }
  if (!value.contains("login")) throw std::invalid_argument("login must be a string");
  if (value.contains("login")) {
    result.login = check_text(
        decode_field<std::string>(value.at("login"), "login"),
        "login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::GitHubAccountStatus>::encode(
    const holder::api::GitHubAccountStatus& value
) {
  json result = json::object();
  result["account"] = value.account ? codec<holder::api::GitHubAccount>::encode(*value.account)
                                    : json(nullptr);
  result["needs_sign_in"] = codec<bool>::encode(value.needs_sign_in);
  return result;
}
inline holder::api::GitHubAccountStatus codec<holder::api::GitHubAccountStatus>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "account" && it.key() != "needs_sign_in")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubAccountStatus result{};
  if (!value.contains("account")) throw std::invalid_argument("account must be an object");
  if (value.contains("account")) {
    if (value.at("account").is_null()) {
      result.account.reset();
    } else {
      result.account = decode_field<holder::api::GitHubAccount>(value.at("account"), "account");
    }
  }
  if (!value.contains("needs_sign_in"))
    throw std::invalid_argument("needs_sign_in must be a boolean");
  if (value.contains("needs_sign_in")) {
    result.needs_sign_in = decode_field<bool>(value.at("needs_sign_in"), "needs_sign_in");
  }
  return result;
}

inline json codec<holder::api::GitHubSignIn>::encode(const holder::api::GitHubSignIn& value) {
  json result = json::object();
  result["attempt_id"] = codec<std::string>::encode(value.attempt_id);
  result["status"] = codec<std::string>::encode(value.status);
  result["user_code"] = value.user_code ? codec<std::string>::encode(*value.user_code)
                                        : json(nullptr);
  result["verification_url"] = codec<std::string>::encode(value.verification_url);
  result["expires_at"] = codec<long long>::encode(value.expires_at);
  result["message"] = value.message ? codec<std::string>::encode(*value.message) : json(nullptr);
  return result;
}
inline holder::api::GitHubSignIn codec<holder::api::GitHubSignIn>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "attempt_id" && it.key() != "status" && it.key() != "user_code" &&
        it.key() != "verification_url" && it.key() != "expires_at" && it.key() != "message")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubSignIn result{};
  if (!value.contains("attempt_id")) throw std::invalid_argument("attempt_id must be a string");
  if (value.contains("attempt_id")) {
    result.attempt_id = check_text(
        decode_field<std::string>(value.at("attempt_id"), "attempt_id"),
        "attempt_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"pending", "connected", "cancelled", "declined", "expired", "failed"}
    );
  }
  if (!value.contains("user_code")) throw std::invalid_argument("user_code must be a string");
  if (value.contains("user_code")) {
    if (value.at("user_code").is_null()) {
      result.user_code.reset();
    } else {
      result.user_code = check_text(
          decode_field<std::string>(value.at("user_code"), "user_code"),
          "user_code",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("verification_url"))
    throw std::invalid_argument("verification_url must be a string");
  if (value.contains("verification_url")) {
    result.verification_url = check_text(
        decode_field<std::string>(value.at("verification_url"), "verification_url"),
        "verification_url",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("expires_at")) throw std::invalid_argument("expires_at must be an integer");
  if (value.contains("expires_at")) {
    result.expires_at = decode_field<long long>(value.at("expires_at"), "expires_at");
  }
  if (!value.contains("message")) throw std::invalid_argument("message must be a string");
  if (value.contains("message")) {
    if (value.at("message").is_null()) {
      result.message.reset();
    } else {
      result.message = check_text(
          decode_field<std::string>(value.at("message"), "message"),
          "message",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::GitHubProjectSharing>::encode(
    const holder::api::GitHubProjectSharing& value
) {
  json result = json::object();
  result["repository"] = value.repository ? codec<std::string>::encode(*value.repository)
                                          : json(nullptr);
  result["access"] = value.access ? codec<std::string>::encode(*value.access) : json(nullptr);
  return result;
}
inline holder::api::GitHubProjectSharing codec<holder::api::GitHubProjectSharing>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "repository" && it.key() != "access")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubProjectSharing result{};
  if (!value.contains("repository")) throw std::invalid_argument("repository must be a string");
  if (value.contains("repository")) {
    if (value.at("repository").is_null()) {
      result.repository.reset();
    } else {
      result.repository = check_text(
          decode_field<std::string>(value.at("repository"), "repository"),
          "repository",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("access")) throw std::invalid_argument("access must be an object");
  if (value.contains("access")) {
    if (value.at("access").is_null()) {
      result.access.reset();
    } else {
      result.access = check_literal(
          decode_field<std::string>(value.at("access"), "access"),
          "access",
          {"admin", "write", "read", "not_visible", "unknown"}
      );
    }
  }
  return result;
}

inline json codec<holder::api::GitHubContributor>::encode(
    const holder::api::GitHubContributor& value
) {
  json result = json::object();
  result["account_id"] = codec<long long>::encode(value.account_id);
  result["login"] = codec<std::string>::encode(value.login);
  result["owner"] = codec<bool>::encode(value.owner);
  result["can_push"] = value.can_push ? codec<bool>::encode(*value.can_push) : json(nullptr);
  return result;
}
inline holder::api::GitHubContributor codec<holder::api::GitHubContributor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "account_id" && it.key() != "login" && it.key() != "owner" &&
        it.key() != "can_push")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubContributor result{};
  if (!value.contains("account_id")) throw std::invalid_argument("account_id must be an integer");
  if (value.contains("account_id")) {
    result.account_id = decode_field<long long>(value.at("account_id"), "account_id");
  }
  if (!value.contains("login")) throw std::invalid_argument("login must be a string");
  if (value.contains("login")) {
    result.login = check_text(
        decode_field<std::string>(value.at("login"), "login"),
        "login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("owner")) throw std::invalid_argument("owner must be a boolean");
  if (value.contains("owner")) {
    result.owner = decode_field<bool>(value.at("owner"), "owner");
  }
  if (!value.contains("can_push")) throw std::invalid_argument("can_push must be a boolean");
  if (value.contains("can_push")) {
    if (value.at("can_push").is_null()) {
      result.can_push.reset();
    } else {
      result.can_push = decode_field<bool>(value.at("can_push"), "can_push");
    }
  }
  return result;
}

inline json codec<holder::api::GitHubInvitation>::encode(const holder::api::GitHubInvitation& value
) {
  json result = json::object();
  result["invitation_id"] = codec<long long>::encode(value.invitation_id);
  result["login"] = codec<std::string>::encode(value.login);
  result["expired"] = codec<bool>::encode(value.expired);
  result["account_id"] = value.account_id ? codec<long long>::encode(*value.account_id)
                                          : json(nullptr);
  return result;
}
inline holder::api::GitHubInvitation codec<holder::api::GitHubInvitation>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "invitation_id" && it.key() != "login" && it.key() != "expired" &&
        it.key() != "account_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubInvitation result{};
  if (!value.contains("invitation_id"))
    throw std::invalid_argument("invitation_id must be an integer");
  if (value.contains("invitation_id")) {
    result.invitation_id = decode_field<long long>(value.at("invitation_id"), "invitation_id");
  }
  if (!value.contains("login")) throw std::invalid_argument("login must be a string");
  if (value.contains("login")) {
    result.login = check_text(
        decode_field<std::string>(value.at("login"), "login"),
        "login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("expired")) throw std::invalid_argument("expired must be a boolean");
  if (value.contains("expired")) {
    result.expired = decode_field<bool>(value.at("expired"), "expired");
  }
  if (!value.contains("account_id")) throw std::invalid_argument("account_id must be an integer");
  if (value.contains("account_id")) {
    if (value.at("account_id").is_null()) {
      result.account_id.reset();
    } else {
      result.account_id = decode_field<long long>(value.at("account_id"), "account_id");
    }
  }
  return result;
}

inline json codec<holder::api::GitHubContributors>::encode(
    const holder::api::GitHubContributors& value
) {
  json result = json::object();
  result["repository"] = codec<std::string>::encode(value.repository);
  result["members"] = codec<std::vector<holder::api::GitHubContributor>>::encode(value.members);
  result["invitations"] = codec<std::vector<holder::api::GitHubInvitation>>::encode(
      value.invitations
  );
  result["devices"] = codec<std::vector<holder::contract::DeviceKeyOwner>>::encode(value.devices);
  result["devices_still_syncing"] = codec<std::vector<holder::contract::DeviceKeyOwner>>::encode(
      value.devices_still_syncing
  );
  result["still_listed"] = codec<std::vector<holder::api::GitHubAccount>>::encode(value.still_listed
  );
  return result;
}
inline holder::api::GitHubContributors codec<holder::api::GitHubContributors>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "repository" && it.key() != "members" && it.key() != "invitations" &&
        it.key() != "devices" && it.key() != "devices_still_syncing" && it.key() != "still_listed")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubContributors result{};
  if (!value.contains("repository")) throw std::invalid_argument("repository must be a string");
  if (value.contains("repository")) {
    result.repository = check_text(
        decode_field<std::string>(value.at("repository"), "repository"),
        "repository",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("members")) throw std::invalid_argument("members must be an array");
  if (value.contains("members")) {
    result.members =
        decode_field<std::vector<holder::api::GitHubContributor>>(value.at("members"), "members");
  }
  if (!value.contains("invitations")) throw std::invalid_argument("invitations must be an array");
  if (value.contains("invitations")) {
    result.invitations = decode_field<std::vector<holder::api::GitHubInvitation>>(
        value.at("invitations"),
        "invitations"
    );
  }
  if (!value.contains("devices")) throw std::invalid_argument("devices must be an array");
  if (value.contains("devices")) {
    result.devices =
        decode_field<std::vector<holder::contract::DeviceKeyOwner>>(value.at("devices"), "devices");
  }
  if (!value.contains("devices_still_syncing"))
    throw std::invalid_argument("devices_still_syncing must be an array");
  if (value.contains("devices_still_syncing")) {
    result.devices_still_syncing = decode_field<std::vector<holder::contract::DeviceKeyOwner>>(
        value.at("devices_still_syncing"),
        "devices_still_syncing"
    );
  }
  if (!value.contains("still_listed")) throw std::invalid_argument("still_listed must be an array");
  if (value.contains("still_listed")) {
    result.still_listed = decode_field<std::vector<holder::api::GitHubAccount>>(
        value.at("still_listed"),
        "still_listed"
    );
  }
  return result;
}

inline json codec<holder::api::GitHubInvitationRequest>::encode(
    const holder::api::GitHubInvitationRequest& value
) {
  json result = json::object();
  result["login"] = codec<std::string>::encode(value.login);
  return result;
}
inline holder::api::GitHubInvitationRequest codec<holder::api::GitHubInvitationRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "login") throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubInvitationRequest result{};
  if (!value.contains("login")) throw std::invalid_argument("login must be a string");
  if (value.contains("login")) {
    result.login = check_text(
        decode_field<std::string>(value.at("login"), "login"),
        "login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::GitHubInvitationResult>::encode(
    const holder::api::GitHubInvitationResult& value
) {
  json result = json::object();
  result["outcome"] = codec<std::string>::encode(value.outcome);
  result["invitation_id"] = value.invitation_id ? codec<long long>::encode(*value.invitation_id)
                                                : json(nullptr);
  return result;
}
inline holder::api::GitHubInvitationResult codec<holder::api::GitHubInvitationResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome" && it.key() != "invitation_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubInvitationResult result{};
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"invited", "already_invited", "already_contributor", "granted_push", "no_such_account"}
    );
  }
  if (!value.contains("invitation_id"))
    throw std::invalid_argument("invitation_id must be an integer");
  if (value.contains("invitation_id")) {
    if (value.at("invitation_id").is_null()) {
      result.invitation_id.reset();
    } else {
      result.invitation_id = decode_field<long long>(value.at("invitation_id"), "invitation_id");
    }
  }
  return result;
}

inline json codec<holder::api::GitHubCancellationResult>::encode(
    const holder::api::GitHubCancellationResult& value
) {
  json result = json::object();
  result["outcome"] = codec<std::string>::encode(value.outcome);
  return result;
}
inline holder::api::GitHubCancellationResult codec<holder::api::GitHubCancellationResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome") throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubCancellationResult result{};
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"cancelled", "accepted_first", "still_there", "unconfirmed"}
    );
  }
  return result;
}

inline json codec<holder::api::GitHubDeviceRemoval>::encode(
    const holder::api::GitHubDeviceRemoval& value
) {
  json result = json::object();
  result["deploy_key_id"] = codec<long long>::encode(value.deploy_key_id);
  result["outcome"] = codec<std::string>::encode(value.outcome);
  return result;
}
inline holder::api::GitHubDeviceRemoval codec<holder::api::GitHubDeviceRemoval>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "deploy_key_id" && it.key() != "outcome")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubDeviceRemoval result{};
  if (!value.contains("deploy_key_id"))
    throw std::invalid_argument("deploy_key_id must be an integer");
  if (value.contains("deploy_key_id")) {
    result.deploy_key_id = decode_field<long long>(value.at("deploy_key_id"), "deploy_key_id");
  }
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"removed", "not_forgotten", "still_there", "unsure"}
    );
  }
  return result;
}

inline json codec<holder::api::GitHubContributorRemoval>::encode(
    const holder::api::GitHubContributorRemoval& value
) {
  json result = json::object();
  result["outcome"] = codec<std::string>::encode(value.outcome);
  result["account_gone"] = codec<bool>::encode(value.account_gone);
  result["devices"] = codec<std::vector<holder::api::GitHubDeviceRemoval>>::encode(value.devices);
  result["records_unread"] = codec<bool>::encode(value.records_unread);
  result["problem"] = value.problem ? codec<std::string>::encode(*value.problem) : json(nullptr);
  return result;
}
inline holder::api::GitHubContributorRemoval codec<holder::api::GitHubContributorRemoval>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome" && it.key() != "account_gone" && it.key() != "devices" &&
        it.key() != "records_unread" && it.key() != "problem")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubContributorRemoval result{};
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"removed", "is_owner", "is_yourself", "still_there", "access_elsewhere", "unconfirmed"}
    );
  }
  if (!value.contains("account_gone"))
    throw std::invalid_argument("account_gone must be a boolean");
  if (value.contains("account_gone")) {
    result.account_gone = decode_field<bool>(value.at("account_gone"), "account_gone");
  }
  if (!value.contains("devices")) throw std::invalid_argument("devices must be an array");
  if (value.contains("devices")) {
    result.devices =
        decode_field<std::vector<holder::api::GitHubDeviceRemoval>>(value.at("devices"), "devices");
  }
  if (!value.contains("records_unread"))
    throw std::invalid_argument("records_unread must be a boolean");
  if (value.contains("records_unread")) {
    result.records_unread = decode_field<bool>(value.at("records_unread"), "records_unread");
  }
  if (!value.contains("problem")) throw std::invalid_argument("problem must be an object");
  if (value.contains("problem")) {
    if (value.at("problem").is_null()) {
      result.problem.reset();
    } else {
      result.problem = check_literal(
          decode_field<std::string>(value.at("problem"), "problem"),
          "problem",
          {"github_sign_in_required",
           "github_forbidden",
           "github_not_found",
           "github_rate_limited",
           "github_offline",
           "github_error",
           "keyring_unavailable"}
      );
    }
  }
  return result;
}

inline json codec<holder::api::GitHubSetupResult>::encode(
    const holder::api::GitHubSetupResult& value
) {
  json result = json::object();
  result["outcome"] = codec<std::string>::encode(value.outcome);
  result["repository"] = value.repository ? codec<std::string>::encode(*value.repository)
                                          : json(nullptr);
  result["url"] = value.url ? codec<std::string>::encode(*value.url) : json(nullptr);
  return result;
}
inline holder::api::GitHubSetupResult codec<holder::api::GitHubSetupResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome" && it.key() != "repository" && it.key() != "url")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubSetupResult result{};
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"ready", "app_needed", "permissions_needed", "repository_public"}
    );
  }
  if (!value.contains("repository")) throw std::invalid_argument("repository must be a string");
  if (value.contains("repository")) {
    if (value.at("repository").is_null()) {
      result.repository.reset();
    } else {
      result.repository = check_text(
          decode_field<std::string>(value.at("repository"), "repository"),
          "repository",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("url")) throw std::invalid_argument("url must be a string");
  if (value.contains("url")) {
    if (value.at("url").is_null()) {
      result.url.reset();
    } else {
      result.url = check_text(
          decode_field<std::string>(value.at("url"), "url"),
          "url",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::GitHubShareFileRequest>::encode(
    const holder::api::GitHubShareFileRequest& value
) {
  json result = json::object();
  result["pin"] = codec<std::string>::encode(value.pin);
  result["invitation_id"] = value.invitation_id ? codec<long long>::encode(*value.invitation_id)
                                                : json(nullptr);
  return result;
}
inline holder::api::GitHubShareFileRequest codec<holder::api::GitHubShareFileRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pin" && it.key() != "invitation_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubShareFileRequest result{};
  if (!value.contains("pin")) throw std::invalid_argument("pin must be a string");
  if (value.contains("pin")) {
    result.pin = check_text(
        decode_field<std::string>(value.at("pin"), "pin"),
        "pin",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("invitation_id"))
    throw std::invalid_argument("invitation_id must be an integer");
  if (value.contains("invitation_id")) {
    if (value.at("invitation_id").is_null()) {
      result.invitation_id.reset();
    } else {
      result.invitation_id = decode_field<long long>(value.at("invitation_id"), "invitation_id");
    }
  }
  return result;
}

inline json codec<holder::api::GitHubShareFile>::encode(const holder::api::GitHubShareFile& value) {
  json result = json::object();
  result["file"] = codec<std::string>::encode(value.file);
  return result;
}
inline holder::api::GitHubShareFile codec<holder::api::GitHubShareFile>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "file") throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubShareFile result{};
  if (!value.contains("file")) throw std::invalid_argument("file must be a string");
  if (value.contains("file")) {
    result.file = check_text(
        decode_field<std::string>(value.at("file"), "file"),
        "file",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::GitHubJoinRequest>::encode(
    const holder::api::GitHubJoinRequest& value
) {
  json result = json::object();
  result["file"] = value.file ? codec<std::string>::encode(*value.file) : json(nullptr);
  return result;
}
inline holder::api::GitHubJoinRequest codec<holder::api::GitHubJoinRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "file") throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubJoinRequest result{};
  if (!value.contains("file")) throw std::invalid_argument("file must be a string");
  if (value.contains("file")) {
    if (value.at("file").is_null()) {
      result.file.reset();
    } else {
      result.file = check_text(
          decode_field<std::string>(value.at("file"), "file"),
          "file",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::GitHubJoinResult>::encode(const holder::api::GitHubJoinResult& value
) {
  json result = json::object();
  result["outcome"] = codec<std::string>::encode(value.outcome);
  return result;
}
inline holder::api::GitHubJoinResult codec<holder::api::GitHubJoinResult>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome") throw std::invalid_argument("there is no field " + it.key());
  holder::api::GitHubJoinResult result{};
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_literal(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        {"joined", "already_in", "read_only", "invitation_expired", "not_invited"}
    );
  }
  return result;
}

inline json codec<holder::api::AiProviderSignIn>::encode(const holder::api::AiProviderSignIn& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["status"] = codec<std::string>::encode(value.status);
  result["authorization_url"] = value.authorization_url
                                    ? codec<std::string>::encode(*value.authorization_url)
                                    : json(nullptr);
  result["message"] = value.message ? codec<std::string>::encode(*value.message) : json(nullptr);
  return result;
}
inline holder::api::AiProviderSignIn codec<holder::api::AiProviderSignIn>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSignIn result{};
  if (!value.contains("id")) throw std::invalid_argument("missing id");
  if (value.contains("id")) {
    result.id = decode_field<std::string>(value.at("id"), "id");
  }
  if (!value.contains("status")) throw std::invalid_argument("missing status");
  if (value.contains("status")) {
    result.status = decode_field<std::string>(value.at("status"), "status");
  }
  if (!value.contains("authorization_url"))
    throw std::invalid_argument("missing authorization_url");
  if (value.contains("authorization_url")) {
    if (value.at("authorization_url").is_null()) {
      result.authorization_url.reset();
    } else {
      result.authorization_url =
          decode_field<std::string>(value.at("authorization_url"), "authorization_url");
    }
  }
  if (!value.contains("message")) throw std::invalid_argument("missing message");
  if (value.contains("message")) {
    if (value.at("message").is_null()) {
      result.message.reset();
    } else {
      result.message = decode_field<std::string>(value.at("message"), "message");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderSignInResponse>::encode(
    const holder::api::AiProviderSignInResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderSignIn>::encode(value.data);
  return result;
}
inline holder::api::AiProviderSignInResponse codec<holder::api::AiProviderSignInResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSignInResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderSignIn>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderAccount>::encode(
    const holder::api::AiProviderAccount& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["email"] = codec<std::string>::encode(value.email);
  result["active"] = codec<bool>::encode(value.active);
  result["allows_plan_use"] = codec<bool>::encode(value.allows_plan_use);
  result["needs_sign_in"] = codec<bool>::encode(value.needs_sign_in);
  return result;
}
inline holder::api::AiProviderAccount codec<holder::api::AiProviderAccount>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderAccount result{};
  if (!value.contains("id")) throw std::invalid_argument("missing id");
  if (value.contains("id")) {
    result.id = decode_field<std::string>(value.at("id"), "id");
  }
  if (!value.contains("email")) throw std::invalid_argument("missing email");
  if (value.contains("email")) {
    result.email = decode_field<std::string>(value.at("email"), "email");
  }
  if (!value.contains("active")) throw std::invalid_argument("missing active");
  if (value.contains("active")) {
    result.active = decode_field<bool>(value.at("active"), "active");
  }
  if (!value.contains("allows_plan_use")) throw std::invalid_argument("missing allows_plan_use");
  if (value.contains("allows_plan_use")) {
    result.allows_plan_use = decode_field<bool>(value.at("allows_plan_use"), "allows_plan_use");
  }
  if (!value.contains("needs_sign_in")) throw std::invalid_argument("missing needs_sign_in");
  if (value.contains("needs_sign_in")) {
    result.needs_sign_in = decode_field<bool>(value.at("needs_sign_in"), "needs_sign_in");
  }
  return result;
}

inline json codec<holder::api::AiProviderAccountsResponse>::encode(
    const holder::api::AiProviderAccountsResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiProviderAccount>>::encode(value.data);
  return result;
}
inline holder::api::AiProviderAccountsResponse codec<
    holder::api::AiProviderAccountsResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderAccountsResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data =
        decode_field<std::vector<holder::api::AiProviderAccount>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderPlanModel>::encode(
    const holder::api::AiProviderPlanModel& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["display_name"] = codec<std::string>::encode(value.display_name);
  return result;
}
inline holder::api::AiProviderPlanModel codec<holder::api::AiProviderPlanModel>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderPlanModel result{};
  if (!value.contains("id")) throw std::invalid_argument("missing id");
  if (value.contains("id")) {
    result.id = decode_field<std::string>(value.at("id"), "id");
  }
  if (!value.contains("display_name")) throw std::invalid_argument("missing display_name");
  if (value.contains("display_name")) {
    result.display_name = decode_field<std::string>(value.at("display_name"), "display_name");
  }
  return result;
}

inline json codec<holder::api::AiProviderPlanModelsResponse>::encode(
    const holder::api::AiProviderPlanModelsResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiProviderPlanModel>>::encode(value.data);
  return result;
}
inline holder::api::AiProviderPlanModelsResponse codec<
    holder::api::AiProviderPlanModelsResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderPlanModelsResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data =
        decode_field<std::vector<holder::api::AiProviderPlanModel>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderDisconnect>::encode(
    const holder::api::AiProviderDisconnect& value
) {
  json result = json::object();
  result["accounts"] = codec<std::vector<holder::api::AiProviderAccount>>::encode(value.accounts);
  result["revocation_confirmed"] = codec<bool>::encode(value.revocation_confirmed);
  return result;
}
inline holder::api::AiProviderDisconnect codec<holder::api::AiProviderDisconnect>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderDisconnect result{};
  if (!value.contains("accounts")) throw std::invalid_argument("missing accounts");
  if (value.contains("accounts")) {
    result.accounts =
        decode_field<std::vector<holder::api::AiProviderAccount>>(value.at("accounts"), "accounts");
  }
  if (!value.contains("revocation_confirmed"))
    throw std::invalid_argument("missing revocation_confirmed");
  if (value.contains("revocation_confirmed")) {
    result.revocation_confirmed =
        decode_field<bool>(value.at("revocation_confirmed"), "revocation_confirmed");
  }
  return result;
}

inline json codec<holder::api::AiProviderDisconnectResponse>::encode(
    const holder::api::AiProviderDisconnectResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderDisconnect>::encode(value.data);
  return result;
}
inline holder::api::AiProviderDisconnectResponse codec<
    holder::api::AiProviderDisconnectResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderDisconnectResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderDisconnect>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiLocalModelConfigData>::encode(
    const holder::api::AiLocalModelConfigData& value
) {
  json result = json::object();
  result["fast_model"] = value.fast_model ? codec<std::string>::encode(*value.fast_model)
                                          : json(nullptr);
  result["strong_model"] = value.strong_model ? codec<std::string>::encode(*value.strong_model)
                                              : json(nullptr);
  result["deep_model"] = value.deep_model ? codec<std::string>::encode(*value.deep_model)
                                          : json(nullptr);
  result["updated_at"] = value.updated_at ? codec<long long>::encode(*value.updated_at)
                                          : json(nullptr);
  return result;
}
inline holder::api::AiLocalModelConfigData codec<holder::api::AiLocalModelConfigData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiLocalModelConfigData result{};
  if (!value.contains("fast_model")) throw std::invalid_argument("missing fast_model");
  if (value.contains("fast_model")) {
    if (value.at("fast_model").is_null()) {
      result.fast_model.reset();
    } else {
      result.fast_model = decode_field<std::string>(value.at("fast_model"), "fast_model");
    }
  }
  if (!value.contains("strong_model")) throw std::invalid_argument("missing strong_model");
  if (value.contains("strong_model")) {
    if (value.at("strong_model").is_null()) {
      result.strong_model.reset();
    } else {
      result.strong_model = decode_field<std::string>(value.at("strong_model"), "strong_model");
    }
  }
  if (!value.contains("deep_model")) throw std::invalid_argument("missing deep_model");
  if (value.contains("deep_model")) {
    if (value.at("deep_model").is_null()) {
      result.deep_model.reset();
    } else {
      result.deep_model = decode_field<std::string>(value.at("deep_model"), "deep_model");
    }
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    if (value.at("updated_at").is_null()) {
      result.updated_at.reset();
    } else {
      result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiLocalModelConfigResponse>::encode(
    const holder::api::AiLocalModelConfigResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiLocalModelConfigData>::encode(value.data);
  return result;
}
inline holder::api::AiLocalModelConfigResponse codec<
    holder::api::AiLocalModelConfigResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiLocalModelConfigResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiLocalModelConfigData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiLocalModelConfigUpdateRequest>::encode(
    const holder::api::AiLocalModelConfigUpdateRequest& value
) {
  json result = json::object();
  if (value.fast_model) {
    result["fast_model"] = *value.fast_model ? codec<std::string>::encode(**value.fast_model)
                                             : json(nullptr);
  }
  if (value.strong_model) {
    result["strong_model"] = *value.strong_model ? codec<std::string>::encode(**value.strong_model)
                                                 : json(nullptr);
  }
  if (value.deep_model) {
    result["deep_model"] = *value.deep_model ? codec<std::string>::encode(**value.deep_model)
                                             : json(nullptr);
  }
  if (value.updated_at) {
    result["updated_at"] = *value.updated_at ? codec<long long>::encode(**value.updated_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::AiLocalModelConfigUpdateRequest codec<
    holder::api::AiLocalModelConfigUpdateRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiLocalModelConfigUpdateRequest result{};
  if (value.contains("fast_model")) {
    if (value.at("fast_model").is_null()) {
      result.fast_model.emplace();
    } else {
      result.fast_model = decode_field<std::string>(value.at("fast_model"), "fast_model");
    }
  }
  if (value.contains("strong_model")) {
    if (value.at("strong_model").is_null()) {
      result.strong_model.emplace();
    } else {
      result.strong_model = decode_field<std::string>(value.at("strong_model"), "strong_model");
    }
  }
  if (value.contains("deep_model")) {
    if (value.at("deep_model").is_null()) {
      result.deep_model.emplace();
    } else {
      result.deep_model = decode_field<std::string>(value.at("deep_model"), "deep_model");
    }
  }
  if (value.contains("updated_at")) {
    if (value.at("updated_at").is_null()) {
      result.updated_at.emplace();
    } else {
      result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiProjectCloudAccess>::encode(
    const holder::api::AiProjectCloudAccess& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["cloud_allowed"] = codec<bool>::encode(value.cloud_allowed);
  return result;
}
inline holder::api::AiProjectCloudAccess codec<holder::api::AiProjectCloudAccess>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "cloud_allowed")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiProjectCloudAccess result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("cloud_allowed"))
    throw std::invalid_argument("cloud_allowed must be a boolean");
  if (value.contains("cloud_allowed")) {
    result.cloud_allowed = decode_field<bool>(value.at("cloud_allowed"), "cloud_allowed");
  }
  return result;
}

inline json codec<holder::api::AiCloudAccess>::encode(const holder::api::AiCloudAccess& value) {
  json result = json::object();
  result["cloud_allowed"] = codec<bool>::encode(value.cloud_allowed);
  result["projects"] = codec<std::vector<holder::api::AiProjectCloudAccess>>::encode(value.projects
  );
  return result;
}
inline holder::api::AiCloudAccess codec<holder::api::AiCloudAccess>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cloud_allowed" && it.key() != "projects")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCloudAccess result{};
  if (!value.contains("cloud_allowed"))
    throw std::invalid_argument("cloud_allowed must be a boolean");
  if (value.contains("cloud_allowed")) {
    result.cloud_allowed = decode_field<bool>(value.at("cloud_allowed"), "cloud_allowed");
  }
  if (!value.contains("projects")) throw std::invalid_argument("projects must be an array");
  if (value.contains("projects")) {
    result.projects = decode_field<std::vector<holder::api::AiProjectCloudAccess>>(
        value.at("projects"),
        "projects"
    );
  }
  return result;
}

inline json codec<holder::api::AiProjectAccessResponse>::encode(
    const holder::api::AiProjectAccessResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiCloudAccess>::encode(value.data);
  return result;
}
inline holder::api::AiProjectAccessResponse codec<holder::api::AiProjectAccessResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiProjectAccessResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiCloudAccess>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProjectAccessUpdate>::encode(
    const holder::api::AiProjectAccessUpdate& value
) {
  json result = json::object();
  result["project_id"] = value.project_id ? codec<std::string>::encode(*value.project_id)
                                          : json(nullptr);
  result["cloud_allowed"] = value.cloud_allowed ? codec<bool>::encode(*value.cloud_allowed)
                                                : json(nullptr);
  return result;
}
inline holder::api::AiProjectAccessUpdate codec<holder::api::AiProjectAccessUpdate>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "cloud_allowed")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiProjectAccessUpdate result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    if (value.at("project_id").is_null()) {
      result.project_id.reset();
    } else {
      result.project_id = check_text(
          decode_field<std::string>(value.at("project_id"), "project_id"),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("cloud_allowed"))
    throw std::invalid_argument("cloud_allowed must be a boolean");
  if (value.contains("cloud_allowed")) {
    if (value.at("cloud_allowed").is_null()) {
      result.cloud_allowed.reset();
    } else {
      result.cloud_allowed = decode_field<bool>(value.at("cloud_allowed"), "cloud_allowed");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderSetting>::encode(
    const holder::api::AiProviderSetting& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  result["enabled"] = codec<bool>::encode(value.enabled);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::api::AiProviderSetting codec<holder::api::AiProviderSetting>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSetting result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  if (!value.contains("enabled")) throw std::invalid_argument("missing enabled");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingsData>::encode(
    const holder::api::AiProviderSettingsData& value
) {
  json result = json::object();
  result["providers"] = codec<std::vector<holder::api::AiProviderSetting>>::encode(value.providers);
  return result;
}
inline holder::api::AiProviderSettingsData codec<holder::api::AiProviderSettingsData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingsData result{};
  if (!value.contains("providers")) throw std::invalid_argument("missing providers");
  if (value.contains("providers")) {
    result.providers = decode_field<std::vector<holder::api::AiProviderSetting>>(
        value.at("providers"),
        "providers"
    );
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingsResponse>::encode(
    const holder::api::AiProviderSettingsResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderSettingsData>::encode(value.data);
  return result;
}
inline holder::api::AiProviderSettingsResponse codec<
    holder::api::AiProviderSettingsResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingsResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderSettingsData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingUpdateRequest>::encode(
    const holder::api::AiProviderSettingUpdateRequest& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  result["enabled"] = codec<bool>::encode(value.enabled);
  if (value.updated_at) {
    result["updated_at"] = *value.updated_at ? codec<long long>::encode(**value.updated_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::AiProviderSettingUpdateRequest codec<
    holder::api::AiProviderSettingUpdateRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingUpdateRequest result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  if (!value.contains("enabled")) throw std::invalid_argument("missing enabled");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  if (value.contains("updated_at")) {
    if (value.at("updated_at").is_null()) {
      result.updated_at.emplace();
    } else {
      result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingResponse>::encode(
    const holder::api::AiProviderSettingResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderSetting>::encode(value.data);
  return result;
}
inline holder::api::AiProviderSettingResponse codec<holder::api::AiProviderSettingResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderSetting>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingDeleteData>::encode(
    const holder::api::AiProviderSettingDeleteData& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  return result;
}
inline holder::api::AiProviderSettingDeleteData codec<
    holder::api::AiProviderSettingDeleteData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingDeleteData result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  return result;
}

inline json codec<holder::api::AiProviderSettingDeleteResponse>::encode(
    const holder::api::AiProviderSettingDeleteResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderSettingDeleteData>::encode(value.data);
  return result;
}
inline holder::api::AiProviderSettingDeleteResponse codec<
    holder::api::AiProviderSettingDeleteResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderSettingDeleteResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderSettingDeleteData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderCredential>::encode(
    const holder::api::AiProviderCredential& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  result["configured"] = codec<bool>::encode(value.configured);
  result["api_key_preview"] = codec<std::string>::encode(value.api_key_preview);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::api::AiProviderCredential codec<holder::api::AiProviderCredential>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredential result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  if (!value.contains("configured")) throw std::invalid_argument("missing configured");
  if (value.contains("configured")) {
    result.configured = decode_field<bool>(value.at("configured"), "configured");
  }
  if (!value.contains("api_key_preview")) throw std::invalid_argument("missing api_key_preview");
  if (value.contains("api_key_preview")) {
    result.api_key_preview =
        decode_field<std::string>(value.at("api_key_preview"), "api_key_preview");
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialsListData>::encode(
    const holder::api::AiProviderCredentialsListData& value
) {
  json result = json::object();
  result["providers"] = codec<std::vector<holder::api::AiProviderCredential>>::encode(
      value.providers
  );
  return result;
}
inline holder::api::AiProviderCredentialsListData codec<
    holder::api::AiProviderCredentialsListData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialsListData result{};
  if (!value.contains("providers")) throw std::invalid_argument("missing providers");
  if (value.contains("providers")) {
    result.providers = decode_field<std::vector<holder::api::AiProviderCredential>>(
        value.at("providers"),
        "providers"
    );
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialsListResponse>::encode(
    const holder::api::AiProviderCredentialsListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderCredentialsListData>::encode(value.data);
  return result;
}
inline holder::api::AiProviderCredentialsListResponse codec<
    holder::api::AiProviderCredentialsListResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialsListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data =
        decode_field<holder::api::AiProviderCredentialsListData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialUpsertRequest>::encode(
    const holder::api::AiProviderCredentialUpsertRequest& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  result["api_key"] = codec<std::string>::encode(value.api_key);
  if (value.updated_at) {
    result["updated_at"] = *value.updated_at ? codec<long long>::encode(**value.updated_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::AiProviderCredentialUpsertRequest codec<
    holder::api::AiProviderCredentialUpsertRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialUpsertRequest result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  if (!value.contains("api_key")) throw std::invalid_argument("missing api_key");
  if (value.contains("api_key")) {
    result.api_key = decode_field<std::string>(value.at("api_key"), "api_key");
  }
  if (value.contains("updated_at")) {
    if (value.at("updated_at").is_null()) {
      result.updated_at.emplace();
    } else {
      result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialUpsertResponse>::encode(
    const holder::api::AiProviderCredentialUpsertResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderCredential>::encode(value.data);
  return result;
}
inline holder::api::AiProviderCredentialUpsertResponse codec<
    holder::api::AiProviderCredentialUpsertResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialUpsertResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiProviderCredential>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialDeleteResponseData>::encode(
    const holder::api::AiProviderCredentialDeleteResponseData& value
) {
  json result = json::object();
  result["provider"] = codec<std::string>::encode(value.provider);
  return result;
}
inline holder::api::AiProviderCredentialDeleteResponseData codec<
    holder::api::AiProviderCredentialDeleteResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialDeleteResponseData result{};
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    result.provider = decode_field<std::string>(value.at("provider"), "provider");
  }
  return result;
}

inline json codec<holder::api::AiProviderCredentialDeleteResponse>::encode(
    const holder::api::AiProviderCredentialDeleteResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderCredentialDeleteResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiProviderCredentialDeleteResponse codec<
    holder::api::AiProviderCredentialDeleteResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCredentialDeleteResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data =
        decode_field<holder::api::AiProviderCredentialDeleteResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogApi>::encode(
    const holder::api::AiProviderCatalogApi& value
) {
  json result = json::object();
  if (value.base_url) {
    result["base_url"] = *value.base_url ? codec<std::string>::encode(**value.base_url)
                                         : json(nullptr);
  }
  if (value.kind) {
    result["kind"] = *value.kind ? codec<std::string>::encode(**value.kind) : json(nullptr);
  }
  return result;
}
inline holder::api::AiProviderCatalogApi codec<holder::api::AiProviderCatalogApi>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogApi result{};
  if (value.contains("base_url")) {
    if (value.at("base_url").is_null()) {
      result.base_url.emplace();
    } else {
      result.base_url = decode_field<std::string>(value.at("base_url"), "base_url");
    }
  }
  if (value.contains("kind")) {
    if (value.at("kind").is_null()) {
      result.kind.emplace();
    } else {
      result.kind = decode_field<std::string>(value.at("kind"), "kind");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogAuth>::encode(
    const holder::api::AiProviderCatalogAuth& value
) {
  json result = json::object();
  if (value.type) {
    result["type"] = *value.type ? codec<std::string>::encode(**value.type) : json(nullptr);
  }
  if (value.key_param) {
    result["key_param"] = *value.key_param ? codec<std::string>::encode(**value.key_param)
                                           : json(nullptr);
  }
  if (value.header_name) {
    result["header_name"] = *value.header_name ? codec<std::string>::encode(**value.header_name)
                                               : json(nullptr);
  }
  if (value.bearer_prefix) {
    result["bearer_prefix"] = *value.bearer_prefix
                                  ? codec<std::string>::encode(**value.bearer_prefix)
                                  : json(nullptr);
  }
  return result;
}
inline holder::api::AiProviderCatalogAuth codec<holder::api::AiProviderCatalogAuth>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogAuth result{};
  if (value.contains("type")) {
    if (value.at("type").is_null()) {
      result.type.emplace();
    } else {
      result.type = decode_field<std::string>(value.at("type"), "type");
    }
  }
  if (value.contains("key_param")) {
    if (value.at("key_param").is_null()) {
      result.key_param.emplace();
    } else {
      result.key_param = decode_field<std::string>(value.at("key_param"), "key_param");
    }
  }
  if (value.contains("header_name")) {
    if (value.at("header_name").is_null()) {
      result.header_name.emplace();
    } else {
      result.header_name = decode_field<std::string>(value.at("header_name"), "header_name");
    }
  }
  if (value.contains("bearer_prefix")) {
    if (value.at("bearer_prefix").is_null()) {
      result.bearer_prefix.emplace();
    } else {
      result.bearer_prefix = decode_field<std::string>(value.at("bearer_prefix"), "bearer_prefix");
    }
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogModelLimits>::encode(
    const holder::api::AiProviderCatalogModelLimits& value
) {
  json result = json::object();
  result["rpm"] = codec<long long>::encode(value.rpm);
  result["tpm"] = codec<long long>::encode(value.tpm);
  result["rpd"] = codec<long long>::encode(value.rpd);
  return result;
}
inline holder::api::AiProviderCatalogModelLimits codec<
    holder::api::AiProviderCatalogModelLimits>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogModelLimits result{};
  if (!value.contains("rpm")) throw std::invalid_argument("missing rpm");
  if (value.contains("rpm")) {
    result.rpm = decode_field<long long>(value.at("rpm"), "rpm");
  }
  if (!value.contains("tpm")) throw std::invalid_argument("missing tpm");
  if (value.contains("tpm")) {
    result.tpm = decode_field<long long>(value.at("tpm"), "tpm");
  }
  if (!value.contains("rpd")) throw std::invalid_argument("missing rpd");
  if (value.contains("rpd")) {
    result.rpd = decode_field<long long>(value.at("rpd"), "rpd");
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogModel>::encode(
    const holder::api::AiProviderCatalogModel& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["endpoint"] = codec<std::string>::encode(value.endpoint);
  result["role"] = value.role ? codec<std::string>::encode(*value.role) : json(nullptr);
  result["cost_tier"] = value.cost_tier ? codec<std::string>::encode(*value.cost_tier)
                                        : json(nullptr);
  result["default_for_low_budget"] = codec<bool>::encode(value.default_for_low_budget);
  result["limits"] = codec<holder::api::AiProviderCatalogModelLimits>::encode(value.limits);
  return result;
}
inline holder::api::AiProviderCatalogModel codec<holder::api::AiProviderCatalogModel>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogModel result{};
  if (!value.contains("id")) throw std::invalid_argument("missing id");
  if (value.contains("id")) {
    result.id = decode_field<std::string>(value.at("id"), "id");
  }
  if (!value.contains("endpoint")) throw std::invalid_argument("missing endpoint");
  if (value.contains("endpoint")) {
    result.endpoint = decode_field<std::string>(value.at("endpoint"), "endpoint");
  }
  if (!value.contains("role")) throw std::invalid_argument("missing role");
  if (value.contains("role")) {
    if (value.at("role").is_null()) {
      result.role.reset();
    } else {
      result.role = decode_field<std::string>(value.at("role"), "role");
    }
  }
  if (!value.contains("cost_tier")) throw std::invalid_argument("missing cost_tier");
  if (value.contains("cost_tier")) {
    if (value.at("cost_tier").is_null()) {
      result.cost_tier.reset();
    } else {
      result.cost_tier = decode_field<std::string>(value.at("cost_tier"), "cost_tier");
    }
  }
  if (!value.contains("default_for_low_budget"))
    throw std::invalid_argument("missing default_for_low_budget");
  if (value.contains("default_for_low_budget")) {
    result.default_for_low_budget =
        decode_field<bool>(value.at("default_for_low_budget"), "default_for_low_budget");
  }
  if (!value.contains("limits")) throw std::invalid_argument("missing limits");
  if (value.contains("limits")) {
    result.limits =
        decode_field<holder::api::AiProviderCatalogModelLimits>(value.at("limits"), "limits");
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogProvider>::encode(
    const holder::api::AiProviderCatalogProvider& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["display_name"] = codec<std::string>::encode(value.display_name);
  result["enabled"] = codec<bool>::encode(value.enabled);
  result["configured"] = codec<bool>::encode(value.configured);
  result["cost_tier"] = value.cost_tier ? codec<std::string>::encode(*value.cost_tier)
                                        : json(nullptr);
  result["setup_url"] = value.setup_url ? codec<std::string>::encode(*value.setup_url)
                                        : json(nullptr);
  result["docs_url"] = value.docs_url ? codec<std::string>::encode(*value.docs_url) : json(nullptr);
  result["api_key_label"] = value.api_key_label ? codec<std::string>::encode(*value.api_key_label)
                                                : json(nullptr);
  result["api_key_hint"] = value.api_key_hint ? codec<std::string>::encode(*value.api_key_hint)
                                              : json(nullptr);
  result["api"] = codec<holder::api::AiProviderCatalogApi>::encode(value.api);
  result["auth"] = codec<holder::api::AiProviderCatalogAuth>::encode(value.auth);
  result["models"] = codec<std::vector<holder::api::AiProviderCatalogModel>>::encode(value.models);
  return result;
}
inline holder::api::AiProviderCatalogProvider codec<holder::api::AiProviderCatalogProvider>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogProvider result{};
  if (!value.contains("id")) throw std::invalid_argument("missing id");
  if (value.contains("id")) {
    result.id = decode_field<std::string>(value.at("id"), "id");
  }
  if (!value.contains("display_name")) throw std::invalid_argument("missing display_name");
  if (value.contains("display_name")) {
    result.display_name = decode_field<std::string>(value.at("display_name"), "display_name");
  }
  if (!value.contains("enabled")) throw std::invalid_argument("missing enabled");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  if (!value.contains("configured")) throw std::invalid_argument("missing configured");
  if (value.contains("configured")) {
    result.configured = decode_field<bool>(value.at("configured"), "configured");
  }
  if (!value.contains("cost_tier")) throw std::invalid_argument("missing cost_tier");
  if (value.contains("cost_tier")) {
    if (value.at("cost_tier").is_null()) {
      result.cost_tier.reset();
    } else {
      result.cost_tier = decode_field<std::string>(value.at("cost_tier"), "cost_tier");
    }
  }
  if (!value.contains("setup_url")) throw std::invalid_argument("missing setup_url");
  if (value.contains("setup_url")) {
    if (value.at("setup_url").is_null()) {
      result.setup_url.reset();
    } else {
      result.setup_url = decode_field<std::string>(value.at("setup_url"), "setup_url");
    }
  }
  if (!value.contains("docs_url")) throw std::invalid_argument("missing docs_url");
  if (value.contains("docs_url")) {
    if (value.at("docs_url").is_null()) {
      result.docs_url.reset();
    } else {
      result.docs_url = decode_field<std::string>(value.at("docs_url"), "docs_url");
    }
  }
  if (!value.contains("api_key_label")) throw std::invalid_argument("missing api_key_label");
  if (value.contains("api_key_label")) {
    if (value.at("api_key_label").is_null()) {
      result.api_key_label.reset();
    } else {
      result.api_key_label = decode_field<std::string>(value.at("api_key_label"), "api_key_label");
    }
  }
  if (!value.contains("api_key_hint")) throw std::invalid_argument("missing api_key_hint");
  if (value.contains("api_key_hint")) {
    if (value.at("api_key_hint").is_null()) {
      result.api_key_hint.reset();
    } else {
      result.api_key_hint = decode_field<std::string>(value.at("api_key_hint"), "api_key_hint");
    }
  }
  if (!value.contains("api")) throw std::invalid_argument("missing api");
  if (value.contains("api")) {
    result.api = decode_field<holder::api::AiProviderCatalogApi>(value.at("api"), "api");
  }
  if (!value.contains("auth")) throw std::invalid_argument("missing auth");
  if (value.contains("auth")) {
    result.auth = decode_field<holder::api::AiProviderCatalogAuth>(value.at("auth"), "auth");
  }
  if (!value.contains("models")) throw std::invalid_argument("missing models");
  if (value.contains("models")) {
    result.models = decode_field<std::vector<holder::api::AiProviderCatalogModel>>(
        value.at("models"),
        "models"
    );
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogResponseData>::encode(
    const holder::api::AiProviderCatalogResponseData& value
) {
  json result = json::object();
  result["default_provider"] = value.default_provider
                                   ? codec<std::string>::encode(*value.default_provider)
                                   : json(nullptr);
  result["providers"] = codec<std::vector<holder::api::AiProviderCatalogProvider>>::encode(
      value.providers
  );
  return result;
}
inline holder::api::AiProviderCatalogResponseData codec<
    holder::api::AiProviderCatalogResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogResponseData result{};
  if (!value.contains("default_provider")) throw std::invalid_argument("missing default_provider");
  if (value.contains("default_provider")) {
    if (value.at("default_provider").is_null()) {
      result.default_provider.reset();
    } else {
      result.default_provider =
          decode_field<std::string>(value.at("default_provider"), "default_provider");
    }
  }
  if (!value.contains("providers")) throw std::invalid_argument("missing providers");
  if (value.contains("providers")) {
    result.providers = decode_field<std::vector<holder::api::AiProviderCatalogProvider>>(
        value.at("providers"),
        "providers"
    );
  }
  return result;
}

inline json codec<holder::api::AiProviderCatalogResponse>::encode(
    const holder::api::AiProviderCatalogResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiProviderCatalogResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiProviderCatalogResponse codec<holder::api::AiProviderCatalogResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiProviderCatalogResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data =
        decode_field<holder::api::AiProviderCatalogResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiNudge>::encode(const holder::api::AiNudge& value) {
  json result = json::object();
  result["nudge_id"] = codec<std::string>::encode(value.nudge_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = value.card_id ? codec<std::string>::encode(*value.card_id) : json(nullptr);
  result["title"] = codec<std::string>::encode(value.title);
  result["body"] = codec<std::string>::encode(value.body);
  result["meta_json"] = codec<nlohmann::json>::encode(value.meta_json);
  result["basis_fingerprint"] = value.basis_fingerprint
                                    ? codec<std::string>::encode(*value.basis_fingerprint)
                                    : json(nullptr);
  result["basis_commit"] = value.basis_commit ? codec<std::string>::encode(*value.basis_commit)
                                              : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  if (value.suggestions) {
    result["suggestions"] = *value.suggestions
                                ? codec<std::vector<std::string>>::encode(**value.suggestions)
                                : json(nullptr);
  }
  return result;
}
inline holder::api::AiNudge codec<holder::api::AiNudge>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudge result{};
  if (!value.contains("nudge_id")) throw std::invalid_argument("missing nudge_id");
  if (value.contains("nudge_id")) {
    result.nudge_id = decode_field<std::string>(value.at("nudge_id"), "nudge_id");
  }
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = decode_field<std::string>(value.at("kind"), "kind");
  }
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  if (value.contains("project_id")) {
    result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
  }
  if (!value.contains("card_id")) throw std::invalid_argument("missing card_id");
  if (value.contains("card_id")) {
    if (value.at("card_id").is_null()) {
      result.card_id.reset();
    } else {
      result.card_id = decode_field<std::string>(value.at("card_id"), "card_id");
    }
  }
  if (!value.contains("title")) throw std::invalid_argument("missing title");
  if (value.contains("title")) {
    result.title = decode_field<std::string>(value.at("title"), "title");
  }
  if (!value.contains("body")) throw std::invalid_argument("missing body");
  if (value.contains("body")) {
    result.body = decode_field<std::string>(value.at("body"), "body");
  }
  if (!value.contains("meta_json")) throw std::invalid_argument("missing meta_json");
  if (value.contains("meta_json")) {
    result.meta_json = decode_json_object(value.at("meta_json"), "meta_json");
  }
  if (!value.contains("basis_fingerprint"))
    throw std::invalid_argument("missing basis_fingerprint");
  if (value.contains("basis_fingerprint")) {
    if (value.at("basis_fingerprint").is_null()) {
      result.basis_fingerprint.reset();
    } else {
      result.basis_fingerprint =
          decode_field<std::string>(value.at("basis_fingerprint"), "basis_fingerprint");
    }
  }
  if (!value.contains("basis_commit")) throw std::invalid_argument("missing basis_commit");
  if (value.contains("basis_commit")) {
    if (value.at("basis_commit").is_null()) {
      result.basis_commit.reset();
    } else {
      result.basis_commit = decode_field<std::string>(value.at("basis_commit"), "basis_commit");
    }
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (value.contains("suggestions")) {
    if (value.at("suggestions").is_null()) {
      result.suggestions.emplace();
    } else {
      result.suggestions =
          decode_field<std::vector<std::string>>(value.at("suggestions"), "suggestions");
    }
  }
  return result;
}

inline json codec<holder::api::AiNudgeListData>::encode(const holder::api::AiNudgeListData& value) {
  json result = json::object();
  result["nudges"] = codec<std::vector<holder::api::AiNudge>>::encode(value.nudges);
  return result;
}
inline holder::api::AiNudgeListData codec<holder::api::AiNudgeListData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeListData result{};
  if (!value.contains("nudges")) throw std::invalid_argument("missing nudges");
  if (value.contains("nudges")) {
    result.nudges = decode_field<std::vector<holder::api::AiNudge>>(value.at("nudges"), "nudges");
  }
  return result;
}

inline json codec<holder::api::AiNudgeListResponse>::encode(
    const holder::api::AiNudgeListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiNudgeListData>::encode(value.data);
  return result;
}
inline holder::api::AiNudgeListResponse codec<holder::api::AiNudgeListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiNudgeListData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiNudgeCandidate>::encode(const holder::api::AiNudgeCandidate& value
) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  if (value.card_id) {
    result["card_id"] = *value.card_id ? codec<std::string>::encode(**value.card_id)
                                       : json(nullptr);
  }
  result["created_at"] = codec<long long>::encode(value.created_at);
  if (value.basis_fingerprint) {
    result["basis_fingerprint"] = *value.basis_fingerprint
                                      ? codec<std::string>::encode(**value.basis_fingerprint)
                                      : json(nullptr);
  }
  if (value.basis_commit) {
    result["basis_commit"] = *value.basis_commit ? codec<std::string>::encode(**value.basis_commit)
                                                 : json(nullptr);
  }
  result["facts"] = codec<nlohmann::json>::encode(value.facts);
  return result;
}
inline holder::api::AiNudgeCandidate codec<holder::api::AiNudgeCandidate>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeCandidate result{};
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = check_text(
        decode_field<std::string>(value.at("kind"), "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("card_id")) {
    if (value.at("card_id").is_null()) {
      result.card_id.emplace();
    } else {
      result.card_id = decode_field<std::string>(value.at("card_id"), "card_id");
    }
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (value.contains("basis_fingerprint")) {
    if (value.at("basis_fingerprint").is_null()) {
      result.basis_fingerprint.emplace();
    } else {
      result.basis_fingerprint =
          decode_field<std::string>(value.at("basis_fingerprint"), "basis_fingerprint");
    }
  }
  if (value.contains("basis_commit")) {
    if (value.at("basis_commit").is_null()) {
      result.basis_commit.emplace();
    } else {
      result.basis_commit = decode_field<std::string>(value.at("basis_commit"), "basis_commit");
    }
  }
  if (!value.contains("facts")) throw std::invalid_argument("missing facts");
  if (value.contains("facts")) {
    result.facts = decode_json_object(value.at("facts"), "facts");
  }
  return result;
}

inline json codec<holder::api::AiNudgeEvaluateData>::encode(
    const holder::api::AiNudgeEvaluateData& value
) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["accepted"] = codec<bool>::encode(value.accepted);
  result["should_nudge"] = codec<bool>::encode(value.should_nudge);
  result["reason"] = codec<std::string>::encode(value.reason);
  result["nudge"] = value.nudge ? codec<holder::api::AiNudge>::encode(*value.nudge) : json(nullptr);
  return result;
}
inline holder::api::AiNudgeEvaluateData codec<holder::api::AiNudgeEvaluateData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeEvaluateData result{};
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = decode_field<std::string>(value.at("kind"), "kind");
  }
  if (!value.contains("accepted")) throw std::invalid_argument("missing accepted");
  if (value.contains("accepted")) {
    result.accepted = decode_field<bool>(value.at("accepted"), "accepted");
  }
  if (!value.contains("should_nudge")) throw std::invalid_argument("missing should_nudge");
  if (value.contains("should_nudge")) {
    result.should_nudge = decode_field<bool>(value.at("should_nudge"), "should_nudge");
  }
  if (!value.contains("reason")) throw std::invalid_argument("missing reason");
  if (value.contains("reason")) {
    result.reason = decode_field<std::string>(value.at("reason"), "reason");
  }
  if (!value.contains("nudge")) throw std::invalid_argument("missing nudge");
  if (value.contains("nudge")) {
    if (value.at("nudge").is_null()) {
      result.nudge.reset();
    } else {
      result.nudge = decode_field<holder::api::AiNudge>(value.at("nudge"), "nudge");
    }
  }
  return result;
}

inline json codec<holder::api::AiNudgeEvaluateResponse>::encode(
    const holder::api::AiNudgeEvaluateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiNudgeEvaluateData>::encode(value.data);
  return result;
}
inline holder::api::AiNudgeEvaluateResponse codec<holder::api::AiNudgeEvaluateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeEvaluateResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiNudgeEvaluateData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiNudgeDismissData>::encode(
    const holder::api::AiNudgeDismissData& value
) {
  json result = json::object();
  result["nudge_id"] = codec<std::string>::encode(value.nudge_id);
  result["dismissed"] = codec<bool>::encode(value.dismissed);
  return result;
}
inline holder::api::AiNudgeDismissData codec<holder::api::AiNudgeDismissData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeDismissData result{};
  if (!value.contains("nudge_id")) throw std::invalid_argument("missing nudge_id");
  if (value.contains("nudge_id")) {
    result.nudge_id = decode_field<std::string>(value.at("nudge_id"), "nudge_id");
  }
  if (!value.contains("dismissed")) throw std::invalid_argument("missing dismissed");
  if (value.contains("dismissed")) {
    result.dismissed = decode_field<bool>(value.at("dismissed"), "dismissed");
  }
  return result;
}

inline json codec<holder::api::AiNudgeDismissResponse>::encode(
    const holder::api::AiNudgeDismissResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiNudgeDismissData>::encode(value.data);
  return result;
}
inline holder::api::AiNudgeDismissResponse codec<holder::api::AiNudgeDismissResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiNudgeDismissResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiNudgeDismissData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::RunnerPullProgress>::encode(
    const holder::api::RunnerPullProgress& value
) {
  json result = json::object();
  result["completed"] = codec<long long>::encode(value.completed);
  result["total"] = codec<long long>::encode(value.total);
  result["percent"] = codec<double>::encode(value.percent);
  result["stage"] = codec<std::string>::encode(value.stage);
  return result;
}
inline holder::api::RunnerPullProgress codec<holder::api::RunnerPullProgress>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerPullProgress result{};
  if (!value.contains("completed")) throw std::invalid_argument("missing completed");
  if (value.contains("completed")) {
    result.completed = decode_field<long long>(value.at("completed"), "completed");
  }
  if (!value.contains("total")) throw std::invalid_argument("missing total");
  if (value.contains("total")) {
    result.total = decode_field<long long>(value.at("total"), "total");
  }
  if (!value.contains("percent")) throw std::invalid_argument("missing percent");
  if (value.contains("percent")) {
    result.percent = decode_field<double>(value.at("percent"), "percent");
  }
  if (!value.contains("stage")) throw std::invalid_argument("missing stage");
  if (value.contains("stage")) {
    result.stage = decode_field<std::string>(value.at("stage"), "stage");
  }
  return result;
}

inline json codec<holder::api::RunnerPullJob>::encode(const holder::api::RunnerPullJob& value) {
  json result = json::object();
  result["job_id"] = codec<std::string>::encode(value.job_id);
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  if (value.model_ref) {
    result["model_ref"] = *value.model_ref ? codec<std::string>::encode(**value.model_ref)
                                           : json(nullptr);
  }
  result["model"] = codec<std::string>::encode(value.model);
  result["status"] = codec<std::string>::encode(value.status);
  result["active"] = codec<bool>::encode(value.active);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  if (value.error) {
    result["error"] = *value.error ? codec<std::string>::encode(**value.error) : json(nullptr);
  }
  result["progress"] = codec<holder::api::RunnerPullProgress>::encode(value.progress);
  return result;
}
inline holder::api::RunnerPullJob codec<holder::api::RunnerPullJob>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerPullJob result{};
  if (!value.contains("job_id")) throw std::invalid_argument("missing job_id");
  if (value.contains("job_id")) {
    result.job_id = decode_field<std::string>(value.at("job_id"), "job_id");
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  if (value.contains("model_ref")) {
    if (value.at("model_ref").is_null()) {
      result.model_ref.emplace();
    } else {
      result.model_ref = decode_field<std::string>(value.at("model_ref"), "model_ref");
    }
  }
  if (!value.contains("model")) throw std::invalid_argument("missing model");
  if (value.contains("model")) {
    result.model = decode_field<std::string>(value.at("model"), "model");
  }
  if (!value.contains("status")) throw std::invalid_argument("missing status");
  if (value.contains("status")) {
    result.status = decode_field<std::string>(value.at("status"), "status");
  }
  if (!value.contains("active")) throw std::invalid_argument("missing active");
  if (value.contains("active")) {
    result.active = decode_field<bool>(value.at("active"), "active");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.emplace();
    } else {
      result.error = decode_field<std::string>(value.at("error"), "error");
    }
  }
  if (!value.contains("progress")) throw std::invalid_argument("missing progress");
  if (value.contains("progress")) {
    result.progress =
        decode_field<holder::api::RunnerPullProgress>(value.at("progress"), "progress");
  }
  return result;
}

inline json codec<holder::api::RunnerPullStatusResponse>::encode(
    const holder::api::RunnerPullStatusResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::RunnerPullJob>::encode(value.data);
  return result;
}
inline holder::api::RunnerPullStatusResponse codec<holder::api::RunnerPullStatusResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerPullStatusResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::RunnerPullJob>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::PostAiRunnerPullRequest>::encode(
    const holder::api::PostAiRunnerPullRequest& value
) {
  json result = json::object();
  result["model"] = codec<std::string>::encode(value.model);
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  return result;
}
inline holder::api::PostAiRunnerPullRequest codec<holder::api::PostAiRunnerPullRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::PostAiRunnerPullRequest result{};
  if (!value.contains("model")) throw std::invalid_argument("missing model");
  if (value.contains("model")) {
    result.model = decode_field<std::string>(value.at("model"), "model");
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  return result;
}

inline json codec<holder::api::RunnerPullStartResponseData>::encode(
    const holder::api::RunnerPullStartResponseData& value
) {
  json result = json::object();
  result["job_id"] = codec<std::string>::encode(value.job_id);
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  if (value.model_ref) {
    result["model_ref"] = *value.model_ref ? codec<std::string>::encode(**value.model_ref)
                                           : json(nullptr);
  }
  result["model"] = codec<std::string>::encode(value.model);
  result["status"] = codec<std::string>::encode(value.status);
  return result;
}
inline holder::api::RunnerPullStartResponseData codec<
    holder::api::RunnerPullStartResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerPullStartResponseData result{};
  if (!value.contains("job_id")) throw std::invalid_argument("missing job_id");
  if (value.contains("job_id")) {
    result.job_id = decode_field<std::string>(value.at("job_id"), "job_id");
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  if (value.contains("model_ref")) {
    if (value.at("model_ref").is_null()) {
      result.model_ref.emplace();
    } else {
      result.model_ref = decode_field<std::string>(value.at("model_ref"), "model_ref");
    }
  }
  if (!value.contains("model")) throw std::invalid_argument("missing model");
  if (value.contains("model")) {
    result.model = decode_field<std::string>(value.at("model"), "model");
  }
  if (!value.contains("status")) throw std::invalid_argument("missing status");
  if (value.contains("status")) {
    result.status = decode_field<std::string>(value.at("status"), "status");
  }
  return result;
}

inline json codec<holder::api::RunnerPullStartResponse>::encode(
    const holder::api::RunnerPullStartResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::RunnerPullStartResponseData>::encode(value.data);
  return result;
}
inline holder::api::RunnerPullStartResponse codec<holder::api::RunnerPullStartResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerPullStartResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::RunnerPullStartResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::LocalModel>::encode(const holder::api::LocalModel& value) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  if (value.model_ref) {
    result["model_ref"] = *value.model_ref ? codec<std::string>::encode(**value.model_ref)
                                           : json(nullptr);
  }
  if (value.digest) {
    result["digest"] = *value.digest ? codec<std::string>::encode(**value.digest) : json(nullptr);
  }
  if (value.size) {
    result["size"] = *value.size ? codec<long long>::encode(**value.size) : json(nullptr);
  }
  if (value.modified_at) {
    result["modified_at"] = *value.modified_at ? codec<std::string>::encode(**value.modified_at)
                                               : json(nullptr);
  }
  return result;
}
inline holder::api::LocalModel codec<holder::api::LocalModel>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::LocalModel result{};
  if (!value.contains("name")) throw std::invalid_argument("missing name");
  if (value.contains("name")) {
    result.name = decode_field<std::string>(value.at("name"), "name");
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  if (value.contains("model_ref")) {
    if (value.at("model_ref").is_null()) {
      result.model_ref.emplace();
    } else {
      result.model_ref = decode_field<std::string>(value.at("model_ref"), "model_ref");
    }
  }
  if (value.contains("digest")) {
    if (value.at("digest").is_null()) {
      result.digest.emplace();
    } else {
      result.digest = decode_field<std::string>(value.at("digest"), "digest");
    }
  }
  if (value.contains("size")) {
    if (value.at("size").is_null()) {
      result.size.emplace();
    } else {
      result.size = decode_field<long long>(value.at("size"), "size");
    }
  }
  if (value.contains("modified_at")) {
    if (value.at("modified_at").is_null()) {
      result.modified_at.emplace();
    } else {
      result.modified_at = decode_field<std::string>(value.at("modified_at"), "modified_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiRunnerRuntime>::encode(const holder::api::AiRunnerRuntime& value) {
  json result = json::object();
  result["configured"] = codec<bool>::encode(value.configured);
  result["available"] = codec<bool>::encode(value.available);
  result["spawn_attempted"] = codec<bool>::encode(value.spawn_attempted);
  result["last_checked"] = codec<long long>::encode(value.last_checked);
  result["version"] = value.version ? codec<std::string>::encode(*value.version) : json(nullptr);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  result["models"] = codec<std::vector<holder::api::LocalModel>>::encode(value.models);
  result["pulls"] = codec<std::vector<holder::api::RunnerPullJob>>::encode(value.pulls);
  return result;
}
inline holder::api::AiRunnerRuntime codec<holder::api::AiRunnerRuntime>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerRuntime result{};
  if (!value.contains("configured")) throw std::invalid_argument("missing configured");
  if (value.contains("configured")) {
    result.configured = decode_field<bool>(value.at("configured"), "configured");
  }
  if (!value.contains("available")) throw std::invalid_argument("missing available");
  if (value.contains("available")) {
    result.available = decode_field<bool>(value.at("available"), "available");
  }
  if (!value.contains("spawn_attempted")) throw std::invalid_argument("missing spawn_attempted");
  if (value.contains("spawn_attempted")) {
    result.spawn_attempted = decode_field<bool>(value.at("spawn_attempted"), "spawn_attempted");
  }
  if (!value.contains("last_checked")) throw std::invalid_argument("missing last_checked");
  if (value.contains("last_checked")) {
    result.last_checked = decode_field<long long>(value.at("last_checked"), "last_checked");
  }
  if (!value.contains("version")) throw std::invalid_argument("missing version");
  if (value.contains("version")) {
    if (value.at("version").is_null()) {
      result.version.reset();
    } else {
      result.version = decode_field<std::string>(value.at("version"), "version");
    }
  }
  if (!value.contains("error")) throw std::invalid_argument("missing error");
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.reset();
    } else {
      result.error = decode_field<std::string>(value.at("error"), "error");
    }
  }
  if (!value.contains("models")) throw std::invalid_argument("missing models");
  if (value.contains("models")) {
    result.models =
        decode_field<std::vector<holder::api::LocalModel>>(value.at("models"), "models");
  }
  if (!value.contains("pulls")) throw std::invalid_argument("missing pulls");
  if (value.contains("pulls")) {
    result.pulls =
        decode_field<std::vector<holder::api::RunnerPullJob>>(value.at("pulls"), "pulls");
  }
  return result;
}

inline json codec<holder::api::AiRunner>::encode(const holder::api::AiRunner& value) {
  json result = json::object();
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["base_url"] = value.base_url ? codec<std::string>::encode(*value.base_url) : json(nullptr);
  result["source"] = codec<std::string>::encode(value.source);
  result["enabled"] = codec<bool>::encode(value.enabled);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["runtime"] = codec<holder::api::AiRunnerRuntime>::encode(value.runtime);
  return result;
}
inline holder::api::AiRunner codec<holder::api::AiRunner>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunner result{};
  if (!value.contains("runner_id")) throw std::invalid_argument("missing runner_id");
  if (value.contains("runner_id")) {
    result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
  }
  if (!value.contains("name")) throw std::invalid_argument("missing name");
  if (value.contains("name")) {
    result.name = decode_field<std::string>(value.at("name"), "name");
  }
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = decode_field<std::string>(value.at("kind"), "kind");
  }
  if (!value.contains("base_url")) throw std::invalid_argument("missing base_url");
  if (value.contains("base_url")) {
    if (value.at("base_url").is_null()) {
      result.base_url.reset();
    } else {
      result.base_url = decode_field<std::string>(value.at("base_url"), "base_url");
    }
  }
  if (!value.contains("source")) throw std::invalid_argument("missing source");
  if (value.contains("source")) {
    result.source = decode_field<std::string>(value.at("source"), "source");
  }
  if (!value.contains("enabled")) throw std::invalid_argument("missing enabled");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  if (!value.contains("runtime")) throw std::invalid_argument("missing runtime");
  if (value.contains("runtime")) {
    result.runtime = decode_field<holder::api::AiRunnerRuntime>(value.at("runtime"), "runtime");
  }
  return result;
}

inline json codec<holder::api::AiRunnerListResponseData>::encode(
    const holder::api::AiRunnerListResponseData& value
) {
  json result = json::object();
  result["runners"] = codec<std::vector<holder::api::AiRunner>>::encode(value.runners);
  return result;
}
inline holder::api::AiRunnerListResponseData codec<holder::api::AiRunnerListResponseData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerListResponseData result{};
  if (!value.contains("runners")) throw std::invalid_argument("missing runners");
  if (value.contains("runners")) {
    result.runners =
        decode_field<std::vector<holder::api::AiRunner>>(value.at("runners"), "runners");
  }
  return result;
}

inline json codec<holder::api::AiRunnerListResponse>::encode(
    const holder::api::AiRunnerListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiRunnerListResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiRunnerListResponse codec<holder::api::AiRunnerListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiRunnerListResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiRunnerResponse>::encode(const holder::api::AiRunnerResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiRunner>::encode(value.data);
  return result;
}
inline holder::api::AiRunnerResponse codec<holder::api::AiRunnerResponse>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiRunner>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiRunnerCreateRequest>::encode(
    const holder::api::AiRunnerCreateRequest& value
) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["base_url"] = codec<std::string>::encode(value.base_url);
  if (value.enabled) {
    result["enabled"] = *value.enabled ? codec<bool>::encode(**value.enabled) : json(nullptr);
  }
  return result;
}
inline holder::api::AiRunnerCreateRequest codec<holder::api::AiRunnerCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerCreateRequest result{};
  if (!value.contains("name")) throw std::invalid_argument("missing name");
  if (value.contains("name")) {
    result.name = decode_field<std::string>(value.at("name"), "name");
  }
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = check_literal(
        decode_field<std::string>(value.at("kind"), "kind"),
        "kind",
        {"ollama"},
        "invalid kind"
    );
  }
  if (!value.contains("base_url")) throw std::invalid_argument("missing base_url");
  if (value.contains("base_url")) {
    result.base_url = decode_field<std::string>(value.at("base_url"), "base_url");
  }
  if (value.contains("enabled")) {
    if (value.at("enabled").is_null()) {
      result.enabled.emplace();
    } else {
      result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
    }
  }
  return result;
}

inline json codec<holder::api::AiRunnerUpdateRequest>::encode(
    const holder::api::AiRunnerUpdateRequest& value
) {
  json result = json::object();
  if (value.name) {
    result["name"] = *value.name ? codec<std::string>::encode(**value.name) : json(nullptr);
  }
  if (value.base_url) {
    result["base_url"] = *value.base_url ? codec<std::string>::encode(**value.base_url)
                                         : json(nullptr);
  }
  if (value.enabled) {
    result["enabled"] = *value.enabled ? codec<bool>::encode(**value.enabled) : json(nullptr);
  }
  return result;
}
inline holder::api::AiRunnerUpdateRequest codec<holder::api::AiRunnerUpdateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerUpdateRequest result{};
  if (value.contains("name")) {
    if (value.at("name").is_null()) {
      result.name.emplace();
    } else {
      result.name = decode_field<std::string>(value.at("name"), "name");
    }
  }
  if (value.contains("base_url")) {
    if (value.at("base_url").is_null()) {
      result.base_url.emplace();
    } else {
      result.base_url = decode_field<std::string>(value.at("base_url"), "base_url");
    }
  }
  if (value.contains("enabled")) {
    if (value.at("enabled").is_null()) {
      result.enabled.emplace();
    } else {
      result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
    }
  }
  return result;
}

inline json codec<holder::api::AiRunnerDeleteResponseData>::encode(
    const holder::api::AiRunnerDeleteResponseData& value
) {
  json result = json::object();
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  return result;
}
inline holder::api::AiRunnerDeleteResponseData codec<
    holder::api::AiRunnerDeleteResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerDeleteResponseData result{};
  if (!value.contains("runner_id")) throw std::invalid_argument("missing runner_id");
  if (value.contains("runner_id")) {
    result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
  }
  return result;
}

inline json codec<holder::api::AiRunnerDeleteResponse>::encode(
    const holder::api::AiRunnerDeleteResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiRunnerDeleteResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiRunnerDeleteResponse codec<holder::api::AiRunnerDeleteResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunnerDeleteResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiRunnerDeleteResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiStatusData>::encode(const holder::api::AiStatusData& value) {
  json result = json::object();
  result["checked_at"] = codec<long long>::encode(value.checked_at);
  result["active_runs"] = codec<long long>::encode(value.active_runs);
  result["active_pull_jobs"] = codec<long long>::encode(value.active_pull_jobs);
  result["runners"] = codec<std::vector<holder::api::AiRunner>>::encode(value.runners);
  result["cloud"] = codec<std::vector<holder::api::AiProviderCredential>>::encode(value.cloud);
  result["cloud_configured_providers"] = codec<long long>::encode(value.cloud_configured_providers);
  return result;
}
inline holder::api::AiStatusData codec<holder::api::AiStatusData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiStatusData result{};
  if (!value.contains("checked_at")) throw std::invalid_argument("missing checked_at");
  if (value.contains("checked_at")) {
    result.checked_at = decode_field<long long>(value.at("checked_at"), "checked_at");
  }
  if (!value.contains("active_runs")) throw std::invalid_argument("missing active_runs");
  if (value.contains("active_runs")) {
    result.active_runs = decode_field<long long>(value.at("active_runs"), "active_runs");
  }
  if (!value.contains("active_pull_jobs")) throw std::invalid_argument("missing active_pull_jobs");
  if (value.contains("active_pull_jobs")) {
    result.active_pull_jobs =
        decode_field<long long>(value.at("active_pull_jobs"), "active_pull_jobs");
  }
  if (!value.contains("runners")) throw std::invalid_argument("missing runners");
  if (value.contains("runners")) {
    result.runners =
        decode_field<std::vector<holder::api::AiRunner>>(value.at("runners"), "runners");
  }
  if (!value.contains("cloud")) throw std::invalid_argument("missing cloud");
  if (value.contains("cloud")) {
    result.cloud =
        decode_field<std::vector<holder::api::AiProviderCredential>>(value.at("cloud"), "cloud");
  }
  if (!value.contains("cloud_configured_providers"))
    throw std::invalid_argument("missing cloud_configured_providers");
  if (value.contains("cloud_configured_providers")) {
    result.cloud_configured_providers = decode_field<long long>(
        value.at("cloud_configured_providers"),
        "cloud_configured_providers"
    );
  }
  return result;
}

inline json codec<holder::api::AiStatusResponse>::encode(const holder::api::AiStatusResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiStatusData>::encode(value.data);
  return result;
}
inline holder::api::AiStatusResponse codec<holder::api::AiStatusResponse>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiStatusResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiStatusData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::CasteInfo>::encode(const holder::api::CasteInfo& value) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  result["reason"] = value.reason ? codec<std::string>::encode(*value.reason) : json(nullptr);
  return result;
}
inline holder::api::CasteInfo codec<holder::api::CasteInfo>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CasteInfo result{};
  if (!value.contains("name")) throw std::invalid_argument("missing name");
  if (value.contains("name")) {
    result.name = check_literal(
        decode_field<std::string>(value.at("name"), "name"),
        "name",
        {"mini", "user", "developer", "workstation", "rig"},
        "invalid name"
    );
  }
  if (!value.contains("reason")) throw std::invalid_argument("missing reason");
  if (value.contains("reason")) {
    if (value.at("reason").is_null()) {
      result.reason.reset();
    } else {
      result.reason = decode_field<std::string>(value.at("reason"), "reason");
    }
  }
  return result;
}

inline json codec<holder::api::CasteRecommendedModel>::encode(
    const holder::api::CasteRecommendedModel& value
) {
  json result = json::object();
  result["tag"] = codec<std::string>::encode(value.tag);
  result["provider"] = value.provider ? codec<std::string>::encode(*value.provider) : json(nullptr);
  result["engine"] = value.engine ? codec<std::string>::encode(*value.engine) : json(nullptr);
  result["category"] = value.category ? codec<std::string>::encode(*value.category) : json(nullptr);
  result["required_caste"] = codec<std::string>::encode(value.required_caste);
  result["installed"] = codec<bool>::encode(value.installed);
  return result;
}
inline holder::api::CasteRecommendedModel codec<holder::api::CasteRecommendedModel>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CasteRecommendedModel result{};
  if (!value.contains("tag")) throw std::invalid_argument("missing tag");
  if (value.contains("tag")) {
    result.tag = decode_field<std::string>(value.at("tag"), "tag");
  }
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.reset();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (!value.contains("engine")) throw std::invalid_argument("missing engine");
  if (value.contains("engine")) {
    if (value.at("engine").is_null()) {
      result.engine.reset();
    } else {
      result.engine = decode_field<std::string>(value.at("engine"), "engine");
    }
  }
  if (!value.contains("category")) throw std::invalid_argument("missing category");
  if (value.contains("category")) {
    if (value.at("category").is_null()) {
      result.category.reset();
    } else {
      result.category = decode_field<std::string>(value.at("category"), "category");
    }
  }
  if (!value.contains("required_caste")) throw std::invalid_argument("missing required_caste");
  if (value.contains("required_caste")) {
    result.required_caste = check_literal(
        decode_field<std::string>(value.at("required_caste"), "required_caste"),
        "required_caste",
        {"mini", "user", "developer", "workstation", "rig"},
        "invalid required_caste"
    );
  }
  if (!value.contains("installed")) throw std::invalid_argument("missing installed");
  if (value.contains("installed")) {
    result.installed = decode_field<bool>(value.at("installed"), "installed");
  }
  return result;
}

inline json codec<holder::api::RunnerCapabilitiesData>::encode(
    const holder::api::RunnerCapabilitiesData& value
) {
  json result = json::object();
  result["local_model_config"] = codec<holder::api::AiLocalModelConfigData>::encode(
      value.local_model_config
  );
  if (value.caste) {
    result["caste"] = *value.caste ? codec<holder::api::CasteInfo>::encode(**value.caste)
                                   : json(nullptr);
  }
  result["runners"] = codec<std::vector<holder::api::AiRunner>>::encode(value.runners);
  result["recommended_models"] = codec<std::vector<holder::api::CasteRecommendedModel>>::encode(
      value.recommended_models
  );
  result["recommended_install"] = codec<std::vector<holder::api::CasteRecommendedModel>>::encode(
      value.recommended_install
  );
  return result;
}
inline holder::api::RunnerCapabilitiesData codec<holder::api::RunnerCapabilitiesData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerCapabilitiesData result{};
  if (!value.contains("local_model_config"))
    throw std::invalid_argument("missing local_model_config");
  if (value.contains("local_model_config")) {
    result.local_model_config = decode_field<holder::api::AiLocalModelConfigData>(
        value.at("local_model_config"),
        "local_model_config"
    );
  }
  if (value.contains("caste")) {
    if (value.at("caste").is_null()) {
      result.caste.emplace();
    } else {
      result.caste = decode_field<holder::api::CasteInfo>(value.at("caste"), "caste");
    }
  }
  if (!value.contains("runners")) throw std::invalid_argument("missing runners");
  if (value.contains("runners")) {
    result.runners =
        decode_field<std::vector<holder::api::AiRunner>>(value.at("runners"), "runners");
  }
  if (!value.contains("recommended_models"))
    throw std::invalid_argument("missing recommended_models");
  if (value.contains("recommended_models")) {
    result.recommended_models = decode_field<std::vector<holder::api::CasteRecommendedModel>>(
        value.at("recommended_models"),
        "recommended_models"
    );
  }
  if (!value.contains("recommended_install"))
    throw std::invalid_argument("missing recommended_install");
  if (value.contains("recommended_install")) {
    result.recommended_install = decode_field<std::vector<holder::api::CasteRecommendedModel>>(
        value.at("recommended_install"),
        "recommended_install"
    );
  }
  return result;
}

inline json codec<holder::api::RunnerCapabilitiesResponse>::encode(
    const holder::api::RunnerCapabilitiesResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::RunnerCapabilitiesData>::encode(value.data);
  return result;
}
inline holder::api::RunnerCapabilitiesResponse codec<
    holder::api::RunnerCapabilitiesResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::RunnerCapabilitiesResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::RunnerCapabilitiesData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiThread>::encode(const holder::api::AiThread& value) {
  json result = json::object();
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  if (value.card_id) {
    result["card_id"] = *value.card_id ? codec<std::string>::encode(**value.card_id)
                                       : json(nullptr);
  }
  result["title"] = codec<std::string>::encode(value.title);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::api::AiThread codec<holder::api::AiThread>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThread result{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  if (value.contains("project_id")) {
    result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
  }
  if (value.contains("card_id")) {
    if (value.at("card_id").is_null()) {
      result.card_id.emplace();
    } else {
      result.card_id = decode_field<std::string>(value.at("card_id"), "card_id");
    }
  }
  if (!value.contains("title")) throw std::invalid_argument("missing title");
  if (value.contains("title")) {
    result.title = decode_field<std::string>(value.at("title"), "title");
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  return result;
}

inline json codec<holder::api::AiThreadListResponse>::encode(
    const holder::api::AiThreadListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiThread>>::encode(value.data);
  return result;
}
inline holder::api::AiThreadListResponse codec<holder::api::AiThreadListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiThread>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiThreadGetResponse>::encode(
    const holder::api::AiThreadGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiThread>::encode(value.data);
  return result;
}
inline holder::api::AiThreadGetResponse codec<holder::api::AiThreadGetResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadGetResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiThread>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiThreadCreateRequest>::encode(
    const holder::api::AiThreadCreateRequest& value
) {
  json result = json::object();
  if (value.thread_id) {
    result["thread_id"] = *value.thread_id ? codec<std::string>::encode(**value.thread_id)
                                           : json(nullptr);
  }
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["title"] = codec<std::string>::encode(value.title);
  if (value.card_id) {
    result["card_id"] = *value.card_id ? codec<std::string>::encode(**value.card_id)
                                       : json(nullptr);
  }
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  if (value.updated_at) {
    result["updated_at"] = *value.updated_at ? codec<long long>::encode(**value.updated_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::AiThreadCreateRequest codec<holder::api::AiThreadCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadCreateRequest result{};
  if (value.contains("thread_id")) {
    if (value.at("thread_id").is_null()) {
      result.thread_id.emplace();
    } else {
      result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
    }
  }
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  if (value.contains("project_id")) {
    result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
  }
  if (!value.contains("title")) throw std::invalid_argument("missing title");
  if (value.contains("title")) {
    result.title = decode_field<std::string>(value.at("title"), "title");
  }
  if (value.contains("card_id")) {
    if (value.at("card_id").is_null()) {
      result.card_id.emplace();
    } else {
      result.card_id = decode_field<std::string>(value.at("card_id"), "card_id");
    }
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  if (value.contains("updated_at")) {
    if (value.at("updated_at").is_null()) {
      result.updated_at.emplace();
    } else {
      result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiThreadCreateResponseData>::encode(
    const holder::api::AiThreadCreateResponseData& value
) {
  json result = json::object();
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  return result;
}
inline holder::api::AiThreadCreateResponseData codec<
    holder::api::AiThreadCreateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadCreateResponseData result{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  return result;
}

inline json codec<holder::api::AiThreadCreateResponse>::encode(
    const holder::api::AiThreadCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiThreadCreateResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiThreadCreateResponse codec<holder::api::AiThreadCreateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadCreateResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiThreadCreateResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiThreadUpdateRequest>::encode(
    const holder::api::AiThreadUpdateRequest& value
) {
  json result = json::object();
  if (value.title) {
    result["title"] = *value.title ? codec<std::string>::encode(**value.title) : json(nullptr);
  }
  if (value.card_id) {
    result["card_id"] = *value.card_id ? codec<std::string>::encode(**value.card_id)
                                       : json(nullptr);
  }
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::api::AiThreadUpdateRequest codec<holder::api::AiThreadUpdateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadUpdateRequest result{};
  if (value.contains("title")) {
    if (value.at("title").is_null()) {
      result.title.emplace();
    } else {
      result.title = decode_field<std::string>(value.at("title"), "title");
    }
  }
  if (value.contains("card_id")) {
    if (value.at("card_id").is_null()) {
      result.card_id.emplace();
    } else {
      result.card_id = decode_field<std::string>(value.at("card_id"), "card_id");
    }
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  return result;
}

inline json codec<holder::api::AiThreadPatchResponseData>::encode(
    const holder::api::AiThreadPatchResponseData& value
) {
  json result = json::object();
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  return result;
}
inline holder::api::AiThreadPatchResponseData codec<holder::api::AiThreadPatchResponseData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadPatchResponseData result{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  return result;
}

inline json codec<holder::api::AiThreadPatchResponse>::encode(
    const holder::api::AiThreadPatchResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiThreadPatchResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiThreadPatchResponse codec<holder::api::AiThreadPatchResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiThreadPatchResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiThreadPatchResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiMessage>::encode(const holder::api::AiMessage& value) {
  json result = json::object();
  result["message_id"] = codec<std::string>::encode(value.message_id);
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["role"] = codec<std::string>::encode(value.role);
  result["source"] = codec<std::string>::encode(value.source);
  result["provider"] = value.provider ? codec<std::string>::encode(*value.provider) : json(nullptr);
  result["model"] = value.model ? codec<std::string>::encode(*value.model) : json(nullptr);
  result["content"] = codec<std::string>::encode(value.content);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  result["prompt_hash"] = value.prompt_hash ? codec<std::string>::encode(*value.prompt_hash)
                                            : json(nullptr);
  result["meta_json"] = value.meta_json ? codec<std::string>::encode(*value.meta_json)
                                        : json(nullptr);
  return result;
}
inline holder::api::AiMessage codec<holder::api::AiMessage>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessage result{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  if (value.contains("message_id")) {
    result.message_id = decode_field<std::string>(value.at("message_id"), "message_id");
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  if (!value.contains("role")) throw std::invalid_argument("missing role");
  if (value.contains("role")) {
    result.role = decode_field<std::string>(value.at("role"), "role");
  }
  if (!value.contains("source")) throw std::invalid_argument("missing source");
  if (value.contains("source")) {
    result.source = decode_field<std::string>(value.at("source"), "source");
  }
  if (!value.contains("provider")) throw std::invalid_argument("missing provider");
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.reset();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (!value.contains("model")) throw std::invalid_argument("missing model");
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.reset();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (!value.contains("content")) throw std::invalid_argument("missing content");
  if (value.contains("content")) {
    result.content = decode_field<std::string>(value.at("content"), "content");
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (!value.contains("deleted_at")) throw std::invalid_argument("missing deleted_at");
  if (value.contains("deleted_at")) {
    if (value.at("deleted_at").is_null()) {
      result.deleted_at.reset();
    } else {
      result.deleted_at = decode_field<long long>(value.at("deleted_at"), "deleted_at");
    }
  }
  if (!value.contains("prompt_hash")) throw std::invalid_argument("missing prompt_hash");
  if (value.contains("prompt_hash")) {
    if (value.at("prompt_hash").is_null()) {
      result.prompt_hash.reset();
    } else {
      result.prompt_hash = decode_field<std::string>(value.at("prompt_hash"), "prompt_hash");
    }
  }
  if (!value.contains("meta_json")) throw std::invalid_argument("missing meta_json");
  if (value.contains("meta_json")) {
    if (value.at("meta_json").is_null()) {
      result.meta_json.reset();
    } else {
      result.meta_json = decode_field<std::string>(value.at("meta_json"), "meta_json");
    }
  }
  return result;
}

inline json codec<holder::api::AiMessageListResponse>::encode(
    const holder::api::AiMessageListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiMessage>>::encode(value.data);
  return result;
}
inline holder::api::AiMessageListResponse codec<holder::api::AiMessageListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiMessage>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiMessageGetResponse>::encode(
    const holder::api::AiMessageGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiMessage>::encode(value.data);
  return result;
}
inline holder::api::AiMessageGetResponse codec<holder::api::AiMessageGetResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageGetResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiMessage>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::CardLink>::encode(const holder::api::CardLink& value) {
  json result = json::object();
  result["from_card_id"] = codec<std::string>::encode(value.from_card_id);
  result["to_card_id"] = codec<std::string>::encode(value.to_card_id);
  if (value.target_project_id) {
    result["target_project_id"] = *value.target_project_id
                                      ? codec<std::string>::encode(**value.target_project_id)
                                      : json(nullptr);
  }
  if (value.source_project_id) {
    result["source_project_id"] = *value.source_project_id
                                      ? codec<std::string>::encode(**value.source_project_id)
                                      : json(nullptr);
  }
  result["to_type"] = codec<std::string>::encode(value.to_type);
  result["kind"] = codec<std::string>::encode(value.kind);
  if (value.label) {
    result["label"] = *value.label ? codec<std::string>::encode(**value.label) : json(nullptr);
  }
  result["created_at"] = codec<long long>::encode(value.created_at);
  return result;
}
inline holder::api::CardLink codec<holder::api::CardLink>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CardLink result{};
  if (!value.contains("from_card_id")) throw std::invalid_argument("missing from_card_id");
  if (value.contains("from_card_id")) {
    result.from_card_id = decode_field<std::string>(value.at("from_card_id"), "from_card_id");
  }
  if (!value.contains("to_card_id")) throw std::invalid_argument("missing to_card_id");
  if (value.contains("to_card_id")) {
    result.to_card_id = decode_field<std::string>(value.at("to_card_id"), "to_card_id");
  }
  if (value.contains("target_project_id")) {
    if (value.at("target_project_id").is_null()) {
      result.target_project_id.emplace();
    } else {
      result.target_project_id =
          decode_field<std::string>(value.at("target_project_id"), "target_project_id");
    }
  }
  if (value.contains("source_project_id")) {
    if (value.at("source_project_id").is_null()) {
      result.source_project_id.emplace();
    } else {
      result.source_project_id =
          decode_field<std::string>(value.at("source_project_id"), "source_project_id");
    }
  }
  if (!value.contains("to_type")) throw std::invalid_argument("missing to_type");
  if (value.contains("to_type")) {
    result.to_type = decode_field<std::string>(value.at("to_type"), "to_type");
  }
  if (!value.contains("kind")) throw std::invalid_argument("missing kind");
  if (value.contains("kind")) {
    result.kind = decode_field<std::string>(value.at("kind"), "kind");
  }
  if (value.contains("label")) {
    if (value.at("label").is_null()) {
      result.label.emplace();
    } else {
      result.label = decode_field<std::string>(value.at("label"), "label");
    }
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  return result;
}

inline json codec<holder::api::CardLinkListResponse>::encode(
    const holder::api::CardLinkListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::CardLink>>::encode(value.data);
  return result;
}
inline holder::api::CardLinkListResponse codec<holder::api::CardLinkListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CardLinkListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::CardLink>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiMessageCreateRequest>::encode(
    const holder::api::AiMessageCreateRequest& value
) {
  json result = json::object();
  if (value.message_id) {
    result["message_id"] = *value.message_id ? codec<std::string>::encode(**value.message_id)
                                             : json(nullptr);
  }
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["role"] = codec<std::string>::encode(value.role);
  result["source"] = codec<std::string>::encode(value.source);
  if (value.provider) {
    result["provider"] = *value.provider ? codec<std::string>::encode(**value.provider)
                                         : json(nullptr);
  }
  if (value.model) {
    result["model"] = *value.model ? codec<std::string>::encode(**value.model) : json(nullptr);
  }
  result["content"] = codec<std::string>::encode(value.content);
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  if (value.prompt_hash) {
    result["prompt_hash"] = *value.prompt_hash ? codec<std::string>::encode(**value.prompt_hash)
                                               : json(nullptr);
  }
  if (value.meta_json) {
    result["meta_json"] = *value.meta_json ? codec<std::string>::encode(**value.meta_json)
                                           : json(nullptr);
  }
  return result;
}
inline holder::api::AiMessageCreateRequest codec<holder::api::AiMessageCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCreateRequest result{};
  if (value.contains("message_id")) {
    if (value.at("message_id").is_null()) {
      result.message_id.emplace();
    } else {
      result.message_id = decode_field<std::string>(value.at("message_id"), "message_id");
    }
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  if (!value.contains("role")) throw std::invalid_argument("missing role");
  if (value.contains("role")) {
    result.role = decode_field<std::string>(value.at("role"), "role");
  }
  if (!value.contains("source")) throw std::invalid_argument("missing source");
  if (value.contains("source")) {
    result.source = decode_field<std::string>(value.at("source"), "source");
  }
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.emplace();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.emplace();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (!value.contains("content")) throw std::invalid_argument("missing content");
  if (value.contains("content")) {
    result.content = decode_field<std::string>(value.at("content"), "content");
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  if (value.contains("prompt_hash")) {
    if (value.at("prompt_hash").is_null()) {
      result.prompt_hash.emplace();
    } else {
      result.prompt_hash = decode_field<std::string>(value.at("prompt_hash"), "prompt_hash");
    }
  }
  if (value.contains("meta_json")) {
    if (value.at("meta_json").is_null()) {
      result.meta_json.emplace();
    } else {
      result.meta_json = decode_field<std::string>(value.at("meta_json"), "meta_json");
    }
  }
  return result;
}

inline json codec<holder::api::AiMessageCreateResponseData>::encode(
    const holder::api::AiMessageCreateResponseData& value
) {
  json result = json::object();
  result["message_id"] = codec<std::string>::encode(value.message_id);
  return result;
}
inline holder::api::AiMessageCreateResponseData codec<
    holder::api::AiMessageCreateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCreateResponseData result{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  if (value.contains("message_id")) {
    result.message_id = decode_field<std::string>(value.at("message_id"), "message_id");
  }
  return result;
}

inline json codec<holder::api::AiMessageCreateResponse>::encode(
    const holder::api::AiMessageCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiMessageCreateResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiMessageCreateResponse codec<holder::api::AiMessageCreateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCreateResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiMessageCreateResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiMessageUpdateRequest>::encode(
    const holder::api::AiMessageUpdateRequest& value
) {
  json result = json::object();
  if (value.role) {
    result["role"] = *value.role ? codec<std::string>::encode(**value.role) : json(nullptr);
  }
  if (value.source) {
    result["source"] = *value.source ? codec<std::string>::encode(**value.source) : json(nullptr);
  }
  if (value.provider) {
    result["provider"] = *value.provider ? codec<std::string>::encode(**value.provider)
                                         : json(nullptr);
  }
  if (value.model) {
    result["model"] = *value.model ? codec<std::string>::encode(**value.model) : json(nullptr);
  }
  if (value.content) {
    result["content"] = *value.content ? codec<std::string>::encode(**value.content)
                                       : json(nullptr);
  }
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  if (value.prompt_hash) {
    result["prompt_hash"] = *value.prompt_hash ? codec<std::string>::encode(**value.prompt_hash)
                                               : json(nullptr);
  }
  if (value.meta_json) {
    result["meta_json"] = *value.meta_json ? codec<std::string>::encode(**value.meta_json)
                                           : json(nullptr);
  }
  return result;
}
inline holder::api::AiMessageUpdateRequest codec<holder::api::AiMessageUpdateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageUpdateRequest result{};
  if (value.contains("role")) {
    if (value.at("role").is_null()) {
      result.role.emplace();
    } else {
      result.role = decode_field<std::string>(value.at("role"), "role");
    }
  }
  if (value.contains("source")) {
    if (value.at("source").is_null()) {
      result.source.emplace();
    } else {
      result.source = decode_field<std::string>(value.at("source"), "source");
    }
  }
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.emplace();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.emplace();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (value.contains("content")) {
    if (value.at("content").is_null()) {
      result.content.emplace();
    } else {
      result.content = decode_field<std::string>(value.at("content"), "content");
    }
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  if (value.contains("prompt_hash")) {
    if (value.at("prompt_hash").is_null()) {
      result.prompt_hash.emplace();
    } else {
      result.prompt_hash = decode_field<std::string>(value.at("prompt_hash"), "prompt_hash");
    }
  }
  if (value.contains("meta_json")) {
    if (value.at("meta_json").is_null()) {
      result.meta_json.emplace();
    } else {
      result.meta_json = decode_field<std::string>(value.at("meta_json"), "meta_json");
    }
  }
  return result;
}

inline json codec<holder::api::AiMessageUpdateResponseData>::encode(
    const holder::api::AiMessageUpdateResponseData& value
) {
  json result = json::object();
  result["message_id"] = codec<std::string>::encode(value.message_id);
  return result;
}
inline holder::api::AiMessageUpdateResponseData codec<
    holder::api::AiMessageUpdateResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageUpdateResponseData result{};
  if (!value.contains("message_id")) throw std::invalid_argument("missing message_id");
  if (value.contains("message_id")) {
    result.message_id = decode_field<std::string>(value.at("message_id"), "message_id");
  }
  return result;
}

inline json codec<holder::api::AiMessageUpdateResponse>::encode(
    const holder::api::AiMessageUpdateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiMessageUpdateResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiMessageUpdateResponse codec<holder::api::AiMessageUpdateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageUpdateResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiMessageUpdateResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiMessageCaptureRequest>::encode(
    const holder::api::AiMessageCaptureRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  if (value.thread_id) {
    result["thread_id"] = *value.thread_id ? codec<std::string>::encode(**value.thread_id)
                                           : json(nullptr);
  }
  result["prompt"] = codec<std::string>::encode(value.prompt);
  result["response"] = codec<std::string>::encode(value.response);
  if (value.source) {
    result["source"] = *value.source ? codec<std::string>::encode(**value.source) : json(nullptr);
  }
  if (value.provider) {
    result["provider"] = *value.provider ? codec<std::string>::encode(**value.provider)
                                         : json(nullptr);
  }
  if (value.model) {
    result["model"] = *value.model ? codec<std::string>::encode(**value.model) : json(nullptr);
  }
  if (value.url) {
    result["url"] = *value.url ? codec<std::string>::encode(**value.url) : json(nullptr);
  }
  if (value.context) {
    result["context"] = *value.context ? codec<nlohmann::json>::encode(**value.context)
                                       : json(nullptr);
  }
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::AiMessageCaptureRequest codec<holder::api::AiMessageCaptureRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCaptureRequest result{};
  if (!value.contains("project_id")) throw std::invalid_argument("missing project_id");
  if (value.contains("project_id")) {
    result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
  }
  if (value.contains("thread_id")) {
    if (value.at("thread_id").is_null()) {
      result.thread_id.emplace();
    } else {
      result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
    }
  }
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  if (value.contains("prompt")) {
    result.prompt = decode_field<std::string>(value.at("prompt"), "prompt");
  }
  if (!value.contains("response")) throw std::invalid_argument("missing response");
  if (value.contains("response")) {
    result.response = decode_field<std::string>(value.at("response"), "response");
  }
  if (value.contains("source")) {
    if (value.at("source").is_null()) {
      result.source.emplace();
    } else {
      result.source = decode_field<std::string>(value.at("source"), "source");
    }
  }
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.emplace();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.emplace();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (value.contains("url")) {
    if (value.at("url").is_null()) {
      result.url.emplace();
    } else {
      result.url = decode_field<std::string>(value.at("url"), "url");
    }
  }
  if (value.contains("context")) {
    if (value.at("context").is_null()) {
      result.context.emplace();
    } else {
      result.context = decode_json_object(value.at("context"), "context");
    }
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  return result;
}

inline json codec<holder::api::AiMessageCaptureResponseData>::encode(
    const holder::api::AiMessageCaptureResponseData& value
) {
  json result = json::object();
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["user_message_id"] = codec<std::string>::encode(value.user_message_id);
  result["assistant_message_id"] = codec<std::string>::encode(value.assistant_message_id);
  return result;
}
inline holder::api::AiMessageCaptureResponseData codec<
    holder::api::AiMessageCaptureResponseData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCaptureResponseData result{};
  if (!value.contains("thread_id")) throw std::invalid_argument("missing thread_id");
  if (value.contains("thread_id")) {
    result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
  }
  if (!value.contains("user_message_id")) throw std::invalid_argument("missing user_message_id");
  if (value.contains("user_message_id")) {
    result.user_message_id =
        decode_field<std::string>(value.at("user_message_id"), "user_message_id");
  }
  if (!value.contains("assistant_message_id"))
    throw std::invalid_argument("missing assistant_message_id");
  if (value.contains("assistant_message_id")) {
    result.assistant_message_id =
        decode_field<std::string>(value.at("assistant_message_id"), "assistant_message_id");
  }
  return result;
}

inline json codec<holder::api::AiMessageCaptureResponse>::encode(
    const holder::api::AiMessageCaptureResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiMessageCaptureResponseData>::encode(value.data);
  return result;
}
inline holder::api::AiMessageCaptureResponse codec<holder::api::AiMessageCaptureResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiMessageCaptureResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiMessageCaptureResponseData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::CardLinkCreateRequest>::encode(
    const holder::api::CardLinkCreateRequest& value
) {
  json result = json::object();
  result["to_card_id"] = codec<std::string>::encode(value.to_card_id);
  if (value.target_project_id) {
    result["target_project_id"] = *value.target_project_id
                                      ? codec<std::string>::encode(**value.target_project_id)
                                      : json(nullptr);
  }
  if (value.to_type) {
    result["to_type"] = *value.to_type ? codec<std::string>::encode(**value.to_type)
                                       : json(nullptr);
  }
  if (value.kind) {
    result["kind"] = *value.kind ? codec<std::string>::encode(**value.kind) : json(nullptr);
  }
  if (value.label) {
    result["label"] = *value.label ? codec<std::string>::encode(**value.label) : json(nullptr);
  }
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  return result;
}
inline holder::api::CardLinkCreateRequest codec<holder::api::CardLinkCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CardLinkCreateRequest result{};
  if (!value.contains("to_card_id")) throw std::invalid_argument("missing to_card_id");
  if (value.contains("to_card_id")) {
    result.to_card_id = decode_field<std::string>(value.at("to_card_id"), "to_card_id");
  }
  if (value.contains("target_project_id")) {
    if (value.at("target_project_id").is_null()) {
      result.target_project_id.emplace();
    } else {
      result.target_project_id =
          decode_field<std::string>(value.at("target_project_id"), "target_project_id");
    }
  }
  if (value.contains("to_type")) {
    if (value.at("to_type").is_null()) {
      result.to_type.emplace();
    } else {
      result.to_type = decode_field<std::string>(value.at("to_type"), "to_type");
    }
  }
  if (value.contains("kind")) {
    if (value.at("kind").is_null()) {
      result.kind.emplace();
    } else {
      result.kind = decode_field<std::string>(value.at("kind"), "kind");
    }
  }
  if (value.contains("label")) {
    if (value.at("label").is_null()) {
      result.label.emplace();
    } else {
      result.label = decode_field<std::string>(value.at("label"), "label");
    }
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  return result;
}

inline json codec<holder::api::CardLinkCreateResponse>::encode(
    const holder::api::CardLinkCreateResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::CardLink>::encode(value.data);
  return result;
}
inline holder::api::CardLinkCreateResponse codec<holder::api::CardLinkCreateResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CardLinkCreateResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::CardLink>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::CardLinkDeleteRequest>::encode(
    const holder::api::CardLinkDeleteRequest& value
) {
  json result = json::object();
  if (value.to_card_id) {
    result["to_card_id"] = *value.to_card_id ? codec<std::string>::encode(**value.to_card_id)
                                             : json(nullptr);
  }
  if (value.target_project_id) {
    result["target_project_id"] = *value.target_project_id
                                      ? codec<std::string>::encode(**value.target_project_id)
                                      : json(nullptr);
  }
  if (value.to_type) {
    result["to_type"] = *value.to_type ? codec<std::string>::encode(**value.to_type)
                                       : json(nullptr);
  }
  if (value.kind) {
    result["kind"] = *value.kind ? codec<std::string>::encode(**value.kind) : json(nullptr);
  }
  return result;
}
inline holder::api::CardLinkDeleteRequest codec<holder::api::CardLinkDeleteRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::CardLinkDeleteRequest result{};
  if (value.contains("to_card_id")) {
    if (value.at("to_card_id").is_null()) {
      result.to_card_id.emplace();
    } else {
      result.to_card_id = decode_field<std::string>(value.at("to_card_id"), "to_card_id");
    }
  }
  if (value.contains("target_project_id")) {
    if (value.at("target_project_id").is_null()) {
      result.target_project_id.emplace();
    } else {
      result.target_project_id =
          decode_field<std::string>(value.at("target_project_id"), "target_project_id");
    }
  }
  if (value.contains("to_type")) {
    if (value.at("to_type").is_null()) {
      result.to_type.emplace();
    } else {
      result.to_type = decode_field<std::string>(value.at("to_type"), "to_type");
    }
  }
  if (value.contains("kind")) {
    if (value.at("kind").is_null()) {
      result.kind.emplace();
    } else {
      result.kind = decode_field<std::string>(value.at("kind"), "kind");
    }
  }
  return result;
}

inline json codec<holder::api::AiTagSelection>::encode(const holder::api::AiTagSelection& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["tags"] = codec<std::vector<std::string>>::encode(value.tags);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  return result;
}
inline holder::api::AiTagSelection codec<holder::api::AiTagSelection>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_ids" && it.key() != "tags" &&
        it.key() != "runner_id" && it.key() != "model")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiTagSelection result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("tags")) throw std::invalid_argument("tags must be an array");
  if (value.contains("tags")) {
    result.tags = decode_field<std::vector<std::string>>(value.at("tags"), "tags");
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiTagPermission>::encode(const holder::api::AiTagPermission& value) {
  json result = json::object();
  result["assignment_id"] = codec<std::string>::encode(value.assignment_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["tags"] = codec<std::vector<std::string>>::encode(value.tags);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  result["account"] = codec<std::string>::encode(value.account);
  result["expires_at"] = codec<long long>::encode(value.expires_at);
  result["max_calls"] = codec<long long>::encode(value.max_calls);
  result["max_changes"] = codec<long long>::encode(value.max_changes);
  result["calls"] = codec<long long>::encode(value.calls);
  result["changed"] = codec<long long>::encode(value.changed);
  result["processed"] = codec<long long>::encode(value.processed);
  result["status"] = codec<std::string>::encode(value.status);
  result["confirmation"] = codec<std::string>::encode(value.confirmation);
  result["too_long_card_ids"] = codec<std::vector<std::string>>::encode(value.too_long_card_ids);
  return result;
}
inline holder::api::AiTagPermission codec<holder::api::AiTagPermission>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "assignment_id" && it.key() != "project_id" && it.key() != "project_name" &&
        it.key() != "card_ids" && it.key() != "tags" && it.key() != "runner_id" &&
        it.key() != "model" && it.key() != "account" && it.key() != "expires_at" &&
        it.key() != "max_calls" && it.key() != "max_changes" && it.key() != "calls" &&
        it.key() != "changed" && it.key() != "processed" && it.key() != "status" &&
        it.key() != "confirmation" && it.key() != "too_long_card_ids")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiTagPermission result{};
  if (!value.contains("assignment_id"))
    throw std::invalid_argument("assignment_id must be a string");
  if (value.contains("assignment_id")) {
    result.assignment_id = check_text(
        decode_field<std::string>(value.at("assignment_id"), "assignment_id"),
        "assignment_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_name")) throw std::invalid_argument("project_name must be a string");
  if (value.contains("project_name")) {
    result.project_name = check_text(
        decode_field<std::string>(value.at("project_name"), "project_name"),
        "project_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("tags")) throw std::invalid_argument("tags must be an array");
  if (value.contains("tags")) {
    result.tags = decode_field<std::vector<std::string>>(value.at("tags"), "tags");
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("account")) throw std::invalid_argument("account must be a string");
  if (value.contains("account")) {
    result.account = check_text(
        decode_field<std::string>(value.at("account"), "account"),
        "account",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("expires_at")) throw std::invalid_argument("expires_at must be an integer");
  if (value.contains("expires_at")) {
    result.expires_at = decode_field<long long>(value.at("expires_at"), "expires_at");
  }
  if (!value.contains("max_calls")) throw std::invalid_argument("max_calls must be an integer");
  if (value.contains("max_calls")) {
    result.max_calls = decode_field<long long>(value.at("max_calls"), "max_calls");
  }
  if (!value.contains("max_changes")) throw std::invalid_argument("max_changes must be an integer");
  if (value.contains("max_changes")) {
    result.max_changes = decode_field<long long>(value.at("max_changes"), "max_changes");
  }
  if (!value.contains("calls")) throw std::invalid_argument("calls must be an integer");
  if (value.contains("calls")) {
    result.calls = decode_field<long long>(value.at("calls"), "calls");
  }
  if (!value.contains("changed")) throw std::invalid_argument("changed must be an integer");
  if (value.contains("changed")) {
    result.changed = decode_field<long long>(value.at("changed"), "changed");
  }
  if (!value.contains("processed")) throw std::invalid_argument("processed must be an integer");
  if (value.contains("processed")) {
    result.processed = decode_field<long long>(value.at("processed"), "processed");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("confirmation")) throw std::invalid_argument("confirmation must be a string");
  if (value.contains("confirmation")) {
    result.confirmation = check_text(
        decode_field<std::string>(value.at("confirmation"), "confirmation"),
        "confirmation",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("too_long_card_ids"))
    throw std::invalid_argument("too_long_card_ids must be an array");
  if (value.contains("too_long_card_ids")) {
    result.too_long_card_ids =
        decode_field<std::vector<std::string>>(value.at("too_long_card_ids"), "too_long_card_ids");
  }
  return result;
}

inline json codec<holder::api::AiTagPermissions>::encode(const holder::api::AiTagPermissions& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiTagPermission>>::encode(value.data);
  return result;
}
inline holder::api::AiTagPermissions codec<holder::api::AiTagPermissions>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiTagPermissions result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiTagPermission>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiTagConfirmation>::encode(
    const holder::api::AiTagConfirmation& value
) {
  json result = json::object();
  result["confirmation"] = codec<std::string>::encode(value.confirmation);
  return result;
}
inline holder::api::AiTagConfirmation codec<holder::api::AiTagConfirmation>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "confirmation") throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiTagConfirmation result{};
  if (!value.contains("confirmation")) throw std::invalid_argument("confirmation must be a string");
  if (value.contains("confirmation")) {
    result.confirmation = check_text(
        decode_field<std::string>(value.at("confirmation"), "confirmation"),
        "confirmation",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiTagStop>::encode(const holder::api::AiTagStop& value) {
  json result = json::object();
  result["revoke"] = codec<bool>::encode(value.revoke);
  return result;
}
inline holder::api::AiTagStop codec<holder::api::AiTagStop>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "revoke") throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiTagStop result{};
  if (!value.contains("revoke")) throw std::invalid_argument("revoke must be a boolean");
  if (value.contains("revoke")) {
    result.revoke = decode_field<bool>(value.at("revoke"), "revoke");
  }
  return result;
}

inline json codec<holder::api::AiLinkSelection>::encode(const holder::api::AiLinkSelection& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  return result;
}
inline holder::api::AiLinkSelection codec<holder::api::AiLinkSelection>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_ids" && it.key() != "target_id" &&
        it.key() != "runner_id" && it.key() != "model")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiLinkSelection result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("target_id")) throw std::invalid_argument("target_id must be a string");
  if (value.contains("target_id")) {
    result.target_id = check_text(
        decode_field<std::string>(value.at("target_id"), "target_id"),
        "target_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiLinkPermission>::encode(const holder::api::AiLinkPermission& value
) {
  json result = json::object();
  result["assignment_id"] = codec<std::string>::encode(value.assignment_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["source_titles"] = codec<std::vector<std::string>>::encode(value.source_titles);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["target_title"] = codec<std::string>::encode(value.target_title);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  result["account"] = codec<std::string>::encode(value.account);
  result["expires_at"] = codec<long long>::encode(value.expires_at);
  result["max_calls"] = codec<long long>::encode(value.max_calls);
  result["max_changes"] = codec<long long>::encode(value.max_changes);
  result["calls"] = codec<long long>::encode(value.calls);
  result["changed"] = codec<long long>::encode(value.changed);
  result["processed"] = codec<long long>::encode(value.processed);
  result["status"] = codec<std::string>::encode(value.status);
  result["confirmation"] = codec<std::string>::encode(value.confirmation);
  result["too_long_card_ids"] = codec<std::vector<std::string>>::encode(value.too_long_card_ids);
  return result;
}
inline holder::api::AiLinkPermission codec<holder::api::AiLinkPermission>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "assignment_id" && it.key() != "project_id" && it.key() != "project_name" &&
        it.key() != "card_ids" && it.key() != "source_titles" && it.key() != "target_id" &&
        it.key() != "target_title" && it.key() != "runner_id" && it.key() != "model" &&
        it.key() != "account" && it.key() != "expires_at" && it.key() != "max_calls" &&
        it.key() != "max_changes" && it.key() != "calls" && it.key() != "changed" &&
        it.key() != "processed" && it.key() != "status" && it.key() != "confirmation" &&
        it.key() != "too_long_card_ids")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiLinkPermission result{};
  if (!value.contains("assignment_id"))
    throw std::invalid_argument("assignment_id must be a string");
  if (value.contains("assignment_id")) {
    result.assignment_id = check_text(
        decode_field<std::string>(value.at("assignment_id"), "assignment_id"),
        "assignment_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_name")) throw std::invalid_argument("project_name must be a string");
  if (value.contains("project_name")) {
    result.project_name = check_text(
        decode_field<std::string>(value.at("project_name"), "project_name"),
        "project_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("source_titles"))
    throw std::invalid_argument("source_titles must be an array");
  if (value.contains("source_titles")) {
    result.source_titles =
        decode_field<std::vector<std::string>>(value.at("source_titles"), "source_titles");
  }
  if (!value.contains("target_id")) throw std::invalid_argument("target_id must be a string");
  if (value.contains("target_id")) {
    result.target_id = check_text(
        decode_field<std::string>(value.at("target_id"), "target_id"),
        "target_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_title")) throw std::invalid_argument("target_title must be a string");
  if (value.contains("target_title")) {
    result.target_title = check_text(
        decode_field<std::string>(value.at("target_title"), "target_title"),
        "target_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("account")) throw std::invalid_argument("account must be a string");
  if (value.contains("account")) {
    result.account = check_text(
        decode_field<std::string>(value.at("account"), "account"),
        "account",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("expires_at")) throw std::invalid_argument("expires_at must be an integer");
  if (value.contains("expires_at")) {
    result.expires_at = decode_field<long long>(value.at("expires_at"), "expires_at");
  }
  if (!value.contains("max_calls")) throw std::invalid_argument("max_calls must be an integer");
  if (value.contains("max_calls")) {
    result.max_calls = decode_field<long long>(value.at("max_calls"), "max_calls");
  }
  if (!value.contains("max_changes")) throw std::invalid_argument("max_changes must be an integer");
  if (value.contains("max_changes")) {
    result.max_changes = decode_field<long long>(value.at("max_changes"), "max_changes");
  }
  if (!value.contains("calls")) throw std::invalid_argument("calls must be an integer");
  if (value.contains("calls")) {
    result.calls = decode_field<long long>(value.at("calls"), "calls");
  }
  if (!value.contains("changed")) throw std::invalid_argument("changed must be an integer");
  if (value.contains("changed")) {
    result.changed = decode_field<long long>(value.at("changed"), "changed");
  }
  if (!value.contains("processed")) throw std::invalid_argument("processed must be an integer");
  if (value.contains("processed")) {
    result.processed = decode_field<long long>(value.at("processed"), "processed");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("confirmation")) throw std::invalid_argument("confirmation must be a string");
  if (value.contains("confirmation")) {
    result.confirmation = check_text(
        decode_field<std::string>(value.at("confirmation"), "confirmation"),
        "confirmation",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("too_long_card_ids"))
    throw std::invalid_argument("too_long_card_ids must be an array");
  if (value.contains("too_long_card_ids")) {
    result.too_long_card_ids =
        decode_field<std::vector<std::string>>(value.at("too_long_card_ids"), "too_long_card_ids");
  }
  return result;
}

inline json codec<holder::api::AiLinkPermissions>::encode(
    const holder::api::AiLinkPermissions& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiLinkPermission>>::encode(value.data);
  return result;
}
inline holder::api::AiLinkPermissions codec<holder::api::AiLinkPermissions>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiLinkPermissions result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data =
        decode_field<std::vector<holder::api::AiLinkPermission>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiSummarySelection>::encode(
    const holder::api::AiSummarySelection& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["parent_id"] = codec<std::string>::encode(value.parent_id);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  return result;
}
inline holder::api::AiSummarySelection codec<holder::api::AiSummarySelection>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_ids" && it.key() != "parent_id" &&
        it.key() != "runner_id" && it.key() != "model")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiSummarySelection result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("parent_id")) throw std::invalid_argument("parent_id must be a string");
  if (value.contains("parent_id")) {
    result.parent_id = check_text(
        decode_field<std::string>(value.at("parent_id"), "parent_id"),
        "parent_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiSummaryPermission>::encode(
    const holder::api::AiSummaryPermission& value
) {
  json result = json::object();
  result["assignment_id"] = codec<std::string>::encode(value.assignment_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["card_ids"] = codec<std::vector<std::string>>::encode(value.card_ids);
  result["source_titles"] = codec<std::vector<std::string>>::encode(value.source_titles);
  result["parent_id"] = codec<std::string>::encode(value.parent_id);
  result["parent_title"] = codec<std::string>::encode(value.parent_title);
  result["runner_id"] = codec<std::string>::encode(value.runner_id);
  result["model"] = codec<std::string>::encode(value.model);
  result["account"] = codec<std::string>::encode(value.account);
  result["expires_at"] = codec<long long>::encode(value.expires_at);
  result["max_calls"] = codec<long long>::encode(value.max_calls);
  result["max_changes"] = codec<long long>::encode(value.max_changes);
  result["calls"] = codec<long long>::encode(value.calls);
  result["changed"] = codec<long long>::encode(value.changed);
  result["processed"] = codec<long long>::encode(value.processed);
  result["status"] = codec<std::string>::encode(value.status);
  result["confirmation"] = codec<std::string>::encode(value.confirmation);
  result["too_long_card_ids"] = codec<std::vector<std::string>>::encode(value.too_long_card_ids);
  return result;
}
inline holder::api::AiSummaryPermission codec<holder::api::AiSummaryPermission>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "assignment_id" && it.key() != "project_id" && it.key() != "project_name" &&
        it.key() != "card_ids" && it.key() != "source_titles" && it.key() != "parent_id" &&
        it.key() != "parent_title" && it.key() != "runner_id" && it.key() != "model" &&
        it.key() != "account" && it.key() != "expires_at" && it.key() != "max_calls" &&
        it.key() != "max_changes" && it.key() != "calls" && it.key() != "changed" &&
        it.key() != "processed" && it.key() != "status" && it.key() != "confirmation" &&
        it.key() != "too_long_card_ids")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiSummaryPermission result{};
  if (!value.contains("assignment_id"))
    throw std::invalid_argument("assignment_id must be a string");
  if (value.contains("assignment_id")) {
    result.assignment_id = check_text(
        decode_field<std::string>(value.at("assignment_id"), "assignment_id"),
        "assignment_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_name")) throw std::invalid_argument("project_name must be a string");
  if (value.contains("project_name")) {
    result.project_name = check_text(
        decode_field<std::string>(value.at("project_name"), "project_name"),
        "project_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_ids")) throw std::invalid_argument("card_ids must be an array");
  if (value.contains("card_ids")) {
    result.card_ids = decode_field<std::vector<std::string>>(value.at("card_ids"), "card_ids");
  }
  if (!value.contains("source_titles"))
    throw std::invalid_argument("source_titles must be an array");
  if (value.contains("source_titles")) {
    result.source_titles =
        decode_field<std::vector<std::string>>(value.at("source_titles"), "source_titles");
  }
  if (!value.contains("parent_id")) throw std::invalid_argument("parent_id must be a string");
  if (value.contains("parent_id")) {
    result.parent_id = check_text(
        decode_field<std::string>(value.at("parent_id"), "parent_id"),
        "parent_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("parent_title")) throw std::invalid_argument("parent_title must be a string");
  if (value.contains("parent_title")) {
    result.parent_title = check_text(
        decode_field<std::string>(value.at("parent_title"), "parent_title"),
        "parent_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("runner_id")) throw std::invalid_argument("runner_id must be a string");
  if (value.contains("runner_id")) {
    result.runner_id = check_text(
        decode_field<std::string>(value.at("runner_id"), "runner_id"),
        "runner_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("model")) throw std::invalid_argument("model must be a string");
  if (value.contains("model")) {
    result.model = check_text(
        decode_field<std::string>(value.at("model"), "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("account")) throw std::invalid_argument("account must be a string");
  if (value.contains("account")) {
    result.account = check_text(
        decode_field<std::string>(value.at("account"), "account"),
        "account",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("expires_at")) throw std::invalid_argument("expires_at must be an integer");
  if (value.contains("expires_at")) {
    result.expires_at = decode_field<long long>(value.at("expires_at"), "expires_at");
  }
  if (!value.contains("max_calls")) throw std::invalid_argument("max_calls must be an integer");
  if (value.contains("max_calls")) {
    result.max_calls = decode_field<long long>(value.at("max_calls"), "max_calls");
  }
  if (!value.contains("max_changes")) throw std::invalid_argument("max_changes must be an integer");
  if (value.contains("max_changes")) {
    result.max_changes = decode_field<long long>(value.at("max_changes"), "max_changes");
  }
  if (!value.contains("calls")) throw std::invalid_argument("calls must be an integer");
  if (value.contains("calls")) {
    result.calls = decode_field<long long>(value.at("calls"), "calls");
  }
  if (!value.contains("changed")) throw std::invalid_argument("changed must be an integer");
  if (value.contains("changed")) {
    result.changed = decode_field<long long>(value.at("changed"), "changed");
  }
  if (!value.contains("processed")) throw std::invalid_argument("processed must be an integer");
  if (value.contains("processed")) {
    result.processed = decode_field<long long>(value.at("processed"), "processed");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("confirmation")) throw std::invalid_argument("confirmation must be a string");
  if (value.contains("confirmation")) {
    result.confirmation = check_text(
        decode_field<std::string>(value.at("confirmation"), "confirmation"),
        "confirmation",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("too_long_card_ids"))
    throw std::invalid_argument("too_long_card_ids must be an array");
  if (value.contains("too_long_card_ids")) {
    result.too_long_card_ids =
        decode_field<std::vector<std::string>>(value.at("too_long_card_ids"), "too_long_card_ids");
  }
  return result;
}

inline json codec<holder::api::AiSummaryPermissions>::encode(
    const holder::api::AiSummaryPermissions& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiSummaryPermission>>::encode(value.data);
  return result;
}
inline holder::api::AiSummaryPermissions codec<holder::api::AiSummaryPermissions>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiSummaryPermissions result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data =
        decode_field<std::vector<holder::api::AiSummaryPermission>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiAssignmentChange>::encode(
    const holder::api::AiAssignmentChange& value
) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["status"] = codec<std::string>::encode(value.status);
  result["commit_oid"] = codec<std::string>::encode(value.commit_oid);
  result["undo_status"] = codec<std::string>::encode(value.undo_status);
  result["undo_oid"] = codec<std::string>::encode(value.undo_oid);
  if (value.source_id) {
    result["source_id"] = *value.source_id ? codec<std::string>::encode(**value.source_id)
                                           : json(nullptr);
  }
  return result;
}
inline holder::api::AiAssignmentChange codec<holder::api::AiAssignmentChange>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "card_id" && it.key() != "target_id" &&
        it.key() != "status" && it.key() != "commit_oid" && it.key() != "undo_status" &&
        it.key() != "undo_oid" && it.key() != "source_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentChange result{};
  if (!value.contains("kind")) throw std::invalid_argument("kind must be a string");
  if (value.contains("kind")) {
    result.kind = check_text(
        decode_field<std::string>(value.at("kind"), "kind"),
        "kind",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_id")) throw std::invalid_argument("target_id must be a string");
  if (value.contains("target_id")) {
    result.target_id = check_text(
        decode_field<std::string>(value.at("target_id"), "target_id"),
        "target_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("commit_oid")) throw std::invalid_argument("commit_oid must be a string");
  if (value.contains("commit_oid")) {
    result.commit_oid = check_text(
        decode_field<std::string>(value.at("commit_oid"), "commit_oid"),
        "commit_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("undo_status")) throw std::invalid_argument("undo_status must be a string");
  if (value.contains("undo_status")) {
    result.undo_status = check_text(
        decode_field<std::string>(value.at("undo_status"), "undo_status"),
        "undo_status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("undo_oid")) throw std::invalid_argument("undo_oid must be a string");
  if (value.contains("undo_oid")) {
    result.undo_oid = check_text(
        decode_field<std::string>(value.at("undo_oid"), "undo_oid"),
        "undo_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source_id")) {
    if (value.at("source_id").is_null()) {
      result.source_id.emplace();
    } else {
      result.source_id = check_text(
          decode_field<std::string>(value.at("source_id"), "source_id"),
          "source_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::AiAssignment>::encode(const holder::api::AiAssignment& value) {
  json result = json::object();
  result["assignment_id"] = codec<std::string>::encode(value.assignment_id);
  result["assistant"] = codec<std::string>::encode(value.assistant);
  result["approved_by"] = codec<std::string>::encode(value.approved_by);
  result["approved_at"] = codec<long long>::encode(value.approved_at);
  result["changes"] = codec<std::vector<holder::api::AiAssignmentChange>>::encode(value.changes);
  result["delegation_status"] = codec<std::string>::encode(value.delegation_status);
  return result;
}
inline holder::api::AiAssignment codec<holder::api::AiAssignment>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "assignment_id" && it.key() != "assistant" && it.key() != "approved_by" &&
        it.key() != "approved_at" && it.key() != "changes" && it.key() != "delegation_status")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignment result{};
  if (!value.contains("assignment_id"))
    throw std::invalid_argument("assignment_id must be a string");
  if (value.contains("assignment_id")) {
    result.assignment_id = check_text(
        decode_field<std::string>(value.at("assignment_id"), "assignment_id"),
        "assignment_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("assistant")) throw std::invalid_argument("assistant must be a string");
  if (value.contains("assistant")) {
    result.assistant = check_text(
        decode_field<std::string>(value.at("assistant"), "assistant"),
        "assistant",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("approved_by")) throw std::invalid_argument("approved_by must be a string");
  if (value.contains("approved_by")) {
    result.approved_by = check_text(
        decode_field<std::string>(value.at("approved_by"), "approved_by"),
        "approved_by",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("approved_at")) throw std::invalid_argument("approved_at must be an integer");
  if (value.contains("approved_at")) {
    result.approved_at = decode_field<long long>(value.at("approved_at"), "approved_at");
  }
  if (!value.contains("changes")) throw std::invalid_argument("changes must be an array");
  if (value.contains("changes")) {
    result.changes =
        decode_field<std::vector<holder::api::AiAssignmentChange>>(value.at("changes"), "changes");
  }
  if (!value.contains("delegation_status"))
    throw std::invalid_argument("delegation_status must be a string");
  if (value.contains("delegation_status")) {
    result.delegation_status = check_text(
        decode_field<std::string>(value.at("delegation_status"), "delegation_status"),
        "delegation_status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiAssignmentPage>::encode(const holder::api::AiAssignmentPage& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiAssignment>>::encode(value.data);
  result["next_cursor"] = codec<std::string>::encode(value.next_cursor);
  return result;
}
inline holder::api::AiAssignmentPage codec<holder::api::AiAssignmentPage>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data" && it.key() != "next_cursor")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentPage result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiAssignment>>(value.at("data"), "data");
  }
  if (!value.contains("next_cursor")) throw std::invalid_argument("next_cursor must be a string");
  if (value.contains("next_cursor")) {
    result.next_cursor = check_text(
        decode_field<std::string>(value.at("next_cursor"), "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiAssignmentUndoRequest>::encode(
    const holder::api::AiAssignmentUndoRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["action"] = codec<std::string>::encode(value.action);
  result["saves"] = codec<std::vector<std::string>>::encode(value.saves);
  result["trash"] = codec<std::vector<std::string>>::encode(value.trash);
  result["preview"] = codec<std::string>::encode(value.preview);
  return result;
}
inline holder::api::AiAssignmentUndoRequest codec<holder::api::AiAssignmentUndoRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "action" && it.key() != "saves" &&
        it.key() != "trash" && it.key() != "preview")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentUndoRequest result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("action")) throw std::invalid_argument("action must be a string");
  if (value.contains("action")) {
    result.action = check_literal(
        decode_field<std::string>(value.at("action"), "action"),
        "action",
        {"preview", "undo"}
    );
  }
  if (!value.contains("saves")) throw std::invalid_argument("saves must be an array");
  if (value.contains("saves")) {
    result.saves = decode_field<std::vector<std::string>>(value.at("saves"), "saves");
  }
  if (!value.contains("trash")) throw std::invalid_argument("trash must be an array");
  if (value.contains("trash")) {
    result.trash = decode_field<std::vector<std::string>>(value.at("trash"), "trash");
  }
  if (!value.contains("preview")) throw std::invalid_argument("preview must be a string");
  if (value.contains("preview")) {
    result.preview = check_text(
        decode_field<std::string>(value.at("preview"), "preview"),
        "preview",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiAssignmentUndoChange>::encode(
    const holder::api::AiAssignmentUndoChange& value
) {
  json result = json::object();
  result["commit_oid"] = codec<std::string>::encode(value.commit_oid);
  result["status"] = codec<std::string>::encode(value.status);
  result["title"] = codec<std::string>::encode(value.title);
  result["value"] = codec<std::string>::encode(value.value);
  if (value.target_title) {
    result["target_title"] = codec<std::string>::encode(*value.target_title);
  }
  return result;
}
inline holder::api::AiAssignmentUndoChange codec<holder::api::AiAssignmentUndoChange>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "commit_oid" && it.key() != "status" && it.key() != "title" &&
        it.key() != "value" && it.key() != "target_title")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentUndoChange result{};
  if (!value.contains("commit_oid")) throw std::invalid_argument("commit_oid must be a string");
  if (value.contains("commit_oid")) {
    result.commit_oid = check_text(
        decode_field<std::string>(value.at("commit_oid"), "commit_oid"),
        "commit_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("title")) throw std::invalid_argument("title must be a string");
  if (value.contains("title")) {
    result.title = check_text(
        decode_field<std::string>(value.at("title"), "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("value")) throw std::invalid_argument("value must be a string");
  if (value.contains("value")) {
    result.value = check_text(
        decode_field<std::string>(value.at("value"), "value"),
        "value",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("target_title")) {
    result.target_title = check_text(
        decode_field<std::string>(value.at("target_title"), "target_title"),
        "target_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiAssignmentUndo>::encode(const holder::api::AiAssignmentUndo& value
) {
  json result = json::object();
  result["preview"] = codec<std::string>::encode(value.preview);
  result["head_oid"] = codec<std::string>::encode(value.head_oid);
  result["changes"] = codec<std::vector<holder::api::AiAssignmentUndoChange>>::encode(value.changes
  );
  return result;
}
inline holder::api::AiAssignmentUndo codec<holder::api::AiAssignmentUndo>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "preview" && it.key() != "head_oid" && it.key() != "changes")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentUndo result{};
  if (!value.contains("preview")) throw std::invalid_argument("preview must be a string");
  if (value.contains("preview")) {
    result.preview = check_text(
        decode_field<std::string>(value.at("preview"), "preview"),
        "preview",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("head_oid")) throw std::invalid_argument("head_oid must be a string");
  if (value.contains("head_oid")) {
    result.head_oid = check_text(
        decode_field<std::string>(value.at("head_oid"), "head_oid"),
        "head_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("changes")) throw std::invalid_argument("changes must be an array");
  if (value.contains("changes")) {
    result.changes = decode_field<std::vector<holder::api::AiAssignmentUndoChange>>(
        value.at("changes"),
        "changes"
    );
  }
  return result;
}

inline json codec<holder::api::AiAssignmentUndoResponse>::encode(
    const holder::api::AiAssignmentUndoResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiAssignmentUndo>::encode(value.data);
  return result;
}
inline holder::api::AiAssignmentUndoResponse codec<holder::api::AiAssignmentUndoResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiAssignmentUndoResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiAssignmentUndo>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiPlanChange>::encode(const holder::api::AiPlanChange& value) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["source"] = codec<std::string>::encode(value.source);
  result["title"] = codec<std::string>::encode(value.title);
  result["value"] = codec<std::string>::encode(value.value);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["target_revision"] = codec<std::string>::encode(value.target_revision);
  result["edited_by_user"] = codec<bool>::encode(value.edited_by_user);
  return result;
}
inline holder::api::AiPlanChange codec<holder::api::AiPlanChange>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "source" && it.key() != "title" && it.key() != "value" &&
        it.key() != "target_id" && it.key() != "target_revision" && it.key() != "edited_by_user")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiPlanChange result{};
  if (!value.contains("kind")) throw std::invalid_argument("kind must be a string");
  if (value.contains("kind")) {
    result.kind = check_literal(
        decode_field<std::string>(value.at("kind"), "kind"),
        "kind",
        {"create", "edit", "tag", "link"}
    );
  }
  if (!value.contains("source")) throw std::invalid_argument("source must be a string");
  if (value.contains("source")) {
    result.source = check_text(
        decode_field<std::string>(value.at("source"), "source"),
        "source",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("title")) throw std::invalid_argument("title must be a string");
  if (value.contains("title")) {
    result.title = check_text(
        decode_field<std::string>(value.at("title"), "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("value")) throw std::invalid_argument("value must be a string");
  if (value.contains("value")) {
    result.value = check_text(
        decode_field<std::string>(value.at("value"), "value"),
        "value",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_id")) throw std::invalid_argument("target_id must be a string");
  if (value.contains("target_id")) {
    result.target_id = check_text(
        decode_field<std::string>(value.at("target_id"), "target_id"),
        "target_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_revision"))
    throw std::invalid_argument("target_revision must be a string");
  if (value.contains("target_revision")) {
    result.target_revision = check_text(
        decode_field<std::string>(value.at("target_revision"), "target_revision"),
        "target_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("edited_by_user")) {
    result.edited_by_user = decode_field<bool>(value.at("edited_by_user"), "edited_by_user");
  }
  return result;
}

inline json codec<holder::api::AiPlanDecision>::encode(const holder::api::AiPlanDecision& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["action"] = codec<std::string>::encode(value.action);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["source_revision"] = codec<std::string>::encode(value.source_revision);
  result["before"] = codec<std::string>::encode(value.before);
  result["changes"] = codec<std::vector<holder::api::AiPlanChange>>::encode(value.changes);
  return result;
}
inline holder::api::AiPlanDecision codec<holder::api::AiPlanDecision>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "thread_id" && it.key() != "action" &&
        it.key() != "card_id" && it.key() != "source_revision" && it.key() != "before" &&
        it.key() != "changes")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiPlanDecision result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("thread_id must be a string");
  if (value.contains("thread_id")) {
    result.thread_id = check_text(
        decode_field<std::string>(value.at("thread_id"), "thread_id"),
        "thread_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("action")) throw std::invalid_argument("action must be a string");
  if (value.contains("action")) {
    result.action = check_literal(
        decode_field<std::string>(value.at("action"), "action"),
        "action",
        {"apply", "undo"}
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_revision"))
    throw std::invalid_argument("source_revision must be a string");
  if (value.contains("source_revision")) {
    result.source_revision = check_text(
        decode_field<std::string>(value.at("source_revision"), "source_revision"),
        "source_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("before")) throw std::invalid_argument("before must be a string");
  if (value.contains("before")) {
    result.before = check_text(
        decode_field<std::string>(value.at("before"), "before"),
        "before",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("changes")) throw std::invalid_argument("changes must be an array");
  if (value.contains("changes")) {
    result.changes =
        decode_field<std::vector<holder::api::AiPlanChange>>(value.at("changes"), "changes");
  }
  return result;
}

inline json codec<holder::api::AiCardOutcome>::encode(const holder::api::AiCardOutcome& value) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["status"] = codec<std::string>::encode(value.status);
  return result;
}
inline holder::api::AiCardOutcome codec<holder::api::AiCardOutcome>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "status")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCardOutcome result{};
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiCardDecisionResponse>::encode(
    const holder::api::AiCardDecisionResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiCardOutcome>>::encode(value.data);
  return result;
}
inline holder::api::AiCardDecisionResponse codec<holder::api::AiCardDecisionResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCardDecisionResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiCardOutcome>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiConnectionAddition>::encode(
    const holder::api::AiConnectionAddition& value
) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  result["target_revision"] = codec<std::string>::encode(value.target_revision);
  return result;
}
inline holder::api::AiConnectionAddition codec<holder::api::AiConnectionAddition>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value" && it.key() != "target_revision")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiConnectionAddition result{};
  if (!value.contains("kind")) throw std::invalid_argument("kind must be a string");
  if (value.contains("kind")) {
    result.kind =
        check_literal(decode_field<std::string>(value.at("kind"), "kind"), "kind", {"tag", "link"});
  }
  if (!value.contains("value")) throw std::invalid_argument("value must be a string");
  if (value.contains("value")) {
    result.value = check_text(
        decode_field<std::string>(value.at("value"), "value"),
        "value",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_revision"))
    throw std::invalid_argument("target_revision must be a string");
  if (value.contains("target_revision")) {
    result.target_revision = check_text(
        decode_field<std::string>(value.at("target_revision"), "target_revision"),
        "target_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AiConnectionDecision>::encode(
    const holder::api::AiConnectionDecision& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["action"] = codec<std::string>::encode(value.action);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["source_revision"] = codec<std::string>::encode(value.source_revision);
  result["base_revision"] = codec<std::string>::encode(value.base_revision);
  result["additions"] = codec<std::vector<holder::api::AiConnectionAddition>>::encode(
      value.additions
  );
  return result;
}
inline holder::api::AiConnectionDecision codec<holder::api::AiConnectionDecision>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "thread_id" && it.key() != "action" &&
        it.key() != "card_id" && it.key() != "source_revision" && it.key() != "base_revision" &&
        it.key() != "additions")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiConnectionDecision result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("thread_id must be a string");
  if (value.contains("thread_id")) {
    result.thread_id = check_text(
        decode_field<std::string>(value.at("thread_id"), "thread_id"),
        "thread_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("action")) throw std::invalid_argument("action must be a string");
  if (value.contains("action")) {
    result.action = check_literal(
        decode_field<std::string>(value.at("action"), "action"),
        "action",
        {"apply", "undo"}
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_revision"))
    throw std::invalid_argument("source_revision must be a string");
  if (value.contains("source_revision")) {
    result.source_revision = check_text(
        decode_field<std::string>(value.at("source_revision"), "source_revision"),
        "source_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("base_revision"))
    throw std::invalid_argument("base_revision must be a string");
  if (value.contains("base_revision")) {
    result.base_revision = check_text(
        decode_field<std::string>(value.at("base_revision"), "base_revision"),
        "base_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("additions")) throw std::invalid_argument("additions must be an array");
  if (value.contains("additions")) {
    result.additions = decode_field<std::vector<holder::api::AiConnectionAddition>>(
        value.at("additions"),
        "additions"
    );
  }
  return result;
}

inline json codec<holder::api::AiCardEditDecision>::encode(
    const holder::api::AiCardEditDecision& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["action"] = codec<std::string>::encode(value.action);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["source_revision"] = codec<std::string>::encode(value.source_revision);
  result["base_revision"] = codec<std::string>::encode(value.base_revision);
  result["before"] = codec<std::string>::encode(value.before);
  result["after"] = codec<std::string>::encode(value.after);
  result["edited_by_user"] = codec<bool>::encode(value.edited_by_user);
  return result;
}
inline holder::api::AiCardEditDecision codec<holder::api::AiCardEditDecision>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "thread_id" && it.key() != "action" &&
        it.key() != "card_id" && it.key() != "source_revision" && it.key() != "base_revision" &&
        it.key() != "before" && it.key() != "after" && it.key() != "edited_by_user")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCardEditDecision result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("thread_id must be a string");
  if (value.contains("thread_id")) {
    result.thread_id = check_text(
        decode_field<std::string>(value.at("thread_id"), "thread_id"),
        "thread_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("action")) throw std::invalid_argument("action must be a string");
  if (value.contains("action")) {
    result.action = check_literal(
        decode_field<std::string>(value.at("action"), "action"),
        "action",
        {"apply", "undo"}
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_revision"))
    throw std::invalid_argument("source_revision must be a string");
  if (value.contains("source_revision")) {
    result.source_revision = check_text(
        decode_field<std::string>(value.at("source_revision"), "source_revision"),
        "source_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("base_revision"))
    throw std::invalid_argument("base_revision must be a string");
  if (value.contains("base_revision")) {
    result.base_revision = check_text(
        decode_field<std::string>(value.at("base_revision"), "base_revision"),
        "base_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("before")) throw std::invalid_argument("before must be a string");
  if (value.contains("before")) {
    result.before = check_text(
        decode_field<std::string>(value.at("before"), "before"),
        "before",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("after")) throw std::invalid_argument("after must be a string");
  if (value.contains("after")) {
    result.after = check_text(
        decode_field<std::string>(value.at("after"), "after"),
        "after",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("edited_by_user")) {
    result.edited_by_user = decode_field<bool>(value.at("edited_by_user"), "edited_by_user");
  }
  return result;
}

inline json codec<holder::api::AiCardDraft>::encode(const holder::api::AiCardDraft& value) {
  json result = json::object();
  result["title"] = codec<std::string>::encode(value.title);
  result["content"] = codec<std::string>::encode(value.content);
  result["edited_by_user"] = codec<bool>::encode(value.edited_by_user);
  return result;
}
inline holder::api::AiCardDraft codec<holder::api::AiCardDraft>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "title" && it.key() != "content" && it.key() != "edited_by_user")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCardDraft result{};
  if (!value.contains("title")) throw std::invalid_argument("title must be a string");
  if (value.contains("title")) {
    result.title = check_text(
        decode_field<std::string>(value.at("title"), "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("content")) throw std::invalid_argument("content must be a string");
  if (value.contains("content")) {
    result.content = check_text(
        decode_field<std::string>(value.at("content"), "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("edited_by_user")) {
    result.edited_by_user = decode_field<bool>(value.at("edited_by_user"), "edited_by_user");
  }
  return result;
}

inline json codec<holder::api::AiCardDecision>::encode(const holder::api::AiCardDecision& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["thread_id"] = codec<std::string>::encode(value.thread_id);
  result["action"] = codec<std::string>::encode(value.action);
  result["cards"] = codec<std::vector<holder::api::AiCardDraft>>::encode(value.cards);
  return result;
}
inline holder::api::AiCardDecision codec<holder::api::AiCardDecision>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "thread_id" && it.key() != "action" &&
        it.key() != "cards")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AiCardDecision result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("thread_id")) throw std::invalid_argument("thread_id must be a string");
  if (value.contains("thread_id")) {
    result.thread_id = check_text(
        decode_field<std::string>(value.at("thread_id"), "thread_id"),
        "thread_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("action")) throw std::invalid_argument("action must be a string");
  if (value.contains("action")) {
    result.action = check_literal(
        decode_field<std::string>(value.at("action"), "action"),
        "action",
        {"create", "undo"}
    );
  }
  if (!value.contains("cards")) throw std::invalid_argument("cards must be an array");
  if (value.contains("cards")) {
    result.cards = decode_field<std::vector<holder::api::AiCardDraft>>(value.at("cards"), "cards");
  }
  return result;
}

inline json codec<holder::api::AiRunItem>::encode(const holder::api::AiRunItem& value) {
  json result = json::object();
  result["run_id"] = codec<std::string>::encode(value.run_id);
  if (value.project_id) {
    result["project_id"] = *value.project_id ? codec<std::string>::encode(**value.project_id)
                                             : json(nullptr);
  }
  if (value.thread_id) {
    result["thread_id"] = *value.thread_id ? codec<std::string>::encode(**value.thread_id)
                                           : json(nullptr);
  }
  if (value.message_id) {
    result["message_id"] = *value.message_id ? codec<std::string>::encode(**value.message_id)
                                             : json(nullptr);
  }
  result["mode"] = codec<std::string>::encode(value.mode);
  result["prompt"] = codec<std::string>::encode(value.prompt);
  if (value.context_json) {
    result["context_json"] = *value.context_json ? codec<std::string>::encode(**value.context_json)
                                                 : json(nullptr);
  }
  if (value.router_model) {
    result["router_model"] = *value.router_model ? codec<std::string>::encode(**value.router_model)
                                                 : json(nullptr);
  }
  if (value.router_runner_id) {
    result["router_runner_id"] = *value.router_runner_id
                                     ? codec<std::string>::encode(**value.router_runner_id)
                                     : json(nullptr);
  }
  if (value.ranked_json) {
    result["ranked_json"] = *value.ranked_json ? codec<std::string>::encode(**value.ranked_json)
                                               : json(nullptr);
  }
  if (value.policy_trace_json) {
    result["policy_trace_json"] = *value.policy_trace_json
                                      ? codec<std::string>::encode(**value.policy_trace_json)
                                      : json(nullptr);
  }
  if (value.policy_trace) {
    result["policy_trace"] = *value.policy_trace
                                 ? codec<nlohmann::json>::encode(**value.policy_trace)
                                 : json(nullptr);
  }
  if (value.chosen_model) {
    result["chosen_model"] = *value.chosen_model ? codec<std::string>::encode(**value.chosen_model)
                                                 : json(nullptr);
  }
  if (value.chosen_runner_id) {
    result["chosen_runner_id"] = *value.chosen_runner_id
                                     ? codec<std::string>::encode(**value.chosen_runner_id)
                                     : json(nullptr);
  }
  result["status"] = codec<std::string>::encode(value.status);
  if (value.error) {
    result["error"] = *value.error ? codec<std::string>::encode(**value.error) : json(nullptr);
  }
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::api::AiRunItem codec<holder::api::AiRunItem>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunItem result{};
  if (!value.contains("run_id")) throw std::invalid_argument("missing run_id");
  if (value.contains("run_id")) {
    result.run_id = decode_field<std::string>(value.at("run_id"), "run_id");
  }
  if (value.contains("project_id")) {
    if (value.at("project_id").is_null()) {
      result.project_id.emplace();
    } else {
      result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
    }
  }
  if (value.contains("thread_id")) {
    if (value.at("thread_id").is_null()) {
      result.thread_id.emplace();
    } else {
      result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
    }
  }
  if (value.contains("message_id")) {
    if (value.at("message_id").is_null()) {
      result.message_id.emplace();
    } else {
      result.message_id = decode_field<std::string>(value.at("message_id"), "message_id");
    }
  }
  if (!value.contains("mode")) throw std::invalid_argument("missing mode");
  if (value.contains("mode")) {
    result.mode = decode_field<std::string>(value.at("mode"), "mode");
  }
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  if (value.contains("prompt")) {
    result.prompt = decode_field<std::string>(value.at("prompt"), "prompt");
  }
  if (value.contains("context_json")) {
    if (value.at("context_json").is_null()) {
      result.context_json.emplace();
    } else {
      result.context_json = decode_field<std::string>(value.at("context_json"), "context_json");
    }
  }
  if (value.contains("router_model")) {
    if (value.at("router_model").is_null()) {
      result.router_model.emplace();
    } else {
      result.router_model = decode_field<std::string>(value.at("router_model"), "router_model");
    }
  }
  if (value.contains("router_runner_id")) {
    if (value.at("router_runner_id").is_null()) {
      result.router_runner_id.emplace();
    } else {
      result.router_runner_id =
          decode_field<std::string>(value.at("router_runner_id"), "router_runner_id");
    }
  }
  if (value.contains("ranked_json")) {
    if (value.at("ranked_json").is_null()) {
      result.ranked_json.emplace();
    } else {
      result.ranked_json = decode_field<std::string>(value.at("ranked_json"), "ranked_json");
    }
  }
  if (value.contains("policy_trace_json")) {
    if (value.at("policy_trace_json").is_null()) {
      result.policy_trace_json.emplace();
    } else {
      result.policy_trace_json =
          decode_field<std::string>(value.at("policy_trace_json"), "policy_trace_json");
    }
  }
  if (value.contains("policy_trace")) {
    if (value.at("policy_trace").is_null()) {
      result.policy_trace.emplace();
    } else {
      result.policy_trace = decode_json_object(value.at("policy_trace"), "policy_trace");
    }
  }
  if (value.contains("chosen_model")) {
    if (value.at("chosen_model").is_null()) {
      result.chosen_model.emplace();
    } else {
      result.chosen_model = decode_field<std::string>(value.at("chosen_model"), "chosen_model");
    }
  }
  if (value.contains("chosen_runner_id")) {
    if (value.at("chosen_runner_id").is_null()) {
      result.chosen_runner_id.emplace();
    } else {
      result.chosen_runner_id =
          decode_field<std::string>(value.at("chosen_runner_id"), "chosen_runner_id");
    }
  }
  if (!value.contains("status")) throw std::invalid_argument("missing status");
  if (value.contains("status")) {
    result.status = decode_field<std::string>(value.at("status"), "status");
  }
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.emplace();
    } else {
      result.error = decode_field<std::string>(value.at("error"), "error");
    }
  }
  if (!value.contains("created_at")) throw std::invalid_argument("missing created_at");
  if (value.contains("created_at")) {
    result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
  }
  if (!value.contains("updated_at")) throw std::invalid_argument("missing updated_at");
  if (value.contains("updated_at")) {
    result.updated_at = decode_field<long long>(value.at("updated_at"), "updated_at");
  }
  return result;
}

inline json codec<holder::api::AiRunListResponse>::encode(
    const holder::api::AiRunListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::api::AiRunItem>>::encode(value.data);
  return result;
}
inline holder::api::AiRunListResponse codec<holder::api::AiRunListResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::api::AiRunItem>>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiRunGetResponse>::encode(const holder::api::AiRunGetResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::AiRunItem>::encode(value.data);
  return result;
}
inline holder::api::AiRunGetResponse codec<holder::api::AiRunGetResponse>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunGetResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("missing ok");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("missing data");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::AiRunItem>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::AiRunCreateRequest>::encode(
    const holder::api::AiRunCreateRequest& value
) {
  json result = json::object();
  result["prompt"] = codec<std::string>::encode(value.prompt);
  if (value.mode) {
    result["mode"] = *value.mode ? codec<std::string>::encode(**value.mode) : json(nullptr);
  }
  if (value.model) {
    result["model"] = *value.model ? codec<std::string>::encode(**value.model) : json(nullptr);
  }
  if (value.provider) {
    result["provider"] = *value.provider ? codec<std::string>::encode(**value.provider)
                                         : json(nullptr);
  }
  if (value.cloud_auth) {
    result["cloud_auth"] = *value.cloud_auth ? codec<std::string>::encode(**value.cloud_auth)
                                             : json(nullptr);
  }
  if (value.project_id) {
    result["project_id"] = *value.project_id ? codec<std::string>::encode(**value.project_id)
                                             : json(nullptr);
  }
  if (value.thread_id) {
    result["thread_id"] = *value.thread_id ? codec<std::string>::encode(**value.thread_id)
                                           : json(nullptr);
  }
  if (value.context) {
    result["context"] = *value.context ? codec<nlohmann::json>::encode(**value.context)
                                       : json(nullptr);
  }
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  if (value.draft_cards) {
    result["draft_cards"] = codec<bool>::encode(*value.draft_cards);
  }
  if (value.edit_revision) {
    result["edit_revision"] = codec<std::string>::encode(*value.edit_revision);
  }
  if (value.connections_revision) {
    result["connections_revision"] = codec<std::string>::encode(*value.connections_revision);
  }
  if (value.plan_revision) {
    result["plan_revision"] = codec<std::string>::encode(*value.plan_revision);
  }
  if (value.plan_lookups) {
    result["plan_lookups"] = codec<bool>::encode(*value.plan_lookups);
  }
  return result;
}
inline holder::api::AiRunCreateRequest codec<holder::api::AiRunCreateRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunCreateRequest result{};
  if (!value.contains("prompt")) throw std::invalid_argument("missing prompt");
  if (value.contains("prompt")) {
    result.prompt = decode_field<std::string>(value.at("prompt"), "prompt");
  }
  if (value.contains("mode")) {
    if (value.at("mode").is_null()) {
      result.mode.emplace();
    } else {
      result.mode = decode_field<std::string>(value.at("mode"), "mode");
    }
  }
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.emplace();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.emplace();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (value.contains("cloud_auth")) {
    if (value.at("cloud_auth").is_null()) {
      result.cloud_auth.emplace();
    } else {
      result.cloud_auth = check_literal(
          decode_field<std::string>(value.at("cloud_auth"), "cloud_auth"),
          "cloud_auth",
          {"api_key", "plan"},
          "invalid cloud_auth"
      );
    }
  }
  if (value.contains("project_id")) {
    if (value.at("project_id").is_null()) {
      result.project_id.emplace();
    } else {
      result.project_id = decode_field<std::string>(value.at("project_id"), "project_id");
    }
  }
  if (value.contains("thread_id")) {
    if (value.at("thread_id").is_null()) {
      result.thread_id.emplace();
    } else {
      result.thread_id = decode_field<std::string>(value.at("thread_id"), "thread_id");
    }
  }
  if (value.contains("context")) {
    if (value.at("context").is_null()) {
      result.context.emplace();
    } else {
      result.context = decode_json_object(value.at("context"), "context");
    }
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  if (value.contains("draft_cards")) {
    result.draft_cards = decode_field<bool>(value.at("draft_cards"), "draft_cards");
  }
  if (value.contains("edit_revision")) {
    result.edit_revision = decode_field<std::string>(value.at("edit_revision"), "edit_revision");
  }
  if (value.contains("connections_revision")) {
    result.connections_revision =
        decode_field<std::string>(value.at("connections_revision"), "connections_revision");
  }
  if (value.contains("plan_revision")) {
    result.plan_revision = decode_field<std::string>(value.at("plan_revision"), "plan_revision");
  }
  if (value.contains("plan_lookups")) {
    result.plan_lookups = decode_field<bool>(value.at("plan_lookups"), "plan_lookups");
  }
  return result;
}

inline json codec<holder::api::AiRunEventData>::encode(const holder::api::AiRunEventData& value) {
  json result = json::object();
  result["run_id"] = codec<std::string>::encode(value.run_id);
  if (value.status) {
    result["status"] = *value.status ? codec<std::string>::encode(**value.status) : json(nullptr);
  }
  if (value.created_at) {
    result["created_at"] = *value.created_at ? codec<long long>::encode(**value.created_at)
                                             : json(nullptr);
  }
  if (value.delta) {
    result["delta"] = *value.delta ? codec<std::string>::encode(**value.delta) : json(nullptr);
  }
  if (value.message) {
    result["message"] = *value.message ? codec<std::string>::encode(**value.message)
                                       : json(nullptr);
  }
  if (value.error) {
    result["error"] = *value.error ? codec<std::string>::encode(**value.error) : json(nullptr);
  }
  if (value.error_code) {
    result["error_code"] = *value.error_code ? codec<std::string>::encode(**value.error_code)
                                             : json(nullptr);
  }
  if (value.question_saved) {
    result["question_saved"] = *value.question_saved ? codec<bool>::encode(**value.question_saved)
                                                     : json(nullptr);
  }
  if (value.runner_id) {
    result["runner_id"] = *value.runner_id ? codec<std::string>::encode(**value.runner_id)
                                           : json(nullptr);
  }
  if (value.model_ref) {
    result["model_ref"] = *value.model_ref ? codec<std::string>::encode(**value.model_ref)
                                           : json(nullptr);
  }
  if (value.model) {
    result["model"] = *value.model ? codec<std::string>::encode(**value.model) : json(nullptr);
  }
  if (value.provider) {
    result["provider"] = *value.provider ? codec<std::string>::encode(**value.provider)
                                         : json(nullptr);
  }
  if (value.context_compacted) {
    result["context_compacted"] = *value.context_compacted
                                      ? codec<bool>::encode(**value.context_compacted)
                                      : json(nullptr);
  }
  if (value.cooldown_until) {
    result["cooldown_until"] = *value.cooldown_until
                                   ? codec<long long>::encode(**value.cooldown_until)
                                   : json(nullptr);
  }
  if (value.router_model) {
    result["router_model"] = *value.router_model ? codec<std::string>::encode(**value.router_model)
                                                 : json(nullptr);
  }
  if (value.ranked) {
    result["ranked"] = *value.ranked ? codec<std::vector<std::string>>::encode(**value.ranked)
                                     : json(nullptr);
  }
  if (value.partial) {
    result["partial"] = *value.partial ? codec<bool>::encode(**value.partial) : json(nullptr);
  }
  if (value.cut_short) {
    result["cut_short"] = *value.cut_short ? codec<std::string>::encode(**value.cut_short)
                                           : json(nullptr);
  }
  return result;
}
inline holder::api::AiRunEventData codec<holder::api::AiRunEventData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiRunEventData result{};
  if (!value.contains("run_id")) throw std::invalid_argument("missing run_id");
  if (value.contains("run_id")) {
    result.run_id = decode_field<std::string>(value.at("run_id"), "run_id");
  }
  if (value.contains("status")) {
    if (value.at("status").is_null()) {
      result.status.emplace();
    } else {
      result.status = decode_field<std::string>(value.at("status"), "status");
    }
  }
  if (value.contains("created_at")) {
    if (value.at("created_at").is_null()) {
      result.created_at.emplace();
    } else {
      result.created_at = decode_field<long long>(value.at("created_at"), "created_at");
    }
  }
  if (value.contains("delta")) {
    if (value.at("delta").is_null()) {
      result.delta.emplace();
    } else {
      result.delta = decode_field<std::string>(value.at("delta"), "delta");
    }
  }
  if (value.contains("message")) {
    if (value.at("message").is_null()) {
      result.message.emplace();
    } else {
      result.message = decode_field<std::string>(value.at("message"), "message");
    }
  }
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.emplace();
    } else {
      result.error = decode_field<std::string>(value.at("error"), "error");
    }
  }
  if (value.contains("error_code")) {
    if (value.at("error_code").is_null()) {
      result.error_code.emplace();
    } else {
      result.error_code = decode_field<std::string>(value.at("error_code"), "error_code");
    }
  }
  if (value.contains("question_saved")) {
    if (value.at("question_saved").is_null()) {
      result.question_saved.emplace();
    } else {
      result.question_saved = decode_field<bool>(value.at("question_saved"), "question_saved");
    }
  }
  if (value.contains("runner_id")) {
    if (value.at("runner_id").is_null()) {
      result.runner_id.emplace();
    } else {
      result.runner_id = decode_field<std::string>(value.at("runner_id"), "runner_id");
    }
  }
  if (value.contains("model_ref")) {
    if (value.at("model_ref").is_null()) {
      result.model_ref.emplace();
    } else {
      result.model_ref = decode_field<std::string>(value.at("model_ref"), "model_ref");
    }
  }
  if (value.contains("model")) {
    if (value.at("model").is_null()) {
      result.model.emplace();
    } else {
      result.model = decode_field<std::string>(value.at("model"), "model");
    }
  }
  if (value.contains("provider")) {
    if (value.at("provider").is_null()) {
      result.provider.emplace();
    } else {
      result.provider = decode_field<std::string>(value.at("provider"), "provider");
    }
  }
  if (value.contains("context_compacted")) {
    if (value.at("context_compacted").is_null()) {
      result.context_compacted.emplace();
    } else {
      result.context_compacted =
          decode_field<bool>(value.at("context_compacted"), "context_compacted");
    }
  }
  if (value.contains("cooldown_until")) {
    if (value.at("cooldown_until").is_null()) {
      result.cooldown_until.emplace();
    } else {
      result.cooldown_until = decode_field<long long>(value.at("cooldown_until"), "cooldown_until");
    }
  }
  if (value.contains("router_model")) {
    if (value.at("router_model").is_null()) {
      result.router_model.emplace();
    } else {
      result.router_model = decode_field<std::string>(value.at("router_model"), "router_model");
    }
  }
  if (value.contains("ranked")) {
    if (value.at("ranked").is_null()) {
      result.ranked.emplace();
    } else {
      result.ranked = decode_field<std::vector<std::string>>(value.at("ranked"), "ranked");
    }
  }
  if (value.contains("partial")) {
    if (value.at("partial").is_null()) {
      result.partial.emplace();
    } else {
      result.partial = decode_field<bool>(value.at("partial"), "partial");
    }
  }
  if (value.contains("cut_short")) {
    if (value.at("cut_short").is_null()) {
      result.cut_short.emplace();
    } else {
      result.cut_short = decode_field<std::string>(value.at("cut_short"), "cut_short");
    }
  }
  return result;
}

inline json codec<holder::api::AiStreamResyncData>::encode(
    const holder::api::AiStreamResyncData& value
) {
  json result = json::object();
  result["reason"] = codec<std::string>::encode(value.reason);
  return result;
}
inline holder::api::AiStreamResyncData codec<holder::api::AiStreamResyncData>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  holder::api::AiStreamResyncData result{};
  if (!value.contains("reason")) throw std::invalid_argument("missing reason");
  if (value.contains("reason")) {
    result.reason = check_literal(
        decode_field<std::string>(value.at("reason"), "reason"),
        "reason",
        {"history_unavailable"},
        "invalid reason"
    );
  }
  return result;
}

inline json codec<holder::api::AliveResponse>::encode(const holder::api::AliveResponse& value) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  return result;
}
inline holder::api::AliveResponse codec<holder::api::AliveResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok") throw std::invalid_argument("there is no field " + it.key());
  holder::api::AliveResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  return result;
}

inline json codec<holder::api::HealthPrivacy>::encode(const holder::api::HealthPrivacy& value) {
  json result = json::object();
  result["backend"] = codec<std::string>::encode(value.backend);
  result["project_mode_supported"] = codec<bool>::encode(value.project_mode_supported);
  return result;
}
inline holder::api::HealthPrivacy codec<holder::api::HealthPrivacy>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "backend" && it.key() != "project_mode_supported")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::HealthPrivacy result{};
  if (!value.contains("backend")) throw std::invalid_argument("backend must be a string");
  if (value.contains("backend")) {
    result.backend = check_text(
        decode_field<std::string>(value.at("backend"), "backend"),
        "backend",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_mode_supported"))
    throw std::invalid_argument("project_mode_supported must be a boolean");
  if (value.contains("project_mode_supported")) {
    result.project_mode_supported =
        decode_field<bool>(value.at("project_mode_supported"), "project_mode_supported");
  }
  return result;
}

inline json codec<holder::api::HealthData>::encode(const holder::api::HealthData& value) {
  json result = json::object();
  result["db_ok"] = codec<bool>::encode(value.db_ok);
  result["uptime_ms"] = codec<long long>::encode(value.uptime_ms);
  result["api_version"] = codec<std::string>::encode(value.api_version);
  result["server_version"] = codec<std::string>::encode(value.server_version);
  result["pid"] = codec<std::int32_t>::encode(value.pid);
  result["privacy"] = codec<holder::api::HealthPrivacy>::encode(value.privacy);
  return result;
}
inline holder::api::HealthData codec<holder::api::HealthData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "db_ok" && it.key() != "uptime_ms" && it.key() != "api_version" &&
        it.key() != "server_version" && it.key() != "pid" && it.key() != "privacy")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::HealthData result{};
  if (!value.contains("db_ok")) throw std::invalid_argument("db_ok must be a boolean");
  if (value.contains("db_ok")) {
    result.db_ok = decode_field<bool>(value.at("db_ok"), "db_ok");
  }
  if (!value.contains("uptime_ms")) throw std::invalid_argument("uptime_ms must be an integer");
  if (value.contains("uptime_ms")) {
    result.uptime_ms = decode_field<long long>(value.at("uptime_ms"), "uptime_ms");
  }
  if (!value.contains("api_version")) throw std::invalid_argument("api_version must be a string");
  if (value.contains("api_version")) {
    result.api_version = check_text(
        decode_field<std::string>(value.at("api_version"), "api_version"),
        "api_version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("server_version"))
    throw std::invalid_argument("server_version must be a string");
  if (value.contains("server_version")) {
    result.server_version = check_text(
        decode_field<std::string>(value.at("server_version"), "server_version"),
        "server_version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("pid")) throw std::invalid_argument("pid must be an integer");
  if (value.contains("pid")) {
    result.pid = decode_field<std::int32_t>(value.at("pid"), "pid");
  }
  if (!value.contains("privacy")) throw std::invalid_argument("privacy must be an object");
  if (value.contains("privacy")) {
    result.privacy = decode_field<holder::api::HealthPrivacy>(value.at("privacy"), "privacy");
  }
  return result;
}

inline json codec<holder::api::HealthResponse>::encode(const holder::api::HealthResponse& value) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::HealthData>::encode(value.data);
  return result;
}
inline holder::api::HealthResponse codec<holder::api::HealthResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::HealthResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::HealthData>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::ByeResponse>::encode(const holder::api::ByeResponse& value) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  return result;
}
inline holder::api::ByeResponse codec<holder::api::ByeResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ByeResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  return result;
}

inline json codec<holder::api::GoogleDriveAuthorization>::encode(
    const holder::api::GoogleDriveAuthorization& value
) {
  json result = json::object();
  result["authorization_url"] = codec<std::string>::encode(value.authorization_url);
  return result;
}
inline holder::api::GoogleDriveAuthorization codec<holder::api::GoogleDriveAuthorization>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "authorization_url")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GoogleDriveAuthorization result{};
  if (!value.contains("authorization_url"))
    throw std::invalid_argument("authorization_url must be a string");
  if (value.contains("authorization_url")) {
    result.authorization_url = check_text(
        decode_field<std::string>(value.at("authorization_url"), "authorization_url"),
        "authorization_url",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::GoogleDriveAuthorizeResponse>::encode(
    const holder::api::GoogleDriveAuthorizeResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::GoogleDriveAuthorization>::encode(value.data);
  return result;
}
inline holder::api::GoogleDriveAuthorizeResponse codec<
    holder::api::GoogleDriveAuthorizeResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::GoogleDriveAuthorizeResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::GoogleDriveAuthorization>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::LocationBindingRequest>::encode(
    const holder::api::LocationBindingRequest& value
) {
  json result = json::object();
  result["values"] = codec<std::map<std::string, std::string>>::encode(value.values);
  if (value.preview) {
    result["preview"] = codec<std::string>::encode(*value.preview);
  }
  return result;
}
inline holder::api::LocationBindingRequest codec<holder::api::LocationBindingRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "values" && it.key() != "preview")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::LocationBindingRequest result{};
  if (!value.contains("values")) throw std::invalid_argument("values must be an object");
  if (value.contains("values")) {
    result.values = decode_text_map(
        value.at("values"),
        "values",
        "binding values must be strings",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("preview")) {
    result.preview = check_text(
        decode_field<std::string>(value.at("preview"), "preview"),
        "preview",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::LocationAction>::encode(const holder::api::LocationAction& value) {
  json result = json::object();
  result["location_id"] = codec<std::string>::encode(value.location_id);
  if (value.bound) {
    result["bound"] = codec<bool>::encode(*value.bound);
  }
  if (value.binding_preview) {
    result["binding_preview"] = *value.binding_preview
                                    ? codec<std::string>::encode(**value.binding_preview)
                                    : json(nullptr);
  }
  return result;
}
inline holder::api::LocationAction codec<holder::api::LocationAction>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "location_id" && it.key() != "bound" && it.key() != "binding_preview")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::LocationAction result{};
  if (!value.contains("location_id")) throw std::invalid_argument("location_id must be a string");
  if (value.contains("location_id")) {
    result.location_id = check_text(
        decode_field<std::string>(value.at("location_id"), "location_id"),
        "location_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("bound")) {
    result.bound = decode_field<bool>(value.at("bound"), "bound");
  }
  if (value.contains("binding_preview")) {
    if (value.at("binding_preview").is_null()) {
      result.binding_preview.emplace();
    } else {
      result.binding_preview = check_text(
          decode_field<std::string>(value.at("binding_preview"), "binding_preview"),
          "binding_preview",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::LocationActionResponse>::encode(
    const holder::api::LocationActionResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::LocationAction>::encode(value.data);
  return result;
}
inline holder::api::LocationActionResponse codec<holder::api::LocationActionResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::LocationActionResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::LocationAction>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::StorageLocationListResponse>::encode(
    const holder::api::StorageLocationListResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<std::vector<holder::contract::ProjectStorageLocation>>::encode(value.data);
  result["preferred_location_id"] = value.preferred_location_id
                                        ? codec<std::string>::encode(*value.preferred_location_id)
                                        : json(nullptr);
  return result;
}
inline holder::api::StorageLocationListResponse codec<
    holder::api::StorageLocationListResponse>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data" && it.key() != "preferred_location_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::StorageLocationListResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an array");
  if (value.contains("data")) {
    result.data = decode_field<std::vector<holder::contract::ProjectStorageLocation>>(
        value.at("data"),
        "data"
    );
  }
  if (!value.contains("preferred_location_id"))
    throw std::invalid_argument("preferred_location_id must be a string");
  if (value.contains("preferred_location_id")) {
    if (value.at("preferred_location_id").is_null()) {
      result.preferred_location_id.reset();
    } else {
      result.preferred_location_id = check_text(
          decode_field<std::string>(value.at("preferred_location_id"), "preferred_location_id"),
          "preferred_location_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::PreferredLocationRequest>::encode(
    const holder::api::PreferredLocationRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["location_id"] = codec<std::string>::encode(value.location_id);
  return result;
}
inline holder::api::PreferredLocationRequest codec<holder::api::PreferredLocationRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "location_id")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::PreferredLocationRequest result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("location_id")) throw std::invalid_argument("location_id must be a string");
  if (value.contains("location_id")) {
    result.location_id = check_text(
        decode_field<std::string>(value.at("location_id"), "location_id"),
        "location_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::LocationTest>::encode(const holder::api::LocationTest& value) {
  json result = json::object();
  result["available"] = codec<bool>::encode(value.available);
  return result;
}
inline holder::api::LocationTest codec<holder::api::LocationTest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "available") throw std::invalid_argument("there is no field " + it.key());
  holder::api::LocationTest result{};
  if (!value.contains("available")) throw std::invalid_argument("available must be a boolean");
  if (value.contains("available")) {
    result.available = decode_field<bool>(value.at("available"), "available");
  }
  return result;
}

inline json codec<holder::api::LocationTestResponse>::encode(
    const holder::api::LocationTestResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::LocationTest>::encode(value.data);
  return result;
}
inline holder::api::LocationTestResponse codec<holder::api::LocationTestResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::LocationTestResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::LocationTest>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::EventCheckpoint>::encode(const holder::api::EventCheckpoint& value) {
  json result = json::object();
  result["cursor"] = codec<std::string>::encode(value.cursor);
  result["git_revisions"] = codec<std::map<std::string, std::optional<std::string>>>::encode(
      value.git_revisions
  );
  result["history_urls"] = codec<std::map<std::string, std::string>>::encode(value.history_urls);
  return result;
}
inline holder::api::EventCheckpoint codec<holder::api::EventCheckpoint>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cursor" && it.key() != "git_revisions" && it.key() != "history_urls")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::EventCheckpoint result{};
  if (!value.contains("cursor")) throw std::invalid_argument("cursor must be a string");
  if (value.contains("cursor")) {
    result.cursor = check_text(
        decode_field<std::string>(value.at("cursor"), "cursor"),
        "cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("git_revisions"))
    throw std::invalid_argument("git_revisions must be an object");
  if (value.contains("git_revisions")) {
    result.git_revisions = decode_text_map<std::optional<std::string>>(
        value.at("git_revisions"),
        "git_revisions",
        "git_revisions values must be strings",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("history_urls"))
    throw std::invalid_argument("history_urls must be an object");
  if (value.contains("history_urls")) {
    result.history_urls = decode_text_map(
        value.at("history_urls"),
        "history_urls",
        "history_urls values must be strings",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::EventCheckpointResponse>::encode(
    const holder::api::EventCheckpointResponse& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["data"] = codec<holder::api::EventCheckpoint>::encode(value.data);
  return result;
}
inline holder::api::EventCheckpointResponse codec<holder::api::EventCheckpointResponse>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "data")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::EventCheckpointResponse result{};
  if (!value.contains("ok")) throw std::invalid_argument("ok must be a boolean");
  if (value.contains("ok")) {
    result.ok = decode_field<bool>(value.at("ok"), "ok");
  }
  if (!value.contains("data")) throw std::invalid_argument("data must be an object");
  if (value.contains("data")) {
    result.data = decode_field<holder::api::EventCheckpoint>(value.at("data"), "data");
  }
  return result;
}

inline json codec<holder::api::ChangeEventData>::encode(const holder::api::ChangeEventData& value) {
  json result = json::object();
  result["entity"] = codec<std::string>::encode(value.entity);
  result["entity_id"] = codec<std::string>::encode(value.entity_id);
  result["project_id"] = value.project_id ? codec<std::string>::encode(*value.project_id)
                                          : json(nullptr);
  result["deleted"] = codec<bool>::encode(value.deleted);
  result["git_revision"] = value.git_revision ? codec<std::string>::encode(*value.git_revision)
                                              : json(nullptr);
  return result;
}
inline holder::api::ChangeEventData codec<holder::api::ChangeEventData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "entity" && it.key() != "entity_id" && it.key() != "project_id" &&
        it.key() != "deleted" && it.key() != "git_revision")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ChangeEventData result{};
  if (!value.contains("entity")) throw std::invalid_argument("entity must be a string");
  if (value.contains("entity")) {
    result.entity = check_literal(
        decode_field<std::string>(value.at("entity"), "entity"),
        "entity",
        {"project", "card", "resource", "location", "thread", "message", "run", "identity", "claim"}
    );
  }
  if (!value.contains("entity_id")) throw std::invalid_argument("entity_id must be a string");
  if (value.contains("entity_id")) {
    result.entity_id = check_text(
        decode_field<std::string>(value.at("entity_id"), "entity_id"),
        "entity_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    if (value.at("project_id").is_null()) {
      result.project_id.reset();
    } else {
      result.project_id = check_text(
          decode_field<std::string>(value.at("project_id"), "project_id"),
          "project_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("deleted")) throw std::invalid_argument("deleted must be a boolean");
  if (value.contains("deleted")) {
    result.deleted = decode_field<bool>(value.at("deleted"), "deleted");
  }
  if (!value.contains("git_revision")) throw std::invalid_argument("git_revision must be a string");
  if (value.contains("git_revision")) {
    if (value.at("git_revision").is_null()) {
      result.git_revision.reset();
    } else {
      result.git_revision = check_text(
          decode_field<std::string>(value.at("git_revision"), "git_revision"),
          "git_revision",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::EventResyncData>::encode(const holder::api::EventResyncData& value) {
  json result = json::object();
  result["cursor"] = codec<std::string>::encode(value.cursor);
  result["git_revisions"] = codec<std::map<std::string, std::optional<std::string>>>::encode(
      value.git_revisions
  );
  result["history_urls"] = codec<std::map<std::string, std::string>>::encode(value.history_urls);
  result["reason"] = codec<std::string>::encode(value.reason);
  result["last_revision"] = value.last_revision ? codec<std::string>::encode(*value.last_revision)
                                                : json(nullptr);
  return result;
}
inline holder::api::EventResyncData codec<holder::api::EventResyncData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cursor" && it.key() != "git_revisions" && it.key() != "history_urls" &&
        it.key() != "reason" && it.key() != "last_revision")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::EventResyncData result{};
  if (!value.contains("cursor")) throw std::invalid_argument("cursor must be a string");
  if (value.contains("cursor")) {
    result.cursor = check_text(
        decode_field<std::string>(value.at("cursor"), "cursor"),
        "cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("git_revisions"))
    throw std::invalid_argument("git_revisions must be an object");
  if (value.contains("git_revisions")) {
    result.git_revisions = decode_text_map<std::optional<std::string>>(
        value.at("git_revisions"),
        "git_revisions",
        "git_revisions values must be strings",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("history_urls"))
    throw std::invalid_argument("history_urls must be an object");
  if (value.contains("history_urls")) {
    result.history_urls = decode_text_map(
        value.at("history_urls"),
        "history_urls",
        "history_urls values must be strings",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("reason")) throw std::invalid_argument("reason must be a string");
  if (value.contains("reason")) {
    result.reason = check_literal(
        decode_field<std::string>(value.at("reason"), "reason"),
        "reason",
        {"history_unavailable", "observer_unavailable"}
    );
  }
  if (!value.contains("last_revision"))
    throw std::invalid_argument("last_revision must be a string");
  if (value.contains("last_revision")) {
    if (value.at("last_revision").is_null()) {
      result.last_revision.reset();
    } else {
      result.last_revision = check_text(
          decode_field<std::string>(value.at("last_revision"), "last_revision"),
          "last_revision",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::AssetImportRequest>::encode(
    const holder::api::AssetImportRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["source_path"] = codec<std::string>::encode(value.source_path);
  return result;
}
inline holder::api::AssetImportRequest codec<holder::api::AssetImportRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "location_id" &&
        it.key() != "source_path")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AssetImportRequest result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("location_id")) throw std::invalid_argument("location_id must be a string");
  if (value.contains("location_id")) {
    result.location_id = check_text(
        decode_field<std::string>(value.at("location_id"), "location_id"),
        "location_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_path")) throw std::invalid_argument("source_path must be a string");
  if (value.contains("source_path")) {
    result.source_path = check_text(
        decode_field<std::string>(value.at("source_path"), "source_path"),
        "source_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::AssetImportJob>::encode(const holder::api::AssetImportJob& value) {
  json result = json::object();
  result["job_id"] = codec<std::string>::encode(value.job_id);
  result["status"] = codec<std::string>::encode(value.status);
  result["resource_id"] = value.resource_id ? codec<std::string>::encode(*value.resource_id)
                                            : json(nullptr);
  result["asset_id"] = value.asset_id ? codec<std::string>::encode(*value.asset_id) : json(nullptr);
  result["duplicate_reused"] = codec<bool>::encode(value.duplicate_reused);
  result["link_created"] = codec<bool>::encode(value.link_created);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  return result;
}
inline holder::api::AssetImportJob codec<holder::api::AssetImportJob>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "job_id" && it.key() != "status" && it.key() != "resource_id" &&
        it.key() != "asset_id" && it.key() != "duplicate_reused" && it.key() != "link_created" &&
        it.key() != "error")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AssetImportJob result{};
  if (!value.contains("job_id")) throw std::invalid_argument("job_id must be a string");
  if (value.contains("job_id")) {
    result.job_id = check_text(
        decode_field<std::string>(value.at("job_id"), "job_id"),
        "job_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"queued", "staging", "storing", "committing", "completed", "failed"}
    );
  }
  if (!value.contains("resource_id")) throw std::invalid_argument("resource_id must be a string");
  if (value.contains("resource_id")) {
    if (value.at("resource_id").is_null()) {
      result.resource_id.reset();
    } else {
      result.resource_id = check_text(
          decode_field<std::string>(value.at("resource_id"), "resource_id"),
          "resource_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("asset_id")) throw std::invalid_argument("asset_id must be a string");
  if (value.contains("asset_id")) {
    if (value.at("asset_id").is_null()) {
      result.asset_id.reset();
    } else {
      result.asset_id = check_text(
          decode_field<std::string>(value.at("asset_id"), "asset_id"),
          "asset_id",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("duplicate_reused"))
    throw std::invalid_argument("duplicate_reused must be a boolean");
  if (value.contains("duplicate_reused")) {
    result.duplicate_reused = decode_field<bool>(value.at("duplicate_reused"), "duplicate_reused");
  }
  if (!value.contains("link_created"))
    throw std::invalid_argument("link_created must be a boolean");
  if (value.contains("link_created")) {
    result.link_created = decode_field<bool>(value.at("link_created"), "link_created");
  }
  if (!value.contains("error")) throw std::invalid_argument("error must be a string");
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.reset();
    } else {
      result.error = check_text(
          decode_field<std::string>(value.at("error"), "error"),
          "error",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::ScriptPython>::encode(const holder::api::ScriptPython& value) {
  json result = json::object();
  result["version"] = codec<std::string>::encode(value.version);
  result["download_bytes"] = codec<long long>::encode(value.download_bytes);
  result["status"] = codec<std::string>::encode(value.status);
  result["received_bytes"] = codec<long long>::encode(value.received_bytes);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  return result;
}
inline holder::api::ScriptPython codec<holder::api::ScriptPython>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "version" && it.key() != "download_bytes" && it.key() != "status" &&
        it.key() != "received_bytes" && it.key() != "error")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptPython result{};
  if (!value.contains("version")) throw std::invalid_argument("version must be a string");
  if (value.contains("version")) {
    result.version = check_text(
        decode_field<std::string>(value.at("version"), "version"),
        "version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("download_bytes"))
    throw std::invalid_argument("download_bytes must be an integer");
  if (value.contains("download_bytes")) {
    result.download_bytes = decode_field<long long>(value.at("download_bytes"), "download_bytes");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"available", "installing", "installed", "failed", "unsupported"}
    );
  }
  if (!value.contains("received_bytes"))
    throw std::invalid_argument("received_bytes must be an integer");
  if (value.contains("received_bytes")) {
    result.received_bytes = decode_field<long long>(value.at("received_bytes"), "received_bytes");
  }
  if (!value.contains("error")) throw std::invalid_argument("error must be a string");
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.reset();
    } else {
      result.error = check_text(
          decode_field<std::string>(value.at("error"), "error"),
          "error",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::ScriptRun>::encode(const holder::api::ScriptRun& value) {
  json result = json::object();
  result["run_id"] = codec<std::string>::encode(value.run_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["started_at"] = codec<long long>::encode(value.started_at);
  result["ended_at"] = value.ended_at ? codec<long long>::encode(*value.ended_at) : json(nullptr);
  result["status"] = codec<std::string>::encode(value.status);
  return result;
}
inline holder::api::ScriptRun codec<holder::api::ScriptRun>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "run_id" && it.key() != "card_id" && it.key() != "started_at" &&
        it.key() != "ended_at" && it.key() != "status")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptRun result{};
  if (!value.contains("run_id")) throw std::invalid_argument("run_id must be a string");
  if (value.contains("run_id")) {
    result.run_id = check_text(
        decode_field<std::string>(value.at("run_id"), "run_id"),
        "run_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("started_at")) throw std::invalid_argument("started_at must be an integer");
  if (value.contains("started_at")) {
    result.started_at = decode_field<long long>(value.at("started_at"), "started_at");
  }
  if (!value.contains("ended_at")) throw std::invalid_argument("ended_at must be an integer");
  if (value.contains("ended_at")) {
    if (value.at("ended_at").is_null()) {
      result.ended_at.reset();
    } else {
      result.ended_at = decode_field<long long>(value.at("ended_at"), "ended_at");
    }
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"running", "finished", "failed", "stopped", "interrupted"}
    );
  }
  return result;
}

inline json codec<holder::api::ScriptSummary>::encode(const holder::api::ScriptSummary& value) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["revision"] = codec<std::string>::encode(value.revision);
  result["title"] = codec<std::string>::encode(value.title);
  result["description"] = codec<std::string>::encode(value.description);
  result["permission"] = codec<std::string>::encode(value.permission);
  result["last_run"] = value.last_run ? codec<holder::api::ScriptRun>::encode(*value.last_run)
                                      : json(nullptr);
  return result;
}
inline holder::api::ScriptSummary codec<holder::api::ScriptSummary>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "revision" && it.key() != "title" &&
        it.key() != "description" && it.key() != "permission" && it.key() != "last_run")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptSummary result{};
  if (!value.contains("card_id")) throw std::invalid_argument("card_id must be a string");
  if (value.contains("card_id")) {
    result.card_id = check_text(
        decode_field<std::string>(value.at("card_id"), "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("revision")) throw std::invalid_argument("revision must be a string");
  if (value.contains("revision")) {
    result.revision =
        check_text(decode_field<std::string>(value.at("revision"), "revision"), "revision", 40, 40);
  }
  if (!value.contains("title")) throw std::invalid_argument("title must be a string");
  if (value.contains("title")) {
    result.title = check_text(
        decode_field<std::string>(value.at("title"), "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("description")) throw std::invalid_argument("description must be a string");
  if (value.contains("description")) {
    result.description = check_text(
        decode_field<std::string>(value.at("description"), "description"),
        "description",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("permission")) throw std::invalid_argument("permission must be a string");
  if (value.contains("permission")) {
    result.permission = check_literal(
        decode_field<std::string>(value.at("permission"), "permission"),
        "permission",
        {"none", "changed", "allowed"}
    );
  }
  if (!value.contains("last_run")) throw std::invalid_argument("last_run must be an object");
  if (value.contains("last_run")) {
    if (value.at("last_run").is_null()) {
      result.last_run.reset();
    } else {
      result.last_run = decode_field<holder::api::ScriptRun>(value.at("last_run"), "last_run");
    }
  }
  return result;
}

inline json codec<holder::api::ScriptList>::encode(const holder::api::ScriptList& value) {
  json result = json::object();
  result["scripts"] = codec<std::vector<holder::api::ScriptSummary>>::encode(value.scripts);
  return result;
}
inline holder::api::ScriptList codec<holder::api::ScriptList>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "scripts") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptList result{};
  if (!value.contains("scripts")) throw std::invalid_argument("scripts must be an array");
  if (value.contains("scripts")) {
    result.scripts =
        decode_field<std::vector<holder::api::ScriptSummary>>(value.at("scripts"), "scripts");
  }
  return result;
}

inline json codec<holder::api::ScriptDetails>::encode(const holder::api::ScriptDetails& value) {
  json result = json::object();
  result["script"] = codec<holder::api::ScriptSummary>::encode(value.script);
  result["code"] = value.code ? codec<std::string>::encode(*value.code) : json(nullptr);
  result["allowed_code"] = value.allowed_code ? codec<std::string>::encode(*value.allowed_code)
                                              : json(nullptr);
  result["allowed_at"] = value.allowed_at ? codec<long long>::encode(*value.allowed_at)
                                          : json(nullptr);
  result["runs"] = codec<std::vector<holder::api::ScriptRun>>::encode(value.runs);
  return result;
}
inline holder::api::ScriptDetails codec<holder::api::ScriptDetails>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "script" && it.key() != "code" && it.key() != "allowed_code" &&
        it.key() != "allowed_at" && it.key() != "runs")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptDetails result{};
  if (!value.contains("script")) throw std::invalid_argument("script must be an object");
  if (value.contains("script")) {
    result.script = decode_field<holder::api::ScriptSummary>(value.at("script"), "script");
  }
  if (!value.contains("code")) throw std::invalid_argument("code must be a string");
  if (value.contains("code")) {
    if (value.at("code").is_null()) {
      result.code.reset();
    } else {
      result.code = check_text(
          decode_field<std::string>(value.at("code"), "code"),
          "code",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("allowed_code")) throw std::invalid_argument("allowed_code must be a string");
  if (value.contains("allowed_code")) {
    if (value.at("allowed_code").is_null()) {
      result.allowed_code.reset();
    } else {
      result.allowed_code = check_text(
          decode_field<std::string>(value.at("allowed_code"), "allowed_code"),
          "allowed_code",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (!value.contains("allowed_at")) throw std::invalid_argument("allowed_at must be an integer");
  if (value.contains("allowed_at")) {
    if (value.at("allowed_at").is_null()) {
      result.allowed_at.reset();
    } else {
      result.allowed_at = decode_field<long long>(value.at("allowed_at"), "allowed_at");
    }
  }
  if (!value.contains("runs")) throw std::invalid_argument("runs must be an array");
  if (value.contains("runs")) {
    result.runs = decode_field<std::vector<holder::api::ScriptRun>>(value.at("runs"), "runs");
  }
  return result;
}

inline json codec<holder::api::ScriptPermission>::encode(const holder::api::ScriptPermission& value
) {
  json result = json::object();
  result["code"] = codec<std::string>::encode(value.code);
  return result;
}
inline holder::api::ScriptPermission codec<holder::api::ScriptPermission>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "code") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptPermission result{};
  if (!value.contains("code")) throw std::invalid_argument("code must be a string");
  if (value.contains("code")) {
    result.code = check_text(
        decode_field<std::string>(value.at("code"), "code"),
        "code",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::ScriptRunDetails>::encode(const holder::api::ScriptRunDetails& value
) {
  json result = json::object();
  result["run"] = codec<holder::api::ScriptRun>::encode(value.run);
  result["code"] = codec<std::string>::encode(value.code);
  result["output"] = codec<std::string>::encode(value.output);
  return result;
}
inline holder::api::ScriptRunDetails codec<holder::api::ScriptRunDetails>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "run" && it.key() != "code" && it.key() != "output")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ScriptRunDetails result{};
  if (!value.contains("run")) throw std::invalid_argument("run must be an object");
  if (value.contains("run")) {
    result.run = decode_field<holder::api::ScriptRun>(value.at("run"), "run");
  }
  if (!value.contains("code")) throw std::invalid_argument("code must be a string");
  if (value.contains("code")) {
    result.code = check_text(
        decode_field<std::string>(value.at("code"), "code"),
        "code",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("output")) throw std::invalid_argument("output must be a string");
  if (value.contains("output")) {
    result.output = check_text(
        decode_field<std::string>(value.at("output"), "output"),
        "output",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::OcrPack>::encode(const holder::api::OcrPack& value) {
  json result = json::object();
  result["pack_id"] = codec<std::string>::encode(value.pack_id);
  result["language"] = codec<std::string>::encode(value.language);
  result["version"] = codec<std::string>::encode(value.version);
  result["sha256"] = codec<std::string>::encode(value.sha256);
  result["download_bytes"] = codec<std::int32_t>::encode(value.download_bytes);
  result["status"] = codec<std::string>::encode(value.status);
  return result;
}
inline holder::api::OcrPack codec<holder::api::OcrPack>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pack_id" && it.key() != "language" && it.key() != "version" &&
        it.key() != "sha256" && it.key() != "download_bytes" && it.key() != "status")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::OcrPack result{};
  if (!value.contains("pack_id")) throw std::invalid_argument("pack_id must be a string");
  if (value.contains("pack_id")) {
    result.pack_id = check_text(
        decode_field<std::string>(value.at("pack_id"), "pack_id"),
        "pack_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("language")) throw std::invalid_argument("language must be a string");
  if (value.contains("language")) {
    result.language = check_text(
        decode_field<std::string>(value.at("language"), "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("version")) throw std::invalid_argument("version must be a string");
  if (value.contains("version")) {
    result.version = check_text(
        decode_field<std::string>(value.at("version"), "version"),
        "version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("sha256")) throw std::invalid_argument("sha256 must be a string");
  if (value.contains("sha256")) {
    result.sha256 = check_text(
        decode_field<std::string>(value.at("sha256"), "sha256"),
        "sha256",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("download_bytes"))
    throw std::invalid_argument("download_bytes must be an integer");
  if (value.contains("download_bytes")) {
    result.download_bytes =
        decode_field<std::int32_t>(value.at("download_bytes"), "download_bytes");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"available", "installed"}
    );
  }
  return result;
}

inline json codec<holder::api::OcrPackCatalog>::encode(const holder::api::OcrPackCatalog& value) {
  json result = json::object();
  result["packs"] = codec<std::vector<holder::api::OcrPack>>::encode(value.packs);
  return result;
}
inline holder::api::OcrPackCatalog codec<holder::api::OcrPackCatalog>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "packs") throw std::invalid_argument("there is no field " + it.key());
  holder::api::OcrPackCatalog result{};
  if (!value.contains("packs")) throw std::invalid_argument("packs must be an array");
  if (value.contains("packs")) {
    result.packs = decode_field<std::vector<holder::api::OcrPack>>(value.at("packs"), "packs");
  }
  return result;
}

inline json codec<holder::api::TranslationPack>::encode(const holder::api::TranslationPack& value) {
  json result = json::object();
  result["pack_id"] = codec<std::string>::encode(value.pack_id);
  result["source_language"] = codec<std::string>::encode(value.source_language);
  result["source_name"] = codec<std::string>::encode(value.source_name);
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["version"] = codec<std::string>::encode(value.version);
  result["sha256"] = codec<std::string>::encode(value.sha256);
  result["download_bytes"] = codec<long long>::encode(value.download_bytes);
  result["status"] = codec<std::string>::encode(value.status);
  result["received_bytes"] = codec<long long>::encode(value.received_bytes);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  return result;
}
inline holder::api::TranslationPack codec<holder::api::TranslationPack>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pack_id" && it.key() != "source_language" && it.key() != "source_name" &&
        it.key() != "target_language" && it.key() != "version" && it.key() != "sha256" &&
        it.key() != "download_bytes" && it.key() != "status" && it.key() != "received_bytes" &&
        it.key() != "error")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationPack result{};
  if (!value.contains("pack_id")) throw std::invalid_argument("pack_id must be a string");
  if (value.contains("pack_id")) {
    result.pack_id = check_text(
        decode_field<std::string>(value.at("pack_id"), "pack_id"),
        "pack_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_language"))
    throw std::invalid_argument("source_language must be a string");
  if (value.contains("source_language")) {
    result.source_language = check_text(
        decode_field<std::string>(value.at("source_language"), "source_language"),
        "source_language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("source_name")) throw std::invalid_argument("source_name must be a string");
  if (value.contains("source_name")) {
    result.source_name = check_text(
        decode_field<std::string>(value.at("source_name"), "source_name"),
        "source_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_language"))
    throw std::invalid_argument("target_language must be a string");
  if (value.contains("target_language")) {
    result.target_language = check_text(
        decode_field<std::string>(value.at("target_language"), "target_language"),
        "target_language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("version")) throw std::invalid_argument("version must be a string");
  if (value.contains("version")) {
    result.version = check_text(
        decode_field<std::string>(value.at("version"), "version"),
        "version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("sha256")) throw std::invalid_argument("sha256 must be a string");
  if (value.contains("sha256")) {
    result.sha256 = check_text(
        decode_field<std::string>(value.at("sha256"), "sha256"),
        "sha256",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("download_bytes"))
    throw std::invalid_argument("download_bytes must be an integer");
  if (value.contains("download_bytes")) {
    result.download_bytes = decode_field<long long>(value.at("download_bytes"), "download_bytes");
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"available", "installing", "installed", "failed"}
    );
  }
  if (!value.contains("received_bytes"))
    throw std::invalid_argument("received_bytes must be an integer");
  if (value.contains("received_bytes")) {
    result.received_bytes = decode_field<long long>(value.at("received_bytes"), "received_bytes");
  }
  if (!value.contains("error")) throw std::invalid_argument("error must be a string");
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.reset();
    } else {
      result.error = check_text(
          decode_field<std::string>(value.at("error"), "error"),
          "error",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::TranslationPackCatalog>::encode(
    const holder::api::TranslationPackCatalog& value
) {
  json result = json::object();
  result["packs"] = codec<std::vector<holder::api::TranslationPack>>::encode(value.packs);
  return result;
}
inline holder::api::TranslationPackCatalog codec<holder::api::TranslationPackCatalog>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "packs") throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationPackCatalog result{};
  if (!value.contains("packs")) throw std::invalid_argument("packs must be an array");
  if (value.contains("packs")) {
    result.packs =
        decode_field<std::vector<holder::api::TranslationPack>>(value.at("packs"), "packs");
  }
  return result;
}

inline json codec<holder::api::TranslationGpuSettings>::encode(
    const holder::api::TranslationGpuSettings& value
) {
  json result = json::object();
  result["enabled"] = codec<bool>::encode(value.enabled);
  result["available"] = codec<bool>::encode(value.available);
  return result;
}
inline holder::api::TranslationGpuSettings codec<holder::api::TranslationGpuSettings>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "enabled" && it.key() != "available")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationGpuSettings result{};
  if (!value.contains("enabled")) throw std::invalid_argument("enabled must be a boolean");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  if (!value.contains("available")) throw std::invalid_argument("available must be a boolean");
  if (value.contains("available")) {
    result.available = decode_field<bool>(value.at("available"), "available");
  }
  return result;
}

inline json codec<holder::api::TranslationGpuPreference>::encode(
    const holder::api::TranslationGpuPreference& value
) {
  json result = json::object();
  result["enabled"] = codec<bool>::encode(value.enabled);
  return result;
}
inline holder::api::TranslationGpuPreference codec<holder::api::TranslationGpuPreference>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "enabled") throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationGpuPreference result{};
  if (!value.contains("enabled")) throw std::invalid_argument("enabled must be a boolean");
  if (value.contains("enabled")) {
    result.enabled = decode_field<bool>(value.at("enabled"), "enabled");
  }
  return result;
}

inline json codec<holder::api::ProjectTranslationTarget>::encode(
    const holder::api::ProjectTranslationTarget& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["language"] = codec<std::string>::encode(value.language);
  return result;
}
inline holder::api::ProjectTranslationTarget codec<holder::api::ProjectTranslationTarget>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "language")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ProjectTranslationTarget result{};
  if (!value.contains("project_id")) throw std::invalid_argument("project_id must be a string");
  if (value.contains("project_id")) {
    result.project_id = check_text(
        decode_field<std::string>(value.at("project_id"), "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("language")) throw std::invalid_argument("language must be a string");
  if (value.contains("language")) {
    result.language = check_text(
        decode_field<std::string>(value.at("language"), "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::PrimaryTranslationSettings>::encode(
    const holder::api::PrimaryTranslationSettings& value
) {
  json result = json::object();
  result["language"] = codec<std::string>::encode(value.language);
  result["supported_languages"] = codec<std::vector<std::string>>::encode(value.supported_languages
  );
  result["project_languages"] = codec<std::vector<holder::api::ProjectTranslationTarget>>::encode(
      value.project_languages
  );
  return result;
}
inline holder::api::PrimaryTranslationSettings codec<
    holder::api::PrimaryTranslationSettings>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "supported_languages" &&
        it.key() != "project_languages")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::PrimaryTranslationSettings result{};
  if (!value.contains("language")) throw std::invalid_argument("language must be a string");
  if (value.contains("language")) {
    result.language = check_text(
        decode_field<std::string>(value.at("language"), "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("supported_languages"))
    throw std::invalid_argument("supported_languages must be an array");
  if (value.contains("supported_languages")) {
    result.supported_languages = decode_field<std::vector<std::string>>(
        value.at("supported_languages"),
        "supported_languages"
    );
  }
  if (!value.contains("project_languages"))
    throw std::invalid_argument("project_languages must be an array");
  if (value.contains("project_languages")) {
    result.project_languages = decode_field<std::vector<holder::api::ProjectTranslationTarget>>(
        value.at("project_languages"),
        "project_languages"
    );
  }
  return result;
}

inline json codec<holder::api::PrimaryTranslationLanguage>::encode(
    const holder::api::PrimaryTranslationLanguage& value
) {
  json result = json::object();
  result["language"] = codec<std::string>::encode(value.language);
  result["seed_if_unset"] = codec<bool>::encode(value.seed_if_unset);
  return result;
}
inline holder::api::PrimaryTranslationLanguage codec<
    holder::api::PrimaryTranslationLanguage>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "seed_if_unset")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::PrimaryTranslationLanguage result{};
  if (!value.contains("language")) throw std::invalid_argument("language must be a string");
  if (value.contains("language")) {
    result.language = check_text(
        decode_field<std::string>(value.at("language"), "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("seed_if_unset")) {
    result.seed_if_unset = decode_field<bool>(value.at("seed_if_unset"), "seed_if_unset");
  }
  return result;
}

inline json codec<holder::api::ProjectTranslationLanguage>::encode(
    const holder::api::ProjectTranslationLanguage& value
) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  return result;
}
inline holder::api::ProjectTranslationLanguage codec<
    holder::api::ProjectTranslationLanguage>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ProjectTranslationLanguage result{};
  if (!value.contains("language")) throw std::invalid_argument("language must be a string");
  if (value.contains("language")) {
    if (value.at("language").is_null()) {
      result.language.reset();
    } else {
      result.language = check_text(
          decode_field<std::string>(value.at("language"), "language"),
          "language",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::AutomaticPdfTranslationNeeds>::encode(
    const holder::api::AutomaticPdfTranslationNeeds& value
) {
  json result = json::object();
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["missing_packs"] = codec<std::vector<std::string>>::encode(value.missing_packs);
  result["unsupported_languages"] = codec<std::vector<std::string>>::encode(
      value.unsupported_languages
  );
  return result;
}
inline holder::api::AutomaticPdfTranslationNeeds codec<
    holder::api::AutomaticPdfTranslationNeeds>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "target_language" && it.key() != "missing_packs" &&
        it.key() != "unsupported_languages")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::AutomaticPdfTranslationNeeds result{};
  if (!value.contains("target_language"))
    throw std::invalid_argument("target_language must be a string");
  if (value.contains("target_language")) {
    result.target_language = check_text(
        decode_field<std::string>(value.at("target_language"), "target_language"),
        "target_language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("missing_packs"))
    throw std::invalid_argument("missing_packs must be an array");
  if (value.contains("missing_packs")) {
    result.missing_packs =
        decode_field<std::vector<std::string>>(value.at("missing_packs"), "missing_packs");
  }
  if (!value.contains("unsupported_languages"))
    throw std::invalid_argument("unsupported_languages must be an array");
  if (value.contains("unsupported_languages")) {
    result.unsupported_languages = decode_field<std::vector<std::string>>(
        value.at("unsupported_languages"),
        "unsupported_languages"
    );
  }
  return result;
}

inline json codec<holder::api::TranslationPreviewRequest>::encode(
    const holder::api::TranslationPreviewRequest& value
) {
  json result = json::object();
  result["extraction_id"] = codec<std::string>::encode(value.extraction_id);
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["source_language"] = value.source_language
                                  ? codec<std::string>::encode(*value.source_language)
                                  : json(nullptr);
  return result;
}
inline holder::api::TranslationPreviewRequest codec<holder::api::TranslationPreviewRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "extraction_id" && it.key() != "target_language" &&
        it.key() != "source_language")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationPreviewRequest result{};
  if (!value.contains("extraction_id"))
    throw std::invalid_argument("extraction_id must be a string");
  if (value.contains("extraction_id")) {
    result.extraction_id = check_text(
        decode_field<std::string>(value.at("extraction_id"), "extraction_id"),
        "extraction_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("target_language"))
    throw std::invalid_argument("target_language must be a string");
  if (value.contains("target_language")) {
    result.target_language = check_text(
        decode_field<std::string>(value.at("target_language"), "target_language"),
        "target_language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source_language")) {
    if (value.at("source_language").is_null()) {
      result.source_language.reset();
    } else {
      result.source_language = check_text(
          decode_field<std::string>(value.at("source_language"), "source_language"),
          "source_language",
          1,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  return result;
}

inline json codec<holder::api::PlanningStep>::encode(const holder::api::PlanningStep& value) {
  json result = json::object();
  result["action_id"] = codec<std::string>::encode(value.action_id);
  result["cost"] = codec<std::int32_t>::encode(value.cost);
  result["outcome"] = codec<std::string>::encode(value.outcome);
  result["detail"] = codec<std::string>::encode(value.detail);
  return result;
}
inline holder::api::PlanningStep codec<holder::api::PlanningStep>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "action_id" && it.key() != "cost" && it.key() != "outcome" &&
        it.key() != "detail")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::PlanningStep result{};
  if (!value.contains("action_id")) throw std::invalid_argument("action_id must be a string");
  if (value.contains("action_id")) {
    result.action_id = check_text(
        decode_field<std::string>(value.at("action_id"), "action_id"),
        "action_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("cost")) throw std::invalid_argument("cost must be an integer");
  if (value.contains("cost")) {
    result.cost = decode_field<std::int32_t>(value.at("cost"), "cost");
  }
  if (!value.contains("outcome")) throw std::invalid_argument("outcome must be a string");
  if (value.contains("outcome")) {
    result.outcome = check_text(
        decode_field<std::string>(value.at("outcome"), "outcome"),
        "outcome",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("detail")) throw std::invalid_argument("detail must be a string");
  if (value.contains("detail")) {
    result.detail = check_text(
        decode_field<std::string>(value.at("detail"), "detail"),
        "detail",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return result;
}

inline json codec<holder::api::PlanningTrace>::encode(const holder::api::PlanningTrace& value) {
  json result = json::object();
  result["status"] = codec<std::string>::encode(value.status);
  result["steps"] = codec<std::vector<holder::api::PlanningStep>>::encode(value.steps);
  return result;
}
inline holder::api::PlanningTrace codec<holder::api::PlanningTrace>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "status" && it.key() != "steps")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::PlanningTrace result{};
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_text(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("steps")) throw std::invalid_argument("steps must be an array");
  if (value.contains("steps")) {
    result.steps = decode_field<std::vector<holder::api::PlanningStep>>(value.at("steps"), "steps");
  }
  return result;
}

inline json codec<holder::api::TranslationPreviewJob>::encode(
    const holder::api::TranslationPreviewJob& value
) {
  json result = json::object();
  result["job_id"] = codec<std::string>::encode(value.job_id);
  result["status"] = codec<std::string>::encode(value.status);
  result["result"] = value.result ? codec<holder::contract::NewTranslation>::encode(*value.result)
                                  : json(nullptr);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  result["planning_trace"] = value.planning_trace
                                 ? codec<holder::api::PlanningTrace>::encode(*value.planning_trace)
                                 : json(nullptr);
  return result;
}
inline holder::api::TranslationPreviewJob codec<holder::api::TranslationPreviewJob>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "job_id" && it.key() != "status" && it.key() != "result" &&
        it.key() != "error" && it.key() != "planning_trace")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationPreviewJob result{};
  if (!value.contains("job_id")) throw std::invalid_argument("job_id must be a string");
  if (value.contains("job_id")) {
    result.job_id = check_text(
        decode_field<std::string>(value.at("job_id"), "job_id"),
        "job_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("status")) throw std::invalid_argument("status must be a string");
  if (value.contains("status")) {
    result.status = check_literal(
        decode_field<std::string>(value.at("status"), "status"),
        "status",
        {"queued", "running", "completed", "failed"}
    );
  }
  if (!value.contains("result")) throw std::invalid_argument("result must be an object");
  if (value.contains("result")) {
    if (value.at("result").is_null()) {
      result.result.reset();
    } else {
      result.result = decode_field<holder::contract::NewTranslation>(value.at("result"), "result");
    }
  }
  if (!value.contains("error")) throw std::invalid_argument("error must be a string");
  if (value.contains("error")) {
    if (value.at("error").is_null()) {
      result.error.reset();
    } else {
      result.error = check_text(
          decode_field<std::string>(value.at("error"), "error"),
          "error",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (value.contains("planning_trace")) {
    if (value.at("planning_trace").is_null()) {
      result.planning_trace.reset();
    } else {
      result.planning_trace =
          decode_field<holder::api::PlanningTrace>(value.at("planning_trace"), "planning_trace");
    }
  }
  return result;
}

inline json codec<holder::api::TranslationPreviewDiscard>::encode(
    const holder::api::TranslationPreviewDiscard& value
) {
  json result = json::object();
  result["discarded"] = codec<bool>::encode(value.discarded);
  return result;
}
inline holder::api::TranslationPreviewDiscard codec<holder::api::TranslationPreviewDiscard>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "discarded") throw std::invalid_argument("there is no field " + it.key());
  holder::api::TranslationPreviewDiscard result{};
  if (!value.contains("discarded")) throw std::invalid_argument("discarded must be a boolean");
  if (value.contains("discarded")) {
    result.discarded = decode_field<bool>(value.at("discarded"), "discarded");
  }
  return result;
}

inline json codec<holder::api::ExtractionPreview>::encode(
    const holder::api::ExtractionPreview& value
) {
  json result = json::object();
  result["preview_id"] = codec<std::string>::encode(value.preview_id);
  result["result"] = codec<holder::contract::Extraction>::encode(value.result);
  result["base_revision"] = value.base_revision ? codec<std::string>::encode(*value.base_revision)
                                                : json(nullptr);
  result["planning_trace"] = value.planning_trace
                                 ? codec<holder::api::PlanningTrace>::encode(*value.planning_trace)
                                 : json(nullptr);
  return result;
}
inline holder::api::ExtractionPreview codec<holder::api::ExtractionPreview>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "preview_id" && it.key() != "result" && it.key() != "base_revision" &&
        it.key() != "planning_trace")
      throw std::invalid_argument("there is no field " + it.key());
  holder::api::ExtractionPreview result{};
  if (!value.contains("preview_id")) throw std::invalid_argument("preview_id must be a string");
  if (value.contains("preview_id")) {
    result.preview_id = check_text(
        decode_field<std::string>(value.at("preview_id"), "preview_id"),
        "preview_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (!value.contains("result")) throw std::invalid_argument("result must be an object");
  if (value.contains("result")) {
    result.result = decode_field<holder::contract::Extraction>(value.at("result"), "result");
  }
  if (!value.contains("base_revision"))
    throw std::invalid_argument("base_revision must be a string");
  if (value.contains("base_revision")) {
    if (value.at("base_revision").is_null()) {
      result.base_revision.reset();
    } else {
      result.base_revision = check_text(
          decode_field<std::string>(value.at("base_revision"), "base_revision"),
          "base_revision",
          0,
          std::numeric_limits<std::size_t>::max()
      );
    }
  }
  if (value.contains("planning_trace")) {
    if (value.at("planning_trace").is_null()) {
      result.planning_trace.reset();
    } else {
      result.planning_trace =
          decode_field<holder::api::PlanningTrace>(value.at("planning_trace"), "planning_trace");
    }
  }
  return result;
}

inline json codec<holder::api::ExtractionDecision>::encode(
    const holder::api::ExtractionDecision& value
) {
  json result = json::object();
  result["mode"] = codec<std::string>::encode(value.mode);
  return result;
}
inline holder::api::ExtractionDecision codec<holder::api::ExtractionDecision>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "mode") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ExtractionDecision result{};
  if (!value.contains("mode")) throw std::invalid_argument("mode must be a string");
  if (value.contains("mode")) {
    result.mode = check_literal(
        decode_field<std::string>(value.at("mode"), "mode"),
        "mode",
        {"create", "replace", "alternative"}
    );
  }
  return result;
}

inline json codec<holder::api::ExtractionPreviewDiscard>::encode(
    const holder::api::ExtractionPreviewDiscard& value
) {
  json result = json::object();
  result["discarded"] = codec<bool>::encode(value.discarded);
  return result;
}
inline holder::api::ExtractionPreviewDiscard codec<holder::api::ExtractionPreviewDiscard>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("the request body must be an object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "discarded") throw std::invalid_argument("there is no field " + it.key());
  holder::api::ExtractionPreviewDiscard result{};
  if (!value.contains("discarded")) throw std::invalid_argument("discarded must be a boolean");
  if (value.contains("discarded")) {
    result.discarded = decode_field<bool>(value.at("discarded"), "discarded");
  }
  return result;
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::RunnerPullJob& data
) {
  if (name != "completed" && name != "failed" && name != "progress")
    throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::RunnerPullJob>::encode(data)};
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::AiRunEventData& data
) {
  if (name != "chunk" && name != "done" && name != "failed" && name != "fallback" &&
      name != "progress" && name != "router" && name != "router_result" && name != "run_started")
    throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::AiRunEventData>::encode(data)};
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::AiStreamResyncData& data
) {
  if (name != "resync_required") throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::AiStreamResyncData>::encode(data)};
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::EventCheckpoint& data
) {
  if (name != "ready") throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::EventCheckpoint>::encode(data)};
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::ChangeEventData& data
) {
  if (name != "card.changed" && name != "claim.changed" && name != "identity.changed" &&
      name != "location.changed" && name != "message.changed" && name != "project.changed" &&
      name != "resource.changed" && name != "run.changed" && name != "thread.changed")
    throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::ChangeEventData>::encode(data)};
}

inline api_runtime::event<json> encode_event(
    std::string name,
    const holder::api::EventResyncData& data
) {
  if (name != "resync_required") throw std::logic_error("unknown daemon event: " + name);
  return {std::move(name), codec<holder::api::EventResyncData>::encode(data)};
}

template <typename T> json encode(const T& value) { return codec<T>::encode(value); }
template <typename T> T decode(const json& value) { return codec<T>::decode(value); }
} // namespace daemon_json

namespace daemon_events {
inline auto make_chunk(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("chunk", data);
}
inline auto make_done(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("done", data);
}
inline auto make_failed(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("failed", data);
}
inline auto make_fallback(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("fallback", data);
}
inline auto make_progress(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("progress", data);
}
inline auto make_router(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("router", data);
}
inline auto make_router_result(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("router_result", data);
}
inline auto make_run_started(const holder::api::AiRunEventData& data) {
  return daemon_json::encode_event("run_started", data);
}
inline auto make_resync_required(const holder::api::AiStreamResyncData& data) {
  return daemon_json::encode_event("resync_required", data);
}
} // namespace daemon_events
