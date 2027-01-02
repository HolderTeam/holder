// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The JSON codec for the contract's types, for the daemon's generated routes.
#pragma once
#include "api/Contract.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace contract_json {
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

template <> struct codec<holder::contract::PlanStatus> {
  static json encode(holder::contract::PlanStatus value) {
    switch (value) {
    case holder::contract::PlanStatus::Found:
      return "found";
    case holder::contract::PlanStatus::Unreachable:
      return "unreachable";
    case holder::contract::PlanStatus::BudgetExhausted:
      return "budget_exhausted";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::PlanStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "found") return holder::contract::PlanStatus::Found;
    if (text == "unreachable") return holder::contract::PlanStatus::Unreachable;
    if (text == "budget_exhausted") return holder::contract::PlanStatus::BudgetExhausted;
    throw std::invalid_argument("must be one of found, unreachable, budget_exhausted");
  }
};

template <> struct codec<holder::contract::TokenKind> {
  static json encode(holder::contract::TokenKind value) {
    switch (value) {
    case holder::contract::TokenKind::Word:
      return "word";
    case holder::contract::TokenKind::Number:
      return "number";
    case holder::contract::TokenKind::Punctuation:
      return "punctuation";
    case holder::contract::TokenKind::Symbol:
      return "symbol";
    case holder::contract::TokenKind::Emoji:
      return "emoji";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::TokenKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "word") return holder::contract::TokenKind::Word;
    if (text == "number") return holder::contract::TokenKind::Number;
    if (text == "punctuation") return holder::contract::TokenKind::Punctuation;
    if (text == "symbol") return holder::contract::TokenKind::Symbol;
    if (text == "emoji") return holder::contract::TokenKind::Emoji;
    throw std::invalid_argument("must be one of word, number, punctuation, symbol, emoji");
  }
};

template <> struct codec<holder::contract::TokenizationScheme> {
  static json encode(holder::contract::TokenizationScheme value) {
    switch (value) {
    case holder::contract::TokenizationScheme::Index:
      return "index";
    case holder::contract::TokenizationScheme::Segments:
      return "segments";
    case holder::contract::TokenizationScheme::Stems:
      return "stems";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::TokenizationScheme decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "index") return holder::contract::TokenizationScheme::Index;
    if (text == "segments") return holder::contract::TokenizationScheme::Segments;
    if (text == "stems") return holder::contract::TokenizationScheme::Stems;
    throw std::invalid_argument("must be one of index, segments, stems");
  }
};

template <> struct codec<holder::contract::ProjectStorageLocationProvider> {
  static json encode(holder::contract::ProjectStorageLocationProvider value) {
    switch (value) {
    case holder::contract::ProjectStorageLocationProvider::LocalDirectory:
      return "local_directory";
    case holder::contract::ProjectStorageLocationProvider::S3Compatible:
      return "s3_compatible";
    case holder::contract::ProjectStorageLocationProvider::GoogleDrive:
      return "google-drive";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ProjectStorageLocationProvider decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "local_directory")
      return holder::contract::ProjectStorageLocationProvider::LocalDirectory;
    if (text == "s3_compatible")
      return holder::contract::ProjectStorageLocationProvider::S3Compatible;
    if (text == "google-drive")
      return holder::contract::ProjectStorageLocationProvider::GoogleDrive;
    throw std::invalid_argument("must be one of local_directory, s3_compatible, google-drive");
  }
};

template <> struct codec<holder::contract::CardBreadcrumbKind> {
  static json encode(holder::contract::CardBreadcrumbKind value) {
    switch (value) {
    case holder::contract::CardBreadcrumbKind::Project:
      return "project";
    case holder::contract::CardBreadcrumbKind::Card:
      return "card";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CardBreadcrumbKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "project") return holder::contract::CardBreadcrumbKind::Project;
    if (text == "card") return holder::contract::CardBreadcrumbKind::Card;
    throw std::invalid_argument("must be one of project, card");
  }
};

template <> struct codec<holder::contract::CardReferenceResolveDataStatus> {
  static json encode(holder::contract::CardReferenceResolveDataStatus value) {
    switch (value) {
    case holder::contract::CardReferenceResolveDataStatus::Resolved:
      return "resolved";
    case holder::contract::CardReferenceResolveDataStatus::Ambiguous:
      return "ambiguous";
    case holder::contract::CardReferenceResolveDataStatus::NotFound:
      return "not_found";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CardReferenceResolveDataStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "resolved") return holder::contract::CardReferenceResolveDataStatus::Resolved;
    if (text == "ambiguous") return holder::contract::CardReferenceResolveDataStatus::Ambiguous;
    if (text == "not_found") return holder::contract::CardReferenceResolveDataStatus::NotFound;
    throw std::invalid_argument("must be one of resolved, ambiguous, not_found");
  }
};

template <> struct codec<holder::contract::LinkSourceType> {
  static json encode(holder::contract::LinkSourceType value) {
    switch (value) {
    case holder::contract::LinkSourceType::Card:
      return "card";
    case holder::contract::LinkSourceType::AiMessage:
      return "ai_message";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::LinkSourceType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::LinkSourceType::Card;
    if (text == "ai_message") return holder::contract::LinkSourceType::AiMessage;
    throw std::invalid_argument("must be one of card, ai_message");
  }
};

template <> struct codec<holder::contract::LinkTargetType> {
  static json encode(holder::contract::LinkTargetType value) {
    switch (value) {
    case holder::contract::LinkTargetType::Card:
      return "card";
    case holder::contract::LinkTargetType::AiMessage:
      return "ai_message";
    case holder::contract::LinkTargetType::AiThread:
      return "ai_thread";
    case holder::contract::LinkTargetType::Resource:
      return "resource";
    case holder::contract::LinkTargetType::Identity:
      return "identity";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::LinkTargetType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::LinkTargetType::Card;
    if (text == "ai_message") return holder::contract::LinkTargetType::AiMessage;
    if (text == "ai_thread") return holder::contract::LinkTargetType::AiThread;
    if (text == "resource") return holder::contract::LinkTargetType::Resource;
    if (text == "identity") return holder::contract::LinkTargetType::Identity;
    throw std::invalid_argument("must be one of card, ai_message, ai_thread, resource, identity");
  }
};

template <> struct codec<holder::contract::MilestonePersonRole> {
  static json encode(holder::contract::MilestonePersonRole value) {
    switch (value) {
    case holder::contract::MilestonePersonRole::Participant:
      return "participant";
    case holder::contract::MilestonePersonRole::Responsible:
      return "responsible";
    case holder::contract::MilestonePersonRole::PromisedTo:
      return "promised_to";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MilestonePersonRole decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "participant") return holder::contract::MilestonePersonRole::Participant;
    if (text == "responsible") return holder::contract::MilestonePersonRole::Responsible;
    if (text == "promised_to") return holder::contract::MilestonePersonRole::PromisedTo;
    throw std::invalid_argument("must be one of participant, responsible, promised_to");
  }
};

template <> struct codec<holder::contract::MilestoneResolutionOutcome> {
  static json encode(holder::contract::MilestoneResolutionOutcome value) {
    switch (value) {
    case holder::contract::MilestoneResolutionOutcome::Outstanding:
      return "outstanding";
    case holder::contract::MilestoneResolutionOutcome::Completed:
      return "completed";
    case holder::contract::MilestoneResolutionOutcome::Cancelled:
      return "cancelled";
    case holder::contract::MilestoneResolutionOutcome::Skipped:
      return "skipped";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MilestoneResolutionOutcome decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "outstanding") return holder::contract::MilestoneResolutionOutcome::Outstanding;
    if (text == "completed") return holder::contract::MilestoneResolutionOutcome::Completed;
    if (text == "cancelled") return holder::contract::MilestoneResolutionOutcome::Cancelled;
    if (text == "skipped") return holder::contract::MilestoneResolutionOutcome::Skipped;
    throw std::invalid_argument("must be one of outstanding, completed, cancelled, skipped");
  }
};

template <> struct codec<holder::contract::AssetPlacementEncoding> {
  static json encode(holder::contract::AssetPlacementEncoding value) {
    switch (value) {
    case holder::contract::AssetPlacementEncoding::Plain:
      return "plain";
    case holder::contract::AssetPlacementEncoding::HolderAssetV1:
      return "holder_asset_v1";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::AssetPlacementEncoding decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "plain") return holder::contract::AssetPlacementEncoding::Plain;
    if (text == "holder_asset_v1") return holder::contract::AssetPlacementEncoding::HolderAssetV1;
    throw std::invalid_argument("must be one of plain, holder_asset_v1");
  }
};

template <> struct codec<holder::contract::ProjectPrivacyMode> {
  static json encode(holder::contract::ProjectPrivacyMode value) {
    switch (value) {
    case holder::contract::ProjectPrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::ProjectPrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ProjectPrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git") return holder::contract::ProjectPrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::ProjectPrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::MissingProjectReason> {
  static json encode(holder::contract::MissingProjectReason value) {
    switch (value) {
    case holder::contract::MissingProjectReason::RemovedHere:
      return "removed_here";
    case holder::contract::MissingProjectReason::NeverSynced:
      return "never_synced";
    case holder::contract::MissingProjectReason::NotFetched:
      return "not_fetched";
    case holder::contract::MissingProjectReason::CannotOpen:
      return "cannot_open";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MissingProjectReason decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "removed_here") return holder::contract::MissingProjectReason::RemovedHere;
    if (text == "never_synced") return holder::contract::MissingProjectReason::NeverSynced;
    if (text == "not_fetched") return holder::contract::MissingProjectReason::NotFetched;
    if (text == "cannot_open") return holder::contract::MissingProjectReason::CannotOpen;
    throw std::invalid_argument(
        "must be one of removed_here, never_synced, not_fetched, cannot_open"
    );
  }
};

template <> struct codec<holder::contract::ProjectEncryptionCheckPrivacyMode> {
  static json encode(holder::contract::ProjectEncryptionCheckPrivacyMode value) {
    switch (value) {
    case holder::contract::ProjectEncryptionCheckPrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::ProjectEncryptionCheckPrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ProjectEncryptionCheckPrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git")
      return holder::contract::ProjectEncryptionCheckPrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::ProjectEncryptionCheckPrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::RecoverySnapshotLinkTargetType> {
  static json encode(holder::contract::RecoverySnapshotLinkTargetType value) {
    switch (value) {
    case holder::contract::RecoverySnapshotLinkTargetType::Card:
      return "card";
    case holder::contract::RecoverySnapshotLinkTargetType::AiMessage:
      return "ai_message";
    case holder::contract::RecoverySnapshotLinkTargetType::AiThread:
      return "ai_thread";
    case holder::contract::RecoverySnapshotLinkTargetType::Resource:
      return "resource";
    case holder::contract::RecoverySnapshotLinkTargetType::Identity:
      return "identity";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoverySnapshotLinkTargetType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::RecoverySnapshotLinkTargetType::Card;
    if (text == "ai_message") return holder::contract::RecoverySnapshotLinkTargetType::AiMessage;
    if (text == "ai_thread") return holder::contract::RecoverySnapshotLinkTargetType::AiThread;
    if (text == "resource") return holder::contract::RecoverySnapshotLinkTargetType::Resource;
    if (text == "identity") return holder::contract::RecoverySnapshotLinkTargetType::Identity;
    throw std::invalid_argument("must be one of card, ai_message, ai_thread, resource, identity");
  }
};

template <> struct codec<holder::contract::RecoverySnapshotPlacementEncoding> {
  static json encode(holder::contract::RecoverySnapshotPlacementEncoding value) {
    switch (value) {
    case holder::contract::RecoverySnapshotPlacementEncoding::Plain:
      return "plain";
    case holder::contract::RecoverySnapshotPlacementEncoding::HolderAssetV1:
      return "holder_asset_v1";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoverySnapshotPlacementEncoding decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "plain") return holder::contract::RecoverySnapshotPlacementEncoding::Plain;
    if (text == "holder_asset_v1")
      return holder::contract::RecoverySnapshotPlacementEncoding::HolderAssetV1;
    throw std::invalid_argument("must be one of plain, holder_asset_v1");
  }
};

template <> struct codec<holder::contract::RecoverySnapshotLocationProvider> {
  static json encode(holder::contract::RecoverySnapshotLocationProvider value) {
    switch (value) {
    case holder::contract::RecoverySnapshotLocationProvider::LocalDirectory:
      return "local_directory";
    case holder::contract::RecoverySnapshotLocationProvider::S3Compatible:
      return "s3_compatible";
    case holder::contract::RecoverySnapshotLocationProvider::GoogleDrive:
      return "google-drive";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoverySnapshotLocationProvider decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "local_directory")
      return holder::contract::RecoverySnapshotLocationProvider::LocalDirectory;
    if (text == "s3_compatible")
      return holder::contract::RecoverySnapshotLocationProvider::S3Compatible;
    if (text == "google-drive")
      return holder::contract::RecoverySnapshotLocationProvider::GoogleDrive;
    throw std::invalid_argument("must be one of local_directory, s3_compatible, google-drive");
  }
};

template <> struct codec<holder::contract::RecoverySnapshotCardPrivacyMode> {
  static json encode(holder::contract::RecoverySnapshotCardPrivacyMode value) {
    switch (value) {
    case holder::contract::RecoverySnapshotCardPrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::RecoverySnapshotCardPrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoverySnapshotCardPrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git")
      return holder::contract::RecoverySnapshotCardPrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::RecoverySnapshotCardPrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::RecoveryTokenGlobalImportResultPullStatus> {
  static json encode(holder::contract::RecoveryTokenGlobalImportResultPullStatus value) {
    switch (value) {
    case holder::contract::RecoveryTokenGlobalImportResultPullStatus::NotAttempted:
      return "not_attempted";
    case holder::contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded:
      return "succeeded";
    case holder::contract::RecoveryTokenGlobalImportResultPullStatus::Failed:
      return "failed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoveryTokenGlobalImportResultPullStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "not_attempted")
      return holder::contract::RecoveryTokenGlobalImportResultPullStatus::NotAttempted;
    if (text == "succeeded")
      return holder::contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded;
    if (text == "failed")
      return holder::contract::RecoveryTokenGlobalImportResultPullStatus::Failed;
    throw std::invalid_argument("must be one of not_attempted, succeeded, failed");
  }
};

template <> struct codec<holder::contract::HolderMessageSummaryType> {
  static json encode(holder::contract::HolderMessageSummaryType value) {
    switch (value) {
    case holder::contract::HolderMessageSummaryType::RecoveryKey:
      return "recovery.key";
    case holder::contract::HolderMessageSummaryType::DeviceRequest:
      return "device.request";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::HolderMessageSummaryType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "recovery.key") return holder::contract::HolderMessageSummaryType::RecoveryKey;
    if (text == "device.request") return holder::contract::HolderMessageSummaryType::DeviceRequest;
    throw std::invalid_argument("must be one of recovery.key, device.request");
  }
};

template <> struct codec<holder::contract::DeviceRequestReadingStatus> {
  static json encode(holder::contract::DeviceRequestReadingStatus value) {
    switch (value) {
    case holder::contract::DeviceRequestReadingStatus::Found:
      return "found";
    case holder::contract::DeviceRequestReadingStatus::NoKey:
      return "no_key";
    case holder::contract::DeviceRequestReadingStatus::Ambiguous:
      return "ambiguous";
    case holder::contract::DeviceRequestReadingStatus::Incomplete:
      return "incomplete";
    case holder::contract::DeviceRequestReadingStatus::InvalidDetails:
      return "invalid_details";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::DeviceRequestReadingStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "found") return holder::contract::DeviceRequestReadingStatus::Found;
    if (text == "no_key") return holder::contract::DeviceRequestReadingStatus::NoKey;
    if (text == "ambiguous") return holder::contract::DeviceRequestReadingStatus::Ambiguous;
    if (text == "incomplete") return holder::contract::DeviceRequestReadingStatus::Incomplete;
    if (text == "invalid_details")
      return holder::contract::DeviceRequestReadingStatus::InvalidDetails;
    throw std::invalid_argument(
        "must be one of found, no_key, ambiguous, incomplete, invalid_details"
    );
  }
};

template <> struct codec<holder::contract::DeviceRequestVerdictDecision> {
  static json encode(holder::contract::DeviceRequestVerdictDecision value) {
    switch (value) {
    case holder::contract::DeviceRequestVerdictDecision::Approve:
      return "approve";
    case holder::contract::DeviceRequestVerdictDecision::Unreadable:
      return "unreadable";
    case holder::contract::DeviceRequestVerdictDecision::Changed:
      return "changed";
    case holder::contract::DeviceRequestVerdictDecision::Edited:
      return "edited";
    case holder::contract::DeviceRequestVerdictDecision::NotAllowed:
      return "not_allowed";
    case holder::contract::DeviceRequestVerdictDecision::Unconfirmed:
      return "unconfirmed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::DeviceRequestVerdictDecision decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "approve") return holder::contract::DeviceRequestVerdictDecision::Approve;
    if (text == "unreadable") return holder::contract::DeviceRequestVerdictDecision::Unreadable;
    if (text == "changed") return holder::contract::DeviceRequestVerdictDecision::Changed;
    if (text == "edited") return holder::contract::DeviceRequestVerdictDecision::Edited;
    if (text == "not_allowed") return holder::contract::DeviceRequestVerdictDecision::NotAllowed;
    if (text == "unconfirmed") return holder::contract::DeviceRequestVerdictDecision::Unconfirmed;
    throw std::invalid_argument(
        "must be one of approve, unreadable, changed, edited, not_allowed, unconfirmed"
    );
  }
};

template <> struct codec<holder::contract::PullClashKind> {
  static json encode(holder::contract::PullClashKind value) {
    switch (value) {
    case holder::contract::PullClashKind::Card:
      return "card";
    case holder::contract::PullClashKind::Resource:
      return "resource";
    case holder::contract::PullClashKind::Location:
      return "location";
    case holder::contract::PullClashKind::AiData:
      return "ai_data";
    case holder::contract::PullClashKind::ProjectSettings:
      return "project_settings";
    case holder::contract::PullClashKind::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::PullClashKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::PullClashKind::Card;
    if (text == "resource") return holder::contract::PullClashKind::Resource;
    if (text == "location") return holder::contract::PullClashKind::Location;
    if (text == "ai_data") return holder::contract::PullClashKind::AiData;
    if (text == "project_settings") return holder::contract::PullClashKind::ProjectSettings;
    if (text == "unknown") return holder::contract::PullClashKind::Unknown;
    throw std::invalid_argument(
        "must be one of card, resource, location, ai_data, project_settings, unknown"
    );
  }
};

template <> struct codec<holder::contract::PullClashKept> {
  static json encode(holder::contract::PullClashKept value) {
    switch (value) {
    case holder::contract::PullClashKept::ThisDevice:
      return "this_device";
    case holder::contract::PullClashKept::AnotherDevice:
      return "another_device";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::PullClashKept decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "this_device") return holder::contract::PullClashKept::ThisDevice;
    if (text == "another_device") return holder::contract::PullClashKept::AnotherDevice;
    throw std::invalid_argument("must be one of this_device, another_device");
  }
};

template <> struct codec<holder::contract::ConflictComparisonOriginalEditedOn> {
  static json encode(holder::contract::ConflictComparisonOriginalEditedOn value) {
    switch (value) {
    case holder::contract::ConflictComparisonOriginalEditedOn::ThisDevice:
      return "this_device";
    case holder::contract::ConflictComparisonOriginalEditedOn::AnotherDevice:
      return "another_device";
    case holder::contract::ConflictComparisonOriginalEditedOn::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ConflictComparisonOriginalEditedOn decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "this_device")
      return holder::contract::ConflictComparisonOriginalEditedOn::ThisDevice;
    if (text == "another_device")
      return holder::contract::ConflictComparisonOriginalEditedOn::AnotherDevice;
    if (text == "unknown") return holder::contract::ConflictComparisonOriginalEditedOn::Unknown;
    throw std::invalid_argument("must be one of this_device, another_device, unknown");
  }
};

template <> struct codec<holder::contract::ConflictComparisonCopyEditedOn> {
  static json encode(holder::contract::ConflictComparisonCopyEditedOn value) {
    switch (value) {
    case holder::contract::ConflictComparisonCopyEditedOn::ThisDevice:
      return "this_device";
    case holder::contract::ConflictComparisonCopyEditedOn::AnotherDevice:
      return "another_device";
    case holder::contract::ConflictComparisonCopyEditedOn::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ConflictComparisonCopyEditedOn decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "this_device") return holder::contract::ConflictComparisonCopyEditedOn::ThisDevice;
    if (text == "another_device")
      return holder::contract::ConflictComparisonCopyEditedOn::AnotherDevice;
    if (text == "unknown") return holder::contract::ConflictComparisonCopyEditedOn::Unknown;
    throw std::invalid_argument("must be one of this_device, another_device, unknown");
  }
};

template <> struct codec<holder::contract::PullPhaseStatus> {
  static json encode(holder::contract::PullPhaseStatus value) {
    switch (value) {
    case holder::contract::PullPhaseStatus::NotAttempted:
      return "not_attempted";
    case holder::contract::PullPhaseStatus::Succeeded:
      return "succeeded";
    case holder::contract::PullPhaseStatus::RemoteUnset:
      return "remote_unset";
    case holder::contract::PullPhaseStatus::Failed:
      return "failed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::PullPhaseStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "not_attempted") return holder::contract::PullPhaseStatus::NotAttempted;
    if (text == "succeeded") return holder::contract::PullPhaseStatus::Succeeded;
    if (text == "remote_unset") return holder::contract::PullPhaseStatus::RemoteUnset;
    if (text == "failed") return holder::contract::PullPhaseStatus::Failed;
    throw std::invalid_argument("must be one of not_attempted, succeeded, remote_unset, failed");
  }
};

template <> struct codec<holder::contract::PushPhaseStatus> {
  static json encode(holder::contract::PushPhaseStatus value) {
    switch (value) {
    case holder::contract::PushPhaseStatus::NotAttempted:
      return "not_attempted";
    case holder::contract::PushPhaseStatus::Pushed:
      return "pushed";
    case holder::contract::PushPhaseStatus::UpToDate:
      return "up_to_date";
    case holder::contract::PushPhaseStatus::AuthFailed:
      return "auth_failed";
    case holder::contract::PushPhaseStatus::NotFound:
      return "not_found";
    case holder::contract::PushPhaseStatus::NetworkError:
      return "network_error";
    case holder::contract::PushPhaseStatus::NonFastForward:
      return "non_fast_forward";
    case holder::contract::PushPhaseStatus::RemoteUnset:
      return "remote_unset";
    case holder::contract::PushPhaseStatus::UnknownError:
      return "unknown_error";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::PushPhaseStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "not_attempted") return holder::contract::PushPhaseStatus::NotAttempted;
    if (text == "pushed") return holder::contract::PushPhaseStatus::Pushed;
    if (text == "up_to_date") return holder::contract::PushPhaseStatus::UpToDate;
    if (text == "auth_failed") return holder::contract::PushPhaseStatus::AuthFailed;
    if (text == "not_found") return holder::contract::PushPhaseStatus::NotFound;
    if (text == "network_error") return holder::contract::PushPhaseStatus::NetworkError;
    if (text == "non_fast_forward") return holder::contract::PushPhaseStatus::NonFastForward;
    if (text == "remote_unset") return holder::contract::PushPhaseStatus::RemoteUnset;
    if (text == "unknown_error") return holder::contract::PushPhaseStatus::UnknownError;
    throw std::invalid_argument(
        "must be one of not_attempted, pushed, up_to_date, auth_failed, not_found, network_error, non_fast_forward, remote_unset, unknown_error"
    );
  }
};

template <> struct codec<holder::contract::SyncResultStatus> {
  static json encode(holder::contract::SyncResultStatus value) {
    switch (value) {
    case holder::contract::SyncResultStatus::Succeeded:
      return "succeeded";
    case holder::contract::SyncResultStatus::Failed:
      return "failed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::SyncResultStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "succeeded") return holder::contract::SyncResultStatus::Succeeded;
    if (text == "failed") return holder::contract::SyncResultStatus::Failed;
    throw std::invalid_argument("must be one of succeeded, failed");
  }
};

template <> struct codec<holder::contract::RemoteTestResultStatus> {
  static json encode(holder::contract::RemoteTestResultStatus value) {
    switch (value) {
    case holder::contract::RemoteTestResultStatus::Reachable:
      return "reachable";
    case holder::contract::RemoteTestResultStatus::AuthFailed:
      return "auth_failed";
    case holder::contract::RemoteTestResultStatus::NotFound:
      return "not_found";
    case holder::contract::RemoteTestResultStatus::NetworkError:
      return "network_error";
    case holder::contract::RemoteTestResultStatus::InvalidRemoteUrl:
      return "invalid_remote_url";
    case holder::contract::RemoteTestResultStatus::RemoteUnset:
      return "remote_unset";
    case holder::contract::RemoteTestResultStatus::UnknownError:
      return "unknown_error";
    case holder::contract::RemoteTestResultStatus::UnknownServer:
      return "unknown_server";
    case holder::contract::RemoteTestResultStatus::ServerChanged:
      return "server_changed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RemoteTestResultStatus decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "reachable") return holder::contract::RemoteTestResultStatus::Reachable;
    if (text == "auth_failed") return holder::contract::RemoteTestResultStatus::AuthFailed;
    if (text == "not_found") return holder::contract::RemoteTestResultStatus::NotFound;
    if (text == "network_error") return holder::contract::RemoteTestResultStatus::NetworkError;
    if (text == "invalid_remote_url")
      return holder::contract::RemoteTestResultStatus::InvalidRemoteUrl;
    if (text == "remote_unset") return holder::contract::RemoteTestResultStatus::RemoteUnset;
    if (text == "unknown_error") return holder::contract::RemoteTestResultStatus::UnknownError;
    if (text == "unknown_server") return holder::contract::RemoteTestResultStatus::UnknownServer;
    if (text == "server_changed") return holder::contract::RemoteTestResultStatus::ServerChanged;
    throw std::invalid_argument(
        "must be one of reachable, auth_failed, not_found, network_error, invalid_remote_url, remote_unset, unknown_error, unknown_server, server_changed"
    );
  }
};

template <> struct codec<holder::contract::HistoryAttributionState> {
  static json encode(holder::contract::HistoryAttributionState value) {
    switch (value) {
    case holder::contract::HistoryAttributionState::Resolved:
      return "resolved";
    case holder::contract::HistoryAttributionState::Ambiguous:
      return "ambiguous";
    case holder::contract::HistoryAttributionState::Unknown:
      return "unknown";
    case holder::contract::HistoryAttributionState::Mixed:
      return "mixed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::HistoryAttributionState decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "resolved") return holder::contract::HistoryAttributionState::Resolved;
    if (text == "ambiguous") return holder::contract::HistoryAttributionState::Ambiguous;
    if (text == "unknown") return holder::contract::HistoryAttributionState::Unknown;
    if (text == "mixed") return holder::contract::HistoryAttributionState::Mixed;
    throw std::invalid_argument("must be one of resolved, ambiguous, unknown, mixed");
  }
};

template <> struct codec<holder::contract::HistoryAffectedObjectKind> {
  static json encode(holder::contract::HistoryAffectedObjectKind value) {
    switch (value) {
    case holder::contract::HistoryAffectedObjectKind::Card:
      return "card";
    case holder::contract::HistoryAffectedObjectKind::Resource:
      return "resource";
    case holder::contract::HistoryAffectedObjectKind::Location:
      return "location";
    case holder::contract::HistoryAffectedObjectKind::AiData:
      return "ai_data";
    case holder::contract::HistoryAffectedObjectKind::ProjectSettings:
      return "project_settings";
    case holder::contract::HistoryAffectedObjectKind::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::HistoryAffectedObjectKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::HistoryAffectedObjectKind::Card;
    if (text == "resource") return holder::contract::HistoryAffectedObjectKind::Resource;
    if (text == "location") return holder::contract::HistoryAffectedObjectKind::Location;
    if (text == "ai_data") return holder::contract::HistoryAffectedObjectKind::AiData;
    if (text == "project_settings")
      return holder::contract::HistoryAffectedObjectKind::ProjectSettings;
    if (text == "unknown") return holder::contract::HistoryAffectedObjectKind::Unknown;
    throw std::invalid_argument(
        "must be one of card, resource, location, ai_data, project_settings, unknown"
    );
  }
};

template <> struct codec<holder::contract::MyCommitAuthorMode> {
  static json encode(holder::contract::MyCommitAuthorMode value) {
    switch (value) {
    case holder::contract::MyCommitAuthorMode::Automatic:
      return "automatic";
    case holder::contract::MyCommitAuthorMode::Anonymous:
      return "anonymous";
    case holder::contract::MyCommitAuthorMode::Git:
      return "git";
    case holder::contract::MyCommitAuthorMode::Github:
      return "github";
    case holder::contract::MyCommitAuthorMode::Custom:
      return "custom";
    case holder::contract::MyCommitAuthorMode::Pseudonym:
      return "pseudonym";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MyCommitAuthorMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "automatic") return holder::contract::MyCommitAuthorMode::Automatic;
    if (text == "anonymous") return holder::contract::MyCommitAuthorMode::Anonymous;
    if (text == "git") return holder::contract::MyCommitAuthorMode::Git;
    if (text == "github") return holder::contract::MyCommitAuthorMode::Github;
    if (text == "custom") return holder::contract::MyCommitAuthorMode::Custom;
    if (text == "pseudonym") return holder::contract::MyCommitAuthorMode::Pseudonym;
    throw std::invalid_argument(
        "must be one of automatic, anonymous, git, github, custom, pseudonym"
    );
  }
};

template <> struct codec<holder::contract::MyCommitAuthorSource> {
  static json encode(holder::contract::MyCommitAuthorSource value) {
    switch (value) {
    case holder::contract::MyCommitAuthorSource::Host:
      return "host";
    case holder::contract::MyCommitAuthorSource::Git:
      return "git";
    case holder::contract::MyCommitAuthorSource::Github:
      return "github";
    case holder::contract::MyCommitAuthorSource::Custom:
      return "custom";
    case holder::contract::MyCommitAuthorSource::Pseudonym:
      return "pseudonym";
    case holder::contract::MyCommitAuthorSource::Anonymous:
      return "anonymous";
    case holder::contract::MyCommitAuthorSource::Unavailable:
      return "unavailable";
    case holder::contract::MyCommitAuthorSource::Invalid:
      return "invalid";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MyCommitAuthorSource decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "host") return holder::contract::MyCommitAuthorSource::Host;
    if (text == "git") return holder::contract::MyCommitAuthorSource::Git;
    if (text == "github") return holder::contract::MyCommitAuthorSource::Github;
    if (text == "custom") return holder::contract::MyCommitAuthorSource::Custom;
    if (text == "pseudonym") return holder::contract::MyCommitAuthorSource::Pseudonym;
    if (text == "anonymous") return holder::contract::MyCommitAuthorSource::Anonymous;
    if (text == "unavailable") return holder::contract::MyCommitAuthorSource::Unavailable;
    if (text == "invalid") return holder::contract::MyCommitAuthorSource::Invalid;
    throw std::invalid_argument(
        "must be one of host, git, github, custom, pseudonym, anonymous, unavailable, invalid"
    );
  }
};

template <> struct codec<holder::contract::ClaimReferenceObjectType> {
  static json encode(holder::contract::ClaimReferenceObjectType value) {
    switch (value) {
    case holder::contract::ClaimReferenceObjectType::Identity:
      return "identity";
    case holder::contract::ClaimReferenceObjectType::Card:
      return "card";
    case holder::contract::ClaimReferenceObjectType::Resource:
      return "resource";
    case holder::contract::ClaimReferenceObjectType::Claim:
      return "claim";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimReferenceObjectType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "identity") return holder::contract::ClaimReferenceObjectType::Identity;
    if (text == "card") return holder::contract::ClaimReferenceObjectType::Card;
    if (text == "resource") return holder::contract::ClaimReferenceObjectType::Resource;
    if (text == "claim") return holder::contract::ClaimReferenceObjectType::Claim;
    throw std::invalid_argument("must be one of identity, card, resource, claim");
  }
};

template <> struct codec<holder::contract::ClaimTextKind> {
  static json encode(holder::contract::ClaimTextKind value) {
    switch (value) {
    case holder::contract::ClaimTextKind::Text:
      return "text";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimTextKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "text") return holder::contract::ClaimTextKind::Text;
    throw std::invalid_argument("must be one of text");
  }
};

template <> struct codec<holder::contract::ClaimAccountKind> {
  static json encode(holder::contract::ClaimAccountKind value) {
    switch (value) {
    case holder::contract::ClaimAccountKind::Account:
      return "account";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimAccountKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "account") return holder::contract::ClaimAccountKind::Account;
    throw std::invalid_argument("must be one of account");
  }
};

template <> struct codec<holder::contract::ClaimAccountIdentifierType> {
  static json encode(holder::contract::ClaimAccountIdentifierType value) {
    switch (value) {
    case holder::contract::ClaimAccountIdentifierType::Id:
      return "id";
    case holder::contract::ClaimAccountIdentifierType::Login:
      return "login";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimAccountIdentifierType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "id") return holder::contract::ClaimAccountIdentifierType::Id;
    if (text == "login") return holder::contract::ClaimAccountIdentifierType::Login;
    throw std::invalid_argument("must be one of id, login");
  }
};

template <> struct codec<holder::contract::ClaimRelationshipKind> {
  static json encode(holder::contract::ClaimRelationshipKind value) {
    switch (value) {
    case holder::contract::ClaimRelationshipKind::Reference:
      return "reference";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimRelationshipKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "reference") return holder::contract::ClaimRelationshipKind::Reference;
    throw std::invalid_argument("must be one of reference");
  }
};

template <> struct codec<holder::contract::ClaimFromKind> {
  static json encode(holder::contract::ClaimFromKind value) {
    switch (value) {
    case holder::contract::ClaimFromKind::From:
      return "from";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimFromKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "from") return holder::contract::ClaimFromKind::From;
    throw std::invalid_argument("must be one of from");
  }
};

template <> struct codec<holder::contract::ClaimUntilKind> {
  static json encode(holder::contract::ClaimUntilKind value) {
    switch (value) {
    case holder::contract::ClaimUntilKind::Until:
      return "until";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ClaimUntilKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "until") return holder::contract::ClaimUntilKind::Until;
    throw std::invalid_argument("must be one of until");
  }
};

template <> struct codec<holder::contract::GitContributorState> {
  static json encode(holder::contract::GitContributorState value) {
    switch (value) {
    case holder::contract::GitContributorState::Resolved:
      return "resolved";
    case holder::contract::GitContributorState::Ambiguous:
      return "ambiguous";
    case holder::contract::GitContributorState::Unknown:
      return "unknown";
    case holder::contract::GitContributorState::Fallback:
      return "fallback";
    case holder::contract::GitContributorState::Invalid:
      return "invalid";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::GitContributorState decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "resolved") return holder::contract::GitContributorState::Resolved;
    if (text == "ambiguous") return holder::contract::GitContributorState::Ambiguous;
    if (text == "unknown") return holder::contract::GitContributorState::Unknown;
    if (text == "fallback") return holder::contract::GitContributorState::Fallback;
    if (text == "invalid") return holder::contract::GitContributorState::Invalid;
    throw std::invalid_argument("must be one of resolved, ambiguous, unknown, fallback, invalid");
  }
};

template <> struct codec<holder::contract::GitAuthorResolutionState> {
  static json encode(holder::contract::GitAuthorResolutionState value) {
    switch (value) {
    case holder::contract::GitAuthorResolutionState::Resolved:
      return "resolved";
    case holder::contract::GitAuthorResolutionState::Ambiguous:
      return "ambiguous";
    case holder::contract::GitAuthorResolutionState::Unknown:
      return "unknown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::GitAuthorResolutionState decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "resolved") return holder::contract::GitAuthorResolutionState::Resolved;
    if (text == "ambiguous") return holder::contract::GitAuthorResolutionState::Ambiguous;
    if (text == "unknown") return holder::contract::GitAuthorResolutionState::Unknown;
    throw std::invalid_argument("must be one of resolved, ambiguous, unknown");
  }
};

template <> struct codec<holder::contract::GitAuthorResolutionReason> {
  static json encode(holder::contract::GitAuthorResolutionReason value) {
    switch (value) {
    case holder::contract::GitAuthorResolutionReason::ExactAuthor:
      return "exact_author";
    case holder::contract::GitAuthorResolutionReason::CompetingIdentities:
      return "competing_identities";
    case holder::contract::GitAuthorResolutionReason::NoMatchingClaim:
      return "no_matching_claim";
    case holder::contract::GitAuthorResolutionReason::HolderFallback:
      return "holder_fallback";
    case holder::contract::GitAuthorResolutionReason::InvalidAuthor:
      return "invalid_author";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::GitAuthorResolutionReason decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "exact_author") return holder::contract::GitAuthorResolutionReason::ExactAuthor;
    if (text == "competing_identities")
      return holder::contract::GitAuthorResolutionReason::CompetingIdentities;
    if (text == "no_matching_claim")
      return holder::contract::GitAuthorResolutionReason::NoMatchingClaim;
    if (text == "holder_fallback")
      return holder::contract::GitAuthorResolutionReason::HolderFallback;
    if (text == "invalid_author") return holder::contract::GitAuthorResolutionReason::InvalidAuthor;
    throw std::invalid_argument(
        "must be one of exact_author, competing_identities, no_matching_claim, holder_fallback, invalid_author"
    );
  }
};

template <> struct codec<holder::contract::IdentityMatchState> {
  static json encode(holder::contract::IdentityMatchState value) {
    switch (value) {
    case holder::contract::IdentityMatchState::Proposed:
      return "proposed";
    case holder::contract::IdentityMatchState::Confirmed:
      return "confirmed";
    case holder::contract::IdentityMatchState::Declined:
      return "declined";
    case holder::contract::IdentityMatchState::Disputed:
      return "disputed";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::IdentityMatchState decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "proposed") return holder::contract::IdentityMatchState::Proposed;
    if (text == "confirmed") return holder::contract::IdentityMatchState::Confirmed;
    if (text == "declined") return holder::contract::IdentityMatchState::Declined;
    if (text == "disputed") return holder::contract::IdentityMatchState::Disputed;
    throw std::invalid_argument("must be one of proposed, confirmed, declined, disputed");
  }
};

template <> struct codec<holder::contract::TrashItemType> {
  static json encode(holder::contract::TrashItemType value) {
    switch (value) {
    case holder::contract::TrashItemType::Card:
      return "card";
    case holder::contract::TrashItemType::AiMessage:
      return "ai_message";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::TrashItemType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::TrashItemType::Card;
    if (text == "ai_message") return holder::contract::TrashItemType::AiMessage;
    throw std::invalid_argument("must be one of card, ai_message");
  }
};

template <> struct codec<holder::contract::SuggestedTagFoundBy> {
  static json encode(holder::contract::SuggestedTagFoundBy value) {
    switch (value) {
    case holder::contract::SuggestedTagFoundBy::Vocabulary:
      return "vocabulary";
    case holder::contract::SuggestedTagFoundBy::Similar:
      return "similar";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::SuggestedTagFoundBy decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "vocabulary") return holder::contract::SuggestedTagFoundBy::Vocabulary;
    if (text == "similar") return holder::contract::SuggestedTagFoundBy::Similar;
    throw std::invalid_argument("must be one of vocabulary, similar");
  }
};

template <> struct codec<holder::contract::SuggestedLinkFoundBy> {
  static json encode(holder::contract::SuggestedLinkFoundBy value) {
    switch (value) {
    case holder::contract::SuggestedLinkFoundBy::Vocabulary:
      return "vocabulary";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::SuggestedLinkFoundBy decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "vocabulary") return holder::contract::SuggestedLinkFoundBy::Vocabulary;
    throw std::invalid_argument("must be one of vocabulary");
  }
};

template <> struct codec<holder::contract::LanguageSampleKind> {
  static json encode(holder::contract::LanguageSampleKind value) {
    switch (value) {
    case holder::contract::LanguageSampleKind::DocumentLanguageSample:
      return "document.language_sample";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::LanguageSampleKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "document.language_sample")
      return holder::contract::LanguageSampleKind::DocumentLanguageSample;
    throw std::invalid_argument("must be one of document.language_sample");
  }
};

template <> struct codec<holder::contract::SourceLanguageKind> {
  static json encode(holder::contract::SourceLanguageKind value) {
    switch (value) {
    case holder::contract::SourceLanguageKind::DocumentSourceLanguage:
      return "document.source_language";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::SourceLanguageKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "document.source_language")
      return holder::contract::SourceLanguageKind::DocumentSourceLanguage;
    throw std::invalid_argument("must be one of document.source_language");
  }
};

template <> struct codec<holder::contract::OcrConfigurationKind> {
  static json encode(holder::contract::OcrConfigurationKind value) {
    switch (value) {
    case holder::contract::OcrConfigurationKind::OcrConfiguration:
      return "ocr.configuration";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::OcrConfigurationKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "ocr.configuration")
      return holder::contract::OcrConfigurationKind::OcrConfiguration;
    throw std::invalid_argument("must be one of ocr.configuration");
  }
};

template <> struct codec<holder::contract::UsableTitleKind> {
  static json encode(holder::contract::UsableTitleKind value) {
    switch (value) {
    case holder::contract::UsableTitleKind::TitleUsable:
      return "title.usable";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::UsableTitleKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "title.usable") return holder::contract::UsableTitleKind::TitleUsable;
    throw std::invalid_argument("must be one of title.usable");
  }
};

template <> struct codec<holder::contract::SourceTextAvailableKind> {
  static json encode(holder::contract::SourceTextAvailableKind value) {
    switch (value) {
    case holder::contract::SourceTextAvailableKind::SourceTextAvailable:
      return "source.text_available";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::SourceTextAvailableKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "source.text_available")
      return holder::contract::SourceTextAvailableKind::SourceTextAvailable;
    throw std::invalid_argument("must be one of source.text_available");
  }
};

template <> struct codec<holder::contract::ReadyModelKind> {
  static json encode(holder::contract::ReadyModelKind value) {
    switch (value) {
    case holder::contract::ReadyModelKind::ModelReady:
      return "model.ready";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ReadyModelKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "model.ready") return holder::contract::ReadyModelKind::ModelReady;
    throw std::invalid_argument("must be one of model.ready");
  }
};

template <> struct codec<holder::contract::KnownFactKind> {
  static json encode(holder::contract::KnownFactKind value) {
    switch (value) {
    case holder::contract::KnownFactKind::DocumentLanguageSample:
      return "document.language_sample";
    case holder::contract::KnownFactKind::DocumentSourceLanguage:
      return "document.source_language";
    case holder::contract::KnownFactKind::OcrConfiguration:
      return "ocr.configuration";
    case holder::contract::KnownFactKind::TitleUsable:
      return "title.usable";
    case holder::contract::KnownFactKind::SourceTextAvailable:
      return "source.text_available";
    case holder::contract::KnownFactKind::ModelReady:
      return "model.ready";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::KnownFactKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "document.language_sample")
      return holder::contract::KnownFactKind::DocumentLanguageSample;
    if (text == "document.source_language")
      return holder::contract::KnownFactKind::DocumentSourceLanguage;
    if (text == "ocr.configuration") return holder::contract::KnownFactKind::OcrConfiguration;
    if (text == "title.usable") return holder::contract::KnownFactKind::TitleUsable;
    if (text == "source.text_available")
      return holder::contract::KnownFactKind::SourceTextAvailable;
    if (text == "model.ready") return holder::contract::KnownFactKind::ModelReady;
    throw std::invalid_argument(
        "must be one of document.language_sample, document.source_language, ocr.configuration, title.usable, source.text_available, model.ready"
    );
  }
};

template <> struct codec<holder::contract::ObserveFactKind> {
  static json encode(holder::contract::ObserveFactKind value) {
    switch (value) {
    case holder::contract::ObserveFactKind::DocumentLanguageSample:
      return "document.language_sample";
    case holder::contract::ObserveFactKind::DocumentSourceLanguage:
      return "document.source_language";
    case holder::contract::ObserveFactKind::OcrConfiguration:
      return "ocr.configuration";
    case holder::contract::ObserveFactKind::TitleUsable:
      return "title.usable";
    case holder::contract::ObserveFactKind::SourceTextAvailable:
      return "source.text_available";
    case holder::contract::ObserveFactKind::ModelReady:
      return "model.ready";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ObserveFactKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "document.language_sample")
      return holder::contract::ObserveFactKind::DocumentLanguageSample;
    if (text == "document.source_language")
      return holder::contract::ObserveFactKind::DocumentSourceLanguage;
    if (text == "ocr.configuration") return holder::contract::ObserveFactKind::OcrConfiguration;
    if (text == "title.usable") return holder::contract::ObserveFactKind::TitleUsable;
    if (text == "source.text_available")
      return holder::contract::ObserveFactKind::SourceTextAvailable;
    if (text == "model.ready") return holder::contract::ObserveFactKind::ModelReady;
    throw std::invalid_argument(
        "must be one of document.language_sample, document.source_language, ocr.configuration, title.usable, source.text_available, model.ready"
    );
  }
};

template <> struct codec<holder::contract::TokenizeRequestScheme> {
  static json encode(holder::contract::TokenizeRequestScheme value) {
    switch (value) {
    case holder::contract::TokenizeRequestScheme::Index:
      return "index";
    case holder::contract::TokenizeRequestScheme::Segments:
      return "segments";
    case holder::contract::TokenizeRequestScheme::Stems:
      return "stems";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::TokenizeRequestScheme decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "index") return holder::contract::TokenizeRequestScheme::Index;
    if (text == "segments") return holder::contract::TokenizeRequestScheme::Segments;
    if (text == "stems") return holder::contract::TokenizeRequestScheme::Stems;
    throw std::invalid_argument("must be one of index, segments, stems");
  }
};

template <> struct codec<holder::contract::KeyphraseRequestFormat> {
  static json encode(holder::contract::KeyphraseRequestFormat value) {
    switch (value) {
    case holder::contract::KeyphraseRequestFormat::Plain:
      return "plain";
    case holder::contract::KeyphraseRequestFormat::Markdown:
      return "markdown";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::KeyphraseRequestFormat decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "plain") return holder::contract::KeyphraseRequestFormat::Plain;
    if (text == "markdown") return holder::contract::KeyphraseRequestFormat::Markdown;
    throw std::invalid_argument("must be one of plain, markdown");
  }
};

template <> struct codec<holder::contract::NewStorageLocationProvider> {
  static json encode(holder::contract::NewStorageLocationProvider value) {
    switch (value) {
    case holder::contract::NewStorageLocationProvider::LocalDirectory:
      return "local_directory";
    case holder::contract::NewStorageLocationProvider::S3Compatible:
      return "s3_compatible";
    case holder::contract::NewStorageLocationProvider::GoogleDrive:
      return "google-drive";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewStorageLocationProvider decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "local_directory")
      return holder::contract::NewStorageLocationProvider::LocalDirectory;
    if (text == "s3_compatible") return holder::contract::NewStorageLocationProvider::S3Compatible;
    if (text == "google-drive") return holder::contract::NewStorageLocationProvider::GoogleDrive;
    throw std::invalid_argument("must be one of local_directory, s3_compatible, google-drive");
  }
};

template <> struct codec<holder::contract::CardReferenceResolveRequestScope> {
  static json encode(holder::contract::CardReferenceResolveRequestScope value) {
    switch (value) {
    case holder::contract::CardReferenceResolveRequestScope::Live:
      return "live";
    case holder::contract::CardReferenceResolveRequestScope::Trashed:
      return "trashed";
    case holder::contract::CardReferenceResolveRequestScope::Either:
      return "either";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CardReferenceResolveRequestScope decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "live") return holder::contract::CardReferenceResolveRequestScope::Live;
    if (text == "trashed") return holder::contract::CardReferenceResolveRequestScope::Trashed;
    if (text == "either") return holder::contract::CardReferenceResolveRequestScope::Either;
    throw std::invalid_argument("must be one of live, trashed, either");
  }
};

template <> struct codec<holder::contract::CardReferenceCandidatesRequestMatchKind> {
  static json encode(holder::contract::CardReferenceCandidatesRequestMatchKind value) {
    switch (value) {
    case holder::contract::CardReferenceCandidatesRequestMatchKind::IdPrefix:
      return "id_prefix";
    case holder::contract::CardReferenceCandidatesRequestMatchKind::ExactTitle:
      return "exact_title";
    case holder::contract::CardReferenceCandidatesRequestMatchKind::TitleIgnoringCase:
      return "title_ignoring_case";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CardReferenceCandidatesRequestMatchKind decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "id_prefix")
      return holder::contract::CardReferenceCandidatesRequestMatchKind::IdPrefix;
    if (text == "exact_title")
      return holder::contract::CardReferenceCandidatesRequestMatchKind::ExactTitle;
    if (text == "title_ignoring_case")
      return holder::contract::CardReferenceCandidatesRequestMatchKind::TitleIgnoringCase;
    throw std::invalid_argument("must be one of id_prefix, exact_title, title_ignoring_case");
  }
};

template <> struct codec<holder::contract::NewCardCardType> {
  static json encode(holder::contract::NewCardCardType value) {
    switch (value) {
    case holder::contract::NewCardCardType::Plain:
      return "plain";
    case holder::contract::NewCardCardType::Script:
      return "script";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewCardCardType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "plain") return holder::contract::NewCardCardType::Plain;
    if (text == "script") return holder::contract::NewCardCardType::Script;
    throw std::invalid_argument("must be one of plain, script");
  }
};

template <> struct codec<holder::contract::CardMoveIntent> {
  static json encode(holder::contract::CardMoveIntent value) {
    switch (value) {
    case holder::contract::CardMoveIntent::Into:
      return "into";
    case holder::contract::CardMoveIntent::Before:
      return "before";
    case holder::contract::CardMoveIntent::After:
      return "after";
    case holder::contract::CardMoveIntent::Left:
      return "left";
    case holder::contract::CardMoveIntent::Right:
      return "right";
    case holder::contract::CardMoveIntent::ToStart:
      return "to_start";
    case holder::contract::CardMoveIntent::ToEnd:
      return "to_end";
    case holder::contract::CardMoveIntent::UpLevel:
      return "up_level";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::CardMoveIntent decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "into") return holder::contract::CardMoveIntent::Into;
    if (text == "before") return holder::contract::CardMoveIntent::Before;
    if (text == "after") return holder::contract::CardMoveIntent::After;
    if (text == "left") return holder::contract::CardMoveIntent::Left;
    if (text == "right") return holder::contract::CardMoveIntent::Right;
    if (text == "to_start") return holder::contract::CardMoveIntent::ToStart;
    if (text == "to_end") return holder::contract::CardMoveIntent::ToEnd;
    if (text == "up_level") return holder::contract::CardMoveIntent::UpLevel;
    throw std::invalid_argument(
        "must be one of into, before, after, left, right, to_start, to_end, up_level"
    );
  }
};

template <> struct codec<holder::contract::NewLinkTargetType> {
  static json encode(holder::contract::NewLinkTargetType value) {
    switch (value) {
    case holder::contract::NewLinkTargetType::Card:
      return "card";
    case holder::contract::NewLinkTargetType::AiMessage:
      return "ai_message";
    case holder::contract::NewLinkTargetType::AiThread:
      return "ai_thread";
    case holder::contract::NewLinkTargetType::Resource:
      return "resource";
    case holder::contract::NewLinkTargetType::Identity:
      return "identity";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewLinkTargetType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::NewLinkTargetType::Card;
    if (text == "ai_message") return holder::contract::NewLinkTargetType::AiMessage;
    if (text == "ai_thread") return holder::contract::NewLinkTargetType::AiThread;
    if (text == "resource") return holder::contract::NewLinkTargetType::Resource;
    if (text == "identity") return holder::contract::NewLinkTargetType::Identity;
    throw std::invalid_argument("must be one of card, ai_message, ai_thread, resource, identity");
  }
};

template <> struct codec<holder::contract::NewProjectPrivacyMode> {
  static json encode(holder::contract::NewProjectPrivacyMode value) {
    switch (value) {
    case holder::contract::NewProjectPrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::NewProjectPrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewProjectPrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git") return holder::contract::NewProjectPrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::NewProjectPrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::NewProjectIdScheme> {
  static json encode(holder::contract::NewProjectIdScheme value) {
    switch (value) {
    case holder::contract::NewProjectIdScheme::Uuid7:
      return "uuid7";
    case holder::contract::NewProjectIdScheme::Uuid4:
      return "uuid4";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewProjectIdScheme decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "uuid7") return holder::contract::NewProjectIdScheme::Uuid7;
    if (text == "uuid4") return holder::contract::NewProjectIdScheme::Uuid4;
    throw std::invalid_argument("must be one of uuid7, uuid4");
  }
};

template <> struct codec<holder::contract::RecoverySnapshotRestorePrivacyMode> {
  static json encode(holder::contract::RecoverySnapshotRestorePrivacyMode value) {
    switch (value) {
    case holder::contract::RecoverySnapshotRestorePrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::RecoverySnapshotRestorePrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoverySnapshotRestorePrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git")
      return holder::contract::RecoverySnapshotRestorePrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::RecoverySnapshotRestorePrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::BackupRestorePrivacyMode> {
  static json encode(holder::contract::BackupRestorePrivacyMode value) {
    switch (value) {
    case holder::contract::BackupRestorePrivacyMode::EncryptedGit:
      return "encrypted_git";
    case holder::contract::BackupRestorePrivacyMode::Plain:
      return "plain";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::BackupRestorePrivacyMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "encrypted_git") return holder::contract::BackupRestorePrivacyMode::EncryptedGit;
    if (text == "plain") return holder::contract::BackupRestorePrivacyMode::Plain;
    throw std::invalid_argument("must be one of encrypted_git, plain");
  }
};

template <> struct codec<holder::contract::RecoveryTokenExportRequestPurpose> {
  static json encode(holder::contract::RecoveryTokenExportRequestPurpose value) {
    switch (value) {
    case holder::contract::RecoveryTokenExportRequestPurpose::Share:
      return "share";
    case holder::contract::RecoveryTokenExportRequestPurpose::Recover:
      return "recover";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::RecoveryTokenExportRequestPurpose decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "share") return holder::contract::RecoveryTokenExportRequestPurpose::Share;
    if (text == "recover") return holder::contract::RecoveryTokenExportRequestPurpose::Recover;
    throw std::invalid_argument("must be one of share, recover");
  }
};

template <> struct codec<holder::contract::ConflictCopyLinkTargetTargetType> {
  static json encode(holder::contract::ConflictCopyLinkTargetTargetType value) {
    switch (value) {
    case holder::contract::ConflictCopyLinkTargetTargetType::Card:
      return "card";
    case holder::contract::ConflictCopyLinkTargetTargetType::AiMessage:
      return "ai_message";
    case holder::contract::ConflictCopyLinkTargetTargetType::AiThread:
      return "ai_thread";
    case holder::contract::ConflictCopyLinkTargetTargetType::Resource:
      return "resource";
    case holder::contract::ConflictCopyLinkTargetTargetType::Identity:
      return "identity";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::ConflictCopyLinkTargetTargetType decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "card") return holder::contract::ConflictCopyLinkTargetTargetType::Card;
    if (text == "ai_message") return holder::contract::ConflictCopyLinkTargetTargetType::AiMessage;
    if (text == "ai_thread") return holder::contract::ConflictCopyLinkTargetTargetType::AiThread;
    if (text == "resource") return holder::contract::ConflictCopyLinkTargetTargetType::Resource;
    if (text == "identity") return holder::contract::ConflictCopyLinkTargetTargetType::Identity;
    throw std::invalid_argument("must be one of card, ai_message, ai_thread, resource, identity");
  }
};

template <> struct codec<holder::contract::MyCommitAuthorChoiceMode> {
  static json encode(holder::contract::MyCommitAuthorChoiceMode value) {
    switch (value) {
    case holder::contract::MyCommitAuthorChoiceMode::Automatic:
      return "automatic";
    case holder::contract::MyCommitAuthorChoiceMode::Anonymous:
      return "anonymous";
    case holder::contract::MyCommitAuthorChoiceMode::Git:
      return "git";
    case holder::contract::MyCommitAuthorChoiceMode::Github:
      return "github";
    case holder::contract::MyCommitAuthorChoiceMode::Custom:
      return "custom";
    case holder::contract::MyCommitAuthorChoiceMode::Pseudonym:
      return "pseudonym";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::MyCommitAuthorChoiceMode decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "automatic") return holder::contract::MyCommitAuthorChoiceMode::Automatic;
    if (text == "anonymous") return holder::contract::MyCommitAuthorChoiceMode::Anonymous;
    if (text == "git") return holder::contract::MyCommitAuthorChoiceMode::Git;
    if (text == "github") return holder::contract::MyCommitAuthorChoiceMode::Github;
    if (text == "custom") return holder::contract::MyCommitAuthorChoiceMode::Custom;
    if (text == "pseudonym") return holder::contract::MyCommitAuthorChoiceMode::Pseudonym;
    throw std::invalid_argument(
        "must be one of automatic, anonymous, git, github, custom, pseudonym"
    );
  }
};

template <> struct codec<holder::contract::GitAuthorReviewAction> {
  static json encode(holder::contract::GitAuthorReviewAction value) {
    switch (value) {
    case holder::contract::GitAuthorReviewAction::Link:
      return "link";
    case holder::contract::GitAuthorReviewAction::Correct:
      return "correct";
    case holder::contract::GitAuthorReviewAction::Withdraw:
      return "withdraw";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::GitAuthorReviewAction decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "link") return holder::contract::GitAuthorReviewAction::Link;
    if (text == "correct") return holder::contract::GitAuthorReviewAction::Correct;
    if (text == "withdraw") return holder::contract::GitAuthorReviewAction::Withdraw;
    throw std::invalid_argument("must be one of link, correct, withdraw");
  }
};

template <> struct codec<holder::contract::IdentityMatchReviewDecision> {
  static json encode(holder::contract::IdentityMatchReviewDecision value) {
    switch (value) {
    case holder::contract::IdentityMatchReviewDecision::Confirm:
      return "confirm";
    case holder::contract::IdentityMatchReviewDecision::Decline:
      return "decline";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::IdentityMatchReviewDecision decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "confirm") return holder::contract::IdentityMatchReviewDecision::Confirm;
    if (text == "decline") return holder::contract::IdentityMatchReviewDecision::Decline;
    throw std::invalid_argument("must be one of confirm, decline");
  }
};

template <> struct codec<holder::contract::NewResourceAttributionRole> {
  static json encode(holder::contract::NewResourceAttributionRole value) {
    switch (value) {
    case holder::contract::NewResourceAttributionRole::Creator:
      return "creator";
    case holder::contract::NewResourceAttributionRole::Sender:
      return "sender";
    case holder::contract::NewResourceAttributionRole::Recipient:
      return "recipient";
    case holder::contract::NewResourceAttributionRole::DepictedPerson:
      return "depicted_person";
    }
    throw std::invalid_argument("is not a known value");
  }
  static holder::contract::NewResourceAttributionRole decode(const json& value) {
    if (!value.is_string()) throw std::invalid_argument("must be a string");
    const auto& text = value.get_ref<const std::string&>();
    if (text == "creator") return holder::contract::NewResourceAttributionRole::Creator;
    if (text == "sender") return holder::contract::NewResourceAttributionRole::Sender;
    if (text == "recipient") return holder::contract::NewResourceAttributionRole::Recipient;
    if (text == "depicted_person")
      return holder::contract::NewResourceAttributionRole::DepictedPerson;
    throw std::invalid_argument("must be one of creator, sender, recipient, depicted_person");
  }
};

template <> struct codec<holder::contract::CoreVersion> {
  static json encode(const holder::contract::CoreVersion& value);
  static holder::contract::CoreVersion decode(const json& value);
};
template <> struct codec<holder::contract::DatabaseRebuildReport> {
  static json encode(const holder::contract::DatabaseRebuildReport& value);
  static holder::contract::DatabaseRebuildReport decode(const json& value);
};
template <> struct codec<holder::contract::Plan> {
  static json encode(const holder::contract::Plan& value);
  static holder::contract::Plan decode(const json& value);
};
template <> struct codec<holder::contract::Token> {
  static json encode(const holder::contract::Token& value);
  static holder::contract::Token decode(const json& value);
};
template <> struct codec<holder::contract::Span> {
  static json encode(const holder::contract::Span& value);
  static holder::contract::Span decode(const json& value);
};
template <> struct codec<holder::contract::Tokenization> {
  static json encode(const holder::contract::Tokenization& value);
  static holder::contract::Tokenization decode(const json& value);
};
template <> struct codec<holder::contract::Segmentation> {
  static json encode(const holder::contract::Segmentation& value);
  static holder::contract::Segmentation decode(const json& value);
};
template <> struct codec<holder::contract::MergedText> {
  static json encode(const holder::contract::MergedText& value);
  static holder::contract::MergedText decode(const json& value);
};
template <> struct codec<holder::contract::Keyphrase> {
  static json encode(const holder::contract::Keyphrase& value);
  static holder::contract::Keyphrase decode(const json& value);
};
template <> struct codec<holder::contract::Keyphrases> {
  static json encode(const holder::contract::Keyphrases& value);
  static holder::contract::Keyphrases decode(const json& value);
};
template <> struct codec<holder::contract::ProjectStorageLocation> {
  static json encode(const holder::contract::ProjectStorageLocation& value);
  static holder::contract::ProjectStorageLocation decode(const json& value);
};
template <> struct codec<holder::contract::StorageLocationList> {
  static json encode(const holder::contract::StorageLocationList& value);
  static holder::contract::StorageLocationList decode(const json& value);
};
template <> struct codec<holder::contract::LocationDeleteResult> {
  static json encode(const holder::contract::LocationDeleteResult& value);
  static holder::contract::LocationDeleteResult decode(const json& value);
};
template <> struct codec<holder::contract::TagOccurrence> {
  static json encode(const holder::contract::TagOccurrence& value);
  static holder::contract::TagOccurrence decode(const json& value);
};
template <> struct codec<holder::contract::CardPrompt> {
  static json encode(const holder::contract::CardPrompt& value);
  static holder::contract::CardPrompt decode(const json& value);
};
template <> struct codec<holder::contract::Card> {
  static json encode(const holder::contract::Card& value);
  static holder::contract::Card decode(const json& value);
};
template <> struct codec<holder::contract::CardMetadata> {
  static json encode(const holder::contract::CardMetadata& value);
  static holder::contract::CardMetadata decode(const json& value);
};
template <> struct codec<holder::contract::CardBreadcrumb> {
  static json encode(const holder::contract::CardBreadcrumb& value);
  static holder::contract::CardBreadcrumb decode(const json& value);
};
template <> struct codec<holder::contract::CardSummary> {
  static json encode(const holder::contract::CardSummary& value);
  static holder::contract::CardSummary decode(const json& value);
};
template <> struct codec<holder::contract::CardNeighbours> {
  static json encode(const holder::contract::CardNeighbours& value);
  static holder::contract::CardNeighbours decode(const json& value);
};
template <> struct codec<holder::contract::CardReferenceCandidate> {
  static json encode(const holder::contract::CardReferenceCandidate& value);
  static holder::contract::CardReferenceCandidate decode(const json& value);
};
template <> struct codec<holder::contract::CardReferenceResolveData> {
  static json encode(const holder::contract::CardReferenceResolveData& value);
  static holder::contract::CardReferenceResolveData decode(const json& value);
};
template <> struct codec<holder::contract::CardReferenceCandidatePage> {
  static json encode(const holder::contract::CardReferenceCandidatePage& value);
  static holder::contract::CardReferenceCandidatePage decode(const json& value);
};
template <> struct codec<holder::contract::CardListItem> {
  static json encode(const holder::contract::CardListItem& value);
  static holder::contract::CardListItem decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::CardListItem>> {
  static json encode(const holder::contract::Page<holder::contract::CardListItem>& value);
  static holder::contract::Page<holder::contract::CardListItem> decode(const json& value);
};
template <> struct codec<holder::contract::KeptCardVersions> {
  static json encode(const holder::contract::KeptCardVersions& value);
  static holder::contract::KeptCardVersions decode(const json& value);
};
template <> struct codec<holder::contract::MovedCard> {
  static json encode(const holder::contract::MovedCard& value);
  static holder::contract::MovedCard decode(const json& value);
};
template <> struct codec<holder::contract::CardsMoved> {
  static json encode(const holder::contract::CardsMoved& value);
  static holder::contract::CardsMoved decode(const json& value);
};
template <> struct codec<holder::contract::TagCount> {
  static json encode(const holder::contract::TagCount& value);
  static holder::contract::TagCount decode(const json& value);
};
template <> struct codec<holder::contract::LinkKindLabels> {
  static json encode(const holder::contract::LinkKindLabels& value);
  static holder::contract::LinkKindLabels decode(const json& value);
};
template <> struct codec<holder::contract::Link> {
  static json encode(const holder::contract::Link& value);
  static holder::contract::Link decode(const json& value);
};
template <> struct codec<holder::contract::MilestoneDate> {
  static json encode(const holder::contract::MilestoneDate& value);
  static holder::contract::MilestoneDate decode(const json& value);
};
template <> struct codec<holder::contract::MilestonePerson> {
  static json encode(const holder::contract::MilestonePerson& value);
  static holder::contract::MilestonePerson decode(const json& value);
};
template <> struct codec<holder::contract::MilestoneResolution> {
  static json encode(const holder::contract::MilestoneResolution& value);
  static holder::contract::MilestoneResolution decode(const json& value);
};
template <> struct codec<holder::contract::Milestone> {
  static json encode(const holder::contract::Milestone& value);
  static holder::contract::Milestone decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::Milestone>> {
  static json encode(const holder::contract::Page<holder::contract::Milestone>& value);
  static holder::contract::Page<holder::contract::Milestone> decode(const json& value);
};
template <> struct codec<holder::contract::CalendarMilestone> {
  static json encode(const holder::contract::CalendarMilestone& value);
  static holder::contract::CalendarMilestone decode(const json& value);
};
template <> struct codec<holder::contract::Calendar> {
  static json encode(const holder::contract::Calendar& value);
  static holder::contract::Calendar decode(const json& value);
};
template <> struct codec<holder::contract::AssetImport> {
  static json encode(const holder::contract::AssetImport& value);
  static holder::contract::AssetImport decode(const json& value);
};
template <> struct codec<holder::contract::AssetFile> {
  static json encode(const holder::contract::AssetFile& value);
  static holder::contract::AssetFile decode(const json& value);
};
template <> struct codec<holder::contract::AssetPlacement> {
  static json encode(const holder::contract::AssetPlacement& value);
  static holder::contract::AssetPlacement decode(const json& value);
};
template <> struct codec<holder::contract::ResourceAsset> {
  static json encode(const holder::contract::ResourceAsset& value);
  static holder::contract::ResourceAsset decode(const json& value);
};
template <> struct codec<holder::contract::Resource> {
  static json encode(const holder::contract::Resource& value);
  static holder::contract::Resource decode(const json& value);
};
template <> struct codec<holder::contract::DocumentRevision> {
  static json encode(const holder::contract::DocumentRevision& value);
  static holder::contract::DocumentRevision decode(const json& value);
};
template <> struct codec<holder::contract::TranslationPage> {
  static json encode(const holder::contract::TranslationPage& value);
  static holder::contract::TranslationPage decode(const json& value);
};
template <> struct codec<holder::contract::TranslationProvenance> {
  static json encode(const holder::contract::TranslationProvenance& value);
  static holder::contract::TranslationProvenance decode(const json& value);
};
template <> struct codec<holder::contract::Translation> {
  static json encode(const holder::contract::Translation& value);
  static holder::contract::Translation decode(const json& value);
};
template <> struct codec<holder::contract::TranslationReference> {
  static json encode(const holder::contract::TranslationReference& value);
  static holder::contract::TranslationReference decode(const json& value);
};
template <> struct codec<holder::contract::ExtractionSaveResult> {
  static json encode(const holder::contract::ExtractionSaveResult& value);
  static holder::contract::ExtractionSaveResult decode(const json& value);
};
template <> struct codec<holder::contract::OcrPage> {
  static json encode(const holder::contract::OcrPage& value);
  static holder::contract::OcrPage decode(const json& value);
};
template <> struct codec<holder::contract::DeferredPdfOcr> {
  static json encode(const holder::contract::DeferredPdfOcr& value);
  static holder::contract::DeferredPdfOcr decode(const json& value);
};
template <> struct codec<holder::contract::ExtractionPage> {
  static json encode(const holder::contract::ExtractionPage& value);
  static holder::contract::ExtractionPage decode(const json& value);
};
template <> struct codec<holder::contract::PinnedExtraction> {
  static json encode(const holder::contract::PinnedExtraction& value);
  static holder::contract::PinnedExtraction decode(const json& value);
};
template <> struct codec<holder::contract::AutomaticTranslationSource> {
  static json encode(const holder::contract::AutomaticTranslationSource& value);
  static holder::contract::AutomaticTranslationSource decode(const json& value);
};
template <> struct codec<holder::contract::AutomaticTranslationSave> {
  static json encode(const holder::contract::AutomaticTranslationSave& value);
  static holder::contract::AutomaticTranslationSave decode(const json& value);
};
template <> struct codec<holder::contract::AttachmentTranslation> {
  static json encode(const holder::contract::AttachmentTranslation& value);
  static holder::contract::AttachmentTranslation decode(const json& value);
};
template <> struct codec<holder::contract::AttachmentSummary> {
  static json encode(const holder::contract::AttachmentSummary& value);
  static holder::contract::AttachmentSummary decode(const json& value);
};
template <> struct codec<holder::contract::ExtractionSource> {
  static json encode(const holder::contract::ExtractionSource& value);
  static holder::contract::ExtractionSource decode(const json& value);
};
template <> struct codec<holder::contract::ExtractionProvenance> {
  static json encode(const holder::contract::ExtractionProvenance& value);
  static holder::contract::ExtractionProvenance decode(const json& value);
};
template <> struct codec<holder::contract::DocumentTitle> {
  static json encode(const holder::contract::DocumentTitle& value);
  static holder::contract::DocumentTitle decode(const json& value);
};
template <> struct codec<holder::contract::Extraction> {
  static json encode(const holder::contract::Extraction& value);
  static holder::contract::Extraction decode(const json& value);
};
template <> struct codec<holder::contract::OcrProvenance> {
  static json encode(const holder::contract::OcrProvenance& value);
  static holder::contract::OcrProvenance decode(const json& value);
};
template <> struct codec<holder::contract::Project> {
  static json encode(const holder::contract::Project& value);
  static holder::contract::Project decode(const json& value);
};
template <> struct codec<holder::contract::HomeProject> {
  static json encode(const holder::contract::HomeProject& value);
  static holder::contract::HomeProject decode(const json& value);
};
template <> struct codec<holder::contract::ProjectListItem> {
  static json encode(const holder::contract::ProjectListItem& value);
  static holder::contract::ProjectListItem decode(const json& value);
};
template <> struct codec<holder::contract::ProjectCardActivity> {
  static json encode(const holder::contract::ProjectCardActivity& value);
  static holder::contract::ProjectCardActivity decode(const json& value);
};
template <> struct codec<holder::contract::MissingProject> {
  static json encode(const holder::contract::MissingProject& value);
  static holder::contract::MissingProject decode(const json& value);
};
template <> struct codec<holder::contract::ProjectSettings> {
  static json encode(const holder::contract::ProjectSettings& value);
  static holder::contract::ProjectSettings decode(const json& value);
};
template <> struct codec<holder::contract::ProjectDevice> {
  static json encode(const holder::contract::ProjectDevice& value);
  static holder::contract::ProjectDevice decode(const json& value);
};
template <> struct codec<holder::contract::EncryptionSafetyCheck> {
  static json encode(const holder::contract::EncryptionSafetyCheck& value);
  static holder::contract::EncryptionSafetyCheck decode(const json& value);
};
template <> struct codec<holder::contract::ProjectEncryptionCheck> {
  static json encode(const holder::contract::ProjectEncryptionCheck& value);
  static holder::contract::ProjectEncryptionCheck decode(const json& value);
};
template <> struct codec<holder::contract::HierarchyRepairMove> {
  static json encode(const holder::contract::HierarchyRepairMove& value);
  static holder::contract::HierarchyRepairMove decode(const json& value);
};
template <> struct codec<holder::contract::HierarchyRepair> {
  static json encode(const holder::contract::HierarchyRepair& value);
  static holder::contract::HierarchyRepair decode(const json& value);
};
template <> struct codec<holder::contract::RebuildResult> {
  static json encode(const holder::contract::RebuildResult& value);
  static holder::contract::RebuildResult decode(const json& value);
};
template <> struct codec<holder::contract::ReindexResult> {
  static json encode(const holder::contract::ReindexResult& value);
  static holder::contract::ReindexResult decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotLink> {
  static json encode(const holder::contract::RecoverySnapshotLink& value);
  static holder::contract::RecoverySnapshotLink decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotMilestone> {
  static json encode(const holder::contract::RecoverySnapshotMilestone& value);
  static holder::contract::RecoverySnapshotMilestone decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotPlacement> {
  static json encode(const holder::contract::RecoverySnapshotPlacement& value);
  static holder::contract::RecoverySnapshotPlacement decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotAsset> {
  static json encode(const holder::contract::RecoverySnapshotAsset& value);
  static holder::contract::RecoverySnapshotAsset decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotResource> {
  static json encode(const holder::contract::RecoverySnapshotResource& value);
  static holder::contract::RecoverySnapshotResource decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotLocation> {
  static json encode(const holder::contract::RecoverySnapshotLocation& value);
  static holder::contract::RecoverySnapshotLocation decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotCard> {
  static json encode(const holder::contract::RecoverySnapshotCard& value);
  static holder::contract::RecoverySnapshotCard decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotPage> {
  static json encode(const holder::contract::RecoverySnapshotPage& value);
  static holder::contract::RecoverySnapshotPage decode(const json& value);
};
template <> struct codec<holder::contract::RestoredBackup> {
  static json encode(const holder::contract::RestoredBackup& value);
  static holder::contract::RestoredBackup decode(const json& value);
};
template <> struct codec<holder::contract::GeneratedPassword> {
  static json encode(const holder::contract::GeneratedPassword& value);
  static holder::contract::GeneratedPassword decode(const json& value);
};
template <> struct codec<holder::contract::ProjectRecoveryTokenExportResult> {
  static json encode(const holder::contract::ProjectRecoveryTokenExportResult& value);
  static holder::contract::ProjectRecoveryTokenExportResult decode(const json& value);
};
template <> struct codec<holder::contract::ProjectRecoveryTokenImportResult> {
  static json encode(const holder::contract::ProjectRecoveryTokenImportResult& value);
  static holder::contract::ProjectRecoveryTokenImportResult decode(const json& value);
};
template <> struct codec<holder::contract::RecoveryTokenGlobalImportResult> {
  static json encode(const holder::contract::RecoveryTokenGlobalImportResult& value);
  static holder::contract::RecoveryTokenGlobalImportResult decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequest> {
  static json encode(const holder::contract::DeviceRequest& value);
  static holder::contract::DeviceRequest decode(const json& value);
};
template <> struct codec<holder::contract::HolderMessageSummary> {
  static json encode(const holder::contract::HolderMessageSummary& value);
  static holder::contract::HolderMessageSummary decode(const json& value);
};
template <> struct codec<holder::contract::HolderMessageFile> {
  static json encode(const holder::contract::HolderMessageFile& value);
  static holder::contract::HolderMessageFile decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestReading> {
  static json encode(const holder::contract::DeviceRequestReading& value);
  static holder::contract::DeviceRequestReading decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestIssueText> {
  static json encode(const holder::contract::DeviceRequestIssueText& value);
  static holder::contract::DeviceRequestIssueText decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestVerdict> {
  static json encode(const holder::contract::DeviceRequestVerdict& value);
  static holder::contract::DeviceRequestVerdict decode(const json& value);
};
template <> struct codec<holder::contract::PushPermission> {
  static json encode(const holder::contract::PushPermission& value);
  static holder::contract::PushPermission decode(const json& value);
};
template <> struct codec<holder::contract::DeviceKeyDescription> {
  static json encode(const holder::contract::DeviceKeyDescription& value);
  static holder::contract::DeviceKeyDescription decode(const json& value);
};
template <> struct codec<holder::contract::DeviceKeyOwner> {
  static json encode(const holder::contract::DeviceKeyOwner& value);
  static holder::contract::DeviceKeyOwner decode(const json& value);
};
template <> struct codec<holder::contract::PullClash> {
  static json encode(const holder::contract::PullClash& value);
  static holder::contract::PullClash decode(const json& value);
};
template <> struct codec<holder::contract::LastPullChanges> {
  static json encode(const holder::contract::LastPullChanges& value);
  static holder::contract::LastPullChanges decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopy> {
  static json encode(const holder::contract::ConflictCopy& value);
  static holder::contract::ConflictCopy decode(const json& value);
};
template <> struct codec<holder::contract::SyncState> {
  static json encode(const holder::contract::SyncState& value);
  static holder::contract::SyncState decode(const json& value);
};
template <> struct codec<holder::contract::ConflictChangedLine> {
  static json encode(const holder::contract::ConflictChangedLine& value);
  static holder::contract::ConflictChangedLine decode(const json& value);
};
template <> struct codec<holder::contract::ConflictComparison> {
  static json encode(const holder::contract::ConflictComparison& value);
  static holder::contract::ConflictComparison decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyCleanupReview> {
  static json encode(const holder::contract::ConflictCopyCleanupReview& value);
  static holder::contract::ConflictCopyCleanupReview decode(const json& value);
};
template <> struct codec<holder::contract::ConflictResolutionResult> {
  static json encode(const holder::contract::ConflictResolutionResult& value);
  static holder::contract::ConflictResolutionResult decode(const json& value);
};
template <> struct codec<holder::contract::PullChanges> {
  static json encode(const holder::contract::PullChanges& value);
  static holder::contract::PullChanges decode(const json& value);
};
template <> struct codec<holder::contract::PullPhase> {
  static json encode(const holder::contract::PullPhase& value);
  static holder::contract::PullPhase decode(const json& value);
};
template <> struct codec<holder::contract::PushPhase> {
  static json encode(const holder::contract::PushPhase& value);
  static holder::contract::PushPhase decode(const json& value);
};
template <> struct codec<holder::contract::SyncResult> {
  static json encode(const holder::contract::SyncResult& value);
  static holder::contract::SyncResult decode(const json& value);
};
template <> struct codec<holder::contract::DueSyncResult> {
  static json encode(const holder::contract::DueSyncResult& value);
  static holder::contract::DueSyncResult decode(const json& value);
};
template <> struct codec<holder::contract::ClearedGitLocks> {
  static json encode(const holder::contract::ClearedGitLocks& value);
  static holder::contract::ClearedGitLocks decode(const json& value);
};
template <> struct codec<holder::contract::GitServerKey> {
  static json encode(const holder::contract::GitServerKey& value);
  static holder::contract::GitServerKey decode(const json& value);
};
template <> struct codec<holder::contract::RemoteTestResult> {
  static json encode(const holder::contract::RemoteTestResult& value);
  static holder::contract::RemoteTestResult decode(const json& value);
};
template <> struct codec<holder::contract::HistoryAttribution> {
  static json encode(const holder::contract::HistoryAttribution& value);
  static holder::contract::HistoryAttribution decode(const json& value);
};
template <> struct codec<holder::contract::HistoryAuthor> {
  static json encode(const holder::contract::HistoryAuthor& value);
  static holder::contract::HistoryAuthor decode(const json& value);
};
template <> struct codec<holder::contract::HistoryAffectedPath> {
  static json encode(const holder::contract::HistoryAffectedPath& value);
  static holder::contract::HistoryAffectedPath decode(const json& value);
};
template <> struct codec<holder::contract::HistoryAffectedObject> {
  static json encode(const holder::contract::HistoryAffectedObject& value);
  static holder::contract::HistoryAffectedObject decode(const json& value);
};
template <> struct codec<holder::contract::ProjectActivity> {
  static json encode(const holder::contract::ProjectActivity& value);
  static holder::contract::ProjectActivity decode(const json& value);
};
template <> struct codec<holder::contract::ProjectHistoryPage> {
  static json encode(const holder::contract::ProjectHistoryPage& value);
  static holder::contract::ProjectHistoryPage decode(const json& value);
};
template <> struct codec<holder::contract::CardHistorySave> {
  static json encode(const holder::contract::CardHistorySave& value);
  static holder::contract::CardHistorySave decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryEntry> {
  static json encode(const holder::contract::CardHistoryEntry& value);
  static holder::contract::CardHistoryEntry decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryPage> {
  static json encode(const holder::contract::CardHistoryPage& value);
  static holder::contract::CardHistoryPage decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryVersion> {
  static json encode(const holder::contract::CardHistoryVersion& value);
  static holder::contract::CardHistoryVersion decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryDiffLine> {
  static json encode(const holder::contract::CardHistoryDiffLine& value);
  static holder::contract::CardHistoryDiffLine decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryComparison> {
  static json encode(const holder::contract::CardHistoryComparison& value);
  static holder::contract::CardHistoryComparison decode(const json& value);
};
template <> struct codec<holder::contract::CardHistorySnapshot> {
  static json encode(const holder::contract::CardHistorySnapshot& value);
  static holder::contract::CardHistorySnapshot decode(const json& value);
};
template <> struct codec<holder::contract::CardHistoryRestoreResult> {
  static json encode(const holder::contract::CardHistoryRestoreResult& value);
  static holder::contract::CardHistoryRestoreResult decode(const json& value);
};
template <> struct codec<holder::contract::ResourceHistoryRevision> {
  static json encode(const holder::contract::ResourceHistoryRevision& value);
  static holder::contract::ResourceHistoryRevision decode(const json& value);
};
template <> struct codec<holder::contract::ResourceHistoryPage> {
  static json encode(const holder::contract::ResourceHistoryPage& value);
  static holder::contract::ResourceHistoryPage decode(const json& value);
};
template <> struct codec<holder::contract::ResourceHistoryMetadata> {
  static json encode(const holder::contract::ResourceHistoryMetadata& value);
  static holder::contract::ResourceHistoryMetadata decode(const json& value);
};
template <> struct codec<holder::contract::ResourceHistorySnapshot> {
  static json encode(const holder::contract::ResourceHistorySnapshot& value);
  static holder::contract::ResourceHistorySnapshot decode(const json& value);
};
template <> struct codec<holder::contract::ResourceHistoryRestoreResult> {
  static json encode(const holder::contract::ResourceHistoryRestoreResult& value);
  static holder::contract::ResourceHistoryRestoreResult decode(const json& value);
};
template <> struct codec<holder::contract::MyIdentity> {
  static json encode(const holder::contract::MyIdentity& value);
  static holder::contract::MyIdentity decode(const json& value);
};
template <> struct codec<holder::contract::MyCommitAuthor> {
  static json encode(const holder::contract::MyCommitAuthor& value);
  static holder::contract::MyCommitAuthor decode(const json& value);
};
template <> struct codec<holder::contract::Identity> {
  static json encode(const holder::contract::Identity& value);
  static holder::contract::Identity decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::Identity>> {
  static json encode(const holder::contract::Page<holder::contract::Identity>& value);
  static holder::contract::Page<holder::contract::Identity> decode(const json& value);
};
template <> struct codec<holder::contract::IdentityNameMatch> {
  static json encode(const holder::contract::IdentityNameMatch& value);
  static holder::contract::IdentityNameMatch decode(const json& value);
};
template <> struct codec<holder::contract::IdentityCardMatch> {
  static json encode(const holder::contract::IdentityCardMatch& value);
  static holder::contract::IdentityCardMatch decode(const json& value);
};
template <> struct codec<holder::contract::IdentitySearchHit> {
  static json encode(const holder::contract::IdentitySearchHit& value);
  static holder::contract::IdentitySearchHit decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::IdentitySearchHit>> {
  static json encode(const holder::contract::Page<holder::contract::IdentitySearchHit>& value);
  static holder::contract::Page<holder::contract::IdentitySearchHit> decode(const json& value);
};
template <> struct codec<holder::contract::BriefingCard> {
  static json encode(const holder::contract::BriefingCard& value);
  static holder::contract::BriefingCard decode(const json& value);
};
template <> struct codec<holder::contract::BriefingResource> {
  static json encode(const holder::contract::BriefingResource& value);
  static holder::contract::BriefingResource decode(const json& value);
};
template <> struct codec<holder::contract::IdentityBriefing> {
  static json encode(const holder::contract::IdentityBriefing& value);
  static holder::contract::IdentityBriefing decode(const json& value);
};
template <> struct codec<holder::contract::ClaimReference> {
  static json encode(const holder::contract::ClaimReference& value);
  static holder::contract::ClaimReference decode(const json& value);
};
template <> struct codec<holder::contract::ClaimText> {
  static json encode(const holder::contract::ClaimText& value);
  static holder::contract::ClaimText decode(const json& value);
};
template <> struct codec<holder::contract::ClaimAccount> {
  static json encode(const holder::contract::ClaimAccount& value);
  static holder::contract::ClaimAccount decode(const json& value);
};
template <> struct codec<holder::contract::ClaimRelationship> {
  static json encode(const holder::contract::ClaimRelationship& value);
  static holder::contract::ClaimRelationship decode(const json& value);
};
template <> struct codec<holder::contract::ClaimFrom> {
  static json encode(const holder::contract::ClaimFrom& value);
  static holder::contract::ClaimFrom decode(const json& value);
};
template <> struct codec<holder::contract::ClaimUntil> {
  static json encode(const holder::contract::ClaimUntil& value);
  static holder::contract::ClaimUntil decode(const json& value);
};
template <> struct codec<holder::contract::Claim> {
  static json encode(const holder::contract::Claim& value);
  static holder::contract::Claim decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::Claim>> {
  static json encode(const holder::contract::Page<holder::contract::Claim>& value);
  static holder::contract::Page<holder::contract::Claim> decode(const json& value);
};
template <> struct codec<holder::contract::GitAuthorObservation> {
  static json encode(const holder::contract::GitAuthorObservation& value);
  static holder::contract::GitAuthorObservation decode(const json& value);
};
template <> struct codec<holder::contract::Page<holder::contract::GitAuthorObservation>> {
  static json encode(const holder::contract::Page<holder::contract::GitAuthorObservation>& value);
  static holder::contract::Page<holder::contract::GitAuthorObservation> decode(const json& value);
};
template <> struct codec<holder::contract::GitContributorAuthor> {
  static json encode(const holder::contract::GitContributorAuthor& value);
  static holder::contract::GitContributorAuthor decode(const json& value);
};
template <> struct codec<holder::contract::GitContributor> {
  static json encode(const holder::contract::GitContributor& value);
  static holder::contract::GitContributor decode(const json& value);
};
template <> struct codec<holder::contract::GitContributorPage> {
  static json encode(const holder::contract::GitContributorPage& value);
  static holder::contract::GitContributorPage decode(const json& value);
};
template <> struct codec<holder::contract::GitAuthorReviewResult> {
  static json encode(const holder::contract::GitAuthorReviewResult& value);
  static holder::contract::GitAuthorReviewResult decode(const json& value);
};
template <> struct codec<holder::contract::GitAuthorResolution> {
  static json encode(const holder::contract::GitAuthorResolution& value);
  static holder::contract::GitAuthorResolution decode(const json& value);
};
template <> struct codec<holder::contract::IdentityMatch> {
  static json encode(const holder::contract::IdentityMatch& value);
  static holder::contract::IdentityMatch decode(const json& value);
};
template <> struct codec<holder::contract::IdentityGroup> {
  static json encode(const holder::contract::IdentityGroup& value);
  static holder::contract::IdentityGroup decode(const json& value);
};
template <> struct codec<holder::contract::TrashItem> {
  static json encode(const holder::contract::TrashItem& value);
  static holder::contract::TrashItem decode(const json& value);
};
template <> struct codec<holder::contract::TrashEmptyResult> {
  static json encode(const holder::contract::TrashEmptyResult& value);
  static holder::contract::TrashEmptyResult decode(const json& value);
};
template <> struct codec<holder::contract::TrashDeleteResult> {
  static json encode(const holder::contract::TrashDeleteResult& value);
  static holder::contract::TrashDeleteResult decode(const json& value);
};
template <> struct codec<holder::contract::SearchCard> {
  static json encode(const holder::contract::SearchCard& value);
  static holder::contract::SearchCard decode(const json& value);
};
template <> struct codec<holder::contract::SearchMessage> {
  static json encode(const holder::contract::SearchMessage& value);
  static holder::contract::SearchMessage decode(const json& value);
};
template <> struct codec<holder::contract::SearchResource> {
  static json encode(const holder::contract::SearchResource& value);
  static holder::contract::SearchResource decode(const json& value);
};
template <> struct codec<holder::contract::SearchPdfPage> {
  static json encode(const holder::contract::SearchPdfPage& value);
  static holder::contract::SearchPdfPage decode(const json& value);
};
template <> struct codec<holder::contract::SearchTextRange> {
  static json encode(const holder::contract::SearchTextRange& value);
  static holder::contract::SearchTextRange decode(const json& value);
};
template <> struct codec<holder::contract::SearchPdfMatch> {
  static json encode(const holder::contract::SearchPdfMatch& value);
  static holder::contract::SearchPdfMatch decode(const json& value);
};
template <> struct codec<holder::contract::TermStatistic> {
  static json encode(const holder::contract::TermStatistic& value);
  static holder::contract::TermStatistic decode(const json& value);
};
template <> struct codec<holder::contract::TermStatistics> {
  static json encode(const holder::contract::TermStatistics& value);
  static holder::contract::TermStatistics decode(const json& value);
};
template <> struct codec<holder::contract::CardKeyphrase> {
  static json encode(const holder::contract::CardKeyphrase& value);
  static holder::contract::CardKeyphrase decode(const json& value);
};
template <> struct codec<holder::contract::CardKeyphrases> {
  static json encode(const holder::contract::CardKeyphrases& value);
  static holder::contract::CardKeyphrases decode(const json& value);
};
template <> struct codec<holder::contract::SimilarCard> {
  static json encode(const holder::contract::SimilarCard& value);
  static holder::contract::SimilarCard decode(const json& value);
};
template <> struct codec<holder::contract::SimilarCards> {
  static json encode(const holder::contract::SimilarCards& value);
  static holder::contract::SimilarCards decode(const json& value);
};
template <> struct codec<holder::contract::SuggestedTag> {
  static json encode(const holder::contract::SuggestedTag& value);
  static holder::contract::SuggestedTag decode(const json& value);
};
template <> struct codec<holder::contract::SuggestedLink> {
  static json encode(const holder::contract::SuggestedLink& value);
  static holder::contract::SuggestedLink decode(const json& value);
};
template <> struct codec<holder::contract::CardConnections> {
  static json encode(const holder::contract::CardConnections& value);
  static holder::contract::CardConnections decode(const json& value);
};
template <> struct codec<holder::contract::HomeDevice> {
  static json encode(const holder::contract::HomeDevice& value);
  static holder::contract::HomeDevice decode(const json& value);
};
template <> struct codec<holder::contract::HomeToJoin> {
  static json encode(const holder::contract::HomeToJoin& value);
  static holder::contract::HomeToJoin decode(const json& value);
};
template <> struct codec<holder::contract::HomeJoinProgress> {
  static json encode(const holder::contract::HomeJoinProgress& value);
  static holder::contract::HomeJoinProgress decode(const json& value);
};
template <> struct codec<holder::contract::LanguageSample> {
  static json encode(const holder::contract::LanguageSample& value);
  static holder::contract::LanguageSample decode(const json& value);
};
template <> struct codec<holder::contract::SourceLanguage> {
  static json encode(const holder::contract::SourceLanguage& value);
  static holder::contract::SourceLanguage decode(const json& value);
};
template <> struct codec<holder::contract::OcrConfiguration> {
  static json encode(const holder::contract::OcrConfiguration& value);
  static holder::contract::OcrConfiguration decode(const json& value);
};
template <> struct codec<holder::contract::UsableTitle> {
  static json encode(const holder::contract::UsableTitle& value);
  static holder::contract::UsableTitle decode(const json& value);
};
template <> struct codec<holder::contract::SourceTextAvailable> {
  static json encode(const holder::contract::SourceTextAvailable& value);
  static holder::contract::SourceTextAvailable decode(const json& value);
};
template <> struct codec<holder::contract::ReadyModel> {
  static json encode(const holder::contract::ReadyModel& value);
  static holder::contract::ReadyModel decode(const json& value);
};
template <> struct codec<holder::contract::State> {
  static json encode(const holder::contract::State& value);
  static holder::contract::State decode(const json& value);
};
template <> struct codec<holder::contract::Known> {
  static json encode(const holder::contract::Known& value);
  static holder::contract::Known decode(const json& value);
};
template <> struct codec<holder::contract::Condition> {
  static json encode(const holder::contract::Condition& value);
  static holder::contract::Condition decode(const json& value);
};
template <> struct codec<holder::contract::Goal> {
  static json encode(const holder::contract::Goal& value);
  static holder::contract::Goal decode(const json& value);
};
template <> struct codec<holder::contract::Observe> {
  static json encode(const holder::contract::Observe& value);
  static holder::contract::Observe decode(const json& value);
};
template <> struct codec<holder::contract::Effect> {
  static json encode(const holder::contract::Effect& value);
  static holder::contract::Effect decode(const json& value);
};
template <> struct codec<holder::contract::Action> {
  static json encode(const holder::contract::Action& value);
  static holder::contract::Action decode(const json& value);
};
template <> struct codec<holder::contract::PlanningRequest> {
  static json encode(const holder::contract::PlanningRequest& value);
  static holder::contract::PlanningRequest decode(const json& value);
};
template <> struct codec<holder::contract::TokenizeRequest> {
  static json encode(const holder::contract::TokenizeRequest& value);
  static holder::contract::TokenizeRequest decode(const json& value);
};
template <> struct codec<holder::contract::SegmentRequest> {
  static json encode(const holder::contract::SegmentRequest& value);
  static holder::contract::SegmentRequest decode(const json& value);
};
template <> struct codec<holder::contract::MergeTextRequest> {
  static json encode(const holder::contract::MergeTextRequest& value);
  static holder::contract::MergeTextRequest decode(const json& value);
};
template <> struct codec<holder::contract::KeyphraseRequest> {
  static json encode(const holder::contract::KeyphraseRequest& value);
  static holder::contract::KeyphraseRequest decode(const json& value);
};
template <> struct codec<holder::contract::NewStorageLocation> {
  static json encode(const holder::contract::NewStorageLocation& value);
  static holder::contract::NewStorageLocation decode(const json& value);
};
template <> struct codec<holder::contract::StorageLocationUpdate> {
  static json encode(const holder::contract::StorageLocationUpdate& value);
  static holder::contract::StorageLocationUpdate decode(const json& value);
};
template <> struct codec<holder::contract::CardReferenceResolveRequest> {
  static json encode(const holder::contract::CardReferenceResolveRequest& value);
  static holder::contract::CardReferenceResolveRequest decode(const json& value);
};
template <> struct codec<holder::contract::CardReferenceCandidatesRequest> {
  static json encode(const holder::contract::CardReferenceCandidatesRequest& value);
  static holder::contract::CardReferenceCandidatesRequest decode(const json& value);
};
template <> struct codec<holder::contract::NewCard> {
  static json encode(const holder::contract::NewCard& value);
  static holder::contract::NewCard decode(const json& value);
};
template <> struct codec<holder::contract::CardUpdate> {
  static json encode(const holder::contract::CardUpdate& value);
  static holder::contract::CardUpdate decode(const json& value);
};
template <> struct codec<holder::contract::CardVersionToKeep> {
  static json encode(const holder::contract::CardVersionToKeep& value);
  static holder::contract::CardVersionToKeep decode(const json& value);
};
template <> struct codec<holder::contract::CardMove> {
  static json encode(const holder::contract::CardMove& value);
  static holder::contract::CardMove decode(const json& value);
};
template <> struct codec<holder::contract::CardMoveToProject> {
  static json encode(const holder::contract::CardMoveToProject& value);
  static holder::contract::CardMoveToProject decode(const json& value);
};
template <> struct codec<holder::contract::NewLink> {
  static json encode(const holder::contract::NewLink& value);
  static holder::contract::NewLink decode(const json& value);
};
template <> struct codec<holder::contract::NewMilestone> {
  static json encode(const holder::contract::NewMilestone& value);
  static holder::contract::NewMilestone decode(const json& value);
};
template <> struct codec<holder::contract::MilestoneUpdate> {
  static json encode(const holder::contract::MilestoneUpdate& value);
  static holder::contract::MilestoneUpdate decode(const json& value);
};
template <> struct codec<holder::contract::AssetImportRequest> {
  static json encode(const holder::contract::AssetImportRequest& value);
  static holder::contract::AssetImportRequest decode(const json& value);
};
template <> struct codec<holder::contract::NewResource> {
  static json encode(const holder::contract::NewResource& value);
  static holder::contract::NewResource decode(const json& value);
};
template <> struct codec<holder::contract::ResourceUpdate> {
  static json encode(const holder::contract::ResourceUpdate& value);
  static holder::contract::ResourceUpdate decode(const json& value);
};
template <> struct codec<holder::contract::NewTranslation> {
  static json encode(const holder::contract::NewTranslation& value);
  static holder::contract::NewTranslation decode(const json& value);
};
template <> struct codec<holder::contract::AutomaticExtraction> {
  static json encode(const holder::contract::AutomaticExtraction& value);
  static holder::contract::AutomaticExtraction decode(const json& value);
};
template <> struct codec<holder::contract::NewProject> {
  static json encode(const holder::contract::NewProject& value);
  static holder::contract::NewProject decode(const json& value);
};
template <> struct codec<holder::contract::ProjectUpdate> {
  static json encode(const holder::contract::ProjectUpdate& value);
  static holder::contract::ProjectUpdate decode(const json& value);
};
template <> struct codec<holder::contract::ProjectSettingsUpdate> {
  static json encode(const holder::contract::ProjectSettingsUpdate& value);
  static holder::contract::ProjectSettingsUpdate decode(const json& value);
};
template <> struct codec<holder::contract::HierarchyRepairRequest> {
  static json encode(const holder::contract::HierarchyRepairRequest& value);
  static holder::contract::HierarchyRepairRequest decode(const json& value);
};
template <> struct codec<holder::contract::RebuildRequest> {
  static json encode(const holder::contract::RebuildRequest& value);
  static holder::contract::RebuildRequest decode(const json& value);
};
template <> struct codec<holder::contract::RecoverySnapshotRestore> {
  static json encode(const holder::contract::RecoverySnapshotRestore& value);
  static holder::contract::RecoverySnapshotRestore decode(const json& value);
};
template <> struct codec<holder::contract::BackupRestore> {
  static json encode(const holder::contract::BackupRestore& value);
  static holder::contract::BackupRestore decode(const json& value);
};
template <> struct codec<holder::contract::RecoveryTokenExportRequest> {
  static json encode(const holder::contract::RecoveryTokenExportRequest& value);
  static holder::contract::RecoveryTokenExportRequest decode(const json& value);
};
template <> struct codec<holder::contract::RecoveryTokenImportRequest> {
  static json encode(const holder::contract::RecoveryTokenImportRequest& value);
  static holder::contract::RecoveryTokenImportRequest decode(const json& value);
};
template <> struct codec<holder::contract::HolderMessageRead> {
  static json encode(const holder::contract::HolderMessageRead& value);
  static holder::contract::HolderMessageRead decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestMessageRequest> {
  static json encode(const holder::contract::DeviceRequestMessageRequest& value);
  static holder::contract::DeviceRequestMessageRequest decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestText> {
  static json encode(const holder::contract::DeviceRequestText& value);
  static holder::contract::DeviceRequestText decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestIssue> {
  static json encode(const holder::contract::DeviceRequestIssue& value);
  static holder::contract::DeviceRequestIssue decode(const json& value);
};
template <> struct codec<holder::contract::DeviceRequestCheck> {
  static json encode(const holder::contract::DeviceRequestCheck& value);
  static holder::contract::DeviceRequestCheck decode(const json& value);
};
template <> struct codec<holder::contract::GitHostAccount> {
  static json encode(const holder::contract::GitHostAccount& value);
  static holder::contract::GitHostAccount decode(const json& value);
};
template <> struct codec<holder::contract::DeviceKeyDescriptionRequest> {
  static json encode(const holder::contract::DeviceKeyDescriptionRequest& value);
  static holder::contract::DeviceKeyDescriptionRequest decode(const json& value);
};
template <> struct codec<holder::contract::RepositoryDeviceKey> {
  static json encode(const holder::contract::RepositoryDeviceKey& value);
  static holder::contract::RepositoryDeviceKey decode(const json& value);
};
template <> struct codec<holder::contract::RepositoryDeviceKeys> {
  static json encode(const holder::contract::RepositoryDeviceKeys& value);
  static holder::contract::RepositoryDeviceKeys decode(const json& value);
};
template <> struct codec<holder::contract::LeftoverDeviceKeySearch> {
  static json encode(const holder::contract::LeftoverDeviceKeySearch& value);
  static holder::contract::LeftoverDeviceKeySearch decode(const json& value);
};
template <> struct codec<holder::contract::ConflictResolution> {
  static json encode(const holder::contract::ConflictResolution& value);
  static holder::contract::ConflictResolution decode(const json& value);
};
template <> struct codec<holder::contract::SeparateConflictCopyRequest> {
  static json encode(const holder::contract::SeparateConflictCopyRequest& value);
  static holder::contract::SeparateConflictCopyRequest decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyLinkTarget> {
  static json encode(const holder::contract::ConflictCopyLinkTarget& value);
  static holder::contract::ConflictCopyLinkTarget decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyMilestoneChoice> {
  static json encode(const holder::contract::ConflictCopyMilestoneChoice& value);
  static holder::contract::ConflictCopyMilestoneChoice decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyTagChoice> {
  static json encode(const holder::contract::ConflictCopyTagChoice& value);
  static holder::contract::ConflictCopyTagChoice decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyChildChoice> {
  static json encode(const holder::contract::ConflictCopyChildChoice& value);
  static holder::contract::ConflictCopyChildChoice decode(const json& value);
};
template <> struct codec<holder::contract::ConflictCopyBacklinkSource> {
  static json encode(const holder::contract::ConflictCopyBacklinkSource& value);
  static holder::contract::ConflictCopyBacklinkSource decode(const json& value);
};
template <> struct codec<holder::contract::TrashConflictCopyRequest> {
  static json encode(const holder::contract::TrashConflictCopyRequest& value);
  static holder::contract::TrashConflictCopyRequest decode(const json& value);
};
template <> struct codec<holder::contract::PushOptions> {
  static json encode(const holder::contract::PushOptions& value);
  static holder::contract::PushOptions decode(const json& value);
};
template <> struct codec<holder::contract::RemoteTest> {
  static json encode(const holder::contract::RemoteTest& value);
  static holder::contract::RemoteTest decode(const json& value);
};
template <> struct codec<holder::contract::MyIdentityChoice> {
  static json encode(const holder::contract::MyIdentityChoice& value);
  static holder::contract::MyIdentityChoice decode(const json& value);
};
template <> struct codec<holder::contract::MyCommitAuthorChoice> {
  static json encode(const holder::contract::MyCommitAuthorChoice& value);
  static holder::contract::MyCommitAuthorChoice decode(const json& value);
};
template <> struct codec<holder::contract::PreferredName> {
  static json encode(const holder::contract::PreferredName& value);
  static holder::contract::PreferredName decode(const json& value);
};
template <> struct codec<holder::contract::NewClaim> {
  static json encode(const holder::contract::NewClaim& value);
  static holder::contract::NewClaim decode(const json& value);
};
template <> struct codec<holder::contract::GitAuthorConfirmation> {
  static json encode(const holder::contract::GitAuthorConfirmation& value);
  static holder::contract::GitAuthorConfirmation decode(const json& value);
};
template <> struct codec<holder::contract::ReviewedGitAuthor> {
  static json encode(const holder::contract::ReviewedGitAuthor& value);
  static holder::contract::ReviewedGitAuthor decode(const json& value);
};
template <> struct codec<holder::contract::GitAuthorReview> {
  static json encode(const holder::contract::GitAuthorReview& value);
  static holder::contract::GitAuthorReview decode(const json& value);
};
template <> struct codec<holder::contract::IdentityMatchProposal> {
  static json encode(const holder::contract::IdentityMatchProposal& value);
  static holder::contract::IdentityMatchProposal decode(const json& value);
};
template <> struct codec<holder::contract::IdentityMatchReview> {
  static json encode(const holder::contract::IdentityMatchReview& value);
  static holder::contract::IdentityMatchReview decode(const json& value);
};
template <> struct codec<holder::contract::ResourceCredit> {
  static json encode(const holder::contract::ResourceCredit& value);
  static holder::contract::ResourceCredit decode(const json& value);
};
template <> struct codec<holder::contract::NewResourceAttribution> {
  static json encode(const holder::contract::NewResourceAttribution& value);
  static holder::contract::NewResourceAttribution decode(const json& value);
};
template <> struct codec<holder::contract::TermStatisticsRequest> {
  static json encode(const holder::contract::TermStatisticsRequest& value);
  static holder::contract::TermStatisticsRequest decode(const json& value);
};
template <> struct codec<holder::contract::CardKeyphrasesRequest> {
  static json encode(const holder::contract::CardKeyphrasesRequest& value);
  static holder::contract::CardKeyphrasesRequest decode(const json& value);
};
template <> struct codec<holder::contract::SimilarCardsRequest> {
  static json encode(const holder::contract::SimilarCardsRequest& value);
  static holder::contract::SimilarCardsRequest decode(const json& value);
};
template <> struct codec<holder::contract::CardConnectionsRequest> {
  static json encode(const holder::contract::CardConnectionsRequest& value);
  static holder::contract::CardConnectionsRequest decode(const json& value);
};

template <> struct codec<holder::contract::Fact> {
  static json encode(const holder::contract::Fact& value) {
    return std::visit(
        [](const auto& item) {
          return codec<std::decay_t<decltype(item)>>::encode(item);
        },
        value
    );
  }
  static holder::contract::Fact decode(const json& value) {
    if (!value.is_object() || !value.contains("kind"))
      throw std::invalid_argument("union discriminator is required");
    if (value.at("kind") == "document.language_sample")
      return codec<holder::contract::LanguageSample>::decode(value);
    if (value.at("kind") == "document.source_language")
      return codec<holder::contract::SourceLanguage>::decode(value);
    if (value.at("kind") == "ocr.configuration")
      return codec<holder::contract::OcrConfiguration>::decode(value);
    if (value.at("kind") == "title.usable")
      return codec<holder::contract::UsableTitle>::decode(value);
    if (value.at("kind") == "source.text_available")
      return codec<holder::contract::SourceTextAvailable>::decode(value);
    if (value.at("kind") == "model.ready")
      return codec<holder::contract::ReadyModel>::decode(value);
    throw std::invalid_argument("unknown union discriminator");
  }
};

template <> struct codec<holder::contract::ClaimValue> {
  static json encode(const holder::contract::ClaimValue& value) {
    return std::visit(
        [](const auto& item) {
          return codec<std::decay_t<decltype(item)>>::encode(item);
        },
        value
    );
  }
  static holder::contract::ClaimValue decode(const json& value) {
    if (!value.is_object() || !value.contains("kind"))
      throw std::invalid_argument("union discriminator is required");
    if (value.at("kind") == "text") return codec<holder::contract::ClaimText>::decode(value);
    if (value.at("kind") == "account") return codec<holder::contract::ClaimAccount>::decode(value);
    if (value.at("kind") == "reference")
      return codec<holder::contract::ClaimRelationship>::decode(value);
    throw std::invalid_argument("unknown union discriminator");
  }
};

template <> struct codec<holder::contract::ClaimValidity> {
  static json encode(const holder::contract::ClaimValidity& value) {
    return std::visit(
        [](const auto& item) {
          return codec<std::decay_t<decltype(item)>>::encode(item);
        },
        value
    );
  }
  static holder::contract::ClaimValidity decode(const json& value) {
    if (!value.is_object() || !value.contains("kind"))
      throw std::invalid_argument("union discriminator is required");
    if (value.at("kind") == "from") return codec<holder::contract::ClaimFrom>::decode(value);
    if (value.at("kind") == "until") return codec<holder::contract::ClaimUntil>::decode(value);
    throw std::invalid_argument("unknown union discriminator");
  }
};

inline json codec<holder::contract::CoreVersion>::encode(const holder::contract::CoreVersion& value
) {
  json result = json::object();
  result["version"] = codec<std::string>::encode(value.version);
  result["major"] = codec<std::int32_t>::encode(value.major);
  result["minor"] = codec<std::int32_t>::encode(value.minor);
  result["patch"] = codec<std::int32_t>::encode(value.patch);
  return result;
}
inline holder::contract::CoreVersion codec<holder::contract::CoreVersion>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CoreVersion object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "version" && it.key() != "major" && it.key() != "minor" && it.key() != "patch")
      throw std::invalid_argument("CoreVersion has no field " + it.key());
  holder::contract::CoreVersion out;
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_text(
        decode_field<std::string>(item, "version"),
        "version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("major") && !value.at("major").is_null()) {
    const auto& item = value.at("major");
    out.major = decode_field<std::int32_t>(item, "major");
  } else {
    throw std::invalid_argument("major is required and must not be null");
  }
  if (value.contains("minor") && !value.at("minor").is_null()) {
    const auto& item = value.at("minor");
    out.minor = decode_field<std::int32_t>(item, "minor");
  } else {
    throw std::invalid_argument("minor is required and must not be null");
  }
  if (value.contains("patch") && !value.at("patch").is_null()) {
    const auto& item = value.at("patch");
    out.patch = decode_field<std::int32_t>(item, "patch");
  } else {
    throw std::invalid_argument("patch is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DatabaseRebuildReport>::encode(
    const holder::contract::DatabaseRebuildReport& value
) {
  json result = json::object();
  result["dry_run"] = codec<bool>::encode(value.dry_run);
  result["previous_health"] = codec<std::string>::encode(value.previous_health);
  result["projects"] = codec<std::int32_t>::encode(value.projects);
  result["cards"] = codec<std::int32_t>::encode(value.cards);
  result["ai_threads"] = codec<std::int32_t>::encode(value.ai_threads);
  result["ai_messages"] = codec<std::int32_t>::encode(value.ai_messages);
  result["resources"] = codec<std::int32_t>::encode(value.resources);
  result["assets"] = codec<std::int32_t>::encode(value.assets);
  result["placements"] = codec<std::int32_t>::encode(value.placements);
  result["locations"] = codec<std::int32_t>::encode(value.locations);
  result["quarantined_cards"] = codec<std::int32_t>::encode(value.quarantined_cards);
  result["backup_path"] = value.backup_path ? codec<std::string>::encode(*value.backup_path)
                                            : json(nullptr);
  return result;
}
inline holder::contract::DatabaseRebuildReport codec<
    holder::contract::DatabaseRebuildReport>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a DatabaseRebuildReport object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "dry_run" && it.key() != "previous_health" && it.key() != "projects" &&
        it.key() != "cards" && it.key() != "ai_threads" && it.key() != "ai_messages" &&
        it.key() != "resources" && it.key() != "assets" && it.key() != "placements" &&
        it.key() != "locations" && it.key() != "quarantined_cards" && it.key() != "backup_path")
      throw std::invalid_argument("DatabaseRebuildReport has no field " + it.key());
  holder::contract::DatabaseRebuildReport out;
  if (value.contains("dry_run") && !value.at("dry_run").is_null()) {
    const auto& item = value.at("dry_run");
    out.dry_run = decode_field<bool>(item, "dry_run");
  } else {
    throw std::invalid_argument("dry_run is required and must not be null");
  }
  if (value.contains("previous_health") && !value.at("previous_health").is_null()) {
    const auto& item = value.at("previous_health");
    out.previous_health = check_text(
        decode_field<std::string>(item, "previous_health"),
        "previous_health",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("previous_health is required and must not be null");
  }
  if (value.contains("projects") && !value.at("projects").is_null()) {
    const auto& item = value.at("projects");
    out.projects = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "projects"),
        "projects",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("projects is required and must not be null");
  }
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "cards"),
        "cards",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  if (value.contains("ai_threads") && !value.at("ai_threads").is_null()) {
    const auto& item = value.at("ai_threads");
    out.ai_threads = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "ai_threads"),
        "ai_threads",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("ai_threads is required and must not be null");
  }
  if (value.contains("ai_messages") && !value.at("ai_messages").is_null()) {
    const auto& item = value.at("ai_messages");
    out.ai_messages = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "ai_messages"),
        "ai_messages",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("ai_messages is required and must not be null");
  }
  if (value.contains("resources") && !value.at("resources").is_null()) {
    const auto& item = value.at("resources");
    out.resources = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "resources"),
        "resources",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("resources is required and must not be null");
  }
  if (value.contains("assets") && !value.at("assets").is_null()) {
    const auto& item = value.at("assets");
    out.assets = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "assets"),
        "assets",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("assets is required and must not be null");
  }
  if (value.contains("placements") && !value.at("placements").is_null()) {
    const auto& item = value.at("placements");
    out.placements = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "placements"),
        "placements",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("placements is required and must not be null");
  }
  if (value.contains("locations") && !value.at("locations").is_null()) {
    const auto& item = value.at("locations");
    out.locations = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "locations"),
        "locations",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("locations is required and must not be null");
  }
  if (value.contains("quarantined_cards") && !value.at("quarantined_cards").is_null()) {
    const auto& item = value.at("quarantined_cards");
    out.quarantined_cards = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "quarantined_cards"),
        "quarantined_cards",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("quarantined_cards is required and must not be null");
  }
  if (value.contains("backup_path") && !value.at("backup_path").is_null()) {
    const auto& item = value.at("backup_path");
    out.backup_path = check_text(
        decode_field<std::string>(item, "backup_path"),
        "backup_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("backup_path")) {
    throw std::invalid_argument("backup_path is required");
  }
  return out;
}

inline json codec<holder::contract::Plan>::encode(const holder::contract::Plan& value) {
  json result = json::object();
  result["status"] = codec<holder::contract::PlanStatus>::encode(value.status);
  result["action_ids"] = codec<std::vector<std::string>>::encode(value.action_ids);
  return result;
}
inline holder::contract::Plan codec<holder::contract::Plan>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Plan object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "status" && it.key() != "action_ids")
      throw std::invalid_argument("Plan has no field " + it.key());
  holder::contract::Plan out;
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::PlanStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("action_ids") && !value.at("action_ids").is_null()) {
    const auto& item = value.at("action_ids");
    out.action_ids =
        check_text_items(decode_field<std::vector<std::string>>(item, "action_ids"), "action_ids");
  } else {
    throw std::invalid_argument("action_ids is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Token>::encode(const holder::contract::Token& value) {
  json result = json::object();
  result["start"] = codec<std::int32_t>::encode(value.start);
  result["end"] = codec<std::int32_t>::encode(value.end);
  result["text"] = codec<std::string>::encode(value.text);
  result["kind"] = codec<holder::contract::TokenKind>::encode(value.kind);
  result["normalized"] = codec<std::string>::encode(value.normalized);
  result["stopword"] = codec<bool>::encode(value.stopword);
  return result;
}
inline holder::contract::Token codec<holder::contract::Token>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Token object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "start" && it.key() != "end" && it.key() != "text" && it.key() != "kind" &&
        it.key() != "normalized" && it.key() != "stopword")
      throw std::invalid_argument("Token has no field " + it.key());
  holder::contract::Token out;
  if (value.contains("start") && !value.at("start").is_null()) {
    const auto& item = value.at("start");
    out.start = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "start"),
        "start",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("start is required and must not be null");
  }
  if (value.contains("end") && !value.at("end").is_null()) {
    const auto& item = value.at("end");
    out.end = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "end"),
        "end",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("end is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::TokenKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("normalized") && !value.at("normalized").is_null()) {
    const auto& item = value.at("normalized");
    out.normalized = check_text(
        decode_field<std::string>(item, "normalized"),
        "normalized",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("normalized is required and must not be null");
  }
  if (value.contains("stopword") && !value.at("stopword").is_null()) {
    const auto& item = value.at("stopword");
    out.stopword = decode_field<bool>(item, "stopword");
  } else {
    throw std::invalid_argument("stopword is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Span>::encode(const holder::contract::Span& value) {
  json result = json::object();
  result["start"] = codec<std::int32_t>::encode(value.start);
  result["end"] = codec<std::int32_t>::encode(value.end);
  return result;
}
inline holder::contract::Span codec<holder::contract::Span>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Span object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "start" && it.key() != "end")
      throw std::invalid_argument("Span has no field " + it.key());
  holder::contract::Span out;
  if (value.contains("start") && !value.at("start").is_null()) {
    const auto& item = value.at("start");
    out.start = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "start"),
        "start",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("start is required and must not be null");
  }
  if (value.contains("end") && !value.at("end").is_null()) {
    const auto& item = value.at("end");
    out.end = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "end"),
        "end",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("end is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Tokenization>::encode(
    const holder::contract::Tokenization& value
) {
  json result = json::object();
  result["scheme"] = codec<holder::contract::TokenizationScheme>::encode(value.scheme);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["stemmer"] = value.stemmer ? codec<std::string>::encode(*value.stemmer) : json(nullptr);
  result["stopwords"] = value.stopwords ? codec<std::string>::encode(*value.stopwords)
                                        : json(nullptr);
  result["segmenter"] = value.segmenter ? codec<std::string>::encode(*value.segmenter)
                                        : json(nullptr);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["unicode_version"] = codec<std::string>::encode(value.unicode_version);
  result["tokens"] = codec<std::vector<holder::contract::Token>>::encode(value.tokens);
  result["sentences"] = value.sentences
                            ? codec<std::vector<holder::contract::Span>>::encode(*value.sentences)
                            : json(nullptr);
  return result;
}
inline holder::contract::Tokenization codec<holder::contract::Tokenization>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a Tokenization object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "scheme" && it.key() != "language" && it.key() != "stemmer" &&
        it.key() != "stopwords" && it.key() != "segmenter" && it.key() != "version" &&
        it.key() != "unicode_version" && it.key() != "tokens" && it.key() != "sentences")
      throw std::invalid_argument("Tokenization has no field " + it.key());
  holder::contract::Tokenization out;
  if (value.contains("scheme") && !value.at("scheme").is_null()) {
    const auto& item = value.at("scheme");
    out.scheme = decode_field<holder::contract::TokenizationScheme>(item, "scheme");
  } else {
    throw std::invalid_argument("scheme is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("stemmer") && !value.at("stemmer").is_null()) {
    const auto& item = value.at("stemmer");
    out.stemmer = check_text(
        decode_field<std::string>(item, "stemmer"),
        "stemmer",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stemmer")) {
    throw std::invalid_argument("stemmer is required");
  }
  if (value.contains("stopwords") && !value.at("stopwords").is_null()) {
    const auto& item = value.at("stopwords");
    out.stopwords = check_text(
        decode_field<std::string>(item, "stopwords"),
        "stopwords",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stopwords")) {
    throw std::invalid_argument("stopwords is required");
  }
  if (value.contains("segmenter") && !value.at("segmenter").is_null()) {
    const auto& item = value.at("segmenter");
    out.segmenter = check_text(
        decode_field<std::string>(item, "segmenter"),
        "segmenter",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("segmenter")) {
    throw std::invalid_argument("segmenter is required");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("unicode_version") && !value.at("unicode_version").is_null()) {
    const auto& item = value.at("unicode_version");
    out.unicode_version = check_text(
        decode_field<std::string>(item, "unicode_version"),
        "unicode_version",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("unicode_version is required and must not be null");
  }
  if (value.contains("tokens") && !value.at("tokens").is_null()) {
    const auto& item = value.at("tokens");
    out.tokens = decode_field<std::vector<holder::contract::Token>>(item, "tokens");
  } else {
    throw std::invalid_argument("tokens is required and must not be null");
  }
  if (value.contains("sentences") && !value.at("sentences").is_null()) {
    const auto& item = value.at("sentences");
    out.sentences = decode_field<std::vector<holder::contract::Span>>(item, "sentences");
  } else if (!value.contains("sentences")) {
    throw std::invalid_argument("sentences is required");
  }
  return out;
}

inline json codec<holder::contract::Segmentation>::encode(
    const holder::contract::Segmentation& value
) {
  json result = json::object();
  result["segmenter"] = codec<std::string>::encode(value.segmenter);
  result["tokens"] = codec<std::vector<holder::contract::Span>>::encode(value.tokens);
  result["sentences"] = codec<std::vector<holder::contract::Span>>::encode(value.sentences);
  return result;
}
inline holder::contract::Segmentation codec<holder::contract::Segmentation>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a Segmentation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "segmenter" && it.key() != "tokens" && it.key() != "sentences")
      throw std::invalid_argument("Segmentation has no field " + it.key());
  holder::contract::Segmentation out;
  if (value.contains("segmenter") && !value.at("segmenter").is_null()) {
    const auto& item = value.at("segmenter");
    out.segmenter = check_text(
        decode_field<std::string>(item, "segmenter"),
        "segmenter",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("segmenter is required and must not be null");
  }
  if (value.contains("tokens") && !value.at("tokens").is_null()) {
    const auto& item = value.at("tokens");
    out.tokens = decode_field<std::vector<holder::contract::Span>>(item, "tokens");
  } else {
    throw std::invalid_argument("tokens is required and must not be null");
  }
  if (value.contains("sentences") && !value.at("sentences").is_null()) {
    const auto& item = value.at("sentences");
    out.sentences = decode_field<std::vector<holder::contract::Span>>(item, "sentences");
  } else {
    throw std::invalid_argument("sentences is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::MergedText>::encode(const holder::contract::MergedText& value) {
  json result = json::object();
  result["text"] = value.text ? codec<std::string>::encode(*value.text) : json(nullptr);
  return result;
}
inline holder::contract::MergedText codec<holder::contract::MergedText>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a MergedText object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text") throw std::invalid_argument("MergedText has no field " + it.key());
  holder::contract::MergedText out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("text")) {
    throw std::invalid_argument("text is required");
  }
  return out;
}

inline json codec<holder::contract::Keyphrase>::encode(const holder::contract::Keyphrase& value) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["key"] = codec<std::string>::encode(value.key);
  result["score"] = codec<double>::encode(value.score);
  result["occurrences"] = codec<std::vector<holder::contract::Span>>::encode(value.occurrences);
  return result;
}
inline holder::contract::Keyphrase codec<holder::contract::Keyphrase>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Keyphrase object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "key" && it.key() != "score" && it.key() != "occurrences")
      throw std::invalid_argument("Keyphrase has no field " + it.key());
  holder::contract::Keyphrase out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("key") && !value.at("key").is_null()) {
    const auto& item = value.at("key");
    out.key = check_text(
        decode_field<std::string>(item, "key"),
        "key",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key is required and must not be null");
  }
  if (value.contains("score") && !value.at("score").is_null()) {
    const auto& item = value.at("score");
    out.score = decode_field<double>(item, "score");
  } else {
    throw std::invalid_argument("score is required and must not be null");
  }
  if (value.contains("occurrences") && !value.at("occurrences").is_null()) {
    const auto& item = value.at("occurrences");
    out.occurrences = decode_field<std::vector<holder::contract::Span>>(item, "occurrences");
  } else {
    throw std::invalid_argument("occurrences is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Keyphrases>::encode(const holder::contract::Keyphrases& value) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["stemmer"] = value.stemmer ? codec<std::string>::encode(*value.stemmer) : json(nullptr);
  result["stopwords"] = value.stopwords ? codec<std::string>::encode(*value.stopwords)
                                        : json(nullptr);
  result["segmenter"] = codec<std::string>::encode(value.segmenter);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["text_version"] = codec<std::int32_t>::encode(value.text_version);
  result["unicode_version"] = codec<std::string>::encode(value.unicode_version);
  result["keyphrases"] = codec<std::vector<holder::contract::Keyphrase>>::encode(value.keyphrases);
  return result;
}
inline holder::contract::Keyphrases codec<holder::contract::Keyphrases>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Keyphrases object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "stemmer" && it.key() != "stopwords" &&
        it.key() != "segmenter" && it.key() != "version" && it.key() != "text_version" &&
        it.key() != "unicode_version" && it.key() != "keyphrases")
      throw std::invalid_argument("Keyphrases has no field " + it.key());
  holder::contract::Keyphrases out;
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("stemmer") && !value.at("stemmer").is_null()) {
    const auto& item = value.at("stemmer");
    out.stemmer = check_text(
        decode_field<std::string>(item, "stemmer"),
        "stemmer",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stemmer")) {
    throw std::invalid_argument("stemmer is required");
  }
  if (value.contains("stopwords") && !value.at("stopwords").is_null()) {
    const auto& item = value.at("stopwords");
    out.stopwords = check_text(
        decode_field<std::string>(item, "stopwords"),
        "stopwords",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stopwords")) {
    throw std::invalid_argument("stopwords is required");
  }
  if (value.contains("segmenter") && !value.at("segmenter").is_null()) {
    const auto& item = value.at("segmenter");
    out.segmenter = check_text(
        decode_field<std::string>(item, "segmenter"),
        "segmenter",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("segmenter is required and must not be null");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("text_version") && !value.at("text_version").is_null()) {
    const auto& item = value.at("text_version");
    out.text_version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "text_version"),
        "text_version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("text_version is required and must not be null");
  }
  if (value.contains("unicode_version") && !value.at("unicode_version").is_null()) {
    const auto& item = value.at("unicode_version");
    out.unicode_version = check_text(
        decode_field<std::string>(item, "unicode_version"),
        "unicode_version",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("unicode_version is required and must not be null");
  }
  if (value.contains("keyphrases") && !value.at("keyphrases").is_null()) {
    const auto& item = value.at("keyphrases");
    out.keyphrases = decode_field<std::vector<holder::contract::Keyphrase>>(item, "keyphrases");
  } else {
    throw std::invalid_argument("keyphrases is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectStorageLocation>::encode(
    const holder::contract::ProjectStorageLocation& value
) {
  json result = json::object();
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["provider"] = codec<holder::contract::ProjectStorageLocationProvider>::encode(
      value.provider
  );
  result["configuration"] = codec<std::map<std::string, std::string>>::encode(value.configuration);
  result["bound"] = codec<bool>::encode(value.bound);
  result["binding_preview"] = value.binding_preview
                                  ? codec<std::string>::encode(*value.binding_preview)
                                  : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::ProjectStorageLocation codec<
    holder::contract::ProjectStorageLocation>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectStorageLocation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "location_id" && it.key() != "project_id" && it.key() != "name" &&
        it.key() != "provider" && it.key() != "configuration" && it.key() != "bound" &&
        it.key() != "binding_preview" && it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("ProjectStorageLocation has no field " + it.key());
  holder::contract::ProjectStorageLocation out;
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("provider") && !value.at("provider").is_null()) {
    const auto& item = value.at("provider");
    out.provider = decode_field<holder::contract::ProjectStorageLocationProvider>(item, "provider");
  } else {
    throw std::invalid_argument("provider is required and must not be null");
  }
  if (value.contains("configuration") && !value.at("configuration").is_null()) {
    const auto& item = value.at("configuration");
    out.configuration = check_text_entries(
        decode_field<std::map<std::string, std::string>>(item, "configuration"),
        "configuration"
    );
  } else {
    throw std::invalid_argument("configuration is required and must not be null");
  }
  if (value.contains("bound") && !value.at("bound").is_null()) {
    const auto& item = value.at("bound");
    out.bound = decode_field<bool>(item, "bound");
  } else {
    throw std::invalid_argument("bound is required and must not be null");
  }
  if (value.contains("binding_preview") && !value.at("binding_preview").is_null()) {
    const auto& item = value.at("binding_preview");
    out.binding_preview = check_text(
        decode_field<std::string>(item, "binding_preview"),
        "binding_preview",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("binding_preview")) {
    throw std::invalid_argument("binding_preview is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::StorageLocationList>::encode(
    const holder::contract::StorageLocationList& value
) {
  json result = json::object();
  result["data"] = codec<std::vector<holder::contract::ProjectStorageLocation>>::encode(value.data);
  result["preferred_location_id"] = value.preferred_location_id
                                        ? codec<std::string>::encode(*value.preferred_location_id)
                                        : json(nullptr);
  return result;
}
inline holder::contract::StorageLocationList codec<holder::contract::StorageLocationList>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a StorageLocationList object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "data" && it.key() != "preferred_location_id")
      throw std::invalid_argument("StorageLocationList has no field " + it.key());
  holder::contract::StorageLocationList out;
  if (value.contains("data") && !value.at("data").is_null()) {
    const auto& item = value.at("data");
    out.data = decode_field<std::vector<holder::contract::ProjectStorageLocation>>(item, "data");
  } else {
    throw std::invalid_argument("data is required and must not be null");
  }
  if (value.contains("preferred_location_id") && !value.at("preferred_location_id").is_null()) {
    const auto& item = value.at("preferred_location_id");
    out.preferred_location_id = check_text(
        decode_field<std::string>(item, "preferred_location_id"),
        "preferred_location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("preferred_location_id")) {
    throw std::invalid_argument("preferred_location_id is required");
  }
  return out;
}

inline json codec<holder::contract::LocationDeleteResult>::encode(
    const holder::contract::LocationDeleteResult& value
) {
  json result = json::object();
  result["location_id"] = codec<std::string>::encode(value.location_id);
  return result;
}
inline holder::contract::LocationDeleteResult codec<holder::contract::LocationDeleteResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a LocationDeleteResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "location_id")
      throw std::invalid_argument("LocationDeleteResult has no field " + it.key());
  holder::contract::LocationDeleteResult out;
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TagOccurrence>::encode(
    const holder::contract::TagOccurrence& value
) {
  json result = json::object();
  result["tag"] = codec<std::string>::encode(value.tag);
  result["byte_start"] = codec<long long>::encode(value.byte_start);
  result["byte_end"] = codec<long long>::encode(value.byte_end);
  return result;
}
inline holder::contract::TagOccurrence codec<holder::contract::TagOccurrence>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TagOccurrence object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "tag" && it.key() != "byte_start" && it.key() != "byte_end")
      throw std::invalid_argument("TagOccurrence has no field " + it.key());
  holder::contract::TagOccurrence out;
  if (value.contains("tag") && !value.at("tag").is_null()) {
    const auto& item = value.at("tag");
    out.tag = check_text(
        decode_field<std::string>(item, "tag"),
        "tag",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("tag is required and must not be null");
  }
  if (value.contains("byte_start") && !value.at("byte_start").is_null()) {
    const auto& item = value.at("byte_start");
    out.byte_start = decode_field<long long>(item, "byte_start");
  } else {
    throw std::invalid_argument("byte_start is required and must not be null");
  }
  if (value.contains("byte_end") && !value.at("byte_end").is_null()) {
    const auto& item = value.at("byte_end");
    out.byte_end = decode_field<long long>(item, "byte_end");
  } else {
    throw std::invalid_argument("byte_end is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardPrompt>::encode(const holder::contract::CardPrompt& value) {
  json result = json::object();
  result["prompt"] = codec<std::string>::encode(value.prompt);
  result["provider"] = value.provider ? codec<std::string>::encode(*value.provider) : json(nullptr);
  result["model"] = value.model ? codec<std::string>::encode(*value.model) : json(nullptr);
  result["outcome"] = value.outcome ? codec<std::string>::encode(*value.outcome) : json(nullptr);
  result["failure"] = value.failure ? codec<std::string>::encode(*value.failure) : json(nullptr);
  result["proposal"] = value.proposal ? codec<std::string>::encode(*value.proposal) : json(nullptr);
  return result;
}
inline holder::contract::CardPrompt codec<holder::contract::CardPrompt>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardPrompt object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "prompt" && it.key() != "provider" && it.key() != "model" &&
        it.key() != "outcome" && it.key() != "failure" && it.key() != "proposal")
      throw std::invalid_argument("CardPrompt has no field " + it.key());
  holder::contract::CardPrompt out;
  if (value.contains("prompt") && !value.at("prompt").is_null()) {
    const auto& item = value.at("prompt");
    out.prompt = check_text(
        decode_field<std::string>(item, "prompt"),
        "prompt",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("prompt is required and must not be null");
  }
  if (value.contains("provider") && !value.at("provider").is_null()) {
    const auto& item = value.at("provider");
    out.provider = check_text(
        decode_field<std::string>(item, "provider"),
        "provider",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("provider")) {
    throw std::invalid_argument("provider is required");
  }
  if (value.contains("model") && !value.at("model").is_null()) {
    const auto& item = value.at("model");
    out.model = check_text(
        decode_field<std::string>(item, "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("model")) {
    throw std::invalid_argument("model is required");
  }
  if (value.contains("outcome") && !value.at("outcome").is_null()) {
    const auto& item = value.at("outcome");
    out.outcome = check_text(
        decode_field<std::string>(item, "outcome"),
        "outcome",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("outcome")) {
    throw std::invalid_argument("outcome is required");
  }
  if (value.contains("failure") && !value.at("failure").is_null()) {
    const auto& item = value.at("failure");
    out.failure = check_text(
        decode_field<std::string>(item, "failure"),
        "failure",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("failure")) {
    throw std::invalid_argument("failure is required");
  }
  if (value.contains("proposal") && !value.at("proposal").is_null()) {
    const auto& item = value.at("proposal");
    out.proposal = check_text(
        decode_field<std::string>(item, "proposal"),
        "proposal",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("proposal")) {
    throw std::invalid_argument("proposal is required");
  }
  return out;
}

inline json codec<holder::contract::Card>::encode(const holder::contract::Card& value) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["rel_path"] = codec<std::string>::encode(value.rel_path);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  result["sort_key"] = codec<double>::encode(value.sort_key);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  result["card_type"] = value.card_type ? codec<std::string>::encode(*value.card_type)
                                        : json(nullptr);
  result["content"] = codec<std::string>::encode(value.content);
  result["revision"] = codec<std::string>::encode(value.revision);
  result["tags"] = codec<std::vector<std::string>>::encode(value.tags);
  result["tag_occurrences"] = codec<std::vector<holder::contract::TagOccurrence>>::encode(
      value.tag_occurrences
  );
  result["removable_tags"] = codec<std::vector<std::string>>::encode(value.removable_tags);
  result["prompted"] = value.prompted ? codec<holder::contract::CardPrompt>::encode(*value.prompted)
                                      : json(nullptr);
  result["written_by_ai"] = codec<bool>::encode(value.written_by_ai);
  return result;
}
inline holder::contract::Card codec<holder::contract::Card>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Card object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "project_id" && it.key() != "title" &&
        it.key() != "rel_path" && it.key() != "parent_card_id" && it.key() != "sort_key" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "deleted_at" &&
        it.key() != "card_type" && it.key() != "content" && it.key() != "revision" &&
        it.key() != "tags" && it.key() != "tag_occurrences" && it.key() != "removable_tags" &&
        it.key() != "prompted" && it.key() != "written_by_ai")
      throw std::invalid_argument("Card has no field " + it.key());
  holder::contract::Card out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("rel_path") && !value.at("rel_path").is_null()) {
    const auto& item = value.at("rel_path");
    out.rel_path = check_text(
        decode_field<std::string>(item, "rel_path"),
        "rel_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("rel_path is required and must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("parent_card_id")) {
    throw std::invalid_argument("parent_card_id is required");
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else {
    throw std::invalid_argument("sort_key is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = check_text(
        decode_field<std::string>(item, "card_type"),
        "card_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_type")) {
    throw std::invalid_argument("card_type is required");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("content is required and must not be null");
  }
  if (value.contains("revision") && !value.at("revision").is_null()) {
    const auto& item = value.at("revision");
    out.revision = check_text(decode_field<std::string>(item, "revision"), "revision", 40, 40);
  } else {
    throw std::invalid_argument("revision is required and must not be null");
  }
  if (value.contains("tags") && !value.at("tags").is_null()) {
    const auto& item = value.at("tags");
    out.tags = check_text_items(decode_field<std::vector<std::string>>(item, "tags"), "tags");
  } else {
    throw std::invalid_argument("tags is required and must not be null");
  }
  if (value.contains("tag_occurrences") && !value.at("tag_occurrences").is_null()) {
    const auto& item = value.at("tag_occurrences");
    out.tag_occurrences =
        decode_field<std::vector<holder::contract::TagOccurrence>>(item, "tag_occurrences");
  } else {
    throw std::invalid_argument("tag_occurrences is required and must not be null");
  }
  if (value.contains("removable_tags") && !value.at("removable_tags").is_null()) {
    const auto& item = value.at("removable_tags");
    out.removable_tags = check_text_items(
        decode_field<std::vector<std::string>>(item, "removable_tags"),
        "removable_tags"
    );
  } else {
    throw std::invalid_argument("removable_tags is required and must not be null");
  }
  if (value.contains("prompted") && !value.at("prompted").is_null()) {
    const auto& item = value.at("prompted");
    out.prompted = codec<holder::contract::CardPrompt>::decode(item);
  } else if (!value.contains("prompted")) {
    throw std::invalid_argument("prompted is required");
  }
  if (value.contains("written_by_ai") && !value.at("written_by_ai").is_null()) {
    const auto& item = value.at("written_by_ai");
    out.written_by_ai = decode_field<bool>(item, "written_by_ai");
  } else {
    throw std::invalid_argument("written_by_ai is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardMetadata>::encode(
    const holder::contract::CardMetadata& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["rel_path"] = codec<std::string>::encode(value.rel_path);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  result["sort_key"] = codec<double>::encode(value.sort_key);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  result["card_type"] = value.card_type ? codec<std::string>::encode(*value.card_type)
                                        : json(nullptr);
  return result;
}
inline holder::contract::CardMetadata codec<holder::contract::CardMetadata>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardMetadata object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "project_id" && it.key() != "title" &&
        it.key() != "rel_path" && it.key() != "parent_card_id" && it.key() != "sort_key" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "deleted_at" &&
        it.key() != "card_type")
      throw std::invalid_argument("CardMetadata has no field " + it.key());
  holder::contract::CardMetadata out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("rel_path") && !value.at("rel_path").is_null()) {
    const auto& item = value.at("rel_path");
    out.rel_path = check_text(
        decode_field<std::string>(item, "rel_path"),
        "rel_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("rel_path is required and must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("parent_card_id")) {
    throw std::invalid_argument("parent_card_id is required");
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else {
    throw std::invalid_argument("sort_key is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = check_text(
        decode_field<std::string>(item, "card_type"),
        "card_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_type")) {
    throw std::invalid_argument("card_type is required");
  }
  return out;
}

inline json codec<holder::contract::CardBreadcrumb>::encode(
    const holder::contract::CardBreadcrumb& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::CardBreadcrumbKind>::encode(value.kind);
  result["id"] = codec<std::string>::encode(value.id);
  result["title"] = codec<std::string>::encode(value.title);
  return result;
}
inline holder::contract::CardBreadcrumb codec<holder::contract::CardBreadcrumb>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardBreadcrumb object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "id" && it.key() != "title")
      throw std::invalid_argument("CardBreadcrumb has no field " + it.key());
  holder::contract::CardBreadcrumb out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::CardBreadcrumbKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("id") && !value.at("id").is_null()) {
    const auto& item = value.at("id");
    out.id = check_text(
        decode_field<std::string>(item, "id"),
        "id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardSummary>::encode(const holder::contract::CardSummary& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  return result;
}
inline holder::contract::CardSummary codec<holder::contract::CardSummary>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardSummary object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "title" && it.key() != "deleted_at")
      throw std::invalid_argument("CardSummary has no field " + it.key());
  holder::contract::CardSummary out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  return out;
}

inline json codec<holder::contract::CardNeighbours>::encode(
    const holder::contract::CardNeighbours& value
) {
  json result = json::object();
  result["newer"] = value.newer ? codec<holder::contract::CardSummary>::encode(*value.newer)
                                : json(nullptr);
  result["older"] = value.older ? codec<holder::contract::CardSummary>::encode(*value.older)
                                : json(nullptr);
  result["next_sibling"] = value.next_sibling
                               ? codec<holder::contract::CardSummary>::encode(*value.next_sibling)
                               : json(nullptr);
  result["previous_sibling"] =
      value.previous_sibling ? codec<holder::contract::CardSummary>::encode(*value.previous_sibling)
                             : json(nullptr);
  return result;
}
inline holder::contract::CardNeighbours codec<holder::contract::CardNeighbours>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardNeighbours object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "newer" && it.key() != "older" && it.key() != "next_sibling" &&
        it.key() != "previous_sibling")
      throw std::invalid_argument("CardNeighbours has no field " + it.key());
  holder::contract::CardNeighbours out;
  if (value.contains("newer") && !value.at("newer").is_null()) {
    const auto& item = value.at("newer");
    out.newer = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("newer")) {
    throw std::invalid_argument("newer is required");
  }
  if (value.contains("older") && !value.at("older").is_null()) {
    const auto& item = value.at("older");
    out.older = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("older")) {
    throw std::invalid_argument("older is required");
  }
  if (value.contains("next_sibling") && !value.at("next_sibling").is_null()) {
    const auto& item = value.at("next_sibling");
    out.next_sibling = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("next_sibling")) {
    throw std::invalid_argument("next_sibling is required");
  }
  if (value.contains("previous_sibling") && !value.at("previous_sibling").is_null()) {
    const auto& item = value.at("previous_sibling");
    out.previous_sibling = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("previous_sibling")) {
    throw std::invalid_argument("previous_sibling is required");
  }
  return out;
}

inline json codec<holder::contract::CardReferenceCandidate>::encode(
    const holder::contract::CardReferenceCandidate& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  return result;
}
inline holder::contract::CardReferenceCandidate codec<
    holder::contract::CardReferenceCandidate>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardReferenceCandidate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "title" && it.key() != "deleted_at")
      throw std::invalid_argument("CardReferenceCandidate has no field " + it.key());
  holder::contract::CardReferenceCandidate out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  return out;
}

inline json codec<holder::contract::CardReferenceResolveData>::encode(
    const holder::contract::CardReferenceResolveData& value
) {
  json result = json::object();
  result["status"] = codec<holder::contract::CardReferenceResolveDataStatus>::encode(value.status);
  if (value.match_kind) result["match_kind"] = codec<std::string>::encode(*value.match_kind);
  if (value.card)
    result["card"] = codec<holder::contract::CardReferenceCandidate>::encode(*value.card);
  if (value.candidates)
    result["candidates"] = codec<std::vector<holder::contract::CardReferenceCandidate>>::encode(
        *value.candidates
    );
  return result;
}
inline holder::contract::CardReferenceResolveData codec<
    holder::contract::CardReferenceResolveData>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardReferenceResolveData object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "status" && it.key() != "match_kind" && it.key() != "card" &&
        it.key() != "candidates")
      throw std::invalid_argument("CardReferenceResolveData has no field " + it.key());
  holder::contract::CardReferenceResolveData out;
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::CardReferenceResolveDataStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("match_kind") && !value.at("match_kind").is_null()) {
    const auto& item = value.at("match_kind");
    out.match_kind = check_text(
        decode_field<std::string>(item, "match_kind"),
        "match_kind",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("match_kind")) {
    throw std::invalid_argument("match_kind must not be null");
  }
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::CardReferenceCandidate>::decode(item);
  } else if (value.contains("card")) {
    throw std::invalid_argument("card must not be null");
  }
  if (value.contains("candidates") && !value.at("candidates").is_null()) {
    const auto& item = value.at("candidates");
    out.candidates =
        decode_field<std::vector<holder::contract::CardReferenceCandidate>>(item, "candidates");
  } else if (value.contains("candidates")) {
    throw std::invalid_argument("candidates must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardReferenceCandidatePage>::encode(
    const holder::contract::CardReferenceCandidatePage& value
) {
  json result = json::object();
  result["candidates"] = codec<std::vector<holder::contract::CardReferenceCandidate>>::encode(
      value.candidates
  );
  if (value.next_offset) result["next_offset"] = codec<std::int32_t>::encode(*value.next_offset);
  return result;
}
inline holder::contract::CardReferenceCandidatePage codec<
    holder::contract::CardReferenceCandidatePage>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a CardReferenceCandidatePage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "candidates" && it.key() != "next_offset")
      throw std::invalid_argument("CardReferenceCandidatePage has no field " + it.key());
  holder::contract::CardReferenceCandidatePage out;
  if (value.contains("candidates") && !value.at("candidates").is_null()) {
    const auto& item = value.at("candidates");
    out.candidates =
        decode_field<std::vector<holder::contract::CardReferenceCandidate>>(item, "candidates");
  } else {
    throw std::invalid_argument("candidates is required and must not be null");
  }
  if (value.contains("next_offset") && !value.at("next_offset").is_null()) {
    const auto& item = value.at("next_offset");
    out.next_offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "next_offset"),
        "next_offset",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else if (value.contains("next_offset")) {
    throw std::invalid_argument("next_offset must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardListItem>::encode(
    const holder::contract::CardListItem& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["rel_path"] = codec<std::string>::encode(value.rel_path);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  result["sort_key"] = codec<double>::encode(value.sort_key);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  result["card_type"] = value.card_type ? codec<std::string>::encode(*value.card_type)
                                        : json(nullptr);
  if (value.child_count) result["child_count"] = codec<std::int32_t>::encode(*value.child_count);
  if (value.content) result["content"] = codec<std::string>::encode(*value.content);
  if (value.revision) result["revision"] = codec<std::string>::encode(*value.revision);
  if (value.prompted)
    result["prompted"] = codec<holder::contract::CardPrompt>::encode(*value.prompted);
  return result;
}
inline holder::contract::CardListItem codec<holder::contract::CardListItem>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardListItem object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "project_id" && it.key() != "title" &&
        it.key() != "rel_path" && it.key() != "parent_card_id" && it.key() != "sort_key" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "deleted_at" &&
        it.key() != "card_type" && it.key() != "child_count" && it.key() != "content" &&
        it.key() != "revision" && it.key() != "prompted")
      throw std::invalid_argument("CardListItem has no field " + it.key());
  holder::contract::CardListItem out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("rel_path") && !value.at("rel_path").is_null()) {
    const auto& item = value.at("rel_path");
    out.rel_path = check_text(
        decode_field<std::string>(item, "rel_path"),
        "rel_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("rel_path is required and must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("parent_card_id")) {
    throw std::invalid_argument("parent_card_id is required");
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else {
    throw std::invalid_argument("sort_key is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = check_text(
        decode_field<std::string>(item, "card_type"),
        "card_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_type")) {
    throw std::invalid_argument("card_type is required");
  }
  if (value.contains("child_count") && !value.at("child_count").is_null()) {
    const auto& item = value.at("child_count");
    out.child_count = decode_field<std::int32_t>(item, "child_count");
  } else if (value.contains("child_count")) {
    throw std::invalid_argument("child_count must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("content")) {
    throw std::invalid_argument("content must not be null");
  }
  if (value.contains("revision") && !value.at("revision").is_null()) {
    const auto& item = value.at("revision");
    out.revision = check_text(decode_field<std::string>(item, "revision"), "revision", 40, 40);
  } else if (value.contains("revision")) {
    throw std::invalid_argument("revision must not be null");
  }
  if (value.contains("prompted") && !value.at("prompted").is_null()) {
    const auto& item = value.at("prompted");
    out.prompted = codec<holder::contract::CardPrompt>::decode(item);
  } else if (value.contains("prompted")) {
    throw std::invalid_argument("prompted must not be null");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::CardListItem>>::encode(
    const holder::contract::Page<holder::contract::CardListItem>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::CardListItem>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::CardListItem> codec<
    holder::contract::Page<holder::contract::CardListItem>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::CardListItem> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::CardListItem>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::KeptCardVersions>::encode(
    const holder::contract::KeptCardVersions& value
) {
  json result = json::object();
  result["card"] = codec<holder::contract::Card>::encode(value.card);
  result["copy_card"] = value.copy_card ? codec<holder::contract::Card>::encode(*value.copy_card)
                                        : json(nullptr);
  return result;
}
inline holder::contract::KeptCardVersions codec<holder::contract::KeptCardVersions>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a KeptCardVersions object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card" && it.key() != "copy_card")
      throw std::invalid_argument("KeptCardVersions has no field " + it.key());
  holder::contract::KeptCardVersions out;
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::Card>::decode(item);
  } else {
    throw std::invalid_argument("card is required and must not be null");
  }
  if (value.contains("copy_card") && !value.at("copy_card").is_null()) {
    const auto& item = value.at("copy_card");
    out.copy_card = codec<holder::contract::Card>::decode(item);
  } else if (!value.contains("copy_card")) {
    throw std::invalid_argument("copy_card is required");
  }
  return out;
}

inline json codec<holder::contract::MovedCard>::encode(const holder::contract::MovedCard& value) {
  json result = json::object();
  result["old_card_id"] = codec<std::string>::encode(value.old_card_id);
  result["new_card_id"] = codec<std::string>::encode(value.new_card_id);
  return result;
}
inline holder::contract::MovedCard codec<holder::contract::MovedCard>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a MovedCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "old_card_id" && it.key() != "new_card_id")
      throw std::invalid_argument("MovedCard has no field " + it.key());
  holder::contract::MovedCard out;
  if (value.contains("old_card_id") && !value.at("old_card_id").is_null()) {
    const auto& item = value.at("old_card_id");
    out.old_card_id = check_text(
        decode_field<std::string>(item, "old_card_id"),
        "old_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("old_card_id is required and must not be null");
  }
  if (value.contains("new_card_id") && !value.at("new_card_id").is_null()) {
    const auto& item = value.at("new_card_id");
    out.new_card_id = check_text(
        decode_field<std::string>(item, "new_card_id"),
        "new_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("new_card_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardsMoved>::encode(const holder::contract::CardsMoved& value) {
  json result = json::object();
  result["card"] = codec<holder::contract::Card>::encode(value.card);
  result["moved"] = codec<std::vector<holder::contract::MovedCard>>::encode(value.moved);
  result["people_left_behind"] = codec<std::vector<std::string>>::encode(value.people_left_behind);
  result["text_links_left_behind"] = codec<std::int32_t>::encode(value.text_links_left_behind);
  return result;
}
inline holder::contract::CardsMoved codec<holder::contract::CardsMoved>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardsMoved object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card" && it.key() != "moved" && it.key() != "people_left_behind" &&
        it.key() != "text_links_left_behind")
      throw std::invalid_argument("CardsMoved has no field " + it.key());
  holder::contract::CardsMoved out;
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::Card>::decode(item);
  } else {
    throw std::invalid_argument("card is required and must not be null");
  }
  if (value.contains("moved") && !value.at("moved").is_null()) {
    const auto& item = value.at("moved");
    out.moved = decode_field<std::vector<holder::contract::MovedCard>>(item, "moved");
  } else {
    throw std::invalid_argument("moved is required and must not be null");
  }
  if (value.contains("people_left_behind") && !value.at("people_left_behind").is_null()) {
    const auto& item = value.at("people_left_behind");
    out.people_left_behind = check_text_items(
        decode_field<std::vector<std::string>>(item, "people_left_behind"),
        "people_left_behind"
    );
  } else {
    throw std::invalid_argument("people_left_behind is required and must not be null");
  }
  if (value.contains("text_links_left_behind") && !value.at("text_links_left_behind").is_null()) {
    const auto& item = value.at("text_links_left_behind");
    out.text_links_left_behind = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "text_links_left_behind"),
        "text_links_left_behind",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("text_links_left_behind is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TagCount>::encode(const holder::contract::TagCount& value) {
  json result = json::object();
  result["tag"] = codec<std::string>::encode(value.tag);
  result["card_count"] = codec<std::int32_t>::encode(value.card_count);
  return result;
}
inline holder::contract::TagCount codec<holder::contract::TagCount>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a TagCount object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "tag" && it.key() != "card_count")
      throw std::invalid_argument("TagCount has no field " + it.key());
  holder::contract::TagCount out;
  if (value.contains("tag") && !value.at("tag").is_null()) {
    const auto& item = value.at("tag");
    out.tag = check_text(
        decode_field<std::string>(item, "tag"),
        "tag",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("tag is required and must not be null");
  }
  if (value.contains("card_count") && !value.at("card_count").is_null()) {
    const auto& item = value.at("card_count");
    out.card_count = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "card_count"),
        "card_count",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("card_count is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::LinkKindLabels>::encode(
    const holder::contract::LinkKindLabels& value
) {
  json result = json::object();
  result["kind"] = codec<std::string>::encode(value.kind);
  result["forward_label"] = codec<std::string>::encode(value.forward_label);
  result["reverse_label"] = codec<std::string>::encode(value.reverse_label);
  return result;
}
inline holder::contract::LinkKindLabels codec<holder::contract::LinkKindLabels>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a LinkKindLabels object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "forward_label" && it.key() != "reverse_label")
      throw std::invalid_argument("LinkKindLabels has no field " + it.key());
  holder::contract::LinkKindLabels out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("forward_label") && !value.at("forward_label").is_null()) {
    const auto& item = value.at("forward_label");
    out.forward_label = check_text(
        decode_field<std::string>(item, "forward_label"),
        "forward_label",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("forward_label is required and must not be null");
  }
  if (value.contains("reverse_label") && !value.at("reverse_label").is_null()) {
    const auto& item = value.at("reverse_label");
    out.reverse_label = check_text(
        decode_field<std::string>(item, "reverse_label"),
        "reverse_label",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("reverse_label is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Link>::encode(const holder::contract::Link& value) {
  json result = json::object();
  result["source_project_id"] = codec<std::string>::encode(value.source_project_id);
  result["source_type"] = codec<holder::contract::LinkSourceType>::encode(value.source_type);
  result["source_id"] = codec<std::string>::encode(value.source_id);
  result["target_project_id"] = codec<std::string>::encode(value.target_project_id);
  result["target_type"] = codec<holder::contract::LinkTargetType>::encode(value.target_type);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["label"] = value.label ? codec<std::string>::encode(*value.label) : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  return result;
}
inline holder::contract::Link codec<holder::contract::Link>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Link object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source_project_id" && it.key() != "source_type" && it.key() != "source_id" &&
        it.key() != "target_project_id" && it.key() != "target_type" && it.key() != "target_id" &&
        it.key() != "kind" && it.key() != "label" && it.key() != "created_at")
      throw std::invalid_argument("Link has no field " + it.key());
  holder::contract::Link out;
  if (value.contains("source_project_id") && !value.at("source_project_id").is_null()) {
    const auto& item = value.at("source_project_id");
    out.source_project_id = check_text(
        decode_field<std::string>(item, "source_project_id"),
        "source_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("source_project_id is required and must not be null");
  }
  if (value.contains("source_type") && !value.at("source_type").is_null()) {
    const auto& item = value.at("source_type");
    out.source_type = decode_field<holder::contract::LinkSourceType>(item, "source_type");
  } else {
    throw std::invalid_argument("source_type is required and must not be null");
  }
  if (value.contains("source_id") && !value.at("source_id").is_null()) {
    const auto& item = value.at("source_id");
    out.source_id = check_text(
        decode_field<std::string>(item, "source_id"),
        "source_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("source_id is required and must not be null");
  }
  if (value.contains("target_project_id") && !value.at("target_project_id").is_null()) {
    const auto& item = value.at("target_project_id");
    out.target_project_id = check_text(
        decode_field<std::string>(item, "target_project_id"),
        "target_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_project_id is required and must not be null");
  }
  if (value.contains("target_type") && !value.at("target_type").is_null()) {
    const auto& item = value.at("target_type");
    out.target_type = decode_field<holder::contract::LinkTargetType>(item, "target_type");
  } else {
    throw std::invalid_argument("target_type is required and must not be null");
  }
  if (value.contains("target_id") && !value.at("target_id").is_null()) {
    const auto& item = value.at("target_id");
    out.target_id = check_text(
        decode_field<std::string>(item, "target_id"),
        "target_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_id is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("label")) {
    throw std::invalid_argument("label is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::MilestoneDate>::encode(
    const holder::contract::MilestoneDate& value
) {
  json result = json::object();
  result["role"] = codec<std::string>::encode(value.role);
  if (value.date) result["date"] = codec<std::string>::encode(*value.date);
  if (value.datetime) result["datetime"] = codec<std::string>::encode(*value.datetime);
  return result;
}
inline holder::contract::MilestoneDate codec<holder::contract::MilestoneDate>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MilestoneDate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "role" && it.key() != "date" && it.key() != "datetime")
      throw std::invalid_argument("MilestoneDate has no field " + it.key());
  holder::contract::MilestoneDate out;
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = check_text(
        decode_field<std::string>(item, "role"),
        "role",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("role is required and must not be null");
  }
  if (value.contains("date") && !value.at("date").is_null()) {
    const auto& item = value.at("date");
    out.date = check_text(decode_field<std::string>(item, "date"), "date", 10, 10);
  } else if (value.contains("date")) {
    throw std::invalid_argument("date must not be null");
  }
  if (value.contains("datetime") && !value.at("datetime").is_null()) {
    const auto& item = value.at("datetime");
    out.datetime = check_text(decode_field<std::string>(item, "datetime"), "datetime", 20, 25);
  } else if (value.contains("datetime")) {
    throw std::invalid_argument("datetime must not be null");
  }
  return out;
}

inline json codec<holder::contract::MilestonePerson>::encode(
    const holder::contract::MilestonePerson& value
) {
  json result = json::object();
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["role"] = codec<holder::contract::MilestonePersonRole>::encode(value.role);
  return result;
}
inline holder::contract::MilestonePerson codec<holder::contract::MilestonePerson>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MilestonePerson object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "identity_id" && it.key() != "role")
      throw std::invalid_argument("MilestonePerson has no field " + it.key());
  holder::contract::MilestonePerson out;
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = decode_field<holder::contract::MilestonePersonRole>(item, "role");
  } else {
    throw std::invalid_argument("role is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::MilestoneResolution>::encode(
    const holder::contract::MilestoneResolution& value
) {
  json result = json::object();
  result["outcome"] = codec<holder::contract::MilestoneResolutionOutcome>::encode(value.outcome);
  return result;
}
inline holder::contract::MilestoneResolution codec<holder::contract::MilestoneResolution>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MilestoneResolution object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "outcome")
      throw std::invalid_argument("MilestoneResolution has no field " + it.key());
  holder::contract::MilestoneResolution out;
  if (value.contains("outcome") && !value.at("outcome").is_null()) {
    const auto& item = value.at("outcome");
    out.outcome = decode_field<holder::contract::MilestoneResolutionOutcome>(item, "outcome");
  } else {
    throw std::invalid_argument("outcome is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Milestone>::encode(const holder::contract::Milestone& value) {
  json result = json::object();
  result["milestone_id"] = codec<std::string>::encode(value.milestone_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["dates"] = codec<std::vector<holder::contract::MilestoneDate>>::encode(value.dates);
  result["kind"] = value.kind ? codec<std::string>::encode(*value.kind) : json(nullptr);
  result["description"] = value.description ? codec<std::string>::encode(*value.description)
                                            : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["people"] = codec<std::vector<holder::contract::MilestonePerson>>::encode(value.people);
  result["resolution"] = codec<holder::contract::MilestoneResolution>::encode(value.resolution);
  return result;
}
inline holder::contract::Milestone codec<holder::contract::Milestone>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Milestone object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "milestone_id" && it.key() != "project_id" && it.key() != "card_id" &&
        it.key() != "dates" && it.key() != "kind" && it.key() != "description" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "people" &&
        it.key() != "resolution")
      throw std::invalid_argument("Milestone has no field " + it.key());
  holder::contract::Milestone out;
  if (value.contains("milestone_id") && !value.at("milestone_id").is_null()) {
    const auto& item = value.at("milestone_id");
    out.milestone_id = check_text(
        decode_field<std::string>(item, "milestone_id"),
        "milestone_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("milestone_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("dates") && !value.at("dates").is_null()) {
    const auto& item = value.at("dates");
    out.dates = decode_field<std::vector<holder::contract::MilestoneDate>>(item, "dates");
  } else {
    throw std::invalid_argument("dates is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("kind")) {
    throw std::invalid_argument("kind is required");
  }
  if (value.contains("description") && !value.at("description").is_null()) {
    const auto& item = value.at("description");
    out.description = check_text(
        decode_field<std::string>(item, "description"),
        "description",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("description")) {
    throw std::invalid_argument("description is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("people") && !value.at("people").is_null()) {
    const auto& item = value.at("people");
    out.people = decode_field<std::vector<holder::contract::MilestonePerson>>(item, "people");
  } else {
    throw std::invalid_argument("people is required and must not be null");
  }
  if (value.contains("resolution") && !value.at("resolution").is_null()) {
    const auto& item = value.at("resolution");
    out.resolution = codec<holder::contract::MilestoneResolution>::decode(item);
  } else {
    throw std::invalid_argument("resolution is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::Milestone>>::encode(
    const holder::contract::Page<holder::contract::Milestone>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::Milestone>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::Milestone> codec<
    holder::contract::Page<holder::contract::Milestone>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::Milestone> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::Milestone>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::CalendarMilestone>::encode(
    const holder::contract::CalendarMilestone& value
) {
  json result = json::object();
  result["milestone_id"] = codec<std::string>::encode(value.milestone_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["dates"] = codec<std::vector<holder::contract::MilestoneDate>>::encode(value.dates);
  result["kind"] = value.kind ? codec<std::string>::encode(*value.kind) : json(nullptr);
  result["description"] = value.description ? codec<std::string>::encode(*value.description)
                                            : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["people"] = codec<std::vector<holder::contract::MilestonePerson>>::encode(value.people);
  result["resolution"] = codec<holder::contract::MilestoneResolution>::encode(value.resolution);
  result["card_title"] = codec<std::string>::encode(value.card_title);
  return result;
}
inline holder::contract::CalendarMilestone codec<holder::contract::CalendarMilestone>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CalendarMilestone object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "milestone_id" && it.key() != "project_id" && it.key() != "card_id" &&
        it.key() != "dates" && it.key() != "kind" && it.key() != "description" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "people" &&
        it.key() != "resolution" && it.key() != "card_title")
      throw std::invalid_argument("CalendarMilestone has no field " + it.key());
  holder::contract::CalendarMilestone out;
  if (value.contains("milestone_id") && !value.at("milestone_id").is_null()) {
    const auto& item = value.at("milestone_id");
    out.milestone_id = check_text(
        decode_field<std::string>(item, "milestone_id"),
        "milestone_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("milestone_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("dates") && !value.at("dates").is_null()) {
    const auto& item = value.at("dates");
    out.dates = decode_field<std::vector<holder::contract::MilestoneDate>>(item, "dates");
  } else {
    throw std::invalid_argument("dates is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("kind")) {
    throw std::invalid_argument("kind is required");
  }
  if (value.contains("description") && !value.at("description").is_null()) {
    const auto& item = value.at("description");
    out.description = check_text(
        decode_field<std::string>(item, "description"),
        "description",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("description")) {
    throw std::invalid_argument("description is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("people") && !value.at("people").is_null()) {
    const auto& item = value.at("people");
    out.people = decode_field<std::vector<holder::contract::MilestonePerson>>(item, "people");
  } else {
    throw std::invalid_argument("people is required and must not be null");
  }
  if (value.contains("resolution") && !value.at("resolution").is_null()) {
    const auto& item = value.at("resolution");
    out.resolution = codec<holder::contract::MilestoneResolution>::decode(item);
  } else {
    throw std::invalid_argument("resolution is required and must not be null");
  }
  if (value.contains("card_title") && !value.at("card_title").is_null()) {
    const auto& item = value.at("card_title");
    out.card_title = check_text(
        decode_field<std::string>(item, "card_title"),
        "card_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_title is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Calendar>::encode(const holder::contract::Calendar& value) {
  json result = json::object();
  result["milestones"] = codec<std::vector<holder::contract::CalendarMilestone>>::encode(
      value.milestones
  );
  result["created_cards"] = codec<std::vector<holder::contract::CardMetadata>>::encode(
      value.created_cards
  );
  result["updated_cards"] = codec<std::vector<holder::contract::CardMetadata>>::encode(
      value.updated_cards
  );
  return result;
}
inline holder::contract::Calendar codec<holder::contract::Calendar>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Calendar object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "milestones" && it.key() != "created_cards" && it.key() != "updated_cards")
      throw std::invalid_argument("Calendar has no field " + it.key());
  holder::contract::Calendar out;
  if (value.contains("milestones") && !value.at("milestones").is_null()) {
    const auto& item = value.at("milestones");
    out.milestones =
        decode_field<std::vector<holder::contract::CalendarMilestone>>(item, "milestones");
  } else {
    throw std::invalid_argument("milestones is required and must not be null");
  }
  if (value.contains("created_cards") && !value.at("created_cards").is_null()) {
    const auto& item = value.at("created_cards");
    out.created_cards =
        decode_field<std::vector<holder::contract::CardMetadata>>(item, "created_cards");
  } else {
    throw std::invalid_argument("created_cards is required and must not be null");
  }
  if (value.contains("updated_cards") && !value.at("updated_cards").is_null()) {
    const auto& item = value.at("updated_cards");
    out.updated_cards =
        decode_field<std::vector<holder::contract::CardMetadata>>(item, "updated_cards");
  } else {
    throw std::invalid_argument("updated_cards is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::AssetImport>::encode(const holder::contract::AssetImport& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["duplicate_reused"] = codec<bool>::encode(value.duplicate_reused);
  result["link_created"] = codec<bool>::encode(value.link_created);
  return result;
}
inline holder::contract::AssetImport codec<holder::contract::AssetImport>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a AssetImport object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "asset_id" && it.key() != "duplicate_reused" &&
        it.key() != "link_created")
      throw std::invalid_argument("AssetImport has no field " + it.key());
  holder::contract::AssetImport out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("duplicate_reused") && !value.at("duplicate_reused").is_null()) {
    const auto& item = value.at("duplicate_reused");
    out.duplicate_reused = decode_field<bool>(item, "duplicate_reused");
  } else {
    throw std::invalid_argument("duplicate_reused is required and must not be null");
  }
  if (value.contains("link_created") && !value.at("link_created").is_null()) {
    const auto& item = value.at("link_created");
    out.link_created = decode_field<bool>(item, "link_created");
  } else {
    throw std::invalid_argument("link_created is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::AssetFile>::encode(const holder::contract::AssetFile& value) {
  json result = json::object();
  result["path"] = codec<std::string>::encode(value.path);
  result["original_filename"] = codec<std::string>::encode(value.original_filename);
  result["media_type"] = codec<std::string>::encode(value.media_type);
  result["byte_size"] = codec<long long>::encode(value.byte_size);
  return result;
}
inline holder::contract::AssetFile codec<holder::contract::AssetFile>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a AssetFile object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "path" && it.key() != "original_filename" && it.key() != "media_type" &&
        it.key() != "byte_size")
      throw std::invalid_argument("AssetFile has no field " + it.key());
  holder::contract::AssetFile out;
  if (value.contains("path") && !value.at("path").is_null()) {
    const auto& item = value.at("path");
    out.path = check_text(
        decode_field<std::string>(item, "path"),
        "path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("path is required and must not be null");
  }
  if (value.contains("original_filename") && !value.at("original_filename").is_null()) {
    const auto& item = value.at("original_filename");
    out.original_filename = check_text(
        decode_field<std::string>(item, "original_filename"),
        "original_filename",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("original_filename is required and must not be null");
  }
  if (value.contains("media_type") && !value.at("media_type").is_null()) {
    const auto& item = value.at("media_type");
    out.media_type = check_text(
        decode_field<std::string>(item, "media_type"),
        "media_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("media_type is required and must not be null");
  }
  if (value.contains("byte_size") && !value.at("byte_size").is_null()) {
    const auto& item = value.at("byte_size");
    out.byte_size = decode_field<long long>(item, "byte_size");
  } else {
    throw std::invalid_argument("byte_size is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::AssetPlacement>::encode(
    const holder::contract::AssetPlacement& value
) {
  json result = json::object();
  result["placement_id"] = codec<std::string>::encode(value.placement_id);
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["encoding"] = codec<holder::contract::AssetPlacementEncoding>::encode(value.encoding);
  result["stored_byte_size"] = codec<long long>::encode(value.stored_byte_size);
  result["created_at"] = codec<long long>::encode(value.created_at);
  return result;
}
inline holder::contract::AssetPlacement codec<holder::contract::AssetPlacement>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a AssetPlacement object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "placement_id" && it.key() != "location_id" && it.key() != "encoding" &&
        it.key() != "stored_byte_size" && it.key() != "created_at")
      throw std::invalid_argument("AssetPlacement has no field " + it.key());
  holder::contract::AssetPlacement out;
  if (value.contains("placement_id") && !value.at("placement_id").is_null()) {
    const auto& item = value.at("placement_id");
    out.placement_id = check_text(
        decode_field<std::string>(item, "placement_id"),
        "placement_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("placement_id is required and must not be null");
  }
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  if (value.contains("encoding") && !value.at("encoding").is_null()) {
    const auto& item = value.at("encoding");
    out.encoding = decode_field<holder::contract::AssetPlacementEncoding>(item, "encoding");
  } else {
    throw std::invalid_argument("encoding is required and must not be null");
  }
  if (value.contains("stored_byte_size") && !value.at("stored_byte_size").is_null()) {
    const auto& item = value.at("stored_byte_size");
    out.stored_byte_size = decode_field<long long>(item, "stored_byte_size");
  } else {
    throw std::invalid_argument("stored_byte_size is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ResourceAsset>::encode(
    const holder::contract::ResourceAsset& value
) {
  json result = json::object();
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["original_filename"] = codec<std::string>::encode(value.original_filename);
  result["media_type"] = codec<std::string>::encode(value.media_type);
  result["byte_size"] = codec<long long>::encode(value.byte_size);
  result["plaintext_sha256"] = codec<std::string>::encode(value.plaintext_sha256);
  result["placements"] = codec<std::vector<holder::contract::AssetPlacement>>::encode(
      value.placements
  );
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::ResourceAsset codec<holder::contract::ResourceAsset>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceAsset object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "asset_id" && it.key() != "original_filename" && it.key() != "media_type" &&
        it.key() != "byte_size" && it.key() != "plaintext_sha256" && it.key() != "placements" &&
        it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("ResourceAsset has no field " + it.key());
  holder::contract::ResourceAsset out;
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("original_filename") && !value.at("original_filename").is_null()) {
    const auto& item = value.at("original_filename");
    out.original_filename = check_text(
        decode_field<std::string>(item, "original_filename"),
        "original_filename",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("original_filename is required and must not be null");
  }
  if (value.contains("media_type") && !value.at("media_type").is_null()) {
    const auto& item = value.at("media_type");
    out.media_type = check_text(
        decode_field<std::string>(item, "media_type"),
        "media_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("media_type is required and must not be null");
  }
  if (value.contains("byte_size") && !value.at("byte_size").is_null()) {
    const auto& item = value.at("byte_size");
    out.byte_size = decode_field<long long>(item, "byte_size");
  } else {
    throw std::invalid_argument("byte_size is required and must not be null");
  }
  if (value.contains("plaintext_sha256") && !value.at("plaintext_sha256").is_null()) {
    const auto& item = value.at("plaintext_sha256");
    out.plaintext_sha256 = check_text(
        decode_field<std::string>(item, "plaintext_sha256"),
        "plaintext_sha256",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("plaintext_sha256 is required and must not be null");
  }
  if (value.contains("placements") && !value.at("placements").is_null()) {
    const auto& item = value.at("placements");
    out.placements =
        decode_field<std::vector<holder::contract::AssetPlacement>>(item, "placements");
  } else {
    throw std::invalid_argument("placements is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Resource>::encode(const holder::contract::Resource& value) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["type"] = codec<std::string>::encode(value.type);
  result["label"] = codec<std::string>::encode(value.label);
  result["metadata"] = codec<std::map<std::string, std::vector<std::string>>>::encode(value.metadata
  );
  result["assets"] = codec<std::vector<holder::contract::ResourceAsset>>::encode(value.assets);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::Resource codec<holder::contract::Resource>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Resource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "project_id" && it.key() != "type" &&
        it.key() != "label" && it.key() != "metadata" && it.key() != "assets" &&
        it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("Resource has no field " + it.key());
  holder::contract::Resource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = check_text(
        decode_field<std::string>(item, "type"),
        "type",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("metadata") && !value.at("metadata").is_null()) {
    const auto& item = value.at("metadata");
    out.metadata = check_text_entries(
        decode_field<std::map<std::string, std::vector<std::string>>>(item, "metadata"),
        "metadata"
    );
  } else {
    throw std::invalid_argument("metadata is required and must not be null");
  }
  if (value.contains("assets") && !value.at("assets").is_null()) {
    const auto& item = value.at("assets");
    out.assets = decode_field<std::vector<holder::contract::ResourceAsset>>(item, "assets");
  } else {
    throw std::invalid_argument("assets is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DocumentRevision>::encode(
    const holder::contract::DocumentRevision& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["revision_oid"] = codec<std::string>::encode(value.revision_oid);
  return result;
}
inline holder::contract::DocumentRevision codec<holder::contract::DocumentRevision>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DocumentRevision object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "revision_oid")
      throw std::invalid_argument("DocumentRevision has no field " + it.key());
  holder::contract::DocumentRevision out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("revision_oid") && !value.at("revision_oid").is_null()) {
    const auto& item = value.at("revision_oid");
    out.revision_oid =
        check_text(decode_field<std::string>(item, "revision_oid"), "revision_oid", 40, 40);
  } else {
    throw std::invalid_argument("revision_oid is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TranslationPage>::encode(
    const holder::contract::TranslationPage& value
) {
  json result = json::object();
  result["source_page_number"] = codec<std::int32_t>::encode(value.source_page_number);
  result["text"] = codec<std::string>::encode(value.text);
  if (value.language_unclassified)
    result["language_unclassified"] = codec<bool>::encode(*value.language_unclassified);
  return result;
}
inline holder::contract::TranslationPage codec<holder::contract::TranslationPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TranslationPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source_page_number" && it.key() != "text" &&
        it.key() != "language_unclassified")
      throw std::invalid_argument("TranslationPage has no field " + it.key());
  holder::contract::TranslationPage out;
  if (value.contains("source_page_number") && !value.at("source_page_number").is_null()) {
    const auto& item = value.at("source_page_number");
    out.source_page_number = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "source_page_number"),
        "source_page_number",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("source_page_number is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("language_unclassified") && !value.at("language_unclassified").is_null()) {
    const auto& item = value.at("language_unclassified");
    out.language_unclassified = decode_field<bool>(item, "language_unclassified");
  } else if (value.contains("language_unclassified")) {
    throw std::invalid_argument("language_unclassified must not be null");
  }
  return out;
}

inline json codec<holder::contract::TranslationProvenance>::encode(
    const holder::contract::TranslationProvenance& value
) {
  json result = json::object();
  result["processor"] = codec<std::string>::encode(value.processor);
  result["processor_version"] = codec<std::string>::encode(value.processor_version);
  result["model"] = value.model ? codec<std::string>::encode(*value.model) : json(nullptr);
  result["instructions"] = value.instructions ? codec<std::string>::encode(*value.instructions)
                                              : json(nullptr);
  result["source_language"] = value.source_language
                                  ? codec<std::string>::encode(*value.source_language)
                                  : json(nullptr);
  return result;
}
inline holder::contract::TranslationProvenance codec<
    holder::contract::TranslationProvenance>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a TranslationProvenance object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "processor" && it.key() != "processor_version" && it.key() != "model" &&
        it.key() != "instructions" && it.key() != "source_language")
      throw std::invalid_argument("TranslationProvenance has no field " + it.key());
  holder::contract::TranslationProvenance out;
  if (value.contains("processor") && !value.at("processor").is_null()) {
    const auto& item = value.at("processor");
    out.processor = check_text(
        decode_field<std::string>(item, "processor"),
        "processor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor is required and must not be null");
  }
  if (value.contains("processor_version") && !value.at("processor_version").is_null()) {
    const auto& item = value.at("processor_version");
    out.processor_version = check_text(
        decode_field<std::string>(item, "processor_version"),
        "processor_version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor_version is required and must not be null");
  }
  if (value.contains("model") && !value.at("model").is_null()) {
    const auto& item = value.at("model");
    out.model = check_text(
        decode_field<std::string>(item, "model"),
        "model",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("instructions") && !value.at("instructions").is_null()) {
    const auto& item = value.at("instructions");
    out.instructions = check_text(
        decode_field<std::string>(item, "instructions"),
        "instructions",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source_language") && !value.at("source_language").is_null()) {
    const auto& item = value.at("source_language");
    out.source_language = check_text(
        decode_field<std::string>(item, "source_language"),
        "source_language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::Translation>::encode(const holder::contract::Translation& value
) {
  json result = json::object();
  result["source"] = codec<holder::contract::DocumentRevision>::encode(value.source);
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["pages"] = codec<std::vector<holder::contract::TranslationPage>>::encode(value.pages);
  result["provenance"] = codec<holder::contract::TranslationProvenance>::encode(value.provenance);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  result["source_title"] = value.source_title ? codec<std::string>::encode(*value.source_title)
                                              : json(nullptr);
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["current_source_title"] = value.current_source_title
                                       ? codec<std::string>::encode(*value.current_source_title)
                                       : json(nullptr);
  return result;
}
inline holder::contract::Translation codec<holder::contract::Translation>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a Translation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source" && it.key() != "target_language" && it.key() != "pages" &&
        it.key() != "provenance" && it.key() != "title" && it.key() != "source_title" &&
        it.key() != "resource_id" && it.key() != "project_id" && it.key() != "created_at" &&
        it.key() != "current_source_title")
      throw std::invalid_argument("Translation has no field " + it.key());
  holder::contract::Translation out;
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::DocumentRevision>::decode(item);
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("target_language") && !value.at("target_language").is_null()) {
    const auto& item = value.at("target_language");
    out.target_language = check_text(
        decode_field<std::string>(item, "target_language"),
        "target_language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_language is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::TranslationPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  if (value.contains("provenance") && !value.at("provenance").is_null()) {
    const auto& item = value.at("provenance");
    out.provenance = codec<holder::contract::TranslationProvenance>::decode(item);
  } else {
    throw std::invalid_argument("provenance is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source_title") && !value.at("source_title").is_null()) {
    const auto& item = value.at("source_title");
    out.source_title = check_text(
        decode_field<std::string>(item, "source_title"),
        "source_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("current_source_title") && !value.at("current_source_title").is_null()) {
    const auto& item = value.at("current_source_title");
    out.current_source_title = check_text(
        decode_field<std::string>(item, "current_source_title"),
        "current_source_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::TranslationReference>::encode(
    const holder::contract::TranslationReference& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["label"] = codec<std::string>::encode(value.label);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["automatic"] = codec<bool>::encode(value.automatic);
  result["source_is_current"] = value.source_is_current
                                    ? codec<bool>::encode(*value.source_is_current)
                                    : json(nullptr);
  return result;
}
inline holder::contract::TranslationReference codec<holder::contract::TranslationReference>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TranslationReference object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "label" && it.key() != "created_at" &&
        it.key() != "automatic" && it.key() != "source_is_current")
      throw std::invalid_argument("TranslationReference has no field " + it.key());
  holder::contract::TranslationReference out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("automatic") && !value.at("automatic").is_null()) {
    const auto& item = value.at("automatic");
    out.automatic = decode_field<bool>(item, "automatic");
  } else {
    throw std::invalid_argument("automatic is required and must not be null");
  }
  if (value.contains("source_is_current") && !value.at("source_is_current").is_null()) {
    const auto& item = value.at("source_is_current");
    out.source_is_current = decode_field<bool>(item, "source_is_current");
  }
  return out;
}

inline json codec<holder::contract::ExtractionSaveResult>::encode(
    const holder::contract::ExtractionSaveResult& value
) {
  json result = json::object();
  result["saved"] = codec<bool>::encode(value.saved);
  return result;
}
inline holder::contract::ExtractionSaveResult codec<holder::contract::ExtractionSaveResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ExtractionSaveResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "saved")
      throw std::invalid_argument("ExtractionSaveResult has no field " + it.key());
  holder::contract::ExtractionSaveResult out;
  if (value.contains("saved") && !value.at("saved").is_null()) {
    const auto& item = value.at("saved");
    out.saved = decode_field<bool>(item, "saved");
  } else {
    throw std::invalid_argument("saved is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::OcrPage>::encode(const holder::contract::OcrPage& value) {
  json result = json::object();
  result["page_number"] = codec<std::int32_t>::encode(value.page_number);
  return result;
}
inline holder::contract::OcrPage codec<holder::contract::OcrPage>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a OcrPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "page_number") throw std::invalid_argument("OcrPage has no field " + it.key());
  holder::contract::OcrPage out;
  if (value.contains("page_number") && !value.at("page_number").is_null()) {
    const auto& item = value.at("page_number");
    out.page_number = decode_field<std::int32_t>(item, "page_number");
  } else {
    throw std::invalid_argument("page_number is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeferredPdfOcr>::encode(
    const holder::contract::DeferredPdfOcr& value
) {
  json result = json::object();
  result["revision"] = value.revision ? codec<std::string>::encode(*value.revision) : json(nullptr);
  result["pages"] = codec<std::vector<holder::contract::OcrPage>>::encode(value.pages);
  return result;
}
inline holder::contract::DeferredPdfOcr codec<holder::contract::DeferredPdfOcr>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeferredPdfOcr object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "revision" && it.key() != "pages")
      throw std::invalid_argument("DeferredPdfOcr has no field " + it.key());
  holder::contract::DeferredPdfOcr out;
  if (value.contains("revision") && !value.at("revision").is_null()) {
    const auto& item = value.at("revision");
    out.revision = check_text(
        decode_field<std::string>(item, "revision"),
        "revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("revision")) {
    throw std::invalid_argument("revision is required");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::OcrPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ExtractionPage>::encode(
    const holder::contract::ExtractionPage& value
) {
  json result = json::object();
  result["page_number"] = codec<std::int32_t>::encode(value.page_number);
  result["text"] = codec<std::string>::encode(value.text);
  return result;
}
inline holder::contract::ExtractionPage codec<holder::contract::ExtractionPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ExtractionPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "page_number" && it.key() != "text")
      throw std::invalid_argument("ExtractionPage has no field " + it.key());
  holder::contract::ExtractionPage out;
  if (value.contains("page_number") && !value.at("page_number").is_null()) {
    const auto& item = value.at("page_number");
    out.page_number = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "page_number"),
        "page_number",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("page_number is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PinnedExtraction>::encode(
    const holder::contract::PinnedExtraction& value
) {
  json result = json::object();
  result["source"] = codec<holder::contract::DocumentRevision>::encode(value.source);
  result["pages"] = codec<std::vector<holder::contract::ExtractionPage>>::encode(value.pages);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  return result;
}
inline holder::contract::PinnedExtraction codec<holder::contract::PinnedExtraction>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PinnedExtraction object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source" && it.key() != "pages" && it.key() != "title")
      throw std::invalid_argument("PinnedExtraction has no field " + it.key());
  holder::contract::PinnedExtraction out;
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::DocumentRevision>::decode(item);
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::ExtractionPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::AutomaticTranslationSource>::encode(
    const holder::contract::AutomaticTranslationSource& value
) {
  json result = json::object();
  result["pinned"] = value.pinned ? codec<holder::contract::PinnedExtraction>::encode(*value.pinned)
                                  : json(nullptr);
  return result;
}
inline holder::contract::AutomaticTranslationSource codec<
    holder::contract::AutomaticTranslationSource>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a AutomaticTranslationSource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pinned")
      throw std::invalid_argument("AutomaticTranslationSource has no field " + it.key());
  holder::contract::AutomaticTranslationSource out;
  if (value.contains("pinned") && !value.at("pinned").is_null()) {
    const auto& item = value.at("pinned");
    out.pinned = codec<holder::contract::PinnedExtraction>::decode(item);
  } else if (!value.contains("pinned")) {
    throw std::invalid_argument("pinned is required");
  }
  return out;
}

inline json codec<holder::contract::AutomaticTranslationSave>::encode(
    const holder::contract::AutomaticTranslationSave& value
) {
  json result = json::object();
  result["saved"] = value.saved ? codec<holder::contract::Translation>::encode(*value.saved)
                                : json(nullptr);
  return result;
}
inline holder::contract::AutomaticTranslationSave codec<
    holder::contract::AutomaticTranslationSave>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a AutomaticTranslationSave object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "saved")
      throw std::invalid_argument("AutomaticTranslationSave has no field " + it.key());
  holder::contract::AutomaticTranslationSave out;
  if (value.contains("saved") && !value.at("saved").is_null()) {
    const auto& item = value.at("saved");
    out.saved = codec<holder::contract::Translation>::decode(item);
  } else if (!value.contains("saved")) {
    throw std::invalid_argument("saved is required");
  }
  return out;
}

inline json codec<holder::contract::AttachmentTranslation>::encode(
    const holder::contract::AttachmentTranslation& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["source_language"] = value.source_language
                                  ? codec<std::string>::encode(*value.source_language)
                                  : json(nullptr);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  result["processor"] = codec<std::string>::encode(value.processor);
  result["automatic"] = codec<bool>::encode(value.automatic);
  result["source_is_current"] = value.source_is_current
                                    ? codec<bool>::encode(*value.source_is_current)
                                    : json(nullptr);
  return result;
}
inline holder::contract::AttachmentTranslation codec<
    holder::contract::AttachmentTranslation>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a AttachmentTranslation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "target_language" &&
        it.key() != "source_language" && it.key() != "title" && it.key() != "processor" &&
        it.key() != "automatic" && it.key() != "source_is_current")
      throw std::invalid_argument("AttachmentTranslation has no field " + it.key());
  holder::contract::AttachmentTranslation out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("target_language") && !value.at("target_language").is_null()) {
    const auto& item = value.at("target_language");
    out.target_language = check_text(
        decode_field<std::string>(item, "target_language"),
        "target_language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_language is required and must not be null");
  }
  if (value.contains("source_language") && !value.at("source_language").is_null()) {
    const auto& item = value.at("source_language");
    out.source_language = check_text(
        decode_field<std::string>(item, "source_language"),
        "source_language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("source_language")) {
    throw std::invalid_argument("source_language is required");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("title")) {
    throw std::invalid_argument("title is required");
  }
  if (value.contains("processor") && !value.at("processor").is_null()) {
    const auto& item = value.at("processor");
    out.processor = check_text(
        decode_field<std::string>(item, "processor"),
        "processor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor is required and must not be null");
  }
  if (value.contains("automatic") && !value.at("automatic").is_null()) {
    const auto& item = value.at("automatic");
    out.automatic = decode_field<bool>(item, "automatic");
  } else {
    throw std::invalid_argument("automatic is required and must not be null");
  }
  if (value.contains("source_is_current") && !value.at("source_is_current").is_null()) {
    const auto& item = value.at("source_is_current");
    out.source_is_current = decode_field<bool>(item, "source_is_current");
  } else if (!value.contains("source_is_current")) {
    throw std::invalid_argument("source_is_current is required");
  }
  return out;
}

inline json codec<holder::contract::AttachmentSummary>::encode(
    const holder::contract::AttachmentSummary& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["file_name"] = codec<std::string>::encode(value.file_name);
  result["media_type"] = codec<std::string>::encode(value.media_type);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  result["page_count"] = value.page_count ? codec<std::int32_t>::encode(*value.page_count)
                                          : json(nullptr);
  result["extraction_id"] = value.extraction_id ? codec<std::string>::encode(*value.extraction_id)
                                                : json(nullptr);
  result["translations"] = codec<std::vector<holder::contract::AttachmentTranslation>>::encode(
      value.translations
  );
  return result;
}
inline holder::contract::AttachmentSummary codec<holder::contract::AttachmentSummary>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a AttachmentSummary object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "asset_id" && it.key() != "file_name" &&
        it.key() != "media_type" && it.key() != "title" && it.key() != "page_count" &&
        it.key() != "extraction_id" && it.key() != "translations")
      throw std::invalid_argument("AttachmentSummary has no field " + it.key());
  holder::contract::AttachmentSummary out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("file_name") && !value.at("file_name").is_null()) {
    const auto& item = value.at("file_name");
    out.file_name = check_text(
        decode_field<std::string>(item, "file_name"),
        "file_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("file_name is required and must not be null");
  }
  if (value.contains("media_type") && !value.at("media_type").is_null()) {
    const auto& item = value.at("media_type");
    out.media_type = check_text(
        decode_field<std::string>(item, "media_type"),
        "media_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("media_type is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("title")) {
    throw std::invalid_argument("title is required");
  }
  if (value.contains("page_count") && !value.at("page_count").is_null()) {
    const auto& item = value.at("page_count");
    out.page_count = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "page_count"),
        "page_count",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else if (!value.contains("page_count")) {
    throw std::invalid_argument("page_count is required");
  }
  if (value.contains("extraction_id") && !value.at("extraction_id").is_null()) {
    const auto& item = value.at("extraction_id");
    out.extraction_id = check_text(
        decode_field<std::string>(item, "extraction_id"),
        "extraction_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("extraction_id")) {
    throw std::invalid_argument("extraction_id is required");
  }
  if (value.contains("translations") && !value.at("translations").is_null()) {
    const auto& item = value.at("translations");
    out.translations =
        decode_field<std::vector<holder::contract::AttachmentTranslation>>(item, "translations");
  } else {
    throw std::invalid_argument("translations is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ExtractionSource>::encode(
    const holder::contract::ExtractionSource& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["plaintext_sha256"] = codec<std::string>::encode(value.plaintext_sha256);
  return result;
}
inline holder::contract::ExtractionSource codec<holder::contract::ExtractionSource>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ExtractionSource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "asset_id" && it.key() != "plaintext_sha256")
      throw std::invalid_argument("ExtractionSource has no field " + it.key());
  holder::contract::ExtractionSource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("plaintext_sha256") && !value.at("plaintext_sha256").is_null()) {
    const auto& item = value.at("plaintext_sha256");
    out.plaintext_sha256 =
        check_text(decode_field<std::string>(item, "plaintext_sha256"), "plaintext_sha256", 64, 64);
  } else {
    throw std::invalid_argument("plaintext_sha256 is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ExtractionProvenance>::encode(
    const holder::contract::ExtractionProvenance& value
) {
  json result = json::object();
  result["operation"] = codec<std::string>::encode(value.operation);
  result["processor"] = codec<std::string>::encode(value.processor);
  result["processor_version"] = codec<std::string>::encode(value.processor_version);
  result["text_layout"] = codec<std::string>::encode(value.text_layout);
  return result;
}
inline holder::contract::ExtractionProvenance codec<holder::contract::ExtractionProvenance>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ExtractionProvenance object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "operation" && it.key() != "processor" && it.key() != "processor_version" &&
        it.key() != "text_layout")
      throw std::invalid_argument("ExtractionProvenance has no field " + it.key());
  holder::contract::ExtractionProvenance out;
  if (value.contains("operation") && !value.at("operation").is_null()) {
    const auto& item = value.at("operation");
    out.operation = check_text(
        decode_field<std::string>(item, "operation"),
        "operation",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("operation is required and must not be null");
  }
  if (value.contains("processor") && !value.at("processor").is_null()) {
    const auto& item = value.at("processor");
    out.processor = check_text(
        decode_field<std::string>(item, "processor"),
        "processor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor is required and must not be null");
  }
  if (value.contains("processor_version") && !value.at("processor_version").is_null()) {
    const auto& item = value.at("processor_version");
    out.processor_version = check_text(
        decode_field<std::string>(item, "processor_version"),
        "processor_version",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor_version is required and must not be null");
  }
  if (value.contains("text_layout") && !value.at("text_layout").is_null()) {
    const auto& item = value.at("text_layout");
    out.text_layout = check_text(
        decode_field<std::string>(item, "text_layout"),
        "text_layout",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text_layout is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DocumentTitle>::encode(
    const holder::contract::DocumentTitle& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["method"] = codec<std::string>::encode(value.method);
  return result;
}
inline holder::contract::DocumentTitle codec<holder::contract::DocumentTitle>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DocumentTitle object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "method")
      throw std::invalid_argument("DocumentTitle has no field " + it.key());
  holder::contract::DocumentTitle out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("method") && !value.at("method").is_null()) {
    const auto& item = value.at("method");
    out.method = check_text(
        decode_field<std::string>(item, "method"),
        "method",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("method is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Extraction>::encode(const holder::contract::Extraction& value) {
  json result = json::object();
  result["extraction_id"] = codec<std::string>::encode(value.extraction_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["source"] = codec<holder::contract::ExtractionSource>::encode(value.source);
  result["provenance"] = codec<holder::contract::ExtractionProvenance>::encode(value.provenance);
  result["pages"] = codec<std::vector<holder::contract::ExtractionPage>>::encode(value.pages);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["title"] = value.title ? codec<holder::contract::DocumentTitle>::encode(*value.title)
                                : json(nullptr);
  return result;
}
inline holder::contract::Extraction codec<holder::contract::Extraction>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Extraction object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "extraction_id" && it.key() != "project_id" && it.key() != "source" &&
        it.key() != "provenance" && it.key() != "pages" && it.key() != "created_at" &&
        it.key() != "title")
      throw std::invalid_argument("Extraction has no field " + it.key());
  holder::contract::Extraction out;
  if (value.contains("extraction_id") && !value.at("extraction_id").is_null()) {
    const auto& item = value.at("extraction_id");
    out.extraction_id = check_text(
        decode_field<std::string>(item, "extraction_id"),
        "extraction_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("extraction_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ExtractionSource>::decode(item);
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("provenance") && !value.at("provenance").is_null()) {
    const auto& item = value.at("provenance");
    out.provenance = codec<holder::contract::ExtractionProvenance>::decode(item);
  } else {
    throw std::invalid_argument("provenance is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::ExtractionPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = codec<holder::contract::DocumentTitle>::decode(item);
  }
  return out;
}

inline json codec<holder::contract::OcrProvenance>::encode(
    const holder::contract::OcrProvenance& value
) {
  json result = json::object();
  result["processor_version"] = codec<std::string>::encode(value.processor_version);
  result["language"] = codec<std::string>::encode(value.language);
  result["pages"] = codec<std::vector<holder::contract::OcrPage>>::encode(value.pages);
  return result;
}
inline holder::contract::OcrProvenance codec<holder::contract::OcrProvenance>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a OcrProvenance object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "processor_version" && it.key() != "language" && it.key() != "pages")
      throw std::invalid_argument("OcrProvenance has no field " + it.key());
  holder::contract::OcrProvenance out;
  if (value.contains("processor_version") && !value.at("processor_version").is_null()) {
    const auto& item = value.at("processor_version");
    out.processor_version = check_text(
        decode_field<std::string>(item, "processor_version"),
        "processor_version",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("processor_version is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("language is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::OcrPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Project>::encode(const holder::contract::Project& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["root_path"] = codec<std::string>::encode(value.root_path);
  result["git_remote_url"] = value.git_remote_url
                                 ? codec<std::string>::encode(*value.git_remote_url)
                                 : json(nullptr);
  result["git_provider"] = value.git_provider ? codec<std::string>::encode(*value.git_provider)
                                              : json(nullptr);
  result["privacy_mode"] = codec<holder::contract::ProjectPrivacyMode>::encode(value.privacy_mode);
  result["project_key_id"] = value.project_key_id
                                 ? codec<std::string>::encode(*value.project_key_id)
                                 : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["is_home"] = codec<bool>::encode(value.is_home);
  result["can_be_shared"] = codec<bool>::encode(value.can_be_shared);
  return result;
}
inline holder::contract::Project codec<holder::contract::Project>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Project object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "name" && it.key() != "root_path" &&
        it.key() != "git_remote_url" && it.key() != "git_provider" && it.key() != "privacy_mode" &&
        it.key() != "project_key_id" && it.key() != "created_at" && it.key() != "updated_at" &&
        it.key() != "is_home" && it.key() != "can_be_shared")
      throw std::invalid_argument("Project has no field " + it.key());
  holder::contract::Project out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("root_path") && !value.at("root_path").is_null()) {
    const auto& item = value.at("root_path");
    out.root_path = check_text(
        decode_field<std::string>(item, "root_path"),
        "root_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("root_path is required and must not be null");
  }
  if (value.contains("git_remote_url") && !value.at("git_remote_url").is_null()) {
    const auto& item = value.at("git_remote_url");
    out.git_remote_url = check_text(
        decode_field<std::string>(item, "git_remote_url"),
        "git_remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("git_remote_url")) {
    throw std::invalid_argument("git_remote_url is required");
  }
  if (value.contains("git_provider") && !value.at("git_provider").is_null()) {
    const auto& item = value.at("git_provider");
    out.git_provider = check_text(
        decode_field<std::string>(item, "git_provider"),
        "git_provider",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("git_provider")) {
    throw std::invalid_argument("git_provider is required");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode = decode_field<holder::contract::ProjectPrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("project_key_id") && !value.at("project_key_id").is_null()) {
    const auto& item = value.at("project_key_id");
    out.project_key_id = check_text(
        decode_field<std::string>(item, "project_key_id"),
        "project_key_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("project_key_id")) {
    throw std::invalid_argument("project_key_id is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("is_home") && !value.at("is_home").is_null()) {
    const auto& item = value.at("is_home");
    out.is_home = decode_field<bool>(item, "is_home");
  } else {
    throw std::invalid_argument("is_home is required and must not be null");
  }
  if (value.contains("can_be_shared") && !value.at("can_be_shared").is_null()) {
    const auto& item = value.at("can_be_shared");
    out.can_be_shared = decode_field<bool>(item, "can_be_shared");
  } else {
    throw std::invalid_argument("can_be_shared is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::HomeProject>::encode(const holder::contract::HomeProject& value
) {
  json result = json::object();
  result["project"] = value.project ? codec<holder::contract::Project>::encode(*value.project)
                                    : json(nullptr);
  return result;
}
inline holder::contract::HomeProject codec<holder::contract::HomeProject>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HomeProject object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project") throw std::invalid_argument("HomeProject has no field " + it.key());
  holder::contract::HomeProject out;
  if (value.contains("project") && !value.at("project").is_null()) {
    const auto& item = value.at("project");
    out.project = codec<holder::contract::Project>::decode(item);
  } else if (!value.contains("project")) {
    throw std::invalid_argument("project is required");
  }
  return out;
}

inline json codec<holder::contract::ProjectListItem>::encode(
    const holder::contract::ProjectListItem& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["root_path"] = codec<std::string>::encode(value.root_path);
  result["git_remote_url"] = value.git_remote_url
                                 ? codec<std::string>::encode(*value.git_remote_url)
                                 : json(nullptr);
  result["git_provider"] = value.git_provider ? codec<std::string>::encode(*value.git_provider)
                                              : json(nullptr);
  result["privacy_mode"] = codec<holder::contract::ProjectPrivacyMode>::encode(value.privacy_mode);
  result["project_key_id"] = value.project_key_id
                                 ? codec<std::string>::encode(*value.project_key_id)
                                 : json(nullptr);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["is_home"] = codec<bool>::encode(value.is_home);
  result["can_be_shared"] = codec<bool>::encode(value.can_be_shared);
  if (value.card_count) result["card_count"] = codec<std::int32_t>::encode(*value.card_count);
  if (value.root_card_count)
    result["root_card_count"] = codec<std::int32_t>::encode(*value.root_card_count);
  return result;
}
inline holder::contract::ProjectListItem codec<holder::contract::ProjectListItem>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectListItem object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "name" && it.key() != "root_path" &&
        it.key() != "git_remote_url" && it.key() != "git_provider" && it.key() != "privacy_mode" &&
        it.key() != "project_key_id" && it.key() != "created_at" && it.key() != "updated_at" &&
        it.key() != "is_home" && it.key() != "can_be_shared" && it.key() != "card_count" &&
        it.key() != "root_card_count")
      throw std::invalid_argument("ProjectListItem has no field " + it.key());
  holder::contract::ProjectListItem out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("root_path") && !value.at("root_path").is_null()) {
    const auto& item = value.at("root_path");
    out.root_path = check_text(
        decode_field<std::string>(item, "root_path"),
        "root_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("root_path is required and must not be null");
  }
  if (value.contains("git_remote_url") && !value.at("git_remote_url").is_null()) {
    const auto& item = value.at("git_remote_url");
    out.git_remote_url = check_text(
        decode_field<std::string>(item, "git_remote_url"),
        "git_remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("git_remote_url")) {
    throw std::invalid_argument("git_remote_url is required");
  }
  if (value.contains("git_provider") && !value.at("git_provider").is_null()) {
    const auto& item = value.at("git_provider");
    out.git_provider = check_text(
        decode_field<std::string>(item, "git_provider"),
        "git_provider",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("git_provider")) {
    throw std::invalid_argument("git_provider is required");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode = decode_field<holder::contract::ProjectPrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("project_key_id") && !value.at("project_key_id").is_null()) {
    const auto& item = value.at("project_key_id");
    out.project_key_id = check_text(
        decode_field<std::string>(item, "project_key_id"),
        "project_key_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("project_key_id")) {
    throw std::invalid_argument("project_key_id is required");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("is_home") && !value.at("is_home").is_null()) {
    const auto& item = value.at("is_home");
    out.is_home = decode_field<bool>(item, "is_home");
  } else {
    throw std::invalid_argument("is_home is required and must not be null");
  }
  if (value.contains("can_be_shared") && !value.at("can_be_shared").is_null()) {
    const auto& item = value.at("can_be_shared");
    out.can_be_shared = decode_field<bool>(item, "can_be_shared");
  } else {
    throw std::invalid_argument("can_be_shared is required and must not be null");
  }
  if (value.contains("card_count") && !value.at("card_count").is_null()) {
    const auto& item = value.at("card_count");
    out.card_count = decode_field<std::int32_t>(item, "card_count");
  } else if (value.contains("card_count")) {
    throw std::invalid_argument("card_count must not be null");
  }
  if (value.contains("root_card_count") && !value.at("root_card_count").is_null()) {
    const auto& item = value.at("root_card_count");
    out.root_card_count = decode_field<std::int32_t>(item, "root_card_count");
  } else if (value.contains("root_card_count")) {
    throw std::invalid_argument("root_card_count must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectCardActivity>::encode(
    const holder::contract::ProjectCardActivity& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_count"] = codec<std::int32_t>::encode(value.card_count);
  if (value.last_card_change_at)
    result["last_card_change_at"] = codec<long long>::encode(*value.last_card_change_at);
  return result;
}
inline holder::contract::ProjectCardActivity codec<holder::contract::ProjectCardActivity>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectCardActivity object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_count" && it.key() != "last_card_change_at")
      throw std::invalid_argument("ProjectCardActivity has no field " + it.key());
  holder::contract::ProjectCardActivity out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_count") && !value.at("card_count").is_null()) {
    const auto& item = value.at("card_count");
    out.card_count = decode_field<std::int32_t>(item, "card_count");
  } else {
    throw std::invalid_argument("card_count is required and must not be null");
  }
  if (value.contains("last_card_change_at") && !value.at("last_card_change_at").is_null()) {
    const auto& item = value.at("last_card_change_at");
    out.last_card_change_at = decode_field<long long>(item, "last_card_change_at");
  } else if (value.contains("last_card_change_at")) {
    throw std::invalid_argument("last_card_change_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::MissingProject>::encode(
    const holder::contract::MissingProject& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["name"] = value.name ? codec<std::string>::encode(*value.name) : json(nullptr);
  result["reason"] = codec<holder::contract::MissingProjectReason>::encode(value.reason);
  result["can_be_opened"] = codec<bool>::encode(value.can_be_opened);
  result["error"] = value.error ? codec<std::string>::encode(*value.error) : json(nullptr);
  return result;
}
inline holder::contract::MissingProject codec<holder::contract::MissingProject>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MissingProject object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "name" && it.key() != "reason" &&
        it.key() != "can_be_opened" && it.key() != "error")
      throw std::invalid_argument("MissingProject has no field " + it.key());
  holder::contract::MissingProject out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("name")) {
    throw std::invalid_argument("name is required");
  }
  if (value.contains("reason") && !value.at("reason").is_null()) {
    const auto& item = value.at("reason");
    out.reason = decode_field<holder::contract::MissingProjectReason>(item, "reason");
  } else {
    throw std::invalid_argument("reason is required and must not be null");
  }
  if (value.contains("can_be_opened") && !value.at("can_be_opened").is_null()) {
    const auto& item = value.at("can_be_opened");
    out.can_be_opened = decode_field<bool>(item, "can_be_opened");
  } else {
    throw std::invalid_argument("can_be_opened is required and must not be null");
  }
  if (value.contains("error") && !value.at("error").is_null()) {
    const auto& item = value.at("error");
    out.error = check_text(
        decode_field<std::string>(item, "error"),
        "error",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("error")) {
    throw std::invalid_argument("error is required");
  }
  return out;
}

inline json codec<holder::contract::ProjectSettings>::encode(
    const holder::contract::ProjectSettings& value
) {
  json result = json::object();
  result["card_titles_in_git_history"] = codec<bool>::encode(value.card_titles_in_git_history);
  return result;
}
inline holder::contract::ProjectSettings codec<holder::contract::ProjectSettings>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectSettings object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_titles_in_git_history")
      throw std::invalid_argument("ProjectSettings has no field " + it.key());
  holder::contract::ProjectSettings out;
  if (value.contains("card_titles_in_git_history") &&
      !value.at("card_titles_in_git_history").is_null()) {
    const auto& item = value.at("card_titles_in_git_history");
    out.card_titles_in_git_history = decode_field<bool>(item, "card_titles_in_git_history");
  } else {
    throw std::invalid_argument("card_titles_in_git_history is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectDevice>::encode(
    const holder::contract::ProjectDevice& value
) {
  json result = json::object();
  result["deploy_key_id"] = codec<long long>::encode(value.deploy_key_id);
  result["key_fingerprint"] = codec<std::string>::encode(value.key_fingerprint);
  result["repository"] = value.repository ? codec<std::string>::encode(*value.repository)
                                          : json(nullptr);
  result["device_name"] = value.device_name ? codec<std::string>::encode(*value.device_name)
                                            : json(nullptr);
  result["host_user_id"] = value.host_user_id ? codec<long long>::encode(*value.host_user_id)
                                              : json(nullptr);
  result["host_login"] = value.host_login ? codec<std::string>::encode(*value.host_login)
                                          : json(nullptr);
  result["request_number"] = value.request_number
                                 ? codec<std::int32_t>::encode(*value.request_number)
                                 : json(nullptr);
  result["added_at"] = codec<long long>::encode(value.added_at);
  result["added_by"] = value.added_by ? codec<std::string>::encode(*value.added_by) : json(nullptr);
  return result;
}
inline holder::contract::ProjectDevice codec<holder::contract::ProjectDevice>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectDevice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "deploy_key_id" && it.key() != "key_fingerprint" && it.key() != "repository" &&
        it.key() != "device_name" && it.key() != "host_user_id" && it.key() != "host_login" &&
        it.key() != "request_number" && it.key() != "added_at" && it.key() != "added_by")
      throw std::invalid_argument("ProjectDevice has no field " + it.key());
  holder::contract::ProjectDevice out;
  if (value.contains("deploy_key_id") && !value.at("deploy_key_id").is_null()) {
    const auto& item = value.at("deploy_key_id");
    out.deploy_key_id = check_range<long long>(
        decode_field<long long>(item, "deploy_key_id"),
        "deploy_key_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("deploy_key_id is required and must not be null");
  }
  if (value.contains("key_fingerprint") && !value.at("key_fingerprint").is_null()) {
    const auto& item = value.at("key_fingerprint");
    out.key_fingerprint = check_text(
        decode_field<std::string>(item, "key_fingerprint"),
        "key_fingerprint",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key_fingerprint is required and must not be null");
  }
  if (value.contains("repository") && !value.at("repository").is_null()) {
    const auto& item = value.at("repository");
    out.repository = check_text(
        decode_field<std::string>(item, "repository"),
        "repository",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("repository")) {
    throw std::invalid_argument("repository is required");
  }
  if (value.contains("device_name") && !value.at("device_name").is_null()) {
    const auto& item = value.at("device_name");
    out.device_name = check_text(
        decode_field<std::string>(item, "device_name"),
        "device_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("device_name")) {
    throw std::invalid_argument("device_name is required");
  }
  if (value.contains("host_user_id") && !value.at("host_user_id").is_null()) {
    const auto& item = value.at("host_user_id");
    out.host_user_id = decode_field<long long>(item, "host_user_id");
  } else if (!value.contains("host_user_id")) {
    throw std::invalid_argument("host_user_id is required");
  }
  if (value.contains("host_login") && !value.at("host_login").is_null()) {
    const auto& item = value.at("host_login");
    out.host_login = check_text(
        decode_field<std::string>(item, "host_login"),
        "host_login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("host_login")) {
    throw std::invalid_argument("host_login is required");
  }
  if (value.contains("request_number") && !value.at("request_number").is_null()) {
    const auto& item = value.at("request_number");
    out.request_number = decode_field<std::int32_t>(item, "request_number");
  } else if (!value.contains("request_number")) {
    throw std::invalid_argument("request_number is required");
  }
  if (value.contains("added_at") && !value.at("added_at").is_null()) {
    const auto& item = value.at("added_at");
    out.added_at = decode_field<long long>(item, "added_at");
  } else {
    throw std::invalid_argument("added_at is required and must not be null");
  }
  if (value.contains("added_by") && !value.at("added_by").is_null()) {
    const auto& item = value.at("added_by");
    out.added_by = check_text(
        decode_field<std::string>(item, "added_by"),
        "added_by",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("added_by")) {
    throw std::invalid_argument("added_by is required");
  }
  return out;
}

inline json codec<holder::contract::EncryptionSafetyCheck>::encode(
    const holder::contract::EncryptionSafetyCheck& value
) {
  json result = json::object();
  result["ok"] = codec<bool>::encode(value.ok);
  result["checked_files"] = codec<std::int32_t>::encode(value.checked_files);
  result["unsafe_files"] = codec<std::int32_t>::encode(value.unsafe_files);
  result["unsafe_paths"] = codec<std::vector<std::string>>::encode(value.unsafe_paths);
  result["message"] = codec<std::string>::encode(value.message);
  return result;
}
inline holder::contract::EncryptionSafetyCheck codec<
    holder::contract::EncryptionSafetyCheck>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a EncryptionSafetyCheck object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "ok" && it.key() != "checked_files" && it.key() != "unsafe_files" &&
        it.key() != "unsafe_paths" && it.key() != "message")
      throw std::invalid_argument("EncryptionSafetyCheck has no field " + it.key());
  holder::contract::EncryptionSafetyCheck out;
  if (value.contains("ok") && !value.at("ok").is_null()) {
    const auto& item = value.at("ok");
    out.ok = decode_field<bool>(item, "ok");
  } else {
    throw std::invalid_argument("ok is required and must not be null");
  }
  if (value.contains("checked_files") && !value.at("checked_files").is_null()) {
    const auto& item = value.at("checked_files");
    out.checked_files = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "checked_files"),
        "checked_files",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("checked_files is required and must not be null");
  }
  if (value.contains("unsafe_files") && !value.at("unsafe_files").is_null()) {
    const auto& item = value.at("unsafe_files");
    out.unsafe_files = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "unsafe_files"),
        "unsafe_files",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("unsafe_files is required and must not be null");
  }
  if (value.contains("unsafe_paths") && !value.at("unsafe_paths").is_null()) {
    const auto& item = value.at("unsafe_paths");
    out.unsafe_paths = check_text_items(
        decode_field<std::vector<std::string>>(item, "unsafe_paths"),
        "unsafe_paths"
    );
  } else {
    throw std::invalid_argument("unsafe_paths is required and must not be null");
  }
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectEncryptionCheck>::encode(
    const holder::contract::ProjectEncryptionCheck& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["privacy_mode"] = codec<holder::contract::ProjectEncryptionCheckPrivacyMode>::encode(
      value.privacy_mode
  );
  result["check"] = codec<holder::contract::EncryptionSafetyCheck>::encode(value.check);
  return result;
}
inline holder::contract::ProjectEncryptionCheck codec<
    holder::contract::ProjectEncryptionCheck>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectEncryptionCheck object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "privacy_mode" && it.key() != "check")
      throw std::invalid_argument("ProjectEncryptionCheck has no field " + it.key());
  holder::contract::ProjectEncryptionCheck out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode =
        decode_field<holder::contract::ProjectEncryptionCheckPrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("check") && !value.at("check").is_null()) {
    const auto& item = value.at("check");
    out.check = codec<holder::contract::EncryptionSafetyCheck>::decode(item);
  } else {
    throw std::invalid_argument("check is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::HierarchyRepairMove>::encode(
    const holder::contract::HierarchyRepairMove& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  return result;
}
inline holder::contract::HierarchyRepairMove codec<holder::contract::HierarchyRepairMove>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HierarchyRepairMove object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "parent_card_id")
      throw std::invalid_argument("HierarchyRepairMove has no field " + it.key());
  holder::contract::HierarchyRepairMove out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("parent_card_id")) {
    throw std::invalid_argument("parent_card_id is required");
  }
  return out;
}

inline json codec<holder::contract::HierarchyRepair>::encode(
    const holder::contract::HierarchyRepair& value
) {
  json result = json::object();
  result["applied"] = codec<bool>::encode(value.applied);
  result["moved"] = codec<std::vector<holder::contract::HierarchyRepairMove>>::encode(value.moved);
  result["changed_card_count"] = codec<std::int32_t>::encode(value.changed_card_count);
  result["cycle_card_ids"] = codec<std::vector<std::string>>::encode(value.cycle_card_ids);
  return result;
}
inline holder::contract::HierarchyRepair codec<holder::contract::HierarchyRepair>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HierarchyRepair object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "applied" && it.key() != "moved" && it.key() != "changed_card_count" &&
        it.key() != "cycle_card_ids")
      throw std::invalid_argument("HierarchyRepair has no field " + it.key());
  holder::contract::HierarchyRepair out;
  if (value.contains("applied") && !value.at("applied").is_null()) {
    const auto& item = value.at("applied");
    out.applied = decode_field<bool>(item, "applied");
  } else {
    throw std::invalid_argument("applied is required and must not be null");
  }
  if (value.contains("moved") && !value.at("moved").is_null()) {
    const auto& item = value.at("moved");
    out.moved = decode_field<std::vector<holder::contract::HierarchyRepairMove>>(item, "moved");
  } else {
    throw std::invalid_argument("moved is required and must not be null");
  }
  if (value.contains("changed_card_count") && !value.at("changed_card_count").is_null()) {
    const auto& item = value.at("changed_card_count");
    out.changed_card_count = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "changed_card_count"),
        "changed_card_count",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("changed_card_count is required and must not be null");
  }
  if (value.contains("cycle_card_ids") && !value.at("cycle_card_ids").is_null()) {
    const auto& item = value.at("cycle_card_ids");
    out.cycle_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "cycle_card_ids"),
        "cycle_card_ids"
    );
  } else {
    throw std::invalid_argument("cycle_card_ids is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RebuildResult>::encode(
    const holder::contract::RebuildResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["cards"] = codec<std::int32_t>::encode(value.cards);
  result["ai_messages"] = codec<std::int32_t>::encode(value.ai_messages);
  result["ai_threads"] = codec<std::int32_t>::encode(value.ai_threads);
  result["links"] = codec<std::int32_t>::encode(value.links);
  return result;
}
inline holder::contract::RebuildResult codec<holder::contract::RebuildResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RebuildResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "cards" && it.key() != "ai_messages" &&
        it.key() != "ai_threads" && it.key() != "links")
      throw std::invalid_argument("RebuildResult has no field " + it.key());
  holder::contract::RebuildResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "cards"),
        "cards",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  if (value.contains("ai_messages") && !value.at("ai_messages").is_null()) {
    const auto& item = value.at("ai_messages");
    out.ai_messages = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "ai_messages"),
        "ai_messages",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("ai_messages is required and must not be null");
  }
  if (value.contains("ai_threads") && !value.at("ai_threads").is_null()) {
    const auto& item = value.at("ai_threads");
    out.ai_threads = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "ai_threads"),
        "ai_threads",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("ai_threads is required and must not be null");
  }
  if (value.contains("links") && !value.at("links").is_null()) {
    const auto& item = value.at("links");
    out.links = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "links"),
        "links",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("links is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ReindexResult>::encode(
    const holder::contract::ReindexResult& value
) {
  json result = json::object();
  result["message"] = codec<std::string>::encode(value.message);
  return result;
}
inline holder::contract::ReindexResult codec<holder::contract::ReindexResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ReindexResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "message")
      throw std::invalid_argument("ReindexResult has no field " + it.key());
  holder::contract::ReindexResult out;
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotLink>::encode(
    const holder::contract::RecoverySnapshotLink& value
) {
  json result = json::object();
  result["target_type"] = codec<holder::contract::RecoverySnapshotLinkTargetType>::encode(
      value.target_type
  );
  result["target_id"] = codec<std::string>::encode(value.target_id);
  if (value.target_project_id)
    result["target_project_id"] = codec<std::string>::encode(*value.target_project_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["label"] = value.label ? codec<std::string>::encode(*value.label) : json(nullptr);
  return result;
}
inline holder::contract::RecoverySnapshotLink codec<holder::contract::RecoverySnapshotLink>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotLink object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "target_type" && it.key() != "target_id" && it.key() != "target_project_id" &&
        it.key() != "kind" && it.key() != "label")
      throw std::invalid_argument("RecoverySnapshotLink has no field " + it.key());
  holder::contract::RecoverySnapshotLink out;
  if (value.contains("target_type") && !value.at("target_type").is_null()) {
    const auto& item = value.at("target_type");
    out.target_type =
        decode_field<holder::contract::RecoverySnapshotLinkTargetType>(item, "target_type");
  } else {
    throw std::invalid_argument("target_type is required and must not be null");
  }
  if (value.contains("target_id") && !value.at("target_id").is_null()) {
    const auto& item = value.at("target_id");
    out.target_id = check_text(
        decode_field<std::string>(item, "target_id"),
        "target_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_id is required and must not be null");
  }
  if (value.contains("target_project_id") && !value.at("target_project_id").is_null()) {
    const auto& item = value.at("target_project_id");
    out.target_project_id = check_text(
        decode_field<std::string>(item, "target_project_id"),
        "target_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("target_project_id")) {
    throw std::invalid_argument("target_project_id must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("label")) {
    throw std::invalid_argument("label is required");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotMilestone>::encode(
    const holder::contract::RecoverySnapshotMilestone& value
) {
  json result = json::object();
  result["dates"] = codec<std::vector<holder::contract::MilestoneDate>>::encode(value.dates);
  result["kind"] = value.kind ? codec<std::string>::encode(*value.kind) : json(nullptr);
  result["description"] = value.description ? codec<std::string>::encode(*value.description)
                                            : json(nullptr);
  result["people"] = codec<std::vector<holder::contract::MilestonePerson>>::encode(value.people);
  result["resolution"] = codec<holder::contract::MilestoneResolution>::encode(value.resolution);
  return result;
}
inline holder::contract::RecoverySnapshotMilestone codec<
    holder::contract::RecoverySnapshotMilestone>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a RecoverySnapshotMilestone object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "dates" && it.key() != "kind" && it.key() != "description" &&
        it.key() != "people" && it.key() != "resolution")
      throw std::invalid_argument("RecoverySnapshotMilestone has no field " + it.key());
  holder::contract::RecoverySnapshotMilestone out;
  if (value.contains("dates") && !value.at("dates").is_null()) {
    const auto& item = value.at("dates");
    out.dates = decode_field<std::vector<holder::contract::MilestoneDate>>(item, "dates");
  } else {
    throw std::invalid_argument("dates is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("kind")) {
    throw std::invalid_argument("kind is required");
  }
  if (value.contains("description") && !value.at("description").is_null()) {
    const auto& item = value.at("description");
    out.description = check_text(
        decode_field<std::string>(item, "description"),
        "description",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("description")) {
    throw std::invalid_argument("description is required");
  }
  if (value.contains("people") && !value.at("people").is_null()) {
    const auto& item = value.at("people");
    out.people = decode_field<std::vector<holder::contract::MilestonePerson>>(item, "people");
  } else {
    throw std::invalid_argument("people is required and must not be null");
  }
  if (value.contains("resolution") && !value.at("resolution").is_null()) {
    const auto& item = value.at("resolution");
    out.resolution = codec<holder::contract::MilestoneResolution>::decode(item);
  } else {
    throw std::invalid_argument("resolution is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotPlacement>::encode(
    const holder::contract::RecoverySnapshotPlacement& value
) {
  json result = json::object();
  result["placement_id"] = codec<std::string>::encode(value.placement_id);
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["object_key"] = codec<std::string>::encode(value.object_key);
  result["encoding"] = codec<holder::contract::RecoverySnapshotPlacementEncoding>::encode(
      value.encoding
  );
  result["stored_byte_size"] = codec<long long>::encode(value.stored_byte_size);
  result["stored_sha256"] = codec<std::string>::encode(value.stored_sha256);
  result["created_at"] = codec<long long>::encode(value.created_at);
  return result;
}
inline holder::contract::RecoverySnapshotPlacement codec<
    holder::contract::RecoverySnapshotPlacement>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a RecoverySnapshotPlacement object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "placement_id" && it.key() != "location_id" && it.key() != "object_key" &&
        it.key() != "encoding" && it.key() != "stored_byte_size" && it.key() != "stored_sha256" &&
        it.key() != "created_at")
      throw std::invalid_argument("RecoverySnapshotPlacement has no field " + it.key());
  holder::contract::RecoverySnapshotPlacement out;
  if (value.contains("placement_id") && !value.at("placement_id").is_null()) {
    const auto& item = value.at("placement_id");
    out.placement_id = check_text(
        decode_field<std::string>(item, "placement_id"),
        "placement_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("placement_id is required and must not be null");
  }
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  if (value.contains("object_key") && !value.at("object_key").is_null()) {
    const auto& item = value.at("object_key");
    out.object_key = check_text(
        decode_field<std::string>(item, "object_key"),
        "object_key",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("object_key is required and must not be null");
  }
  if (value.contains("encoding") && !value.at("encoding").is_null()) {
    const auto& item = value.at("encoding");
    out.encoding =
        decode_field<holder::contract::RecoverySnapshotPlacementEncoding>(item, "encoding");
  } else {
    throw std::invalid_argument("encoding is required and must not be null");
  }
  if (value.contains("stored_byte_size") && !value.at("stored_byte_size").is_null()) {
    const auto& item = value.at("stored_byte_size");
    out.stored_byte_size = decode_field<long long>(item, "stored_byte_size");
  } else {
    throw std::invalid_argument("stored_byte_size is required and must not be null");
  }
  if (value.contains("stored_sha256") && !value.at("stored_sha256").is_null()) {
    const auto& item = value.at("stored_sha256");
    out.stored_sha256 = check_text(
        decode_field<std::string>(item, "stored_sha256"),
        "stored_sha256",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("stored_sha256 is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotAsset>::encode(
    const holder::contract::RecoverySnapshotAsset& value
) {
  json result = json::object();
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["original_filename"] = codec<std::string>::encode(value.original_filename);
  result["media_type"] = codec<std::string>::encode(value.media_type);
  result["byte_size"] = codec<long long>::encode(value.byte_size);
  result["plaintext_sha256"] = codec<std::string>::encode(value.plaintext_sha256);
  result["placements"] = codec<std::vector<holder::contract::RecoverySnapshotPlacement>>::encode(
      value.placements
  );
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::RecoverySnapshotAsset codec<
    holder::contract::RecoverySnapshotAsset>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotAsset object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "asset_id" && it.key() != "original_filename" && it.key() != "media_type" &&
        it.key() != "byte_size" && it.key() != "plaintext_sha256" && it.key() != "placements" &&
        it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("RecoverySnapshotAsset has no field " + it.key());
  holder::contract::RecoverySnapshotAsset out;
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("original_filename") && !value.at("original_filename").is_null()) {
    const auto& item = value.at("original_filename");
    out.original_filename = check_text(
        decode_field<std::string>(item, "original_filename"),
        "original_filename",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("original_filename is required and must not be null");
  }
  if (value.contains("media_type") && !value.at("media_type").is_null()) {
    const auto& item = value.at("media_type");
    out.media_type = check_text(
        decode_field<std::string>(item, "media_type"),
        "media_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("media_type is required and must not be null");
  }
  if (value.contains("byte_size") && !value.at("byte_size").is_null()) {
    const auto& item = value.at("byte_size");
    out.byte_size = decode_field<long long>(item, "byte_size");
  } else {
    throw std::invalid_argument("byte_size is required and must not be null");
  }
  if (value.contains("plaintext_sha256") && !value.at("plaintext_sha256").is_null()) {
    const auto& item = value.at("plaintext_sha256");
    out.plaintext_sha256 = check_text(
        decode_field<std::string>(item, "plaintext_sha256"),
        "plaintext_sha256",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("plaintext_sha256 is required and must not be null");
  }
  if (value.contains("placements") && !value.at("placements").is_null()) {
    const auto& item = value.at("placements");
    out.placements =
        decode_field<std::vector<holder::contract::RecoverySnapshotPlacement>>(item, "placements");
  } else {
    throw std::invalid_argument("placements is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotResource>::encode(
    const holder::contract::RecoverySnapshotResource& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["type"] = codec<std::string>::encode(value.type);
  result["label"] = codec<std::string>::encode(value.label);
  result["metadata"] = codec<std::map<std::string, std::vector<std::string>>>::encode(value.metadata
  );
  result["assets"] = codec<std::vector<holder::contract::RecoverySnapshotAsset>>::encode(
      value.assets
  );
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::RecoverySnapshotResource codec<
    holder::contract::RecoverySnapshotResource>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotResource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "type" && it.key() != "label" &&
        it.key() != "metadata" && it.key() != "assets" && it.key() != "created_at" &&
        it.key() != "updated_at")
      throw std::invalid_argument("RecoverySnapshotResource has no field " + it.key());
  holder::contract::RecoverySnapshotResource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = check_text(
        decode_field<std::string>(item, "type"),
        "type",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("metadata") && !value.at("metadata").is_null()) {
    const auto& item = value.at("metadata");
    out.metadata = check_text_entries(
        decode_field<std::map<std::string, std::vector<std::string>>>(item, "metadata"),
        "metadata"
    );
  } else {
    throw std::invalid_argument("metadata is required and must not be null");
  }
  if (value.contains("assets") && !value.at("assets").is_null()) {
    const auto& item = value.at("assets");
    out.assets = decode_field<std::vector<holder::contract::RecoverySnapshotAsset>>(item, "assets");
  } else {
    throw std::invalid_argument("assets is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotLocation>::encode(
    const holder::contract::RecoverySnapshotLocation& value
) {
  json result = json::object();
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["provider"] = codec<holder::contract::RecoverySnapshotLocationProvider>::encode(
      value.provider
  );
  result["configuration"] = codec<std::map<std::string, std::string>>::encode(value.configuration);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::RecoverySnapshotLocation codec<
    holder::contract::RecoverySnapshotLocation>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotLocation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "location_id" && it.key() != "name" && it.key() != "provider" &&
        it.key() != "configuration" && it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("RecoverySnapshotLocation has no field " + it.key());
  holder::contract::RecoverySnapshotLocation out;
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("provider") && !value.at("provider").is_null()) {
    const auto& item = value.at("provider");
    out.provider =
        decode_field<holder::contract::RecoverySnapshotLocationProvider>(item, "provider");
  } else {
    throw std::invalid_argument("provider is required and must not be null");
  }
  if (value.contains("configuration") && !value.at("configuration").is_null()) {
    const auto& item = value.at("configuration");
    out.configuration = check_text_entries(
        decode_field<std::map<std::string, std::string>>(item, "configuration"),
        "configuration"
    );
  } else {
    throw std::invalid_argument("configuration is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotCard>::encode(
    const holder::contract::RecoverySnapshotCard& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["privacy_mode"] = codec<holder::contract::RecoverySnapshotCardPrivacyMode>::encode(
      value.privacy_mode
  );
  result["title"] = codec<std::string>::encode(value.title);
  result["content"] = codec<std::string>::encode(value.content);
  result["tags"] = codec<std::vector<std::string>>::encode(value.tags);
  result["card_type"] = value.card_type ? codec<std::string>::encode(*value.card_type)
                                        : json(nullptr);
  result["prompted"] = value.prompted ? codec<holder::contract::CardPrompt>::encode(*value.prompted)
                                      : json(nullptr);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  result["sort_key"] = codec<double>::encode(value.sort_key);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["links"] = codec<std::vector<holder::contract::RecoverySnapshotLink>>::encode(value.links);
  result["milestones"] = codec<std::vector<holder::contract::RecoverySnapshotMilestone>>::encode(
      value.milestones
  );
  result["resources"] = codec<std::vector<holder::contract::RecoverySnapshotResource>>::encode(
      value.resources
  );
  result["locations"] = codec<std::vector<holder::contract::RecoverySnapshotLocation>>::encode(
      value.locations
  );
  result["written_by_ai"] = codec<bool>::encode(value.written_by_ai);
  return result;
}
inline holder::contract::RecoverySnapshotCard codec<holder::contract::RecoverySnapshotCard>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "project_id" && it.key() != "project_name" &&
        it.key() != "privacy_mode" && it.key() != "title" && it.key() != "content" &&
        it.key() != "tags" && it.key() != "card_type" && it.key() != "prompted" &&
        it.key() != "parent_card_id" && it.key() != "sort_key" && it.key() != "created_at" &&
        it.key() != "updated_at" && it.key() != "links" && it.key() != "milestones" &&
        it.key() != "resources" && it.key() != "locations" && it.key() != "written_by_ai")
      throw std::invalid_argument("RecoverySnapshotCard has no field " + it.key());
  holder::contract::RecoverySnapshotCard out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("project_name") && !value.at("project_name").is_null()) {
    const auto& item = value.at("project_name");
    out.project_name = check_text(
        decode_field<std::string>(item, "project_name"),
        "project_name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_name is required and must not be null");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode =
        decode_field<holder::contract::RecoverySnapshotCardPrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("content is required and must not be null");
  }
  if (value.contains("tags") && !value.at("tags").is_null()) {
    const auto& item = value.at("tags");
    out.tags = check_text_items(decode_field<std::vector<std::string>>(item, "tags"), "tags");
  } else {
    throw std::invalid_argument("tags is required and must not be null");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = check_text(
        decode_field<std::string>(item, "card_type"),
        "card_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_type")) {
    throw std::invalid_argument("card_type is required");
  }
  if (value.contains("prompted") && !value.at("prompted").is_null()) {
    const auto& item = value.at("prompted");
    out.prompted = codec<holder::contract::CardPrompt>::decode(item);
  } else if (!value.contains("prompted")) {
    throw std::invalid_argument("prompted is required");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("parent_card_id")) {
    throw std::invalid_argument("parent_card_id is required");
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else {
    throw std::invalid_argument("sort_key is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("links") && !value.at("links").is_null()) {
    const auto& item = value.at("links");
    out.links = decode_field<std::vector<holder::contract::RecoverySnapshotLink>>(item, "links");
  } else {
    throw std::invalid_argument("links is required and must not be null");
  }
  if (value.contains("milestones") && !value.at("milestones").is_null()) {
    const auto& item = value.at("milestones");
    out.milestones =
        decode_field<std::vector<holder::contract::RecoverySnapshotMilestone>>(item, "milestones");
  } else {
    throw std::invalid_argument("milestones is required and must not be null");
  }
  if (value.contains("resources") && !value.at("resources").is_null()) {
    const auto& item = value.at("resources");
    out.resources =
        decode_field<std::vector<holder::contract::RecoverySnapshotResource>>(item, "resources");
  } else {
    throw std::invalid_argument("resources is required and must not be null");
  }
  if (value.contains("locations") && !value.at("locations").is_null()) {
    const auto& item = value.at("locations");
    out.locations =
        decode_field<std::vector<holder::contract::RecoverySnapshotLocation>>(item, "locations");
  } else {
    throw std::invalid_argument("locations is required and must not be null");
  }
  if (value.contains("written_by_ai") && !value.at("written_by_ai").is_null()) {
    const auto& item = value.at("written_by_ai");
    out.written_by_ai = decode_field<bool>(item, "written_by_ai");
  } else {
    throw std::invalid_argument("written_by_ai is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotPage>::encode(
    const holder::contract::RecoverySnapshotPage& value
) {
  json result = json::object();
  result["cards"] = codec<std::vector<holder::contract::RecoverySnapshotCard>>::encode(value.cards);
  result["lines"] = codec<std::vector<std::string>>::encode(value.lines);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  result["commit"] = value.commit ? codec<std::string>::encode(*value.commit) : json(nullptr);
  result["synced_commit"] = value.synced_commit ? codec<std::string>::encode(*value.synced_commit)
                                                : json(nullptr);
  return result;
}
inline holder::contract::RecoverySnapshotPage codec<holder::contract::RecoverySnapshotPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cards" && it.key() != "lines" && it.key() != "next_cursor" &&
        it.key() != "commit" && it.key() != "synced_commit")
      throw std::invalid_argument("RecoverySnapshotPage has no field " + it.key());
  holder::contract::RecoverySnapshotPage out;
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = decode_field<std::vector<holder::contract::RecoverySnapshotCard>>(item, "cards");
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  if (value.contains("lines") && !value.at("lines").is_null()) {
    const auto& item = value.at("lines");
    out.lines = check_text_items(decode_field<std::vector<std::string>>(item, "lines"), "lines");
  } else {
    throw std::invalid_argument("lines is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  if (value.contains("commit") && !value.at("commit").is_null()) {
    const auto& item = value.at("commit");
    out.commit = check_text(
        decode_field<std::string>(item, "commit"),
        "commit",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("commit")) {
    throw std::invalid_argument("commit is required");
  }
  if (value.contains("synced_commit") && !value.at("synced_commit").is_null()) {
    const auto& item = value.at("synced_commit");
    out.synced_commit = check_text(
        decode_field<std::string>(item, "synced_commit"),
        "synced_commit",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("synced_commit")) {
    throw std::invalid_argument("synced_commit is required");
  }
  return out;
}

inline json codec<holder::contract::RestoredBackup>::encode(
    const holder::contract::RestoredBackup& value
) {
  json result = json::object();
  result["project"] = codec<holder::contract::Project>::encode(value.project);
  result["added_cards"] = codec<std::int32_t>::encode(value.added_cards);
  return result;
}
inline holder::contract::RestoredBackup codec<holder::contract::RestoredBackup>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RestoredBackup object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project" && it.key() != "added_cards")
      throw std::invalid_argument("RestoredBackup has no field " + it.key());
  holder::contract::RestoredBackup out;
  if (value.contains("project") && !value.at("project").is_null()) {
    const auto& item = value.at("project");
    out.project = codec<holder::contract::Project>::decode(item);
  } else {
    throw std::invalid_argument("project is required and must not be null");
  }
  if (value.contains("added_cards") && !value.at("added_cards").is_null()) {
    const auto& item = value.at("added_cards");
    out.added_cards = decode_field<std::int32_t>(item, "added_cards");
  } else {
    throw std::invalid_argument("added_cards is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GeneratedPassword>::encode(
    const holder::contract::GeneratedPassword& value
) {
  json result = json::object();
  result["password"] = codec<std::string>::encode(value.password);
  return result;
}
inline holder::contract::GeneratedPassword codec<holder::contract::GeneratedPassword>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GeneratedPassword object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "password")
      throw std::invalid_argument("GeneratedPassword has no field " + it.key());
  holder::contract::GeneratedPassword out;
  if (value.contains("password") && !value.at("password").is_null()) {
    const auto& item = value.at("password");
    out.password = check_text(
        decode_field<std::string>(item, "password"),
        "password",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("password is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectRecoveryTokenExportResult>::encode(
    const holder::contract::ProjectRecoveryTokenExportResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["key_id"] = codec<std::string>::encode(value.key_id);
  result["recovery_token"] = codec<std::string>::encode(value.recovery_token);
  return result;
}
inline holder::contract::ProjectRecoveryTokenExportResult codec<
    holder::contract::ProjectRecoveryTokenExportResult>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ProjectRecoveryTokenExportResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "key_id" && it.key() != "recovery_token")
      throw std::invalid_argument("ProjectRecoveryTokenExportResult has no field " + it.key());
  holder::contract::ProjectRecoveryTokenExportResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("key_id") && !value.at("key_id").is_null()) {
    const auto& item = value.at("key_id");
    out.key_id = check_text(
        decode_field<std::string>(item, "key_id"),
        "key_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key_id is required and must not be null");
  }
  if (value.contains("recovery_token") && !value.at("recovery_token").is_null()) {
    const auto& item = value.at("recovery_token");
    out.recovery_token = check_text(
        decode_field<std::string>(item, "recovery_token"),
        "recovery_token",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("recovery_token is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectRecoveryTokenImportResult>::encode(
    const holder::contract::ProjectRecoveryTokenImportResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  return result;
}
inline holder::contract::ProjectRecoveryTokenImportResult codec<
    holder::contract::ProjectRecoveryTokenImportResult>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ProjectRecoveryTokenImportResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id")
      throw std::invalid_argument("ProjectRecoveryTokenImportResult has no field " + it.key());
  holder::contract::ProjectRecoveryTokenImportResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoveryTokenGlobalImportResult>::encode(
    const holder::contract::RecoveryTokenGlobalImportResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["project_created"] = codec<bool>::encode(value.project_created);
  result["remote_hint_present"] = codec<bool>::encode(value.remote_hint_present);
  result["remote_configured"] = codec<bool>::encode(value.remote_configured);
  result["remote_error"] = value.remote_error ? codec<std::string>::encode(*value.remote_error)
                                              : json(nullptr);
  result["pull_status"] =
      codec<holder::contract::RecoveryTokenGlobalImportResultPullStatus>::encode(value.pull_status);
  result["pull_error"] = value.pull_error ? codec<std::string>::encode(*value.pull_error)
                                          : json(nullptr);
  return result;
}
inline holder::contract::RecoveryTokenGlobalImportResult codec<
    holder::contract::RecoveryTokenGlobalImportResult>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a RecoveryTokenGlobalImportResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "project_created" &&
        it.key() != "remote_hint_present" && it.key() != "remote_configured" &&
        it.key() != "remote_error" && it.key() != "pull_status" && it.key() != "pull_error")
      throw std::invalid_argument("RecoveryTokenGlobalImportResult has no field " + it.key());
  holder::contract::RecoveryTokenGlobalImportResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("project_created") && !value.at("project_created").is_null()) {
    const auto& item = value.at("project_created");
    out.project_created = decode_field<bool>(item, "project_created");
  } else {
    throw std::invalid_argument("project_created is required and must not be null");
  }
  if (value.contains("remote_hint_present") && !value.at("remote_hint_present").is_null()) {
    const auto& item = value.at("remote_hint_present");
    out.remote_hint_present = decode_field<bool>(item, "remote_hint_present");
  } else {
    throw std::invalid_argument("remote_hint_present is required and must not be null");
  }
  if (value.contains("remote_configured") && !value.at("remote_configured").is_null()) {
    const auto& item = value.at("remote_configured");
    out.remote_configured = decode_field<bool>(item, "remote_configured");
  } else {
    throw std::invalid_argument("remote_configured is required and must not be null");
  }
  if (value.contains("remote_error") && !value.at("remote_error").is_null()) {
    const auto& item = value.at("remote_error");
    out.remote_error = check_text(
        decode_field<std::string>(item, "remote_error"),
        "remote_error",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("remote_error")) {
    throw std::invalid_argument("remote_error is required");
  }
  if (value.contains("pull_status") && !value.at("pull_status").is_null()) {
    const auto& item = value.at("pull_status");
    out.pull_status = decode_field<holder::contract::RecoveryTokenGlobalImportResultPullStatus>(
        item,
        "pull_status"
    );
  } else {
    throw std::invalid_argument("pull_status is required and must not be null");
  }
  if (value.contains("pull_error") && !value.at("pull_error").is_null()) {
    const auto& item = value.at("pull_error");
    out.pull_error = check_text(
        decode_field<std::string>(item, "pull_error"),
        "pull_error",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("pull_error")) {
    throw std::invalid_argument("pull_error is required");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequest>::encode(
    const holder::contract::DeviceRequest& value
) {
  json result = json::object();
  result["public_key"] = codec<std::string>::encode(value.public_key);
  if (value.device_name) result["device_name"] = codec<std::string>::encode(*value.device_name);
  if (value.repository) result["repository"] = codec<std::string>::encode(*value.repository);
  return result;
}
inline holder::contract::DeviceRequest codec<holder::contract::DeviceRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "public_key" && it.key() != "device_name" && it.key() != "repository")
      throw std::invalid_argument("DeviceRequest has no field " + it.key());
  holder::contract::DeviceRequest out;
  if (value.contains("public_key") && !value.at("public_key").is_null()) {
    const auto& item = value.at("public_key");
    out.public_key = check_text(
        decode_field<std::string>(item, "public_key"),
        "public_key",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("public_key is required and must not be null");
  }
  if (value.contains("device_name") && !value.at("device_name").is_null()) {
    const auto& item = value.at("device_name");
    out.device_name = check_text(
        decode_field<std::string>(item, "device_name"),
        "device_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("device_name")) {
    throw std::invalid_argument("device_name must not be null");
  }
  if (value.contains("repository") && !value.at("repository").is_null()) {
    const auto& item = value.at("repository");
    out.repository = check_text(
        decode_field<std::string>(item, "repository"),
        "repository",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("repository")) {
    throw std::invalid_argument("repository must not be null");
  }
  return out;
}

inline json codec<holder::contract::HolderMessageSummary>::encode(
    const holder::contract::HolderMessageSummary& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["type"] = codec<holder::contract::HolderMessageSummaryType>::encode(value.type);
  result["created_at"] = codec<long long>::encode(value.created_at);
  if (value.project_id) result["project_id"] = codec<std::string>::encode(*value.project_id);
  if (value.project_name) result["project_name"] = codec<std::string>::encode(*value.project_name);
  if (value.from_device) result["from_device"] = codec<std::string>::encode(*value.from_device);
  if (value.device_request)
    result["device_request"] = codec<holder::contract::DeviceRequest>::encode(*value.device_request
    );
  return result;
}
inline holder::contract::HolderMessageSummary codec<holder::contract::HolderMessageSummary>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HolderMessageSummary object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "id" && it.key() != "type" && it.key() != "created_at" &&
        it.key() != "project_id" && it.key() != "project_name" && it.key() != "from_device" &&
        it.key() != "device_request")
      throw std::invalid_argument("HolderMessageSummary has no field " + it.key());
  holder::contract::HolderMessageSummary out;
  if (value.contains("id") && !value.at("id").is_null()) {
    const auto& item = value.at("id");
    out.id = check_text(
        decode_field<std::string>(item, "id"),
        "id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("id is required and must not be null");
  }
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = decode_field<holder::contract::HolderMessageSummaryType>(item, "type");
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("project_id")) {
    throw std::invalid_argument("project_id must not be null");
  }
  if (value.contains("project_name") && !value.at("project_name").is_null()) {
    const auto& item = value.at("project_name");
    out.project_name = check_text(
        decode_field<std::string>(item, "project_name"),
        "project_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("project_name")) {
    throw std::invalid_argument("project_name must not be null");
  }
  if (value.contains("from_device") && !value.at("from_device").is_null()) {
    const auto& item = value.at("from_device");
    out.from_device = check_text(
        decode_field<std::string>(item, "from_device"),
        "from_device",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("from_device")) {
    throw std::invalid_argument("from_device must not be null");
  }
  if (value.contains("device_request") && !value.at("device_request").is_null()) {
    const auto& item = value.at("device_request");
    out.device_request = codec<holder::contract::DeviceRequest>::decode(item);
  } else if (value.contains("device_request")) {
    throw std::invalid_argument("device_request must not be null");
  }
  return out;
}

inline json codec<holder::contract::HolderMessageFile>::encode(
    const holder::contract::HolderMessageFile& value
) {
  json result = json::object();
  result["id"] = codec<std::string>::encode(value.id);
  result["message"] = codec<std::string>::encode(value.message);
  result["file_name"] = codec<std::string>::encode(value.file_name);
  return result;
}
inline holder::contract::HolderMessageFile codec<holder::contract::HolderMessageFile>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HolderMessageFile object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "id" && it.key() != "message" && it.key() != "file_name")
      throw std::invalid_argument("HolderMessageFile has no field " + it.key());
  holder::contract::HolderMessageFile out;
  if (value.contains("id") && !value.at("id").is_null()) {
    const auto& item = value.at("id");
    out.id = check_text(
        decode_field<std::string>(item, "id"),
        "id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("id is required and must not be null");
  }
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  if (value.contains("file_name") && !value.at("file_name").is_null()) {
    const auto& item = value.at("file_name");
    out.file_name = check_text(
        decode_field<std::string>(item, "file_name"),
        "file_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("file_name is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestReading>::encode(
    const holder::contract::DeviceRequestReading& value
) {
  json result = json::object();
  result["status"] = codec<holder::contract::DeviceRequestReadingStatus>::encode(value.status);
  if (value.request)
    result["request"] = codec<holder::contract::DeviceRequest>::encode(*value.request);
  return result;
}
inline holder::contract::DeviceRequestReading codec<holder::contract::DeviceRequestReading>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestReading object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "status" && it.key() != "request")
      throw std::invalid_argument("DeviceRequestReading has no field " + it.key());
  holder::contract::DeviceRequestReading out;
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::DeviceRequestReadingStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("request") && !value.at("request").is_null()) {
    const auto& item = value.at("request");
    out.request = codec<holder::contract::DeviceRequest>::decode(item);
  } else if (value.contains("request")) {
    throw std::invalid_argument("request must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestIssueText>::encode(
    const holder::contract::DeviceRequestIssueText& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["title"] = codec<std::string>::encode(value.title);
  result["body"] = codec<std::string>::encode(value.body);
  result["label"] = codec<std::string>::encode(value.label);
  return result;
}
inline holder::contract::DeviceRequestIssueText codec<
    holder::contract::DeviceRequestIssueText>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestIssueText object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "title" && it.key() != "body" && it.key() != "label")
      throw std::invalid_argument("DeviceRequestIssueText has no field " + it.key());
  holder::contract::DeviceRequestIssueText out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = check_text(
        decode_field<std::string>(item, "body"),
        "body",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestVerdict>::encode(
    const holder::contract::DeviceRequestVerdict& value
) {
  json result = json::object();
  result["decision"] = codec<holder::contract::DeviceRequestVerdictDecision>::encode(value.decision
  );
  return result;
}
inline holder::contract::DeviceRequestVerdict codec<holder::contract::DeviceRequestVerdict>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestVerdict object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "decision")
      throw std::invalid_argument("DeviceRequestVerdict has no field " + it.key());
  holder::contract::DeviceRequestVerdict out;
  if (value.contains("decision") && !value.at("decision").is_null()) {
    const auto& item = value.at("decision");
    out.decision = decode_field<holder::contract::DeviceRequestVerdictDecision>(item, "decision");
  } else {
    throw std::invalid_argument("decision is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PushPermission>::encode(
    const holder::contract::PushPermission& value
) {
  json result = json::object();
  result["can_push"] = codec<bool>::encode(value.can_push);
  return result;
}
inline holder::contract::PushPermission codec<holder::contract::PushPermission>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PushPermission object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "can_push")
      throw std::invalid_argument("PushPermission has no field " + it.key());
  holder::contract::PushPermission out;
  if (value.contains("can_push") && !value.at("can_push").is_null()) {
    const auto& item = value.at("can_push");
    out.can_push = decode_field<bool>(item, "can_push");
  } else {
    throw std::invalid_argument("can_push is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceKeyDescription>::encode(
    const holder::contract::DeviceKeyDescription& value
) {
  json result = json::object();
  result["title"] = codec<std::string>::encode(value.title);
  result["key_fingerprint"] = codec<std::string>::encode(value.key_fingerprint);
  return result;
}
inline holder::contract::DeviceKeyDescription codec<holder::contract::DeviceKeyDescription>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceKeyDescription object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "title" && it.key() != "key_fingerprint")
      throw std::invalid_argument("DeviceKeyDescription has no field " + it.key());
  holder::contract::DeviceKeyDescription out;
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("key_fingerprint") && !value.at("key_fingerprint").is_null()) {
    const auto& item = value.at("key_fingerprint");
    out.key_fingerprint = check_text(
        decode_field<std::string>(item, "key_fingerprint"),
        "key_fingerprint",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key_fingerprint is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceKeyOwner>::encode(
    const holder::contract::DeviceKeyOwner& value
) {
  json result = json::object();
  result["deploy_key_id"] = codec<long long>::encode(value.deploy_key_id);
  result["account_id"] = value.account_id ? codec<long long>::encode(*value.account_id)
                                          : json(nullptr);
  result["login"] = value.login ? codec<std::string>::encode(*value.login) : json(nullptr);
  result["device_name"] = value.device_name ? codec<std::string>::encode(*value.device_name)
                                            : json(nullptr);
  return result;
}
inline holder::contract::DeviceKeyOwner codec<holder::contract::DeviceKeyOwner>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceKeyOwner object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "deploy_key_id" && it.key() != "account_id" && it.key() != "login" &&
        it.key() != "device_name")
      throw std::invalid_argument("DeviceKeyOwner has no field " + it.key());
  holder::contract::DeviceKeyOwner out;
  if (value.contains("deploy_key_id") && !value.at("deploy_key_id").is_null()) {
    const auto& item = value.at("deploy_key_id");
    out.deploy_key_id = check_range<long long>(
        decode_field<long long>(item, "deploy_key_id"),
        "deploy_key_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("deploy_key_id is required and must not be null");
  }
  if (value.contains("account_id") && !value.at("account_id").is_null()) {
    const auto& item = value.at("account_id");
    out.account_id = decode_field<long long>(item, "account_id");
  } else if (!value.contains("account_id")) {
    throw std::invalid_argument("account_id is required");
  }
  if (value.contains("login") && !value.at("login").is_null()) {
    const auto& item = value.at("login");
    out.login = check_text(
        decode_field<std::string>(item, "login"),
        "login",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("login")) {
    throw std::invalid_argument("login is required");
  }
  if (value.contains("device_name") && !value.at("device_name").is_null()) {
    const auto& item = value.at("device_name");
    out.device_name = check_text(
        decode_field<std::string>(item, "device_name"),
        "device_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("device_name")) {
    throw std::invalid_argument("device_name is required");
  }
  return out;
}

inline json codec<holder::contract::PullClash>::encode(const holder::contract::PullClash& value) {
  json result = json::object();
  result["kind"] = codec<holder::contract::PullClashKind>::encode(value.kind);
  result["path"] = codec<std::string>::encode(value.path);
  result["label"] = value.label ? codec<std::string>::encode(*value.label) : json(nullptr);
  result["field"] = value.field ? codec<std::string>::encode(*value.field) : json(nullptr);
  result["kept"] = codec<holder::contract::PullClashKept>::encode(value.kept);
  result["dropped_text"] = value.dropped_text ? codec<std::string>::encode(*value.dropped_text)
                                              : json(nullptr);
  return result;
}
inline holder::contract::PullClash codec<holder::contract::PullClash>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a PullClash object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "path" && it.key() != "label" && it.key() != "field" &&
        it.key() != "kept" && it.key() != "dropped_text")
      throw std::invalid_argument("PullClash has no field " + it.key());
  holder::contract::PullClash out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::PullClashKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("path") && !value.at("path").is_null()) {
    const auto& item = value.at("path");
    out.path = check_text(
        decode_field<std::string>(item, "path"),
        "path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("path is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("label")) {
    throw std::invalid_argument("label is required");
  }
  if (value.contains("field") && !value.at("field").is_null()) {
    const auto& item = value.at("field");
    out.field = check_text(
        decode_field<std::string>(item, "field"),
        "field",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("field")) {
    throw std::invalid_argument("field is required");
  }
  if (value.contains("kept") && !value.at("kept").is_null()) {
    const auto& item = value.at("kept");
    out.kept = decode_field<holder::contract::PullClashKept>(item, "kept");
  } else {
    throw std::invalid_argument("kept is required and must not be null");
  }
  if (value.contains("dropped_text") && !value.at("dropped_text").is_null()) {
    const auto& item = value.at("dropped_text");
    out.dropped_text = check_text(
        decode_field<std::string>(item, "dropped_text"),
        "dropped_text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("dropped_text")) {
    throw std::invalid_argument("dropped_text is required");
  }
  return out;
}

inline json codec<holder::contract::LastPullChanges>::encode(
    const holder::contract::LastPullChanges& value
) {
  json result = json::object();
  result["merged_card_ids"] = codec<std::vector<std::string>>::encode(value.merged_card_ids);
  result["kept_out_of_trash_card_ids"] = codec<std::vector<std::string>>::encode(
      value.kept_out_of_trash_card_ids
  );
  result["restored_from_trash_card_ids"] = codec<std::vector<std::string>>::encode(
      value.restored_from_trash_card_ids
  );
  result["conflict_copy_ids"] = codec<std::vector<std::string>>::encode(value.conflict_copy_ids);
  result["hidden_cards_repaired"] = codec<std::int32_t>::encode(value.hidden_cards_repaired);
  result["clashes"] = codec<std::vector<holder::contract::PullClash>>::encode(value.clashes);
  result["pulled_at"] = codec<long long>::encode(value.pulled_at);
  return result;
}
inline holder::contract::LastPullChanges codec<holder::contract::LastPullChanges>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a LastPullChanges object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "merged_card_ids" && it.key() != "kept_out_of_trash_card_ids" &&
        it.key() != "restored_from_trash_card_ids" && it.key() != "conflict_copy_ids" &&
        it.key() != "hidden_cards_repaired" && it.key() != "clashes" && it.key() != "pulled_at")
      throw std::invalid_argument("LastPullChanges has no field " + it.key());
  holder::contract::LastPullChanges out;
  if (value.contains("merged_card_ids") && !value.at("merged_card_ids").is_null()) {
    const auto& item = value.at("merged_card_ids");
    out.merged_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "merged_card_ids"),
        "merged_card_ids"
    );
  } else {
    throw std::invalid_argument("merged_card_ids is required and must not be null");
  }
  if (value.contains("kept_out_of_trash_card_ids") &&
      !value.at("kept_out_of_trash_card_ids").is_null()) {
    const auto& item = value.at("kept_out_of_trash_card_ids");
    out.kept_out_of_trash_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "kept_out_of_trash_card_ids"),
        "kept_out_of_trash_card_ids"
    );
  } else {
    throw std::invalid_argument("kept_out_of_trash_card_ids is required and must not be null");
  }
  if (value.contains("restored_from_trash_card_ids") &&
      !value.at("restored_from_trash_card_ids").is_null()) {
    const auto& item = value.at("restored_from_trash_card_ids");
    out.restored_from_trash_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "restored_from_trash_card_ids"),
        "restored_from_trash_card_ids"
    );
  } else {
    throw std::invalid_argument("restored_from_trash_card_ids is required and must not be null");
  }
  if (value.contains("conflict_copy_ids") && !value.at("conflict_copy_ids").is_null()) {
    const auto& item = value.at("conflict_copy_ids");
    out.conflict_copy_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "conflict_copy_ids"),
        "conflict_copy_ids"
    );
  } else {
    throw std::invalid_argument("conflict_copy_ids is required and must not be null");
  }
  if (value.contains("hidden_cards_repaired") && !value.at("hidden_cards_repaired").is_null()) {
    const auto& item = value.at("hidden_cards_repaired");
    out.hidden_cards_repaired = decode_field<std::int32_t>(item, "hidden_cards_repaired");
  } else {
    throw std::invalid_argument("hidden_cards_repaired is required and must not be null");
  }
  if (value.contains("clashes") && !value.at("clashes").is_null()) {
    const auto& item = value.at("clashes");
    out.clashes = decode_field<std::vector<holder::contract::PullClash>>(item, "clashes");
  } else {
    throw std::invalid_argument("clashes is required and must not be null");
  }
  if (value.contains("pulled_at") && !value.at("pulled_at").is_null()) {
    const auto& item = value.at("pulled_at");
    out.pulled_at = decode_field<long long>(item, "pulled_at");
  } else {
    throw std::invalid_argument("pulled_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopy>::encode(
    const holder::contract::ConflictCopy& value
) {
  json result = json::object();
  result["original_card_id"] = codec<std::string>::encode(value.original_card_id);
  result["original"] = value.original
                           ? codec<holder::contract::CardSummary>::encode(*value.original)
                           : json(nullptr);
  result["copy_card"] = codec<holder::contract::CardSummary>::encode(value.copy_card);
  return result;
}
inline holder::contract::ConflictCopy codec<holder::contract::ConflictCopy>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictCopy object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "original_card_id" && it.key() != "original" && it.key() != "copy_card")
      throw std::invalid_argument("ConflictCopy has no field " + it.key());
  holder::contract::ConflictCopy out;
  if (value.contains("original_card_id") && !value.at("original_card_id").is_null()) {
    const auto& item = value.at("original_card_id");
    out.original_card_id = check_text(
        decode_field<std::string>(item, "original_card_id"),
        "original_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("original_card_id is required and must not be null");
  }
  if (value.contains("original") && !value.at("original").is_null()) {
    const auto& item = value.at("original");
    out.original = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("original")) {
    throw std::invalid_argument("original is required");
  }
  if (value.contains("copy_card") && !value.at("copy_card").is_null()) {
    const auto& item = value.at("copy_card");
    out.copy_card = codec<holder::contract::CardSummary>::decode(item);
  } else {
    throw std::invalid_argument("copy_card is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SyncState>::encode(const holder::contract::SyncState& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["last_commit_at"] = value.last_commit_at ? codec<long long>::encode(*value.last_commit_at)
                                                  : json(nullptr);
  result["last_push_at"] = value.last_push_at ? codec<long long>::encode(*value.last_push_at)
                                              : json(nullptr);
  result["last_pull_at"] = value.last_pull_at ? codec<long long>::encode(*value.last_pull_at)
                                              : json(nullptr);
  result["uncommitted_changes_count"] = codec<std::int32_t>::encode(value.uncommitted_changes_count
  );
  result["unpushed_commits_count"] = codec<std::int32_t>::encode(value.unpushed_commits_count);
  result["last_push_status"] = value.last_push_status
                                   ? codec<std::string>::encode(*value.last_push_status)
                                   : json(nullptr);
  result["last_pull_status"] = value.last_pull_status
                                   ? codec<std::string>::encode(*value.last_pull_status)
                                   : json(nullptr);
  result["last_sync_error"] = value.last_sync_error
                                  ? codec<std::string>::encode(*value.last_sync_error)
                                  : json(nullptr);
  result["last_sync_error_at"] = value.last_sync_error_at
                                     ? codec<long long>::encode(*value.last_sync_error_at)
                                     : json(nullptr);
  result["retry_count"] = codec<std::int32_t>::encode(value.retry_count);
  result["next_retry_at"] = value.next_retry_at ? codec<long long>::encode(*value.next_retry_at)
                                                : json(nullptr);
  result["pull_retry_count"] = codec<std::int32_t>::encode(value.pull_retry_count);
  result["next_pull_retry_at"] = value.next_pull_retry_at
                                     ? codec<long long>::encode(*value.next_pull_retry_at)
                                     : json(nullptr);
  result["updated_at"] = value.updated_at ? codec<long long>::encode(*value.updated_at)
                                          : json(nullptr);
  result["last_pull_changes"] = value.last_pull_changes
                                    ? codec<holder::contract::LastPullChanges>::encode(
                                          *value.last_pull_changes
                                      )
                                    : json(nullptr);
  if (value.conflict_copies)
    result["conflict_copies"] = codec<std::vector<holder::contract::ConflictCopy>>::encode(
        *value.conflict_copies
    );
  return result;
}
inline holder::contract::SyncState codec<holder::contract::SyncState>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a SyncState object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "last_commit_at" && it.key() != "last_push_at" &&
        it.key() != "last_pull_at" && it.key() != "uncommitted_changes_count" &&
        it.key() != "unpushed_commits_count" && it.key() != "last_push_status" &&
        it.key() != "last_pull_status" && it.key() != "last_sync_error" &&
        it.key() != "last_sync_error_at" && it.key() != "retry_count" &&
        it.key() != "next_retry_at" && it.key() != "pull_retry_count" &&
        it.key() != "next_pull_retry_at" && it.key() != "updated_at" &&
        it.key() != "last_pull_changes" && it.key() != "conflict_copies")
      throw std::invalid_argument("SyncState has no field " + it.key());
  holder::contract::SyncState out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("last_commit_at") && !value.at("last_commit_at").is_null()) {
    const auto& item = value.at("last_commit_at");
    out.last_commit_at = decode_field<long long>(item, "last_commit_at");
  } else if (!value.contains("last_commit_at")) {
    throw std::invalid_argument("last_commit_at is required");
  }
  if (value.contains("last_push_at") && !value.at("last_push_at").is_null()) {
    const auto& item = value.at("last_push_at");
    out.last_push_at = decode_field<long long>(item, "last_push_at");
  } else if (!value.contains("last_push_at")) {
    throw std::invalid_argument("last_push_at is required");
  }
  if (value.contains("last_pull_at") && !value.at("last_pull_at").is_null()) {
    const auto& item = value.at("last_pull_at");
    out.last_pull_at = decode_field<long long>(item, "last_pull_at");
  } else if (!value.contains("last_pull_at")) {
    throw std::invalid_argument("last_pull_at is required");
  }
  if (value.contains("uncommitted_changes_count") &&
      !value.at("uncommitted_changes_count").is_null()) {
    const auto& item = value.at("uncommitted_changes_count");
    out.uncommitted_changes_count = decode_field<std::int32_t>(item, "uncommitted_changes_count");
  } else {
    throw std::invalid_argument("uncommitted_changes_count is required and must not be null");
  }
  if (value.contains("unpushed_commits_count") && !value.at("unpushed_commits_count").is_null()) {
    const auto& item = value.at("unpushed_commits_count");
    out.unpushed_commits_count = decode_field<std::int32_t>(item, "unpushed_commits_count");
  } else {
    throw std::invalid_argument("unpushed_commits_count is required and must not be null");
  }
  if (value.contains("last_push_status") && !value.at("last_push_status").is_null()) {
    const auto& item = value.at("last_push_status");
    out.last_push_status = check_text(
        decode_field<std::string>(item, "last_push_status"),
        "last_push_status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("last_push_status")) {
    throw std::invalid_argument("last_push_status is required");
  }
  if (value.contains("last_pull_status") && !value.at("last_pull_status").is_null()) {
    const auto& item = value.at("last_pull_status");
    out.last_pull_status = check_text(
        decode_field<std::string>(item, "last_pull_status"),
        "last_pull_status",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("last_pull_status")) {
    throw std::invalid_argument("last_pull_status is required");
  }
  if (value.contains("last_sync_error") && !value.at("last_sync_error").is_null()) {
    const auto& item = value.at("last_sync_error");
    out.last_sync_error = check_text(
        decode_field<std::string>(item, "last_sync_error"),
        "last_sync_error",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("last_sync_error")) {
    throw std::invalid_argument("last_sync_error is required");
  }
  if (value.contains("last_sync_error_at") && !value.at("last_sync_error_at").is_null()) {
    const auto& item = value.at("last_sync_error_at");
    out.last_sync_error_at = decode_field<long long>(item, "last_sync_error_at");
  } else if (!value.contains("last_sync_error_at")) {
    throw std::invalid_argument("last_sync_error_at is required");
  }
  if (value.contains("retry_count") && !value.at("retry_count").is_null()) {
    const auto& item = value.at("retry_count");
    out.retry_count = decode_field<std::int32_t>(item, "retry_count");
  } else {
    throw std::invalid_argument("retry_count is required and must not be null");
  }
  if (value.contains("next_retry_at") && !value.at("next_retry_at").is_null()) {
    const auto& item = value.at("next_retry_at");
    out.next_retry_at = decode_field<long long>(item, "next_retry_at");
  } else if (!value.contains("next_retry_at")) {
    throw std::invalid_argument("next_retry_at is required");
  }
  if (value.contains("pull_retry_count") && !value.at("pull_retry_count").is_null()) {
    const auto& item = value.at("pull_retry_count");
    out.pull_retry_count = decode_field<std::int32_t>(item, "pull_retry_count");
  } else {
    throw std::invalid_argument("pull_retry_count is required and must not be null");
  }
  if (value.contains("next_pull_retry_at") && !value.at("next_pull_retry_at").is_null()) {
    const auto& item = value.at("next_pull_retry_at");
    out.next_pull_retry_at = decode_field<long long>(item, "next_pull_retry_at");
  } else if (!value.contains("next_pull_retry_at")) {
    throw std::invalid_argument("next_pull_retry_at is required");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (!value.contains("updated_at")) {
    throw std::invalid_argument("updated_at is required");
  }
  if (value.contains("last_pull_changes") && !value.at("last_pull_changes").is_null()) {
    const auto& item = value.at("last_pull_changes");
    out.last_pull_changes = codec<holder::contract::LastPullChanges>::decode(item);
  } else if (!value.contains("last_pull_changes")) {
    throw std::invalid_argument("last_pull_changes is required");
  }
  if (value.contains("conflict_copies") && !value.at("conflict_copies").is_null()) {
    const auto& item = value.at("conflict_copies");
    out.conflict_copies =
        decode_field<std::vector<holder::contract::ConflictCopy>>(item, "conflict_copies");
  } else if (value.contains("conflict_copies")) {
    throw std::invalid_argument("conflict_copies must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictChangedLine>::encode(
    const holder::contract::ConflictChangedLine& value
) {
  json result = json::object();
  result["line"] = codec<std::int32_t>::encode(value.line);
  return result;
}
inline holder::contract::ConflictChangedLine codec<holder::contract::ConflictChangedLine>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictChangedLine object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "line")
      throw std::invalid_argument("ConflictChangedLine has no field " + it.key());
  holder::contract::ConflictChangedLine out;
  if (value.contains("line") && !value.at("line").is_null()) {
    const auto& item = value.at("line");
    out.line = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "line"),
        "line",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("line is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictComparison>::encode(
    const holder::contract::ConflictComparison& value
) {
  json result = json::object();
  result["original"] = codec<holder::contract::Card>::encode(value.original);
  result["copy_card"] = codec<holder::contract::Card>::encode(value.copy_card);
  result["original_changed_lines"] =
      codec<std::vector<holder::contract::ConflictChangedLine>>::encode(value.original_changed_lines
      );
  result["copy_changed_lines"] = codec<std::vector<holder::contract::ConflictChangedLine>>::encode(
      value.copy_changed_lines
  );
  result["truncated"] = codec<bool>::encode(value.truncated);
  result["original_edited_on"] =
      codec<holder::contract::ConflictComparisonOriginalEditedOn>::encode(value.original_edited_on);
  result["copy_edited_on"] = codec<holder::contract::ConflictComparisonCopyEditedOn>::encode(
      value.copy_edited_on
  );
  result["review_token"] = codec<std::string>::encode(value.review_token);
  return result;
}
inline holder::contract::ConflictComparison codec<holder::contract::ConflictComparison>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictComparison object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "original" && it.key() != "copy_card" && it.key() != "original_changed_lines" &&
        it.key() != "copy_changed_lines" && it.key() != "truncated" &&
        it.key() != "original_edited_on" && it.key() != "copy_edited_on" &&
        it.key() != "review_token")
      throw std::invalid_argument("ConflictComparison has no field " + it.key());
  holder::contract::ConflictComparison out;
  if (value.contains("original") && !value.at("original").is_null()) {
    const auto& item = value.at("original");
    out.original = codec<holder::contract::Card>::decode(item);
  } else {
    throw std::invalid_argument("original is required and must not be null");
  }
  if (value.contains("copy_card") && !value.at("copy_card").is_null()) {
    const auto& item = value.at("copy_card");
    out.copy_card = codec<holder::contract::Card>::decode(item);
  } else {
    throw std::invalid_argument("copy_card is required and must not be null");
  }
  if (value.contains("original_changed_lines") && !value.at("original_changed_lines").is_null()) {
    const auto& item = value.at("original_changed_lines");
    out.original_changed_lines = decode_field<std::vector<holder::contract::ConflictChangedLine>>(
        item,
        "original_changed_lines"
    );
  } else {
    throw std::invalid_argument("original_changed_lines is required and must not be null");
  }
  if (value.contains("copy_changed_lines") && !value.at("copy_changed_lines").is_null()) {
    const auto& item = value.at("copy_changed_lines");
    out.copy_changed_lines = decode_field<std::vector<holder::contract::ConflictChangedLine>>(
        item,
        "copy_changed_lines"
    );
  } else {
    throw std::invalid_argument("copy_changed_lines is required and must not be null");
  }
  if (value.contains("truncated") && !value.at("truncated").is_null()) {
    const auto& item = value.at("truncated");
    out.truncated = decode_field<bool>(item, "truncated");
  } else {
    throw std::invalid_argument("truncated is required and must not be null");
  }
  if (value.contains("original_edited_on") && !value.at("original_edited_on").is_null()) {
    const auto& item = value.at("original_edited_on");
    out.original_edited_on = decode_field<holder::contract::ConflictComparisonOriginalEditedOn>(
        item,
        "original_edited_on"
    );
  } else {
    throw std::invalid_argument("original_edited_on is required and must not be null");
  }
  if (value.contains("copy_edited_on") && !value.at("copy_edited_on").is_null()) {
    const auto& item = value.at("copy_edited_on");
    out.copy_edited_on =
        decode_field<holder::contract::ConflictComparisonCopyEditedOn>(item, "copy_edited_on");
  } else {
    throw std::invalid_argument("copy_edited_on is required and must not be null");
  }
  if (value.contains("review_token") && !value.at("review_token").is_null()) {
    const auto& item = value.at("review_token");
    out.review_token = check_text(
        decode_field<std::string>(item, "review_token"),
        "review_token",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("review_token is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyCleanupReview>::encode(
    const holder::contract::ConflictCopyCleanupReview& value
) {
  json result = json::object();
  result["cleanup_token"] = codec<std::string>::encode(value.cleanup_token);
  result["copy_links"] = codec<std::vector<holder::contract::Link>>::encode(value.copy_links);
  result["copy_milestones"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.copy_milestones
  );
  result["backlinks"] = codec<std::vector<holder::contract::Link>>::encode(value.backlinks);
  result["children"] = codec<std::vector<holder::contract::CardSummary>>::encode(value.children);
  result["promotion_parent"] =
      value.promotion_parent ? codec<holder::contract::CardSummary>::encode(*value.promotion_parent)
                             : json(nullptr);
  result["placement_differs"] = codec<bool>::encode(value.placement_differs);
  result["preserves_original"] = codec<bool>::encode(value.preserves_original);
  result["copy_tags"] = codec<std::vector<std::string>>::encode(value.copy_tags);
  return result;
}
inline holder::contract::ConflictCopyCleanupReview codec<
    holder::contract::ConflictCopyCleanupReview>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ConflictCopyCleanupReview object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cleanup_token" && it.key() != "copy_links" && it.key() != "copy_milestones" &&
        it.key() != "backlinks" && it.key() != "children" && it.key() != "promotion_parent" &&
        it.key() != "placement_differs" && it.key() != "preserves_original" &&
        it.key() != "copy_tags")
      throw std::invalid_argument("ConflictCopyCleanupReview has no field " + it.key());
  holder::contract::ConflictCopyCleanupReview out;
  if (value.contains("cleanup_token") && !value.at("cleanup_token").is_null()) {
    const auto& item = value.at("cleanup_token");
    out.cleanup_token = check_text(
        decode_field<std::string>(item, "cleanup_token"),
        "cleanup_token",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("cleanup_token is required and must not be null");
  }
  if (value.contains("copy_links") && !value.at("copy_links").is_null()) {
    const auto& item = value.at("copy_links");
    out.copy_links = decode_field<std::vector<holder::contract::Link>>(item, "copy_links");
  } else {
    throw std::invalid_argument("copy_links is required and must not be null");
  }
  if (value.contains("copy_milestones") && !value.at("copy_milestones").is_null()) {
    const auto& item = value.at("copy_milestones");
    out.copy_milestones =
        decode_field<std::vector<holder::contract::Milestone>>(item, "copy_milestones");
  } else {
    throw std::invalid_argument("copy_milestones is required and must not be null");
  }
  if (value.contains("backlinks") && !value.at("backlinks").is_null()) {
    const auto& item = value.at("backlinks");
    out.backlinks = decode_field<std::vector<holder::contract::Link>>(item, "backlinks");
  } else {
    throw std::invalid_argument("backlinks is required and must not be null");
  }
  if (value.contains("children") && !value.at("children").is_null()) {
    const auto& item = value.at("children");
    out.children = decode_field<std::vector<holder::contract::CardSummary>>(item, "children");
  } else {
    throw std::invalid_argument("children is required and must not be null");
  }
  if (value.contains("promotion_parent") && !value.at("promotion_parent").is_null()) {
    const auto& item = value.at("promotion_parent");
    out.promotion_parent = codec<holder::contract::CardSummary>::decode(item);
  } else if (!value.contains("promotion_parent")) {
    throw std::invalid_argument("promotion_parent is required");
  }
  if (value.contains("placement_differs") && !value.at("placement_differs").is_null()) {
    const auto& item = value.at("placement_differs");
    out.placement_differs = decode_field<bool>(item, "placement_differs");
  } else {
    throw std::invalid_argument("placement_differs is required and must not be null");
  }
  if (value.contains("preserves_original") && !value.at("preserves_original").is_null()) {
    const auto& item = value.at("preserves_original");
    out.preserves_original = decode_field<bool>(item, "preserves_original");
  } else {
    throw std::invalid_argument("preserves_original is required and must not be null");
  }
  if (value.contains("copy_tags") && !value.at("copy_tags").is_null()) {
    const auto& item = value.at("copy_tags");
    out.copy_tags =
        check_text_items(decode_field<std::vector<std::string>>(item, "copy_tags"), "copy_tags");
  } else {
    throw std::invalid_argument("copy_tags is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictResolutionResult>::encode(
    const holder::contract::ConflictResolutionResult& value
) {
  json result = json::object();
  result["card"] = codec<holder::contract::Card>::encode(value.card);
  result["cleanup"] = codec<holder::contract::ConflictCopyCleanupReview>::encode(value.cleanup);
  return result;
}
inline holder::contract::ConflictResolutionResult codec<
    holder::contract::ConflictResolutionResult>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictResolutionResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card" && it.key() != "cleanup")
      throw std::invalid_argument("ConflictResolutionResult has no field " + it.key());
  holder::contract::ConflictResolutionResult out;
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::Card>::decode(item);
  } else {
    throw std::invalid_argument("card is required and must not be null");
  }
  if (value.contains("cleanup") && !value.at("cleanup").is_null()) {
    const auto& item = value.at("cleanup");
    out.cleanup = codec<holder::contract::ConflictCopyCleanupReview>::decode(item);
  } else {
    throw std::invalid_argument("cleanup is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PullChanges>::encode(const holder::contract::PullChanges& value
) {
  json result = json::object();
  result["merged_card_ids"] = codec<std::vector<std::string>>::encode(value.merged_card_ids);
  result["kept_out_of_trash_card_ids"] = codec<std::vector<std::string>>::encode(
      value.kept_out_of_trash_card_ids
  );
  result["restored_from_trash_card_ids"] = codec<std::vector<std::string>>::encode(
      value.restored_from_trash_card_ids
  );
  result["conflict_copy_ids"] = codec<std::vector<std::string>>::encode(value.conflict_copy_ids);
  result["hidden_cards_repaired"] = codec<std::int32_t>::encode(value.hidden_cards_repaired);
  result["clashes"] = codec<std::vector<holder::contract::PullClash>>::encode(value.clashes);
  return result;
}
inline holder::contract::PullChanges codec<holder::contract::PullChanges>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PullChanges object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "merged_card_ids" && it.key() != "kept_out_of_trash_card_ids" &&
        it.key() != "restored_from_trash_card_ids" && it.key() != "conflict_copy_ids" &&
        it.key() != "hidden_cards_repaired" && it.key() != "clashes")
      throw std::invalid_argument("PullChanges has no field " + it.key());
  holder::contract::PullChanges out;
  if (value.contains("merged_card_ids") && !value.at("merged_card_ids").is_null()) {
    const auto& item = value.at("merged_card_ids");
    out.merged_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "merged_card_ids"),
        "merged_card_ids"
    );
  } else {
    throw std::invalid_argument("merged_card_ids is required and must not be null");
  }
  if (value.contains("kept_out_of_trash_card_ids") &&
      !value.at("kept_out_of_trash_card_ids").is_null()) {
    const auto& item = value.at("kept_out_of_trash_card_ids");
    out.kept_out_of_trash_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "kept_out_of_trash_card_ids"),
        "kept_out_of_trash_card_ids"
    );
  } else {
    throw std::invalid_argument("kept_out_of_trash_card_ids is required and must not be null");
  }
  if (value.contains("restored_from_trash_card_ids") &&
      !value.at("restored_from_trash_card_ids").is_null()) {
    const auto& item = value.at("restored_from_trash_card_ids");
    out.restored_from_trash_card_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "restored_from_trash_card_ids"),
        "restored_from_trash_card_ids"
    );
  } else {
    throw std::invalid_argument("restored_from_trash_card_ids is required and must not be null");
  }
  if (value.contains("conflict_copy_ids") && !value.at("conflict_copy_ids").is_null()) {
    const auto& item = value.at("conflict_copy_ids");
    out.conflict_copy_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "conflict_copy_ids"),
        "conflict_copy_ids"
    );
  } else {
    throw std::invalid_argument("conflict_copy_ids is required and must not be null");
  }
  if (value.contains("hidden_cards_repaired") && !value.at("hidden_cards_repaired").is_null()) {
    const auto& item = value.at("hidden_cards_repaired");
    out.hidden_cards_repaired = decode_field<std::int32_t>(item, "hidden_cards_repaired");
  } else {
    throw std::invalid_argument("hidden_cards_repaired is required and must not be null");
  }
  if (value.contains("clashes") && !value.at("clashes").is_null()) {
    const auto& item = value.at("clashes");
    out.clashes = decode_field<std::vector<holder::contract::PullClash>>(item, "clashes");
  } else {
    throw std::invalid_argument("clashes is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PullPhase>::encode(const holder::contract::PullPhase& value) {
  json result = json::object();
  result["attempted"] = codec<bool>::encode(value.attempted);
  result["status"] = codec<holder::contract::PullPhaseStatus>::encode(value.status);
  result["conflicts_resolved"] = codec<std::int32_t>::encode(value.conflicts_resolved);
  result["hidden_cards_repaired"] = codec<std::int32_t>::encode(value.hidden_cards_repaired);
  result["changes"] = codec<holder::contract::PullChanges>::encode(value.changes);
  result["error_message"] = value.error_message ? codec<std::string>::encode(*value.error_message)
                                                : json(nullptr);
  return result;
}
inline holder::contract::PullPhase codec<holder::contract::PullPhase>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a PullPhase object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "attempted" && it.key() != "status" && it.key() != "conflicts_resolved" &&
        it.key() != "hidden_cards_repaired" && it.key() != "changes" && it.key() != "error_message")
      throw std::invalid_argument("PullPhase has no field " + it.key());
  holder::contract::PullPhase out;
  if (value.contains("attempted") && !value.at("attempted").is_null()) {
    const auto& item = value.at("attempted");
    out.attempted = decode_field<bool>(item, "attempted");
  } else {
    throw std::invalid_argument("attempted is required and must not be null");
  }
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::PullPhaseStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("conflicts_resolved") && !value.at("conflicts_resolved").is_null()) {
    const auto& item = value.at("conflicts_resolved");
    out.conflicts_resolved = decode_field<std::int32_t>(item, "conflicts_resolved");
  } else {
    throw std::invalid_argument("conflicts_resolved is required and must not be null");
  }
  if (value.contains("hidden_cards_repaired") && !value.at("hidden_cards_repaired").is_null()) {
    const auto& item = value.at("hidden_cards_repaired");
    out.hidden_cards_repaired = decode_field<std::int32_t>(item, "hidden_cards_repaired");
  } else {
    throw std::invalid_argument("hidden_cards_repaired is required and must not be null");
  }
  if (value.contains("changes") && !value.at("changes").is_null()) {
    const auto& item = value.at("changes");
    out.changes = codec<holder::contract::PullChanges>::decode(item);
  } else {
    throw std::invalid_argument("changes is required and must not be null");
  }
  if (value.contains("error_message") && !value.at("error_message").is_null()) {
    const auto& item = value.at("error_message");
    out.error_message = check_text(
        decode_field<std::string>(item, "error_message"),
        "error_message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("error_message")) {
    throw std::invalid_argument("error_message is required");
  }
  return out;
}

inline json codec<holder::contract::PushPhase>::encode(const holder::contract::PushPhase& value) {
  json result = json::object();
  result["attempted"] = codec<bool>::encode(value.attempted);
  result["status"] = codec<holder::contract::PushPhaseStatus>::encode(value.status);
  result["ahead_count"] = codec<std::int32_t>::encode(value.ahead_count);
  result["behind_count"] = codec<std::int32_t>::encode(value.behind_count);
  result["local_head_commit"] = value.local_head_commit
                                    ? codec<std::string>::encode(*value.local_head_commit)
                                    : json(nullptr);
  result["error_message"] = value.error_message ? codec<std::string>::encode(*value.error_message)
                                                : json(nullptr);
  return result;
}
inline holder::contract::PushPhase codec<holder::contract::PushPhase>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a PushPhase object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "attempted" && it.key() != "status" && it.key() != "ahead_count" &&
        it.key() != "behind_count" && it.key() != "local_head_commit" &&
        it.key() != "error_message")
      throw std::invalid_argument("PushPhase has no field " + it.key());
  holder::contract::PushPhase out;
  if (value.contains("attempted") && !value.at("attempted").is_null()) {
    const auto& item = value.at("attempted");
    out.attempted = decode_field<bool>(item, "attempted");
  } else {
    throw std::invalid_argument("attempted is required and must not be null");
  }
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::PushPhaseStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("ahead_count") && !value.at("ahead_count").is_null()) {
    const auto& item = value.at("ahead_count");
    out.ahead_count = decode_field<std::int32_t>(item, "ahead_count");
  } else {
    throw std::invalid_argument("ahead_count is required and must not be null");
  }
  if (value.contains("behind_count") && !value.at("behind_count").is_null()) {
    const auto& item = value.at("behind_count");
    out.behind_count = decode_field<std::int32_t>(item, "behind_count");
  } else {
    throw std::invalid_argument("behind_count is required and must not be null");
  }
  if (value.contains("local_head_commit") && !value.at("local_head_commit").is_null()) {
    const auto& item = value.at("local_head_commit");
    out.local_head_commit = check_text(
        decode_field<std::string>(item, "local_head_commit"),
        "local_head_commit",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("local_head_commit")) {
    throw std::invalid_argument("local_head_commit is required");
  }
  if (value.contains("error_message") && !value.at("error_message").is_null()) {
    const auto& item = value.at("error_message");
    out.error_message = check_text(
        decode_field<std::string>(item, "error_message"),
        "error_message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("error_message")) {
    throw std::invalid_argument("error_message is required");
  }
  return out;
}

inline json codec<holder::contract::SyncResult>::encode(const holder::contract::SyncResult& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["status"] = codec<holder::contract::SyncResultStatus>::encode(value.status);
  result["remote_url"] = value.remote_url ? codec<std::string>::encode(*value.remote_url)
                                          : json(nullptr);
  result["pull"] = codec<holder::contract::PullPhase>::encode(value.pull);
  result["push"] = codec<holder::contract::PushPhase>::encode(value.push);
  return result;
}
inline holder::contract::SyncResult codec<holder::contract::SyncResult>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a SyncResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "status" && it.key() != "remote_url" &&
        it.key() != "pull" && it.key() != "push")
      throw std::invalid_argument("SyncResult has no field " + it.key());
  holder::contract::SyncResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::SyncResultStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("remote_url") && !value.at("remote_url").is_null()) {
    const auto& item = value.at("remote_url");
    out.remote_url = check_text(
        decode_field<std::string>(item, "remote_url"),
        "remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("remote_url")) {
    throw std::invalid_argument("remote_url is required");
  }
  if (value.contains("pull") && !value.at("pull").is_null()) {
    const auto& item = value.at("pull");
    out.pull = codec<holder::contract::PullPhase>::decode(item);
  } else {
    throw std::invalid_argument("pull is required and must not be null");
  }
  if (value.contains("push") && !value.at("push").is_null()) {
    const auto& item = value.at("push");
    out.push = codec<holder::contract::PushPhase>::decode(item);
  } else {
    throw std::invalid_argument("push is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DueSyncResult>::encode(
    const holder::contract::DueSyncResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["remote_url"] = value.remote_url ? codec<std::string>::encode(*value.remote_url)
                                          : json(nullptr);
  result["pull"] = codec<holder::contract::PullPhase>::encode(value.pull);
  result["push"] = codec<holder::contract::PushPhase>::encode(value.push);
  return result;
}
inline holder::contract::DueSyncResult codec<holder::contract::DueSyncResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DueSyncResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "remote_url" && it.key() != "pull" &&
        it.key() != "push")
      throw std::invalid_argument("DueSyncResult has no field " + it.key());
  holder::contract::DueSyncResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("remote_url") && !value.at("remote_url").is_null()) {
    const auto& item = value.at("remote_url");
    out.remote_url = check_text(
        decode_field<std::string>(item, "remote_url"),
        "remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("remote_url")) {
    throw std::invalid_argument("remote_url is required");
  }
  if (value.contains("pull") && !value.at("pull").is_null()) {
    const auto& item = value.at("pull");
    out.pull = codec<holder::contract::PullPhase>::decode(item);
  } else {
    throw std::invalid_argument("pull is required and must not be null");
  }
  if (value.contains("push") && !value.at("push").is_null()) {
    const auto& item = value.at("push");
    out.push = codec<holder::contract::PushPhase>::decode(item);
  } else {
    throw std::invalid_argument("push is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClearedGitLocks>::encode(
    const holder::contract::ClearedGitLocks& value
) {
  json result = json::object();
  result["removed"] = codec<std::vector<std::string>>::encode(value.removed);
  return result;
}
inline holder::contract::ClearedGitLocks codec<holder::contract::ClearedGitLocks>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClearedGitLocks object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "removed")
      throw std::invalid_argument("ClearedGitLocks has no field " + it.key());
  holder::contract::ClearedGitLocks out;
  if (value.contains("removed") && !value.at("removed").is_null()) {
    const auto& item = value.at("removed");
    out.removed =
        check_text_items(decode_field<std::vector<std::string>>(item, "removed"), "removed");
  } else {
    throw std::invalid_argument("removed is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GitServerKey>::encode(
    const holder::contract::GitServerKey& value
) {
  json result = json::object();
  result["host"] = codec<std::string>::encode(value.host);
  result["port"] = codec<std::int32_t>::encode(value.port);
  result["key"] = codec<std::string>::encode(value.key);
  result["fingerprint"] = codec<std::string>::encode(value.fingerprint);
  result["trusted_elsewhere"] = codec<bool>::encode(value.trusted_elsewhere);
  return result;
}
inline holder::contract::GitServerKey codec<holder::contract::GitServerKey>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitServerKey object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "host" && it.key() != "port" && it.key() != "key" &&
        it.key() != "fingerprint" && it.key() != "trusted_elsewhere")
      throw std::invalid_argument("GitServerKey has no field " + it.key());
  holder::contract::GitServerKey out;
  if (value.contains("host") && !value.at("host").is_null()) {
    const auto& item = value.at("host");
    out.host = check_text(
        decode_field<std::string>(item, "host"),
        "host",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("host is required and must not be null");
  }
  if (value.contains("port") && !value.at("port").is_null()) {
    const auto& item = value.at("port");
    out.port =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "port"), "port", 1, 65535);
  } else {
    throw std::invalid_argument("port is required and must not be null");
  }
  if (value.contains("key") && !value.at("key").is_null()) {
    const auto& item = value.at("key");
    out.key = check_text(
        decode_field<std::string>(item, "key"),
        "key",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key is required and must not be null");
  }
  if (value.contains("fingerprint") && !value.at("fingerprint").is_null()) {
    const auto& item = value.at("fingerprint");
    out.fingerprint = check_text(
        decode_field<std::string>(item, "fingerprint"),
        "fingerprint",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("fingerprint is required and must not be null");
  }
  if (value.contains("trusted_elsewhere") && !value.at("trusted_elsewhere").is_null()) {
    const auto& item = value.at("trusted_elsewhere");
    out.trusted_elsewhere = decode_field<bool>(item, "trusted_elsewhere");
  } else {
    throw std::invalid_argument("trusted_elsewhere is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RemoteTestResult>::encode(
    const holder::contract::RemoteTestResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["status"] = codec<holder::contract::RemoteTestResultStatus>::encode(value.status);
  result["remote_url"] = value.remote_url ? codec<std::string>::encode(*value.remote_url)
                                          : json(nullptr);
  result["remote_has_head"] = codec<bool>::encode(value.remote_has_head);
  result["error_message"] = value.error_message ? codec<std::string>::encode(*value.error_message)
                                                : json(nullptr);
  result["server"] = value.server ? codec<holder::contract::GitServerKey>::encode(*value.server)
                                  : json(nullptr);
  return result;
}
inline holder::contract::RemoteTestResult codec<holder::contract::RemoteTestResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RemoteTestResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "status" && it.key() != "remote_url" &&
        it.key() != "remote_has_head" && it.key() != "error_message" && it.key() != "server")
      throw std::invalid_argument("RemoteTestResult has no field " + it.key());
  holder::contract::RemoteTestResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("status") && !value.at("status").is_null()) {
    const auto& item = value.at("status");
    out.status = decode_field<holder::contract::RemoteTestResultStatus>(item, "status");
  } else {
    throw std::invalid_argument("status is required and must not be null");
  }
  if (value.contains("remote_url") && !value.at("remote_url").is_null()) {
    const auto& item = value.at("remote_url");
    out.remote_url = check_text(
        decode_field<std::string>(item, "remote_url"),
        "remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("remote_url")) {
    throw std::invalid_argument("remote_url is required");
  }
  if (value.contains("remote_has_head") && !value.at("remote_has_head").is_null()) {
    const auto& item = value.at("remote_has_head");
    out.remote_has_head = decode_field<bool>(item, "remote_has_head");
  } else {
    throw std::invalid_argument("remote_has_head is required and must not be null");
  }
  if (value.contains("error_message") && !value.at("error_message").is_null()) {
    const auto& item = value.at("error_message");
    out.error_message = check_text(
        decode_field<std::string>(item, "error_message"),
        "error_message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("error_message")) {
    throw std::invalid_argument("error_message is required");
  }
  if (value.contains("server") && !value.at("server").is_null()) {
    const auto& item = value.at("server");
    out.server = codec<holder::contract::GitServerKey>::decode(item);
  } else if (!value.contains("server")) {
    throw std::invalid_argument("server is required");
  }
  return out;
}

inline json codec<holder::contract::HistoryAttribution>::encode(
    const holder::contract::HistoryAttribution& value
) {
  json result = json::object();
  result["state"] = codec<holder::contract::HistoryAttributionState>::encode(value.state);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  result["display_name"] = value.display_name ? codec<std::string>::encode(*value.display_name)
                                              : json(nullptr);
  return result;
}
inline holder::contract::HistoryAttribution codec<holder::contract::HistoryAttribution>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HistoryAttribution object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "state" && it.key() != "identity_id" && it.key() != "display_name")
      throw std::invalid_argument("HistoryAttribution has no field " + it.key());
  holder::contract::HistoryAttribution out;
  if (value.contains("state") && !value.at("state").is_null()) {
    const auto& item = value.at("state");
    out.state = decode_field<holder::contract::HistoryAttributionState>(item, "state");
  } else {
    throw std::invalid_argument("state is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("identity_id")) {
    throw std::invalid_argument("identity_id is required");
  }
  if (value.contains("display_name") && !value.at("display_name").is_null()) {
    const auto& item = value.at("display_name");
    out.display_name = check_text(
        decode_field<std::string>(item, "display_name"),
        "display_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("display_name")) {
    throw std::invalid_argument("display_name is required");
  }
  return out;
}

inline json codec<holder::contract::HistoryAuthor>::encode(
    const holder::contract::HistoryAuthor& value
) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  result["username"] = value.username ? codec<std::string>::encode(*value.username) : json(nullptr);
  if (value.attribution)
    result["attribution"] = codec<holder::contract::HistoryAttribution>::encode(*value.attribution);
  return result;
}
inline holder::contract::HistoryAuthor codec<holder::contract::HistoryAuthor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HistoryAuthor object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "name" && it.key() != "email" && it.key() != "username" &&
        it.key() != "attribution")
      throw std::invalid_argument("HistoryAuthor has no field " + it.key());
  holder::contract::HistoryAuthor out;
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  if (value.contains("username") && !value.at("username").is_null()) {
    const auto& item = value.at("username");
    out.username = check_text(
        decode_field<std::string>(item, "username"),
        "username",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("username")) {
    throw std::invalid_argument("username is required");
  }
  if (value.contains("attribution") && !value.at("attribution").is_null()) {
    const auto& item = value.at("attribution");
    out.attribution = codec<holder::contract::HistoryAttribution>::decode(item);
  } else if (value.contains("attribution")) {
    throw std::invalid_argument("attribution must not be null");
  }
  return out;
}

inline json codec<holder::contract::HistoryAffectedPath>::encode(
    const holder::contract::HistoryAffectedPath& value
) {
  json result = json::object();
  result["path"] = codec<std::string>::encode(value.path);
  if (value.title) result["title"] = codec<std::string>::encode(*value.title);
  if (value.detail) result["detail"] = codec<std::string>::encode(*value.detail);
  return result;
}
inline holder::contract::HistoryAffectedPath codec<holder::contract::HistoryAffectedPath>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HistoryAffectedPath object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "path" && it.key() != "title" && it.key() != "detail")
      throw std::invalid_argument("HistoryAffectedPath has no field " + it.key());
  holder::contract::HistoryAffectedPath out;
  if (value.contains("path") && !value.at("path").is_null()) {
    const auto& item = value.at("path");
    out.path = check_text(
        decode_field<std::string>(item, "path"),
        "path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("path is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("title")) {
    throw std::invalid_argument("title must not be null");
  }
  if (value.contains("detail") && !value.at("detail").is_null()) {
    const auto& item = value.at("detail");
    out.detail = check_text(
        decode_field<std::string>(item, "detail"),
        "detail",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("detail")) {
    throw std::invalid_argument("detail must not be null");
  }
  return out;
}

inline json codec<holder::contract::HistoryAffectedObject>::encode(
    const holder::contract::HistoryAffectedObject& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::HistoryAffectedObjectKind>::encode(value.kind);
  result["paths"] = codec<std::vector<std::string>>::encode(value.paths);
  result["items"] = codec<std::vector<holder::contract::HistoryAffectedPath>>::encode(value.items);
  return result;
}
inline holder::contract::HistoryAffectedObject codec<
    holder::contract::HistoryAffectedObject>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a HistoryAffectedObject object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "paths" && it.key() != "items")
      throw std::invalid_argument("HistoryAffectedObject has no field " + it.key());
  holder::contract::HistoryAffectedObject out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::HistoryAffectedObjectKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("paths") && !value.at("paths").is_null()) {
    const auto& item = value.at("paths");
    out.paths = check_text_items(decode_field<std::vector<std::string>>(item, "paths"), "paths");
  } else {
    throw std::invalid_argument("paths is required and must not be null");
  }
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::HistoryAffectedPath>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectActivity>::encode(
    const holder::contract::ProjectActivity& value
) {
  json result = json::object();
  result["oid"] = codec<std::string>::encode(value.oid);
  result["parent_oids"] = codec<std::vector<std::string>>::encode(value.parent_oids);
  result["author"] = codec<holder::contract::HistoryAuthor>::encode(value.author);
  result["authored_at"] = codec<long long>::encode(value.authored_at);
  result["committed_at"] = codec<long long>::encode(value.committed_at);
  result["message"] = codec<std::string>::encode(value.message);
  result["affected_objects"] = codec<std::vector<holder::contract::HistoryAffectedObject>>::encode(
      value.affected_objects
  );
  result["is_merge"] = codec<bool>::encode(value.is_merge);
  return result;
}
inline holder::contract::ProjectActivity codec<holder::contract::ProjectActivity>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectActivity object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "oid" && it.key() != "parent_oids" && it.key() != "author" &&
        it.key() != "authored_at" && it.key() != "committed_at" && it.key() != "message" &&
        it.key() != "affected_objects" && it.key() != "is_merge")
      throw std::invalid_argument("ProjectActivity has no field " + it.key());
  holder::contract::ProjectActivity out;
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("parent_oids") && !value.at("parent_oids").is_null()) {
    const auto& item = value.at("parent_oids");
    out.parent_oids = check_text_items(
        decode_field<std::vector<std::string>>(item, "parent_oids"),
        "parent_oids"
    );
  } else {
    throw std::invalid_argument("parent_oids is required and must not be null");
  }
  if (value.contains("author") && !value.at("author").is_null()) {
    const auto& item = value.at("author");
    out.author = codec<holder::contract::HistoryAuthor>::decode(item);
  } else {
    throw std::invalid_argument("author is required and must not be null");
  }
  if (value.contains("authored_at") && !value.at("authored_at").is_null()) {
    const auto& item = value.at("authored_at");
    out.authored_at = decode_field<long long>(item, "authored_at");
  } else {
    throw std::invalid_argument("authored_at is required and must not be null");
  }
  if (value.contains("committed_at") && !value.at("committed_at").is_null()) {
    const auto& item = value.at("committed_at");
    out.committed_at = decode_field<long long>(item, "committed_at");
  } else {
    throw std::invalid_argument("committed_at is required and must not be null");
  }
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  if (value.contains("affected_objects") && !value.at("affected_objects").is_null()) {
    const auto& item = value.at("affected_objects");
    out.affected_objects = decode_field<std::vector<holder::contract::HistoryAffectedObject>>(
        item,
        "affected_objects"
    );
  } else {
    throw std::invalid_argument("affected_objects is required and must not be null");
  }
  if (value.contains("is_merge") && !value.at("is_merge").is_null()) {
    const auto& item = value.at("is_merge");
    out.is_merge = decode_field<bool>(item, "is_merge");
  } else {
    throw std::invalid_argument("is_merge is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectHistoryPage>::encode(
    const holder::contract::ProjectHistoryPage& value
) {
  json result = json::object();
  result["head_oid"] = value.head_oid ? codec<std::string>::encode(*value.head_oid) : json(nullptr);
  result["activities"] = codec<std::vector<holder::contract::ProjectActivity>>::encode(
      value.activities
  );
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  result["scan_limited"] = codec<bool>::encode(value.scan_limited);
  return result;
}
inline holder::contract::ProjectHistoryPage codec<holder::contract::ProjectHistoryPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectHistoryPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "head_oid" && it.key() != "activities" && it.key() != "next_cursor" &&
        it.key() != "scan_limited")
      throw std::invalid_argument("ProjectHistoryPage has no field " + it.key());
  holder::contract::ProjectHistoryPage out;
  if (value.contains("head_oid") && !value.at("head_oid").is_null()) {
    const auto& item = value.at("head_oid");
    out.head_oid = check_text(
        decode_field<std::string>(item, "head_oid"),
        "head_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("head_oid")) {
    throw std::invalid_argument("head_oid is required");
  }
  if (value.contains("activities") && !value.at("activities").is_null()) {
    const auto& item = value.at("activities");
    out.activities =
        decode_field<std::vector<holder::contract::ProjectActivity>>(item, "activities");
  } else {
    throw std::invalid_argument("activities is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  if (value.contains("scan_limited") && !value.at("scan_limited").is_null()) {
    const auto& item = value.at("scan_limited");
    out.scan_limited = decode_field<bool>(item, "scan_limited");
  } else {
    throw std::invalid_argument("scan_limited is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistorySave>::encode(
    const holder::contract::CardHistorySave& value
) {
  json result = json::object();
  result["oid"] = codec<std::string>::encode(value.oid);
  result["parent_oids"] = codec<std::vector<std::string>>::encode(value.parent_oids);
  result["authored_at"] = codec<long long>::encode(value.authored_at);
  result["committed_at"] = codec<long long>::encode(value.committed_at);
  result["message"] = codec<std::string>::encode(value.message);
  if (value.attribution)
    result["attribution"] = codec<holder::contract::HistoryAttribution>::encode(*value.attribution);
  return result;
}
inline holder::contract::CardHistorySave codec<holder::contract::CardHistorySave>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistorySave object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "oid" && it.key() != "parent_oids" && it.key() != "authored_at" &&
        it.key() != "committed_at" && it.key() != "message" && it.key() != "attribution")
      throw std::invalid_argument("CardHistorySave has no field " + it.key());
  holder::contract::CardHistorySave out;
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("parent_oids") && !value.at("parent_oids").is_null()) {
    const auto& item = value.at("parent_oids");
    out.parent_oids = check_text_items(
        decode_field<std::vector<std::string>>(item, "parent_oids"),
        "parent_oids"
    );
  } else {
    throw std::invalid_argument("parent_oids is required and must not be null");
  }
  if (value.contains("authored_at") && !value.at("authored_at").is_null()) {
    const auto& item = value.at("authored_at");
    out.authored_at = decode_field<long long>(item, "authored_at");
  } else {
    throw std::invalid_argument("authored_at is required and must not be null");
  }
  if (value.contains("committed_at") && !value.at("committed_at").is_null()) {
    const auto& item = value.at("committed_at");
    out.committed_at = decode_field<long long>(item, "committed_at");
  } else {
    throw std::invalid_argument("committed_at is required and must not be null");
  }
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  if (value.contains("attribution") && !value.at("attribution").is_null()) {
    const auto& item = value.at("attribution");
    out.attribution = codec<holder::contract::HistoryAttribution>::decode(item);
  } else if (value.contains("attribution")) {
    throw std::invalid_argument("attribution must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryEntry>::encode(
    const holder::contract::CardHistoryEntry& value
) {
  json result = json::object();
  result["first_oid"] = codec<std::string>::encode(value.first_oid);
  result["last_oid"] = codec<std::string>::encode(value.last_oid);
  result["parent_oids"] = codec<std::vector<std::string>>::encode(value.parent_oids);
  result["visible_parent_oids"] = codec<std::vector<std::string>>::encode(value.visible_parent_oids
  );
  result["author"] = codec<holder::contract::HistoryAuthor>::encode(value.author);
  result["started_at"] = codec<long long>::encode(value.started_at);
  result["ended_at"] = codec<long long>::encode(value.ended_at);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["summary"] = codec<std::string>::encode(value.summary);
  result["commit_count"] = codec<std::int32_t>::encode(value.commit_count);
  result["is_merge"] = codec<bool>::encode(value.is_merge);
  result["saves"] = codec<std::vector<holder::contract::CardHistorySave>>::encode(value.saves);
  if (value.resource_id) result["resource_id"] = codec<std::string>::encode(*value.resource_id);
  if (value.linked_resource_id)
    result["linked_resource_id"] = codec<std::string>::encode(*value.linked_resource_id);
  if (value.resource_title)
    result["resource_title"] = codec<std::string>::encode(*value.resource_title);
  if (value.language) result["language"] = codec<std::string>::encode(*value.language);
  return result;
}
inline holder::contract::CardHistoryEntry codec<holder::contract::CardHistoryEntry>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryEntry object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "first_oid" && it.key() != "last_oid" && it.key() != "parent_oids" &&
        it.key() != "visible_parent_oids" && it.key() != "author" && it.key() != "started_at" &&
        it.key() != "ended_at" && it.key() != "kind" && it.key() != "summary" &&
        it.key() != "commit_count" && it.key() != "is_merge" && it.key() != "saves" &&
        it.key() != "resource_id" && it.key() != "linked_resource_id" &&
        it.key() != "resource_title" && it.key() != "language")
      throw std::invalid_argument("CardHistoryEntry has no field " + it.key());
  holder::contract::CardHistoryEntry out;
  if (value.contains("first_oid") && !value.at("first_oid").is_null()) {
    const auto& item = value.at("first_oid");
    out.first_oid = check_text(
        decode_field<std::string>(item, "first_oid"),
        "first_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("first_oid is required and must not be null");
  }
  if (value.contains("last_oid") && !value.at("last_oid").is_null()) {
    const auto& item = value.at("last_oid");
    out.last_oid = check_text(
        decode_field<std::string>(item, "last_oid"),
        "last_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("last_oid is required and must not be null");
  }
  if (value.contains("parent_oids") && !value.at("parent_oids").is_null()) {
    const auto& item = value.at("parent_oids");
    out.parent_oids = check_text_items(
        decode_field<std::vector<std::string>>(item, "parent_oids"),
        "parent_oids"
    );
  } else {
    throw std::invalid_argument("parent_oids is required and must not be null");
  }
  if (value.contains("visible_parent_oids") && !value.at("visible_parent_oids").is_null()) {
    const auto& item = value.at("visible_parent_oids");
    out.visible_parent_oids = check_text_items(
        decode_field<std::vector<std::string>>(item, "visible_parent_oids"),
        "visible_parent_oids"
    );
  } else {
    throw std::invalid_argument("visible_parent_oids is required and must not be null");
  }
  if (value.contains("author") && !value.at("author").is_null()) {
    const auto& item = value.at("author");
    out.author = codec<holder::contract::HistoryAuthor>::decode(item);
  } else {
    throw std::invalid_argument("author is required and must not be null");
  }
  if (value.contains("started_at") && !value.at("started_at").is_null()) {
    const auto& item = value.at("started_at");
    out.started_at = decode_field<long long>(item, "started_at");
  } else {
    throw std::invalid_argument("started_at is required and must not be null");
  }
  if (value.contains("ended_at") && !value.at("ended_at").is_null()) {
    const auto& item = value.at("ended_at");
    out.ended_at = decode_field<long long>(item, "ended_at");
  } else {
    throw std::invalid_argument("ended_at is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("summary") && !value.at("summary").is_null()) {
    const auto& item = value.at("summary");
    out.summary = check_text(
        decode_field<std::string>(item, "summary"),
        "summary",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("summary is required and must not be null");
  }
  if (value.contains("commit_count") && !value.at("commit_count").is_null()) {
    const auto& item = value.at("commit_count");
    out.commit_count = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "commit_count"),
        "commit_count",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("commit_count is required and must not be null");
  }
  if (value.contains("is_merge") && !value.at("is_merge").is_null()) {
    const auto& item = value.at("is_merge");
    out.is_merge = decode_field<bool>(item, "is_merge");
  } else {
    throw std::invalid_argument("is_merge is required and must not be null");
  }
  if (value.contains("saves") && !value.at("saves").is_null()) {
    const auto& item = value.at("saves");
    out.saves = decode_field<std::vector<holder::contract::CardHistorySave>>(item, "saves");
  } else {
    throw std::invalid_argument("saves is required and must not be null");
  }
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("resource_id")) {
    throw std::invalid_argument("resource_id must not be null");
  }
  if (value.contains("linked_resource_id") && !value.at("linked_resource_id").is_null()) {
    const auto& item = value.at("linked_resource_id");
    out.linked_resource_id = check_text(
        decode_field<std::string>(item, "linked_resource_id"),
        "linked_resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("linked_resource_id")) {
    throw std::invalid_argument("linked_resource_id must not be null");
  }
  if (value.contains("resource_title") && !value.at("resource_title").is_null()) {
    const auto& item = value.at("resource_title");
    out.resource_title = check_text(
        decode_field<std::string>(item, "resource_title"),
        "resource_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("resource_title")) {
    throw std::invalid_argument("resource_title must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("language")) {
    throw std::invalid_argument("language must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryPage>::encode(
    const holder::contract::CardHistoryPage& value
) {
  json result = json::object();
  result["head_oid"] = value.head_oid ? codec<std::string>::encode(*value.head_oid) : json(nullptr);
  result["entries"] = codec<std::vector<holder::contract::CardHistoryEntry>>::encode(value.entries);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  result["scan_limited"] = codec<bool>::encode(value.scan_limited);
  return result;
}
inline holder::contract::CardHistoryPage codec<holder::contract::CardHistoryPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "head_oid" && it.key() != "entries" && it.key() != "next_cursor" &&
        it.key() != "scan_limited")
      throw std::invalid_argument("CardHistoryPage has no field " + it.key());
  holder::contract::CardHistoryPage out;
  if (value.contains("head_oid") && !value.at("head_oid").is_null()) {
    const auto& item = value.at("head_oid");
    out.head_oid = check_text(
        decode_field<std::string>(item, "head_oid"),
        "head_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("head_oid")) {
    throw std::invalid_argument("head_oid is required");
  }
  if (value.contains("entries") && !value.at("entries").is_null()) {
    const auto& item = value.at("entries");
    out.entries = decode_field<std::vector<holder::contract::CardHistoryEntry>>(item, "entries");
  } else {
    throw std::invalid_argument("entries is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  if (value.contains("scan_limited") && !value.at("scan_limited").is_null()) {
    const auto& item = value.at("scan_limited");
    out.scan_limited = decode_field<bool>(item, "scan_limited");
  } else {
    throw std::invalid_argument("scan_limited is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryVersion>::encode(
    const holder::contract::CardHistoryVersion& value
) {
  json result = json::object();
  result["exists"] = codec<bool>::encode(value.exists);
  result["oid"] = codec<std::string>::encode(value.oid);
  result["title"] = codec<std::string>::encode(value.title);
  result["body"] = codec<std::string>::encode(value.body);
  return result;
}
inline holder::contract::CardHistoryVersion codec<holder::contract::CardHistoryVersion>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryVersion object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "exists" && it.key() != "oid" && it.key() != "title" && it.key() != "body")
      throw std::invalid_argument("CardHistoryVersion has no field " + it.key());
  holder::contract::CardHistoryVersion out;
  if (value.contains("exists") && !value.at("exists").is_null()) {
    const auto& item = value.at("exists");
    out.exists = decode_field<bool>(item, "exists");
  } else {
    throw std::invalid_argument("exists is required and must not be null");
  }
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = check_text(
        decode_field<std::string>(item, "body"),
        "body",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryDiffLine>::encode(
    const holder::contract::CardHistoryDiffLine& value
) {
  json result = json::object();
  result["origin"] = codec<std::string>::encode(value.origin);
  result["text"] = codec<std::string>::encode(value.text);
  result["old_line"] = value.old_line ? codec<long long>::encode(*value.old_line) : json(nullptr);
  result["new_line"] = value.new_line ? codec<long long>::encode(*value.new_line) : json(nullptr);
  return result;
}
inline holder::contract::CardHistoryDiffLine codec<holder::contract::CardHistoryDiffLine>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryDiffLine object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "origin" && it.key() != "text" && it.key() != "old_line" &&
        it.key() != "new_line")
      throw std::invalid_argument("CardHistoryDiffLine has no field " + it.key());
  holder::contract::CardHistoryDiffLine out;
  if (value.contains("origin") && !value.at("origin").is_null()) {
    const auto& item = value.at("origin");
    out.origin = check_text(
        decode_field<std::string>(item, "origin"),
        "origin",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("origin is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("old_line") && !value.at("old_line").is_null()) {
    const auto& item = value.at("old_line");
    out.old_line = decode_field<long long>(item, "old_line");
  } else if (!value.contains("old_line")) {
    throw std::invalid_argument("old_line is required");
  }
  if (value.contains("new_line") && !value.at("new_line").is_null()) {
    const auto& item = value.at("new_line");
    out.new_line = decode_field<long long>(item, "new_line");
  } else if (!value.contains("new_line")) {
    throw std::invalid_argument("new_line is required");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryComparison>::encode(
    const holder::contract::CardHistoryComparison& value
) {
  json result = json::object();
  result["before"] = codec<holder::contract::CardHistoryVersion>::encode(value.before);
  result["after"] = codec<holder::contract::CardHistoryVersion>::encode(value.after);
  result["summary"] = codec<std::string>::encode(value.summary);
  result["added_tags"] = codec<std::vector<std::string>>::encode(value.added_tags);
  result["removed_tags"] = codec<std::vector<std::string>>::encode(value.removed_tags);
  result["lines"] = codec<std::vector<holder::contract::CardHistoryDiffLine>>::encode(value.lines);
  result["truncated"] = codec<bool>::encode(value.truncated);
  return result;
}
inline holder::contract::CardHistoryComparison codec<
    holder::contract::CardHistoryComparison>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryComparison object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "before" && it.key() != "after" && it.key() != "summary" &&
        it.key() != "added_tags" && it.key() != "removed_tags" && it.key() != "lines" &&
        it.key() != "truncated")
      throw std::invalid_argument("CardHistoryComparison has no field " + it.key());
  holder::contract::CardHistoryComparison out;
  if (value.contains("before") && !value.at("before").is_null()) {
    const auto& item = value.at("before");
    out.before = codec<holder::contract::CardHistoryVersion>::decode(item);
  } else {
    throw std::invalid_argument("before is required and must not be null");
  }
  if (value.contains("after") && !value.at("after").is_null()) {
    const auto& item = value.at("after");
    out.after = codec<holder::contract::CardHistoryVersion>::decode(item);
  } else {
    throw std::invalid_argument("after is required and must not be null");
  }
  if (value.contains("summary") && !value.at("summary").is_null()) {
    const auto& item = value.at("summary");
    out.summary = check_text(
        decode_field<std::string>(item, "summary"),
        "summary",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("summary is required and must not be null");
  }
  if (value.contains("added_tags") && !value.at("added_tags").is_null()) {
    const auto& item = value.at("added_tags");
    out.added_tags =
        check_text_items(decode_field<std::vector<std::string>>(item, "added_tags"), "added_tags");
  } else {
    throw std::invalid_argument("added_tags is required and must not be null");
  }
  if (value.contains("removed_tags") && !value.at("removed_tags").is_null()) {
    const auto& item = value.at("removed_tags");
    out.removed_tags = check_text_items(
        decode_field<std::vector<std::string>>(item, "removed_tags"),
        "removed_tags"
    );
  } else {
    throw std::invalid_argument("removed_tags is required and must not be null");
  }
  if (value.contains("lines") && !value.at("lines").is_null()) {
    const auto& item = value.at("lines");
    out.lines = decode_field<std::vector<holder::contract::CardHistoryDiffLine>>(item, "lines");
  } else {
    throw std::invalid_argument("lines is required and must not be null");
  }
  if (value.contains("truncated") && !value.at("truncated").is_null()) {
    const auto& item = value.at("truncated");
    out.truncated = decode_field<bool>(item, "truncated");
  } else {
    throw std::invalid_argument("truncated is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistorySnapshot>::encode(
    const holder::contract::CardHistorySnapshot& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["snapshot"] = codec<holder::contract::CardHistoryVersion>::encode(value.snapshot);
  return result;
}
inline holder::contract::CardHistorySnapshot codec<holder::contract::CardHistorySnapshot>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistorySnapshot object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "snapshot")
      throw std::invalid_argument("CardHistorySnapshot has no field " + it.key());
  holder::contract::CardHistorySnapshot out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("snapshot") && !value.at("snapshot").is_null()) {
    const auto& item = value.at("snapshot");
    out.snapshot = codec<holder::contract::CardHistoryVersion>::decode(item);
  } else {
    throw std::invalid_argument("snapshot is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardHistoryRestoreResult>::encode(
    const holder::contract::CardHistoryRestoreResult& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["restored_from_oid"] = codec<std::string>::encode(value.restored_from_oid);
  result["result_oid"] = codec<std::string>::encode(value.result_oid);
  result["title"] = codec<std::string>::encode(value.title);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["deleted_at"] = value.deleted_at ? codec<long long>::encode(*value.deleted_at)
                                          : json(nullptr);
  return result;
}
inline holder::contract::CardHistoryRestoreResult codec<
    holder::contract::CardHistoryRestoreResult>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardHistoryRestoreResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "restored_from_oid" && it.key() != "result_oid" &&
        it.key() != "title" && it.key() != "updated_at" && it.key() != "deleted_at")
      throw std::invalid_argument("CardHistoryRestoreResult has no field " + it.key());
  holder::contract::CardHistoryRestoreResult out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("restored_from_oid") && !value.at("restored_from_oid").is_null()) {
    const auto& item = value.at("restored_from_oid");
    out.restored_from_oid = check_text(
        decode_field<std::string>(item, "restored_from_oid"),
        "restored_from_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("restored_from_oid is required and must not be null");
  }
  if (value.contains("result_oid") && !value.at("result_oid").is_null()) {
    const auto& item = value.at("result_oid");
    out.result_oid = check_text(
        decode_field<std::string>(item, "result_oid"),
        "result_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("result_oid is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else if (!value.contains("deleted_at")) {
    throw std::invalid_argument("deleted_at is required");
  }
  return out;
}

inline json codec<holder::contract::ResourceHistoryRevision>::encode(
    const holder::contract::ResourceHistoryRevision& value
) {
  json result = json::object();
  result["oid"] = codec<std::string>::encode(value.oid);
  result["author"] = codec<holder::contract::HistoryAuthor>::encode(value.author);
  result["committed_at"] = codec<long long>::encode(value.committed_at);
  result["message"] = codec<std::string>::encode(value.message);
  if (value.authored_at) result["authored_at"] = codec<long long>::encode(*value.authored_at);
  return result;
}
inline holder::contract::ResourceHistoryRevision codec<
    holder::contract::ResourceHistoryRevision>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceHistoryRevision object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "oid" && it.key() != "author" && it.key() != "committed_at" &&
        it.key() != "message" && it.key() != "authored_at")
      throw std::invalid_argument("ResourceHistoryRevision has no field " + it.key());
  holder::contract::ResourceHistoryRevision out;
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("author") && !value.at("author").is_null()) {
    const auto& item = value.at("author");
    out.author = codec<holder::contract::HistoryAuthor>::decode(item);
  } else {
    throw std::invalid_argument("author is required and must not be null");
  }
  if (value.contains("committed_at") && !value.at("committed_at").is_null()) {
    const auto& item = value.at("committed_at");
    out.committed_at = decode_field<long long>(item, "committed_at");
  } else {
    throw std::invalid_argument("committed_at is required and must not be null");
  }
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  if (value.contains("authored_at") && !value.at("authored_at").is_null()) {
    const auto& item = value.at("authored_at");
    out.authored_at = decode_field<long long>(item, "authored_at");
  } else if (value.contains("authored_at")) {
    throw std::invalid_argument("authored_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::ResourceHistoryPage>::encode(
    const holder::contract::ResourceHistoryPage& value
) {
  json result = json::object();
  result["head_oid"] = value.head_oid ? codec<std::string>::encode(*value.head_oid) : json(nullptr);
  result["revisions"] = codec<std::vector<holder::contract::ResourceHistoryRevision>>::encode(
      value.revisions
  );
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  result["scan_limited"] = codec<bool>::encode(value.scan_limited);
  return result;
}
inline holder::contract::ResourceHistoryPage codec<holder::contract::ResourceHistoryPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceHistoryPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "head_oid" && it.key() != "revisions" && it.key() != "next_cursor" &&
        it.key() != "scan_limited")
      throw std::invalid_argument("ResourceHistoryPage has no field " + it.key());
  holder::contract::ResourceHistoryPage out;
  if (value.contains("head_oid") && !value.at("head_oid").is_null()) {
    const auto& item = value.at("head_oid");
    out.head_oid = check_text(
        decode_field<std::string>(item, "head_oid"),
        "head_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("head_oid")) {
    throw std::invalid_argument("head_oid is required");
  }
  if (value.contains("revisions") && !value.at("revisions").is_null()) {
    const auto& item = value.at("revisions");
    out.revisions =
        decode_field<std::vector<holder::contract::ResourceHistoryRevision>>(item, "revisions");
  } else {
    throw std::invalid_argument("revisions is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  if (value.contains("scan_limited") && !value.at("scan_limited").is_null()) {
    const auto& item = value.at("scan_limited");
    out.scan_limited = decode_field<bool>(item, "scan_limited");
  } else {
    throw std::invalid_argument("scan_limited is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ResourceHistoryMetadata>::encode(
    const holder::contract::ResourceHistoryMetadata& value
) {
  json result = json::object();
  result["type"] = codec<std::string>::encode(value.type);
  result["label"] = codec<std::string>::encode(value.label);
  result["metadata"] = codec<std::map<std::string, std::vector<std::string>>>::encode(value.metadata
  );
  return result;
}
inline holder::contract::ResourceHistoryMetadata codec<
    holder::contract::ResourceHistoryMetadata>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceHistoryMetadata object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "type" && it.key() != "label" && it.key() != "metadata")
      throw std::invalid_argument("ResourceHistoryMetadata has no field " + it.key());
  holder::contract::ResourceHistoryMetadata out;
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = check_text(
        decode_field<std::string>(item, "type"),
        "type",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("metadata") && !value.at("metadata").is_null()) {
    const auto& item = value.at("metadata");
    out.metadata = check_text_entries(
        decode_field<std::map<std::string, std::vector<std::string>>>(item, "metadata"),
        "metadata"
    );
  } else {
    throw std::invalid_argument("metadata is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ResourceHistorySnapshot>::encode(
    const holder::contract::ResourceHistorySnapshot& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["oid"] = codec<std::string>::encode(value.oid);
  result["snapshot"] = value.snapshot ? codec<holder::contract::ResourceHistoryMetadata>::encode(
                                            *value.snapshot
                                        )
                                      : json(nullptr);
  return result;
}
inline holder::contract::ResourceHistorySnapshot codec<
    holder::contract::ResourceHistorySnapshot>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceHistorySnapshot object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "oid" && it.key() != "snapshot")
      throw std::invalid_argument("ResourceHistorySnapshot has no field " + it.key());
  holder::contract::ResourceHistorySnapshot out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("snapshot") && !value.at("snapshot").is_null()) {
    const auto& item = value.at("snapshot");
    out.snapshot = codec<holder::contract::ResourceHistoryMetadata>::decode(item);
  } else if (!value.contains("snapshot")) {
    throw std::invalid_argument("snapshot is required");
  }
  return out;
}

inline json codec<holder::contract::ResourceHistoryRestoreResult>::encode(
    const holder::contract::ResourceHistoryRestoreResult& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["restored_from_oid"] = codec<std::string>::encode(value.restored_from_oid);
  result["result_oid"] = codec<std::string>::encode(value.result_oid);
  return result;
}
inline holder::contract::ResourceHistoryRestoreResult codec<
    holder::contract::ResourceHistoryRestoreResult>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ResourceHistoryRestoreResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "restored_from_oid" && it.key() != "result_oid")
      throw std::invalid_argument("ResourceHistoryRestoreResult has no field " + it.key());
  holder::contract::ResourceHistoryRestoreResult out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("restored_from_oid") && !value.at("restored_from_oid").is_null()) {
    const auto& item = value.at("restored_from_oid");
    out.restored_from_oid = check_text(
        decode_field<std::string>(item, "restored_from_oid"),
        "restored_from_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("restored_from_oid is required and must not be null");
  }
  if (value.contains("result_oid") && !value.at("result_oid").is_null()) {
    const auto& item = value.at("result_oid");
    out.result_oid = check_text(
        decode_field<std::string>(item, "result_oid"),
        "result_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("result_oid is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::MyIdentity>::encode(const holder::contract::MyIdentity& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  result["available"] = codec<bool>::encode(value.available);
  return result;
}
inline holder::contract::MyIdentity codec<holder::contract::MyIdentity>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a MyIdentity object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "available")
      throw std::invalid_argument("MyIdentity has no field " + it.key());
  holder::contract::MyIdentity out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("identity_id")) {
    throw std::invalid_argument("identity_id is required");
  }
  if (value.contains("available") && !value.at("available").is_null()) {
    const auto& item = value.at("available");
    out.available = decode_field<bool>(item, "available");
  } else {
    throw std::invalid_argument("available is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::MyCommitAuthor>::encode(
    const holder::contract::MyCommitAuthor& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["revision"] = value.revision ? codec<std::string>::encode(*value.revision) : json(nullptr);
  result["mode"] = codec<holder::contract::MyCommitAuthorMode>::encode(value.mode);
  result["source"] = codec<holder::contract::MyCommitAuthorSource>::encode(value.source);
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  return result;
}
inline holder::contract::MyCommitAuthor codec<holder::contract::MyCommitAuthor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MyCommitAuthor object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "revision" && it.key() != "mode" &&
        it.key() != "source" && it.key() != "name" && it.key() != "email")
      throw std::invalid_argument("MyCommitAuthor has no field " + it.key());
  holder::contract::MyCommitAuthor out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("revision") && !value.at("revision").is_null()) {
    const auto& item = value.at("revision");
    out.revision = check_text(
        decode_field<std::string>(item, "revision"),
        "revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("revision")) {
    throw std::invalid_argument("revision is required");
  }
  if (value.contains("mode") && !value.at("mode").is_null()) {
    const auto& item = value.at("mode");
    out.mode = decode_field<holder::contract::MyCommitAuthorMode>(item, "mode");
  } else {
    throw std::invalid_argument("mode is required and must not be null");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = decode_field<holder::contract::MyCommitAuthorSource>(item, "source");
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Identity>::encode(const holder::contract::Identity& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["preferred_name_claim_id"] =
      value.preferred_name_claim_id ? codec<std::string>::encode(*value.preferred_name_claim_id)
                                    : json(nullptr);
  return result;
}
inline holder::contract::Identity codec<holder::contract::Identity>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Identity object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "created_at" &&
        it.key() != "preferred_name_claim_id")
      throw std::invalid_argument("Identity has no field " + it.key());
  holder::contract::Identity out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("preferred_name_claim_id") && !value.at("preferred_name_claim_id").is_null()) {
    const auto& item = value.at("preferred_name_claim_id");
    out.preferred_name_claim_id = check_text(
        decode_field<std::string>(item, "preferred_name_claim_id"),
        "preferred_name_claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("preferred_name_claim_id")) {
    throw std::invalid_argument("preferred_name_claim_id is required");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::Identity>>::encode(
    const holder::contract::Page<holder::contract::Identity>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::Identity>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::Identity> codec<
    holder::contract::Page<holder::contract::Identity>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::Identity> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::Identity>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::IdentityNameMatch>::encode(
    const holder::contract::IdentityNameMatch& value
) {
  json result = json::object();
  result["claim_id"] = codec<std::string>::encode(value.claim_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["preferred"] = codec<bool>::encode(value.preferred);
  result["spelling_variant"] = codec<bool>::encode(value.spelling_variant);
  return result;
}
inline holder::contract::IdentityNameMatch codec<holder::contract::IdentityNameMatch>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityNameMatch object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "claim_id" && it.key() != "name" && it.key() != "preferred" &&
        it.key() != "spelling_variant")
      throw std::invalid_argument("IdentityNameMatch has no field " + it.key());
  holder::contract::IdentityNameMatch out;
  if (value.contains("claim_id") && !value.at("claim_id").is_null()) {
    const auto& item = value.at("claim_id");
    out.claim_id = check_text(
        decode_field<std::string>(item, "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("claim_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("preferred") && !value.at("preferred").is_null()) {
    const auto& item = value.at("preferred");
    out.preferred = decode_field<bool>(item, "preferred");
  } else {
    throw std::invalid_argument("preferred is required and must not be null");
  }
  if (value.contains("spelling_variant") && !value.at("spelling_variant").is_null()) {
    const auto& item = value.at("spelling_variant");
    out.spelling_variant = decode_field<bool>(item, "spelling_variant");
  } else {
    throw std::invalid_argument("spelling_variant is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::IdentityCardMatch>::encode(
    const holder::contract::IdentityCardMatch& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["excerpt"] = codec<std::string>::encode(value.excerpt);
  result["roles"] = codec<std::vector<std::string>>::encode(value.roles);
  result["role_count"] = codec<long long>::encode(value.role_count);
  result["phrase_match"] = codec<bool>::encode(value.phrase_match);
  return result;
}
inline holder::contract::IdentityCardMatch codec<holder::contract::IdentityCardMatch>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityCardMatch object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "title" && it.key() != "excerpt" &&
        it.key() != "roles" && it.key() != "role_count" && it.key() != "phrase_match")
      throw std::invalid_argument("IdentityCardMatch has no field " + it.key());
  holder::contract::IdentityCardMatch out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("excerpt") && !value.at("excerpt").is_null()) {
    const auto& item = value.at("excerpt");
    out.excerpt = check_text(
        decode_field<std::string>(item, "excerpt"),
        "excerpt",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("excerpt is required and must not be null");
  }
  if (value.contains("roles") && !value.at("roles").is_null()) {
    const auto& item = value.at("roles");
    out.roles = check_text_items(decode_field<std::vector<std::string>>(item, "roles"), "roles");
  } else {
    throw std::invalid_argument("roles is required and must not be null");
  }
  if (value.contains("role_count") && !value.at("role_count").is_null()) {
    const auto& item = value.at("role_count");
    out.role_count = decode_field<long long>(item, "role_count");
  } else {
    throw std::invalid_argument("role_count is required and must not be null");
  }
  if (value.contains("phrase_match") && !value.at("phrase_match").is_null()) {
    const auto& item = value.at("phrase_match");
    out.phrase_match = decode_field<bool>(item, "phrase_match");
  } else {
    throw std::invalid_argument("phrase_match is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::IdentitySearchHit>::encode(
    const holder::contract::IdentitySearchHit& value
) {
  json result = json::object();
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["preferred_name"] = value.preferred_name
                                 ? codec<std::string>::encode(*value.preferred_name)
                                 : json(nullptr);
  result["matched_name"] = value.matched_name ? codec<holder::contract::IdentityNameMatch>::encode(
                                                    *value.matched_name
                                                )
                                              : json(nullptr);
  result["cards"] = codec<std::vector<holder::contract::IdentityCardMatch>>::encode(value.cards);
  result["matching_card_count"] = codec<long long>::encode(value.matching_card_count);
  return result;
}
inline holder::contract::IdentitySearchHit codec<holder::contract::IdentitySearchHit>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentitySearchHit object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "identity_id" && it.key() != "preferred_name" && it.key() != "matched_name" &&
        it.key() != "cards" && it.key() != "matching_card_count")
      throw std::invalid_argument("IdentitySearchHit has no field " + it.key());
  holder::contract::IdentitySearchHit out;
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("preferred_name") && !value.at("preferred_name").is_null()) {
    const auto& item = value.at("preferred_name");
    out.preferred_name = check_text(
        decode_field<std::string>(item, "preferred_name"),
        "preferred_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("preferred_name")) {
    throw std::invalid_argument("preferred_name is required");
  }
  if (value.contains("matched_name") && !value.at("matched_name").is_null()) {
    const auto& item = value.at("matched_name");
    out.matched_name = codec<holder::contract::IdentityNameMatch>::decode(item);
  } else if (!value.contains("matched_name")) {
    throw std::invalid_argument("matched_name is required");
  }
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = decode_field<std::vector<holder::contract::IdentityCardMatch>>(item, "cards");
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  if (value.contains("matching_card_count") && !value.at("matching_card_count").is_null()) {
    const auto& item = value.at("matching_card_count");
    out.matching_card_count = decode_field<long long>(item, "matching_card_count");
  } else {
    throw std::invalid_argument("matching_card_count is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::IdentitySearchHit>>::encode(
    const holder::contract::Page<holder::contract::IdentitySearchHit>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::IdentitySearchHit>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::IdentitySearchHit> codec<
    holder::contract::Page<holder::contract::IdentitySearchHit>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::IdentitySearchHit> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::IdentitySearchHit>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::BriefingCard>::encode(
    const holder::contract::BriefingCard& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["role"] = codec<std::string>::encode(value.role);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::BriefingCard codec<holder::contract::BriefingCard>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a BriefingCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "title" && it.key() != "role" &&
        it.key() != "updated_at")
      throw std::invalid_argument("BriefingCard has no field " + it.key());
  holder::contract::BriefingCard out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = check_text(
        decode_field<std::string>(item, "role"),
        "role",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("role is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::BriefingResource>::encode(
    const holder::contract::BriefingResource& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["label"] = codec<std::string>::encode(value.label);
  result["claim_id"] = codec<std::string>::encode(value.claim_id);
  result["role"] = codec<std::string>::encode(value.role);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  return result;
}
inline holder::contract::BriefingResource codec<holder::contract::BriefingResource>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a BriefingResource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "label" && it.key() != "claim_id" &&
        it.key() != "role" && it.key() != "updated_at")
      throw std::invalid_argument("BriefingResource has no field " + it.key());
  holder::contract::BriefingResource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("claim_id") && !value.at("claim_id").is_null()) {
    const auto& item = value.at("claim_id");
    out.claim_id = check_text(
        decode_field<std::string>(item, "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("claim_id is required and must not be null");
  }
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = check_text(
        decode_field<std::string>(item, "role"),
        "role",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("role is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::IdentityBriefing>::encode(
    const holder::contract::IdentityBriefing& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["viewer_id"] = value.viewer_id ? codec<std::string>::encode(*value.viewer_id)
                                        : json(nullptr);
  result["recent_cards"] = codec<std::vector<holder::contract::BriefingCard>>::encode(
      value.recent_cards
  );
  result["recent_resources"] = codec<std::vector<holder::contract::BriefingResource>>::encode(
      value.recent_resources
  );
  result["recorded_days"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.recorded_days
  );
  result["recorded_instants"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.recorded_instants
  );
  result["unconfirmed_days"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.unconfirmed_days
  );
  result["unconfirmed_instants"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.unconfirmed_instants
  );
  result["upcoming_days"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.upcoming_days
  );
  result["upcoming_instants"] = codec<std::vector<holder::contract::Milestone>>::encode(
      value.upcoming_instants
  );
  result["responsible"] = codec<std::vector<holder::contract::Milestone>>::encode(value.responsible
  );
  result["promised_to"] = codec<std::vector<holder::contract::Milestone>>::encode(value.promised_to
  );
  result["more"] = codec<std::vector<std::string>>::encode(value.more);
  return result;
}
inline holder::contract::IdentityBriefing codec<holder::contract::IdentityBriefing>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityBriefing object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "viewer_id" &&
        it.key() != "recent_cards" && it.key() != "recent_resources" &&
        it.key() != "recorded_days" && it.key() != "recorded_instants" &&
        it.key() != "unconfirmed_days" && it.key() != "unconfirmed_instants" &&
        it.key() != "upcoming_days" && it.key() != "upcoming_instants" &&
        it.key() != "responsible" && it.key() != "promised_to" && it.key() != "more")
      throw std::invalid_argument("IdentityBriefing has no field " + it.key());
  holder::contract::IdentityBriefing out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("viewer_id") && !value.at("viewer_id").is_null()) {
    const auto& item = value.at("viewer_id");
    out.viewer_id = check_text(
        decode_field<std::string>(item, "viewer_id"),
        "viewer_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("viewer_id")) {
    throw std::invalid_argument("viewer_id is required");
  }
  if (value.contains("recent_cards") && !value.at("recent_cards").is_null()) {
    const auto& item = value.at("recent_cards");
    out.recent_cards =
        decode_field<std::vector<holder::contract::BriefingCard>>(item, "recent_cards");
  } else {
    throw std::invalid_argument("recent_cards is required and must not be null");
  }
  if (value.contains("recent_resources") && !value.at("recent_resources").is_null()) {
    const auto& item = value.at("recent_resources");
    out.recent_resources =
        decode_field<std::vector<holder::contract::BriefingResource>>(item, "recent_resources");
  } else {
    throw std::invalid_argument("recent_resources is required and must not be null");
  }
  if (value.contains("recorded_days") && !value.at("recorded_days").is_null()) {
    const auto& item = value.at("recorded_days");
    out.recorded_days =
        decode_field<std::vector<holder::contract::Milestone>>(item, "recorded_days");
  } else {
    throw std::invalid_argument("recorded_days is required and must not be null");
  }
  if (value.contains("recorded_instants") && !value.at("recorded_instants").is_null()) {
    const auto& item = value.at("recorded_instants");
    out.recorded_instants =
        decode_field<std::vector<holder::contract::Milestone>>(item, "recorded_instants");
  } else {
    throw std::invalid_argument("recorded_instants is required and must not be null");
  }
  if (value.contains("unconfirmed_days") && !value.at("unconfirmed_days").is_null()) {
    const auto& item = value.at("unconfirmed_days");
    out.unconfirmed_days =
        decode_field<std::vector<holder::contract::Milestone>>(item, "unconfirmed_days");
  } else {
    throw std::invalid_argument("unconfirmed_days is required and must not be null");
  }
  if (value.contains("unconfirmed_instants") && !value.at("unconfirmed_instants").is_null()) {
    const auto& item = value.at("unconfirmed_instants");
    out.unconfirmed_instants =
        decode_field<std::vector<holder::contract::Milestone>>(item, "unconfirmed_instants");
  } else {
    throw std::invalid_argument("unconfirmed_instants is required and must not be null");
  }
  if (value.contains("upcoming_days") && !value.at("upcoming_days").is_null()) {
    const auto& item = value.at("upcoming_days");
    out.upcoming_days =
        decode_field<std::vector<holder::contract::Milestone>>(item, "upcoming_days");
  } else {
    throw std::invalid_argument("upcoming_days is required and must not be null");
  }
  if (value.contains("upcoming_instants") && !value.at("upcoming_instants").is_null()) {
    const auto& item = value.at("upcoming_instants");
    out.upcoming_instants =
        decode_field<std::vector<holder::contract::Milestone>>(item, "upcoming_instants");
  } else {
    throw std::invalid_argument("upcoming_instants is required and must not be null");
  }
  if (value.contains("responsible") && !value.at("responsible").is_null()) {
    const auto& item = value.at("responsible");
    out.responsible = decode_field<std::vector<holder::contract::Milestone>>(item, "responsible");
  } else {
    throw std::invalid_argument("responsible is required and must not be null");
  }
  if (value.contains("promised_to") && !value.at("promised_to").is_null()) {
    const auto& item = value.at("promised_to");
    out.promised_to = decode_field<std::vector<holder::contract::Milestone>>(item, "promised_to");
  } else {
    throw std::invalid_argument("promised_to is required and must not be null");
  }
  if (value.contains("more") && !value.at("more").is_null()) {
    const auto& item = value.at("more");
    out.more = check_text_items(decode_field<std::vector<std::string>>(item, "more"), "more");
  } else {
    throw std::invalid_argument("more is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClaimReference>::encode(
    const holder::contract::ClaimReference& value
) {
  json result = json::object();
  result["object_type"] = codec<holder::contract::ClaimReferenceObjectType>::encode(
      value.object_type
  );
  result["object_id"] = codec<std::string>::encode(value.object_id);
  return result;
}
inline holder::contract::ClaimReference codec<holder::contract::ClaimReference>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimReference object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "object_type" && it.key() != "object_id")
      throw std::invalid_argument("ClaimReference has no field " + it.key());
  holder::contract::ClaimReference out;
  if (value.contains("object_type") && !value.at("object_type").is_null()) {
    const auto& item = value.at("object_type");
    out.object_type = decode_field<holder::contract::ClaimReferenceObjectType>(item, "object_type");
  } else {
    throw std::invalid_argument("object_type is required and must not be null");
  }
  if (value.contains("object_id") && !value.at("object_id").is_null()) {
    const auto& item = value.at("object_id");
    out.object_id = check_text(
        decode_field<std::string>(item, "object_id"),
        "object_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("object_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClaimText>::encode(const holder::contract::ClaimText& value) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ClaimTextKind>::encode(value.kind);
  result["text"] = codec<std::string>::encode(value.text);
  return result;
}
inline holder::contract::ClaimText codec<holder::contract::ClaimText>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimText object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "text")
      throw std::invalid_argument("ClaimText has no field " + it.key());
  holder::contract::ClaimText out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ClaimTextKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClaimAccount>::encode(
    const holder::contract::ClaimAccount& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ClaimAccountKind>::encode(value.kind);
  result["service"] = codec<std::string>::encode(value.service);
  result["host"] = codec<std::string>::encode(value.host);
  result["identifier_type"] = codec<holder::contract::ClaimAccountIdentifierType>::encode(
      value.identifier_type
  );
  result["identifier"] = codec<std::string>::encode(value.identifier);
  return result;
}
inline holder::contract::ClaimAccount codec<holder::contract::ClaimAccount>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimAccount object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "service" && it.key() != "host" &&
        it.key() != "identifier_type" && it.key() != "identifier")
      throw std::invalid_argument("ClaimAccount has no field " + it.key());
  holder::contract::ClaimAccount out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ClaimAccountKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("service") && !value.at("service").is_null()) {
    const auto& item = value.at("service");
    out.service = check_text(
        decode_field<std::string>(item, "service"),
        "service",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("service is required and must not be null");
  }
  if (value.contains("host") && !value.at("host").is_null()) {
    const auto& item = value.at("host");
    out.host = check_text(
        decode_field<std::string>(item, "host"),
        "host",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("host is required and must not be null");
  }
  if (value.contains("identifier_type") && !value.at("identifier_type").is_null()) {
    const auto& item = value.at("identifier_type");
    out.identifier_type =
        decode_field<holder::contract::ClaimAccountIdentifierType>(item, "identifier_type");
  } else {
    throw std::invalid_argument("identifier_type is required and must not be null");
  }
  if (value.contains("identifier") && !value.at("identifier").is_null()) {
    const auto& item = value.at("identifier");
    out.identifier = check_text(
        decode_field<std::string>(item, "identifier"),
        "identifier",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identifier is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClaimRelationship>::encode(
    const holder::contract::ClaimRelationship& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ClaimRelationshipKind>::encode(value.kind);
  result["target"] = codec<holder::contract::ClaimReference>::encode(value.target);
  return result;
}
inline holder::contract::ClaimRelationship codec<holder::contract::ClaimRelationship>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimRelationship object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "target")
      throw std::invalid_argument("ClaimRelationship has no field " + it.key());
  holder::contract::ClaimRelationship out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ClaimRelationshipKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("target") && !value.at("target").is_null()) {
    const auto& item = value.at("target");
    out.target = codec<holder::contract::ClaimReference>::decode(item);
  } else {
    throw std::invalid_argument("target is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ClaimFrom>::encode(const holder::contract::ClaimFrom& value) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ClaimFromKind>::encode(value.kind);
  result["valid_from"] = codec<long long>::encode(value.valid_from);
  result["duration_seconds"] = value.duration_seconds
                                   ? codec<long long>::encode(*value.duration_seconds)
                                   : json(nullptr);
  return result;
}
inline holder::contract::ClaimFrom codec<holder::contract::ClaimFrom>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimFrom object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "valid_from" && it.key() != "duration_seconds")
      throw std::invalid_argument("ClaimFrom has no field " + it.key());
  holder::contract::ClaimFrom out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ClaimFromKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("valid_from") && !value.at("valid_from").is_null()) {
    const auto& item = value.at("valid_from");
    out.valid_from = decode_field<long long>(item, "valid_from");
  } else {
    throw std::invalid_argument("valid_from is required and must not be null");
  }
  if (value.contains("duration_seconds") && !value.at("duration_seconds").is_null()) {
    const auto& item = value.at("duration_seconds");
    out.duration_seconds = check_range<long long>(
        decode_field<long long>(item, "duration_seconds"),
        "duration_seconds",
        1,
        std::numeric_limits<long long>::max()
    );
  } else if (!value.contains("duration_seconds")) {
    throw std::invalid_argument("duration_seconds is required");
  }
  return out;
}

inline json codec<holder::contract::ClaimUntil>::encode(const holder::contract::ClaimUntil& value) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ClaimUntilKind>::encode(value.kind);
  result["valid_until"] = codec<long long>::encode(value.valid_until);
  return result;
}
inline holder::contract::ClaimUntil codec<holder::contract::ClaimUntil>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ClaimUntil object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "valid_until")
      throw std::invalid_argument("ClaimUntil has no field " + it.key());
  holder::contract::ClaimUntil out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ClaimUntilKind>(item, "kind");
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  if (value.contains("valid_until") && !value.at("valid_until").is_null()) {
    const auto& item = value.at("valid_until");
    out.valid_until = decode_field<long long>(item, "valid_until");
  } else {
    throw std::invalid_argument("valid_until is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Claim>::encode(const holder::contract::Claim& value) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["claim_id"] = codec<std::string>::encode(value.claim_id);
  result["subject"] = codec<holder::contract::ClaimReference>::encode(value.subject);
  result["property"] = codec<std::string>::encode(value.property);
  result["value"] = codec<holder::contract::ClaimValue>::encode(value.value);
  result["validity"] = value.validity
                           ? codec<holder::contract::ClaimValidity>::encode(*value.validity)
                           : json(nullptr);
  result["recorded_at"] = codec<long long>::encode(value.recorded_at);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["corrects"] = value.corrects ? codec<std::string>::encode(*value.corrects) : json(nullptr);
  result["withdrawn"] = codec<bool>::encode(value.withdrawn);
  return result;
}
inline holder::contract::Claim codec<holder::contract::Claim>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Claim object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "claim_id" && it.key() != "subject" &&
        it.key() != "property" && it.key() != "value" && it.key() != "validity" &&
        it.key() != "recorded_at" && it.key() != "asserted_by" && it.key() != "source" &&
        it.key() != "corrects" && it.key() != "withdrawn")
      throw std::invalid_argument("Claim has no field " + it.key());
  holder::contract::Claim out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("claim_id") && !value.at("claim_id").is_null()) {
    const auto& item = value.at("claim_id");
    out.claim_id = check_text(
        decode_field<std::string>(item, "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("claim_id is required and must not be null");
  }
  if (value.contains("subject") && !value.at("subject").is_null()) {
    const auto& item = value.at("subject");
    out.subject = codec<holder::contract::ClaimReference>::decode(item);
  } else {
    throw std::invalid_argument("subject is required and must not be null");
  }
  if (value.contains("property") && !value.at("property").is_null()) {
    const auto& item = value.at("property");
    out.property = check_text(
        decode_field<std::string>(item, "property"),
        "property",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("property is required and must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = decode_field<holder::contract::ClaimValue>(item, "value");
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  if (value.contains("validity") && !value.at("validity").is_null()) {
    const auto& item = value.at("validity");
    out.validity = decode_field<holder::contract::ClaimValidity>(item, "validity");
  } else if (!value.contains("validity")) {
    throw std::invalid_argument("validity is required");
  }
  if (value.contains("recorded_at") && !value.at("recorded_at").is_null()) {
    const auto& item = value.at("recorded_at");
    out.recorded_at = decode_field<long long>(item, "recorded_at");
  } else {
    throw std::invalid_argument("recorded_at is required and must not be null");
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("asserted_by")) {
    throw std::invalid_argument("asserted_by is required");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  } else if (!value.contains("source")) {
    throw std::invalid_argument("source is required");
  }
  if (value.contains("corrects") && !value.at("corrects").is_null()) {
    const auto& item = value.at("corrects");
    out.corrects = check_text(
        decode_field<std::string>(item, "corrects"),
        "corrects",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("corrects")) {
    throw std::invalid_argument("corrects is required");
  }
  if (value.contains("withdrawn") && !value.at("withdrawn").is_null()) {
    const auto& item = value.at("withdrawn");
    out.withdrawn = decode_field<bool>(item, "withdrawn");
  } else {
    throw std::invalid_argument("withdrawn is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::Claim>>::encode(
    const holder::contract::Page<holder::contract::Claim>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::Claim>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::Claim> codec<
    holder::contract::Page<holder::contract::Claim>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::Claim> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::Claim>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::GitAuthorObservation>::encode(
    const holder::contract::GitAuthorObservation& value
) {
  json result = json::object();
  result["oid"] = codec<std::string>::encode(value.oid);
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  result["authored_at"] = codec<long long>::encode(value.authored_at);
  return result;
}
inline holder::contract::GitAuthorObservation codec<holder::contract::GitAuthorObservation>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitAuthorObservation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "oid" && it.key() != "name" && it.key() != "email" && it.key() != "authored_at")
      throw std::invalid_argument("GitAuthorObservation has no field " + it.key());
  holder::contract::GitAuthorObservation out;
  if (value.contains("oid") && !value.at("oid").is_null()) {
    const auto& item = value.at("oid");
    out.oid = check_text(
        decode_field<std::string>(item, "oid"),
        "oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("oid is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  if (value.contains("authored_at") && !value.at("authored_at").is_null()) {
    const auto& item = value.at("authored_at");
    out.authored_at = decode_field<long long>(item, "authored_at");
  } else {
    throw std::invalid_argument("authored_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Page<holder::contract::GitAuthorObservation>>::encode(
    const holder::contract::Page<holder::contract::GitAuthorObservation>& value
) {
  json result = json::object();
  result["items"] = codec<std::vector<holder::contract::GitAuthorObservation>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::Page<holder::contract::GitAuthorObservation> codec<
    holder::contract::Page<holder::contract::GitAuthorObservation>>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Page object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("Page has no field " + it.key());
  holder::contract::Page<holder::contract::GitAuthorObservation> out;
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::GitAuthorObservation>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::GitContributorAuthor>::encode(
    const holder::contract::GitContributorAuthor& value
) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  result["commit_count"] = codec<long long>::encode(value.commit_count);
  result["example_oid"] = codec<std::string>::encode(value.example_oid);
  result["example_authored_at"] = codec<long long>::encode(value.example_authored_at);
  return result;
}
inline holder::contract::GitContributorAuthor codec<holder::contract::GitContributorAuthor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitContributorAuthor object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "name" && it.key() != "email" && it.key() != "commit_count" &&
        it.key() != "example_oid" && it.key() != "example_authored_at")
      throw std::invalid_argument("GitContributorAuthor has no field " + it.key());
  holder::contract::GitContributorAuthor out;
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  if (value.contains("commit_count") && !value.at("commit_count").is_null()) {
    const auto& item = value.at("commit_count");
    out.commit_count = decode_field<long long>(item, "commit_count");
  } else {
    throw std::invalid_argument("commit_count is required and must not be null");
  }
  if (value.contains("example_oid") && !value.at("example_oid").is_null()) {
    const auto& item = value.at("example_oid");
    out.example_oid = check_text(
        decode_field<std::string>(item, "example_oid"),
        "example_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("example_oid is required and must not be null");
  }
  if (value.contains("example_authored_at") && !value.at("example_authored_at").is_null()) {
    const auto& item = value.at("example_authored_at");
    out.example_authored_at = decode_field<long long>(item, "example_authored_at");
  } else {
    throw std::invalid_argument("example_authored_at is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GitContributor>::encode(
    const holder::contract::GitContributor& value
) {
  json result = json::object();
  result["state"] = codec<holder::contract::GitContributorState>::encode(value.state);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  result["display_name"] = value.display_name ? codec<std::string>::encode(*value.display_name)
                                              : json(nullptr);
  result["commit_count"] = codec<long long>::encode(value.commit_count);
  result["first_authored_at"] = codec<long long>::encode(value.first_authored_at);
  result["last_authored_at"] = codec<long long>::encode(value.last_authored_at);
  result["authors"] = codec<std::vector<holder::contract::GitContributorAuthor>>::encode(
      value.authors
  );
  return result;
}
inline holder::contract::GitContributor codec<holder::contract::GitContributor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitContributor object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "state" && it.key() != "identity_id" && it.key() != "display_name" &&
        it.key() != "commit_count" && it.key() != "first_authored_at" &&
        it.key() != "last_authored_at" && it.key() != "authors")
      throw std::invalid_argument("GitContributor has no field " + it.key());
  holder::contract::GitContributor out;
  if (value.contains("state") && !value.at("state").is_null()) {
    const auto& item = value.at("state");
    out.state = decode_field<holder::contract::GitContributorState>(item, "state");
  } else {
    throw std::invalid_argument("state is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("identity_id")) {
    throw std::invalid_argument("identity_id is required");
  }
  if (value.contains("display_name") && !value.at("display_name").is_null()) {
    const auto& item = value.at("display_name");
    out.display_name = check_text(
        decode_field<std::string>(item, "display_name"),
        "display_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("display_name")) {
    throw std::invalid_argument("display_name is required");
  }
  if (value.contains("commit_count") && !value.at("commit_count").is_null()) {
    const auto& item = value.at("commit_count");
    out.commit_count = decode_field<long long>(item, "commit_count");
  } else {
    throw std::invalid_argument("commit_count is required and must not be null");
  }
  if (value.contains("first_authored_at") && !value.at("first_authored_at").is_null()) {
    const auto& item = value.at("first_authored_at");
    out.first_authored_at = decode_field<long long>(item, "first_authored_at");
  } else {
    throw std::invalid_argument("first_authored_at is required and must not be null");
  }
  if (value.contains("last_authored_at") && !value.at("last_authored_at").is_null()) {
    const auto& item = value.at("last_authored_at");
    out.last_authored_at = decode_field<long long>(item, "last_authored_at");
  } else {
    throw std::invalid_argument("last_authored_at is required and must not be null");
  }
  if (value.contains("authors") && !value.at("authors").is_null()) {
    const auto& item = value.at("authors");
    out.authors =
        decode_field<std::vector<holder::contract::GitContributorAuthor>>(item, "authors");
  } else {
    throw std::invalid_argument("authors is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GitContributorPage>::encode(
    const holder::contract::GitContributorPage& value
) {
  json result = json::object();
  result["head_oid"] = value.head_oid ? codec<std::string>::encode(*value.head_oid) : json(nullptr);
  result["items"] = codec<std::vector<holder::contract::GitContributor>>::encode(value.items);
  result["next_cursor"] = value.next_cursor ? codec<std::string>::encode(*value.next_cursor)
                                            : json(nullptr);
  return result;
}
inline holder::contract::GitContributorPage codec<holder::contract::GitContributorPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitContributorPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "head_oid" && it.key() != "items" && it.key() != "next_cursor")
      throw std::invalid_argument("GitContributorPage has no field " + it.key());
  holder::contract::GitContributorPage out;
  if (value.contains("head_oid") && !value.at("head_oid").is_null()) {
    const auto& item = value.at("head_oid");
    out.head_oid = check_text(
        decode_field<std::string>(item, "head_oid"),
        "head_oid",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("head_oid")) {
    throw std::invalid_argument("head_oid is required");
  }
  if (value.contains("items") && !value.at("items").is_null()) {
    const auto& item = value.at("items");
    out.items = decode_field<std::vector<holder::contract::GitContributor>>(item, "items");
  } else {
    throw std::invalid_argument("items is required and must not be null");
  }
  if (value.contains("next_cursor") && !value.at("next_cursor").is_null()) {
    const auto& item = value.at("next_cursor");
    out.next_cursor = check_text(
        decode_field<std::string>(item, "next_cursor"),
        "next_cursor",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("next_cursor")) {
    throw std::invalid_argument("next_cursor is required");
  }
  return out;
}

inline json codec<holder::contract::GitAuthorReviewResult>::encode(
    const holder::contract::GitAuthorReviewResult& value
) {
  json result = json::object();
  result["changes"] = codec<std::vector<holder::contract::Claim>>::encode(value.changes);
  return result;
}
inline holder::contract::GitAuthorReviewResult codec<
    holder::contract::GitAuthorReviewResult>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitAuthorReviewResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "changes")
      throw std::invalid_argument("GitAuthorReviewResult has no field " + it.key());
  holder::contract::GitAuthorReviewResult out;
  if (value.contains("changes") && !value.at("changes").is_null()) {
    const auto& item = value.at("changes");
    out.changes = decode_field<std::vector<holder::contract::Claim>>(item, "changes");
  } else {
    throw std::invalid_argument("changes is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GitAuthorResolution>::encode(
    const holder::contract::GitAuthorResolution& value
) {
  json result = json::object();
  result["state"] = codec<holder::contract::GitAuthorResolutionState>::encode(value.state);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  result["reason"] = codec<holder::contract::GitAuthorResolutionReason>::encode(value.reason);
  result["claim_ids"] = codec<std::vector<std::string>>::encode(value.claim_ids);
  return result;
}
inline holder::contract::GitAuthorResolution codec<holder::contract::GitAuthorResolution>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitAuthorResolution object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "state" && it.key() != "identity_id" && it.key() != "reason" &&
        it.key() != "claim_ids")
      throw std::invalid_argument("GitAuthorResolution has no field " + it.key());
  holder::contract::GitAuthorResolution out;
  if (value.contains("state") && !value.at("state").is_null()) {
    const auto& item = value.at("state");
    out.state = decode_field<holder::contract::GitAuthorResolutionState>(item, "state");
  } else {
    throw std::invalid_argument("state is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("identity_id")) {
    throw std::invalid_argument("identity_id is required");
  }
  if (value.contains("reason") && !value.at("reason").is_null()) {
    const auto& item = value.at("reason");
    out.reason = decode_field<holder::contract::GitAuthorResolutionReason>(item, "reason");
  } else {
    throw std::invalid_argument("reason is required and must not be null");
  }
  if (value.contains("claim_ids") && !value.at("claim_ids").is_null()) {
    const auto& item = value.at("claim_ids");
    out.claim_ids =
        check_text_items(decode_field<std::vector<std::string>>(item, "claim_ids"), "claim_ids");
  } else {
    throw std::invalid_argument("claim_ids is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::IdentityMatch>::encode(
    const holder::contract::IdentityMatch& value
) {
  json result = json::object();
  result["first_id"] = codec<std::string>::encode(value.first_id);
  result["second_id"] = codec<std::string>::encode(value.second_id);
  result["state"] = codec<holder::contract::IdentityMatchState>::encode(value.state);
  result["proposal_ids"] = codec<std::vector<std::string>>::encode(value.proposal_ids);
  result["confirmation_ids"] = codec<std::vector<std::string>>::encode(value.confirmation_ids);
  result["decline_ids"] = codec<std::vector<std::string>>::encode(value.decline_ids);
  return result;
}
inline holder::contract::IdentityMatch codec<holder::contract::IdentityMatch>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityMatch object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "first_id" && it.key() != "second_id" && it.key() != "state" &&
        it.key() != "proposal_ids" && it.key() != "confirmation_ids" && it.key() != "decline_ids")
      throw std::invalid_argument("IdentityMatch has no field " + it.key());
  holder::contract::IdentityMatch out;
  if (value.contains("first_id") && !value.at("first_id").is_null()) {
    const auto& item = value.at("first_id");
    out.first_id = check_text(
        decode_field<std::string>(item, "first_id"),
        "first_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("first_id is required and must not be null");
  }
  if (value.contains("second_id") && !value.at("second_id").is_null()) {
    const auto& item = value.at("second_id");
    out.second_id = check_text(
        decode_field<std::string>(item, "second_id"),
        "second_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("second_id is required and must not be null");
  }
  if (value.contains("state") && !value.at("state").is_null()) {
    const auto& item = value.at("state");
    out.state = decode_field<holder::contract::IdentityMatchState>(item, "state");
  } else {
    throw std::invalid_argument("state is required and must not be null");
  }
  if (value.contains("proposal_ids") && !value.at("proposal_ids").is_null()) {
    const auto& item = value.at("proposal_ids");
    out.proposal_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "proposal_ids"),
        "proposal_ids"
    );
  } else {
    throw std::invalid_argument("proposal_ids is required and must not be null");
  }
  if (value.contains("confirmation_ids") && !value.at("confirmation_ids").is_null()) {
    const auto& item = value.at("confirmation_ids");
    out.confirmation_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "confirmation_ids"),
        "confirmation_ids"
    );
  } else {
    throw std::invalid_argument("confirmation_ids is required and must not be null");
  }
  if (value.contains("decline_ids") && !value.at("decline_ids").is_null()) {
    const auto& item = value.at("decline_ids");
    out.decline_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "decline_ids"),
        "decline_ids"
    );
  } else {
    throw std::invalid_argument("decline_ids is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::IdentityGroup>::encode(
    const holder::contract::IdentityGroup& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["identity_ids"] = codec<std::vector<std::string>>::encode(value.identity_ids);
  result["matches"] = codec<std::vector<holder::contract::IdentityMatch>>::encode(value.matches);
  return result;
}
inline holder::contract::IdentityGroup codec<holder::contract::IdentityGroup>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityGroup object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "identity_id" && it.key() != "identity_ids" &&
        it.key() != "matches")
      throw std::invalid_argument("IdentityGroup has no field " + it.key());
  holder::contract::IdentityGroup out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("identity_ids") && !value.at("identity_ids").is_null()) {
    const auto& item = value.at("identity_ids");
    out.identity_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "identity_ids"),
        "identity_ids"
    );
  } else {
    throw std::invalid_argument("identity_ids is required and must not be null");
  }
  if (value.contains("matches") && !value.at("matches").is_null()) {
    const auto& item = value.at("matches");
    out.matches = decode_field<std::vector<holder::contract::IdentityMatch>>(item, "matches");
  } else {
    throw std::invalid_argument("matches is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TrashItem>::encode(const holder::contract::TrashItem& value) {
  json result = json::object();
  result["type"] = codec<holder::contract::TrashItemType>::encode(value.type);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = value.card_id ? codec<std::string>::encode(*value.card_id) : json(nullptr);
  result["message_id"] = value.message_id ? codec<std::string>::encode(*value.message_id)
                                          : json(nullptr);
  result["thread_id"] = value.thread_id ? codec<std::string>::encode(*value.thread_id)
                                        : json(nullptr);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  result["role"] = value.role ? codec<std::string>::encode(*value.role) : json(nullptr);
  result["deleted_at"] = codec<long long>::encode(value.deleted_at);
  result["created_at"] = value.created_at ? codec<long long>::encode(*value.created_at)
                                          : json(nullptr);
  result["rel_path"] = value.rel_path ? codec<std::string>::encode(*value.rel_path) : json(nullptr);
  return result;
}
inline holder::contract::TrashItem codec<holder::contract::TrashItem>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a TrashItem object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "type" && it.key() != "project_id" && it.key() != "card_id" &&
        it.key() != "message_id" && it.key() != "thread_id" && it.key() != "title" &&
        it.key() != "role" && it.key() != "deleted_at" && it.key() != "created_at" &&
        it.key() != "rel_path")
      throw std::invalid_argument("TrashItem has no field " + it.key());
  holder::contract::TrashItem out;
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = decode_field<holder::contract::TrashItemType>(item, "type");
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_id")) {
    throw std::invalid_argument("card_id is required");
  }
  if (value.contains("message_id") && !value.at("message_id").is_null()) {
    const auto& item = value.at("message_id");
    out.message_id = check_text(
        decode_field<std::string>(item, "message_id"),
        "message_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("message_id")) {
    throw std::invalid_argument("message_id is required");
  }
  if (value.contains("thread_id") && !value.at("thread_id").is_null()) {
    const auto& item = value.at("thread_id");
    out.thread_id = check_text(
        decode_field<std::string>(item, "thread_id"),
        "thread_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("thread_id")) {
    throw std::invalid_argument("thread_id is required");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("title")) {
    throw std::invalid_argument("title is required");
  }
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = check_text(
        decode_field<std::string>(item, "role"),
        "role",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("role")) {
    throw std::invalid_argument("role is required");
  }
  if (value.contains("deleted_at") && !value.at("deleted_at").is_null()) {
    const auto& item = value.at("deleted_at");
    out.deleted_at = decode_field<long long>(item, "deleted_at");
  } else {
    throw std::invalid_argument("deleted_at is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else if (!value.contains("created_at")) {
    throw std::invalid_argument("created_at is required");
  }
  if (value.contains("rel_path") && !value.at("rel_path").is_null()) {
    const auto& item = value.at("rel_path");
    out.rel_path = check_text(
        decode_field<std::string>(item, "rel_path"),
        "rel_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("rel_path")) {
    throw std::invalid_argument("rel_path is required");
  }
  return out;
}

inline json codec<holder::contract::TrashEmptyResult>::encode(
    const holder::contract::TrashEmptyResult& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  return result;
}
inline holder::contract::TrashEmptyResult codec<holder::contract::TrashEmptyResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TrashEmptyResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id")
      throw std::invalid_argument("TrashEmptyResult has no field " + it.key());
  holder::contract::TrashEmptyResult out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TrashDeleteResult>::encode(
    const holder::contract::TrashDeleteResult& value
) {
  json result = json::object();
  result["card_id"] = value.card_id ? codec<std::string>::encode(*value.card_id) : json(nullptr);
  result["message_id"] = value.message_id ? codec<std::string>::encode(*value.message_id)
                                          : json(nullptr);
  return result;
}
inline holder::contract::TrashDeleteResult codec<holder::contract::TrashDeleteResult>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TrashDeleteResult object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "message_id")
      throw std::invalid_argument("TrashDeleteResult has no field " + it.key());
  holder::contract::TrashDeleteResult out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_id")) {
    throw std::invalid_argument("card_id is required");
  }
  if (value.contains("message_id") && !value.at("message_id").is_null()) {
    const auto& item = value.at("message_id");
    out.message_id = check_text(
        decode_field<std::string>(item, "message_id"),
        "message_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("message_id")) {
    throw std::invalid_argument("message_id is required");
  }
  return out;
}

inline json codec<holder::contract::SearchCard>::encode(const holder::contract::SearchCard& value) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["title"] = codec<std::string>::encode(value.title);
  result["updated_at"] = codec<long long>::encode(value.updated_at);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["snippet"] = codec<std::string>::encode(value.snippet);
  result["rank"] = codec<double>::encode(value.rank);
  result["card_type"] = value.card_type ? codec<std::string>::encode(*value.card_type)
                                        : json(nullptr);
  return result;
}
inline holder::contract::SearchCard codec<holder::contract::SearchCard>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id" && it.key() != "title" && it.key() != "updated_at" &&
        it.key() != "created_at" && it.key() != "snippet" && it.key() != "rank" &&
        it.key() != "card_type")
      throw std::invalid_argument("SearchCard has no field " + it.key());
  holder::contract::SearchCard out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else {
    throw std::invalid_argument("updated_at is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("snippet") && !value.at("snippet").is_null()) {
    const auto& item = value.at("snippet");
    out.snippet = check_text(
        decode_field<std::string>(item, "snippet"),
        "snippet",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snippet is required and must not be null");
  }
  if (value.contains("rank") && !value.at("rank").is_null()) {
    const auto& item = value.at("rank");
    out.rank = decode_field<double>(item, "rank");
  } else {
    throw std::invalid_argument("rank is required and must not be null");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = check_text(
        decode_field<std::string>(item, "card_type"),
        "card_type",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("card_type")) {
    throw std::invalid_argument("card_type is required");
  }
  return out;
}

inline json codec<holder::contract::SearchMessage>::encode(
    const holder::contract::SearchMessage& value
) {
  json result = json::object();
  result["message_id"] = codec<std::string>::encode(value.message_id);
  result["created_at"] = codec<long long>::encode(value.created_at);
  result["snippet"] = codec<std::string>::encode(value.snippet);
  result["rank"] = codec<double>::encode(value.rank);
  return result;
}
inline holder::contract::SearchMessage codec<holder::contract::SearchMessage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchMessage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "message_id" && it.key() != "created_at" && it.key() != "snippet" &&
        it.key() != "rank")
      throw std::invalid_argument("SearchMessage has no field " + it.key());
  holder::contract::SearchMessage out;
  if (value.contains("message_id") && !value.at("message_id").is_null()) {
    const auto& item = value.at("message_id");
    out.message_id = check_text(
        decode_field<std::string>(item, "message_id"),
        "message_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message_id is required and must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else {
    throw std::invalid_argument("created_at is required and must not be null");
  }
  if (value.contains("snippet") && !value.at("snippet").is_null()) {
    const auto& item = value.at("snippet");
    out.snippet = check_text(
        decode_field<std::string>(item, "snippet"),
        "snippet",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snippet is required and must not be null");
  }
  if (value.contains("rank") && !value.at("rank").is_null()) {
    const auto& item = value.at("rank");
    out.rank = decode_field<double>(item, "rank");
  } else {
    throw std::invalid_argument("rank is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SearchResource>::encode(
    const holder::contract::SearchResource& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["label"] = codec<std::string>::encode(value.label);
  result["snippet"] = codec<std::string>::encode(value.snippet);
  result["rank"] = codec<double>::encode(value.rank);
  return result;
}
inline holder::contract::SearchResource codec<holder::contract::SearchResource>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchResource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "label" && it.key() != "snippet" &&
        it.key() != "rank")
      throw std::invalid_argument("SearchResource has no field " + it.key());
  holder::contract::SearchResource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("snippet") && !value.at("snippet").is_null()) {
    const auto& item = value.at("snippet");
    out.snippet = check_text(
        decode_field<std::string>(item, "snippet"),
        "snippet",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snippet is required and must not be null");
  }
  if (value.contains("rank") && !value.at("rank").is_null()) {
    const auto& item = value.at("rank");
    out.rank = decode_field<double>(item, "rank");
  } else {
    throw std::invalid_argument("rank is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SearchPdfPage>::encode(
    const holder::contract::SearchPdfPage& value
) {
  json result = json::object();
  result["asset_id"] = codec<std::string>::encode(value.asset_id);
  result["filename"] = codec<std::string>::encode(value.filename);
  result["page_number"] = codec<std::int32_t>::encode(value.page_number);
  return result;
}
inline holder::contract::SearchPdfPage codec<holder::contract::SearchPdfPage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchPdfPage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "asset_id" && it.key() != "filename" && it.key() != "page_number")
      throw std::invalid_argument("SearchPdfPage has no field " + it.key());
  holder::contract::SearchPdfPage out;
  if (value.contains("asset_id") && !value.at("asset_id").is_null()) {
    const auto& item = value.at("asset_id");
    out.asset_id = check_text(
        decode_field<std::string>(item, "asset_id"),
        "asset_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("asset_id is required and must not be null");
  }
  if (value.contains("filename") && !value.at("filename").is_null()) {
    const auto& item = value.at("filename");
    out.filename = check_text(
        decode_field<std::string>(item, "filename"),
        "filename",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("filename is required and must not be null");
  }
  if (value.contains("page_number") && !value.at("page_number").is_null()) {
    const auto& item = value.at("page_number");
    out.page_number = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "page_number"),
        "page_number",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("page_number is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SearchTextRange>::encode(
    const holder::contract::SearchTextRange& value
) {
  json result = json::object();
  result["start_byte"] = codec<std::int32_t>::encode(value.start_byte);
  result["end_byte"] = codec<std::int32_t>::encode(value.end_byte);
  return result;
}
inline holder::contract::SearchTextRange codec<holder::contract::SearchTextRange>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchTextRange object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "start_byte" && it.key() != "end_byte")
      throw std::invalid_argument("SearchTextRange has no field " + it.key());
  holder::contract::SearchTextRange out;
  if (value.contains("start_byte") && !value.at("start_byte").is_null()) {
    const auto& item = value.at("start_byte");
    out.start_byte = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "start_byte"),
        "start_byte",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("start_byte is required and must not be null");
  }
  if (value.contains("end_byte") && !value.at("end_byte").is_null()) {
    const auto& item = value.at("end_byte");
    out.end_byte = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "end_byte"),
        "end_byte",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("end_byte is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SearchPdfMatch>::encode(
    const holder::contract::SearchPdfMatch& value
) {
  json result = json::object();
  result["resource_id"] = codec<std::string>::encode(value.resource_id);
  result["label"] = codec<std::string>::encode(value.label);
  result["snippet"] = codec<std::string>::encode(value.snippet);
  result["rank"] = codec<double>::encode(value.rank);
  result["pdf_page"] = codec<holder::contract::SearchPdfPage>::encode(value.pdf_page);
  result["extraction_id"] = codec<std::string>::encode(value.extraction_id);
  result["page_text_sha256"] = codec<std::string>::encode(value.page_text_sha256);
  result["translation_id"] = value.translation_id
                                 ? codec<std::string>::encode(*value.translation_id)
                                 : json(nullptr);
  result["attachment_sha256"] = value.attachment_sha256
                                    ? codec<std::string>::encode(*value.attachment_sha256)
                                    : json(nullptr);
  result["snippet_ranges"] = codec<std::vector<holder::contract::SearchTextRange>>::encode(
      value.snippet_ranges
  );
  result["page_match_ranges"] = codec<std::vector<holder::contract::SearchTextRange>>::encode(
      value.page_match_ranges
  );
  return result;
}
inline holder::contract::SearchPdfMatch codec<holder::contract::SearchPdfMatch>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SearchPdfMatch object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "label" && it.key() != "snippet" &&
        it.key() != "rank" && it.key() != "pdf_page" && it.key() != "extraction_id" &&
        it.key() != "page_text_sha256" && it.key() != "translation_id" &&
        it.key() != "attachment_sha256" && it.key() != "snippet_ranges" &&
        it.key() != "page_match_ranges")
      throw std::invalid_argument("SearchPdfMatch has no field " + it.key());
  holder::contract::SearchPdfMatch out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("resource_id is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("snippet") && !value.at("snippet").is_null()) {
    const auto& item = value.at("snippet");
    out.snippet = check_text(
        decode_field<std::string>(item, "snippet"),
        "snippet",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snippet is required and must not be null");
  }
  if (value.contains("rank") && !value.at("rank").is_null()) {
    const auto& item = value.at("rank");
    out.rank = decode_field<double>(item, "rank");
  } else {
    throw std::invalid_argument("rank is required and must not be null");
  }
  if (value.contains("pdf_page") && !value.at("pdf_page").is_null()) {
    const auto& item = value.at("pdf_page");
    out.pdf_page = codec<holder::contract::SearchPdfPage>::decode(item);
  } else {
    throw std::invalid_argument("pdf_page is required and must not be null");
  }
  if (value.contains("extraction_id") && !value.at("extraction_id").is_null()) {
    const auto& item = value.at("extraction_id");
    out.extraction_id = check_text(
        decode_field<std::string>(item, "extraction_id"),
        "extraction_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("extraction_id is required and must not be null");
  }
  if (value.contains("page_text_sha256") && !value.at("page_text_sha256").is_null()) {
    const auto& item = value.at("page_text_sha256");
    out.page_text_sha256 =
        check_text(decode_field<std::string>(item, "page_text_sha256"), "page_text_sha256", 64, 64);
  } else {
    throw std::invalid_argument("page_text_sha256 is required and must not be null");
  }
  if (value.contains("translation_id") && !value.at("translation_id").is_null()) {
    const auto& item = value.at("translation_id");
    out.translation_id = check_text(
        decode_field<std::string>(item, "translation_id"),
        "translation_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("attachment_sha256") && !value.at("attachment_sha256").is_null()) {
    const auto& item = value.at("attachment_sha256");
    out.attachment_sha256 = check_text(
        decode_field<std::string>(item, "attachment_sha256"),
        "attachment_sha256",
        64,
        64
    );
  }
  if (value.contains("snippet_ranges") && !value.at("snippet_ranges").is_null()) {
    const auto& item = value.at("snippet_ranges");
    out.snippet_ranges =
        decode_field<std::vector<holder::contract::SearchTextRange>>(item, "snippet_ranges");
  } else {
    throw std::invalid_argument("snippet_ranges is required and must not be null");
  }
  if (value.contains("page_match_ranges") && !value.at("page_match_ranges").is_null()) {
    const auto& item = value.at("page_match_ranges");
    out.page_match_ranges =
        decode_field<std::vector<holder::contract::SearchTextRange>>(item, "page_match_ranges");
  } else {
    throw std::invalid_argument("page_match_ranges is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TermStatistic>::encode(
    const holder::contract::TermStatistic& value
) {
  json result = json::object();
  result["term"] = codec<std::string>::encode(value.term);
  result["cards"] = codec<long long>::encode(value.cards);
  result["occurrences"] = codec<long long>::encode(value.occurrences);
  return result;
}
inline holder::contract::TermStatistic codec<holder::contract::TermStatistic>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TermStatistic object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "term" && it.key() != "cards" && it.key() != "occurrences")
      throw std::invalid_argument("TermStatistic has no field " + it.key());
  holder::contract::TermStatistic out;
  if (value.contains("term") && !value.at("term").is_null()) {
    const auto& item = value.at("term");
    out.term = check_text(
        decode_field<std::string>(item, "term"),
        "term",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("term is required and must not be null");
  }
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = decode_field<long long>(item, "cards");
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  if (value.contains("occurrences") && !value.at("occurrences").is_null()) {
    const auto& item = value.at("occurrences");
    out.occurrences = decode_field<long long>(item, "occurrences");
  } else {
    throw std::invalid_argument("occurrences is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TermStatistics>::encode(
    const holder::contract::TermStatistics& value
) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["segmenter"] = codec<std::string>::encode(value.segmenter);
  result["stemmer"] = value.stemmer ? codec<std::string>::encode(*value.stemmer) : json(nullptr);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["unicode_version"] = codec<std::string>::encode(value.unicode_version);
  result["live_cards"] = codec<long long>::encode(value.live_cards);
  result["counted_cards"] = codec<long long>::encode(value.counted_cards);
  result["distinct_terms"] = codec<long long>::encode(value.distinct_terms);
  result["occurrences"] = codec<long long>::encode(value.occurrences);
  result["complete"] = codec<bool>::encode(value.complete);
  result["terms"] = codec<std::vector<holder::contract::TermStatistic>>::encode(value.terms);
  return result;
}
inline holder::contract::TermStatistics codec<holder::contract::TermStatistics>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TermStatistics object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "segmenter" && it.key() != "stemmer" &&
        it.key() != "version" && it.key() != "unicode_version" && it.key() != "live_cards" &&
        it.key() != "counted_cards" && it.key() != "distinct_terms" && it.key() != "occurrences" &&
        it.key() != "complete" && it.key() != "terms")
      throw std::invalid_argument("TermStatistics has no field " + it.key());
  holder::contract::TermStatistics out;
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("segmenter") && !value.at("segmenter").is_null()) {
    const auto& item = value.at("segmenter");
    out.segmenter = check_text(
        decode_field<std::string>(item, "segmenter"),
        "segmenter",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("segmenter is required and must not be null");
  }
  if (value.contains("stemmer") && !value.at("stemmer").is_null()) {
    const auto& item = value.at("stemmer");
    out.stemmer = check_text(
        decode_field<std::string>(item, "stemmer"),
        "stemmer",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stemmer")) {
    throw std::invalid_argument("stemmer is required");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("unicode_version") && !value.at("unicode_version").is_null()) {
    const auto& item = value.at("unicode_version");
    out.unicode_version = check_text(
        decode_field<std::string>(item, "unicode_version"),
        "unicode_version",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("unicode_version is required and must not be null");
  }
  if (value.contains("live_cards") && !value.at("live_cards").is_null()) {
    const auto& item = value.at("live_cards");
    out.live_cards = check_range<long long>(
        decode_field<long long>(item, "live_cards"),
        "live_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("live_cards is required and must not be null");
  }
  if (value.contains("counted_cards") && !value.at("counted_cards").is_null()) {
    const auto& item = value.at("counted_cards");
    out.counted_cards = check_range<long long>(
        decode_field<long long>(item, "counted_cards"),
        "counted_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("counted_cards is required and must not be null");
  }
  if (value.contains("distinct_terms") && !value.at("distinct_terms").is_null()) {
    const auto& item = value.at("distinct_terms");
    out.distinct_terms = check_range<long long>(
        decode_field<long long>(item, "distinct_terms"),
        "distinct_terms",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("distinct_terms is required and must not be null");
  }
  if (value.contains("occurrences") && !value.at("occurrences").is_null()) {
    const auto& item = value.at("occurrences");
    out.occurrences = check_range<long long>(
        decode_field<long long>(item, "occurrences"),
        "occurrences",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("occurrences is required and must not be null");
  }
  if (value.contains("complete") && !value.at("complete").is_null()) {
    const auto& item = value.at("complete");
    out.complete = decode_field<bool>(item, "complete");
  } else {
    throw std::invalid_argument("complete is required and must not be null");
  }
  if (value.contains("terms") && !value.at("terms").is_null()) {
    const auto& item = value.at("terms");
    out.terms = decode_field<std::vector<holder::contract::TermStatistic>>(item, "terms");
  } else {
    throw std::invalid_argument("terms is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardKeyphrase>::encode(
    const holder::contract::CardKeyphrase& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["key"] = codec<std::string>::encode(value.key);
  result["score"] = codec<double>::encode(value.score);
  result["title"] = codec<std::vector<holder::contract::Span>>::encode(value.title);
  result["body"] = codec<std::vector<holder::contract::Span>>::encode(value.body);
  return result;
}
inline holder::contract::CardKeyphrase codec<holder::contract::CardKeyphrase>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardKeyphrase object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "key" && it.key() != "score" && it.key() != "title" &&
        it.key() != "body")
      throw std::invalid_argument("CardKeyphrase has no field " + it.key());
  holder::contract::CardKeyphrase out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("key") && !value.at("key").is_null()) {
    const auto& item = value.at("key");
    out.key = check_text(
        decode_field<std::string>(item, "key"),
        "key",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("key is required and must not be null");
  }
  if (value.contains("score") && !value.at("score").is_null()) {
    const auto& item = value.at("score");
    out.score = decode_field<double>(item, "score");
  } else {
    throw std::invalid_argument("score is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = decode_field<std::vector<holder::contract::Span>>(item, "title");
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = decode_field<std::vector<holder::contract::Span>>(item, "body");
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardKeyphrases>::encode(
    const holder::contract::CardKeyphrases& value
) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["stemmer"] = value.stemmer ? codec<std::string>::encode(*value.stemmer) : json(nullptr);
  result["stopwords"] = value.stopwords ? codec<std::string>::encode(*value.stopwords)
                                        : json(nullptr);
  result["segmenter"] = codec<std::string>::encode(value.segmenter);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["text_version"] = codec<std::int32_t>::encode(value.text_version);
  result["unicode_version"] = codec<std::string>::encode(value.unicode_version);
  result["live_cards"] = codec<long long>::encode(value.live_cards);
  result["counted_cards"] = codec<long long>::encode(value.counted_cards);
  result["complete"] = codec<bool>::encode(value.complete);
  result["keyphrases"] = codec<std::vector<holder::contract::CardKeyphrase>>::encode(
      value.keyphrases
  );
  return result;
}
inline holder::contract::CardKeyphrases codec<holder::contract::CardKeyphrases>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardKeyphrases object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "stemmer" && it.key() != "stopwords" &&
        it.key() != "segmenter" && it.key() != "version" && it.key() != "text_version" &&
        it.key() != "unicode_version" && it.key() != "live_cards" && it.key() != "counted_cards" &&
        it.key() != "complete" && it.key() != "keyphrases")
      throw std::invalid_argument("CardKeyphrases has no field " + it.key());
  holder::contract::CardKeyphrases out;
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("stemmer") && !value.at("stemmer").is_null()) {
    const auto& item = value.at("stemmer");
    out.stemmer = check_text(
        decode_field<std::string>(item, "stemmer"),
        "stemmer",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stemmer")) {
    throw std::invalid_argument("stemmer is required");
  }
  if (value.contains("stopwords") && !value.at("stopwords").is_null()) {
    const auto& item = value.at("stopwords");
    out.stopwords = check_text(
        decode_field<std::string>(item, "stopwords"),
        "stopwords",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("stopwords")) {
    throw std::invalid_argument("stopwords is required");
  }
  if (value.contains("segmenter") && !value.at("segmenter").is_null()) {
    const auto& item = value.at("segmenter");
    out.segmenter = check_text(
        decode_field<std::string>(item, "segmenter"),
        "segmenter",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("segmenter is required and must not be null");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("text_version") && !value.at("text_version").is_null()) {
    const auto& item = value.at("text_version");
    out.text_version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "text_version"),
        "text_version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("text_version is required and must not be null");
  }
  if (value.contains("unicode_version") && !value.at("unicode_version").is_null()) {
    const auto& item = value.at("unicode_version");
    out.unicode_version = check_text(
        decode_field<std::string>(item, "unicode_version"),
        "unicode_version",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("unicode_version is required and must not be null");
  }
  if (value.contains("live_cards") && !value.at("live_cards").is_null()) {
    const auto& item = value.at("live_cards");
    out.live_cards = check_range<long long>(
        decode_field<long long>(item, "live_cards"),
        "live_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("live_cards is required and must not be null");
  }
  if (value.contains("counted_cards") && !value.at("counted_cards").is_null()) {
    const auto& item = value.at("counted_cards");
    out.counted_cards = check_range<long long>(
        decode_field<long long>(item, "counted_cards"),
        "counted_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("counted_cards is required and must not be null");
  }
  if (value.contains("complete") && !value.at("complete").is_null()) {
    const auto& item = value.at("complete");
    out.complete = decode_field<bool>(item, "complete");
  } else {
    throw std::invalid_argument("complete is required and must not be null");
  }
  if (value.contains("keyphrases") && !value.at("keyphrases").is_null()) {
    const auto& item = value.at("keyphrases");
    out.keyphrases = decode_field<std::vector<holder::contract::CardKeyphrase>>(item, "keyphrases");
  } else {
    throw std::invalid_argument("keyphrases is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SimilarCard>::encode(const holder::contract::SimilarCard& value
) {
  json result = json::object();
  result["card"] = codec<holder::contract::CardSummary>::encode(value.card);
  result["score"] = codec<double>::encode(value.score);
  result["shared"] = codec<std::vector<std::string>>::encode(value.shared);
  return result;
}
inline holder::contract::SimilarCard codec<holder::contract::SimilarCard>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SimilarCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card" && it.key() != "score" && it.key() != "shared")
      throw std::invalid_argument("SimilarCard has no field " + it.key());
  holder::contract::SimilarCard out;
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::CardSummary>::decode(item);
  } else {
    throw std::invalid_argument("card is required and must not be null");
  }
  if (value.contains("score") && !value.at("score").is_null()) {
    const auto& item = value.at("score");
    out.score = decode_field<double>(item, "score");
  } else {
    throw std::invalid_argument("score is required and must not be null");
  }
  if (value.contains("shared") && !value.at("shared").is_null()) {
    const auto& item = value.at("shared");
    out.shared = check_text_items(decode_field<std::vector<std::string>>(item, "shared"), "shared");
  } else {
    throw std::invalid_argument("shared is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SimilarCards>::encode(
    const holder::contract::SimilarCards& value
) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["live_cards"] = codec<long long>::encode(value.live_cards);
  result["counted_cards"] = codec<long long>::encode(value.counted_cards);
  result["complete"] = codec<bool>::encode(value.complete);
  result["cards"] = codec<std::vector<holder::contract::SimilarCard>>::encode(value.cards);
  return result;
}
inline holder::contract::SimilarCards codec<holder::contract::SimilarCards>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SimilarCards object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "version" && it.key() != "live_cards" &&
        it.key() != "counted_cards" && it.key() != "complete" && it.key() != "cards")
      throw std::invalid_argument("SimilarCards has no field " + it.key());
  holder::contract::SimilarCards out;
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("live_cards") && !value.at("live_cards").is_null()) {
    const auto& item = value.at("live_cards");
    out.live_cards = check_range<long long>(
        decode_field<long long>(item, "live_cards"),
        "live_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("live_cards is required and must not be null");
  }
  if (value.contains("counted_cards") && !value.at("counted_cards").is_null()) {
    const auto& item = value.at("counted_cards");
    out.counted_cards = check_range<long long>(
        decode_field<long long>(item, "counted_cards"),
        "counted_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("counted_cards is required and must not be null");
  }
  if (value.contains("complete") && !value.at("complete").is_null()) {
    const auto& item = value.at("complete");
    out.complete = decode_field<bool>(item, "complete");
  } else {
    throw std::invalid_argument("complete is required and must not be null");
  }
  if (value.contains("cards") && !value.at("cards").is_null()) {
    const auto& item = value.at("cards");
    out.cards = decode_field<std::vector<holder::contract::SimilarCard>>(item, "cards");
  } else {
    throw std::invalid_argument("cards is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SuggestedTag>::encode(
    const holder::contract::SuggestedTag& value
) {
  json result = json::object();
  result["tag"] = codec<std::string>::encode(value.tag);
  result["found_by"] = codec<holder::contract::SuggestedTagFoundBy>::encode(value.found_by);
  result["exact"] = codec<bool>::encode(value.exact);
  result["score"] = codec<double>::encode(value.score);
  result["title"] = codec<std::vector<holder::contract::Span>>::encode(value.title);
  result["body"] = codec<std::vector<holder::contract::Span>>::encode(value.body);
  result["similar_cards"] = codec<std::vector<holder::contract::CardSummary>>::encode(
      value.similar_cards
  );
  return result;
}
inline holder::contract::SuggestedTag codec<holder::contract::SuggestedTag>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SuggestedTag object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "tag" && it.key() != "found_by" && it.key() != "exact" && it.key() != "score" &&
        it.key() != "title" && it.key() != "body" && it.key() != "similar_cards")
      throw std::invalid_argument("SuggestedTag has no field " + it.key());
  holder::contract::SuggestedTag out;
  if (value.contains("tag") && !value.at("tag").is_null()) {
    const auto& item = value.at("tag");
    out.tag = check_text(
        decode_field<std::string>(item, "tag"),
        "tag",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("tag is required and must not be null");
  }
  if (value.contains("found_by") && !value.at("found_by").is_null()) {
    const auto& item = value.at("found_by");
    out.found_by = decode_field<holder::contract::SuggestedTagFoundBy>(item, "found_by");
  } else {
    throw std::invalid_argument("found_by is required and must not be null");
  }
  if (value.contains("exact") && !value.at("exact").is_null()) {
    const auto& item = value.at("exact");
    out.exact = decode_field<bool>(item, "exact");
  } else {
    throw std::invalid_argument("exact is required and must not be null");
  }
  if (value.contains("score") && !value.at("score").is_null()) {
    const auto& item = value.at("score");
    out.score = decode_field<double>(item, "score");
  } else {
    throw std::invalid_argument("score is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = decode_field<std::vector<holder::contract::Span>>(item, "title");
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = decode_field<std::vector<holder::contract::Span>>(item, "body");
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  if (value.contains("similar_cards") && !value.at("similar_cards").is_null()) {
    const auto& item = value.at("similar_cards");
    out.similar_cards =
        decode_field<std::vector<holder::contract::CardSummary>>(item, "similar_cards");
  } else {
    throw std::invalid_argument("similar_cards is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SuggestedLink>::encode(
    const holder::contract::SuggestedLink& value
) {
  json result = json::object();
  result["card"] = codec<holder::contract::CardSummary>::encode(value.card);
  result["ambiguous"] = codec<bool>::encode(value.ambiguous);
  result["found_by"] = codec<holder::contract::SuggestedLinkFoundBy>::encode(value.found_by);
  result["exact"] = codec<bool>::encode(value.exact);
  result["score"] = codec<double>::encode(value.score);
  result["title"] = codec<std::vector<holder::contract::Span>>::encode(value.title);
  result["body"] = codec<std::vector<holder::contract::Span>>::encode(value.body);
  return result;
}
inline holder::contract::SuggestedLink codec<holder::contract::SuggestedLink>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SuggestedLink object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card" && it.key() != "ambiguous" && it.key() != "found_by" &&
        it.key() != "exact" && it.key() != "score" && it.key() != "title" && it.key() != "body")
      throw std::invalid_argument("SuggestedLink has no field " + it.key());
  holder::contract::SuggestedLink out;
  if (value.contains("card") && !value.at("card").is_null()) {
    const auto& item = value.at("card");
    out.card = codec<holder::contract::CardSummary>::decode(item);
  } else {
    throw std::invalid_argument("card is required and must not be null");
  }
  if (value.contains("ambiguous") && !value.at("ambiguous").is_null()) {
    const auto& item = value.at("ambiguous");
    out.ambiguous = decode_field<bool>(item, "ambiguous");
  } else {
    throw std::invalid_argument("ambiguous is required and must not be null");
  }
  if (value.contains("found_by") && !value.at("found_by").is_null()) {
    const auto& item = value.at("found_by");
    out.found_by = decode_field<holder::contract::SuggestedLinkFoundBy>(item, "found_by");
  } else {
    throw std::invalid_argument("found_by is required and must not be null");
  }
  if (value.contains("exact") && !value.at("exact").is_null()) {
    const auto& item = value.at("exact");
    out.exact = decode_field<bool>(item, "exact");
  } else {
    throw std::invalid_argument("exact is required and must not be null");
  }
  if (value.contains("score") && !value.at("score").is_null()) {
    const auto& item = value.at("score");
    out.score = decode_field<double>(item, "score");
  } else {
    throw std::invalid_argument("score is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = decode_field<std::vector<holder::contract::Span>>(item, "title");
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = decode_field<std::vector<holder::contract::Span>>(item, "body");
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardConnections>::encode(
    const holder::contract::CardConnections& value
) {
  json result = json::object();
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["version"] = codec<std::int32_t>::encode(value.version);
  result["live_cards"] = codec<long long>::encode(value.live_cards);
  result["counted_cards"] = codec<long long>::encode(value.counted_cards);
  result["complete"] = codec<bool>::encode(value.complete);
  result["tags"] = codec<std::vector<holder::contract::SuggestedTag>>::encode(value.tags);
  result["links"] = codec<std::vector<holder::contract::SuggestedLink>>::encode(value.links);
  return result;
}
inline holder::contract::CardConnections codec<holder::contract::CardConnections>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardConnections object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "language" && it.key() != "version" && it.key() != "live_cards" &&
        it.key() != "counted_cards" && it.key() != "complete" && it.key() != "tags" &&
        it.key() != "links")
      throw std::invalid_argument("CardConnections has no field " + it.key());
  holder::contract::CardConnections out;
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("version") && !value.at("version").is_null()) {
    const auto& item = value.at("version");
    out.version = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "version"),
        "version",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("version is required and must not be null");
  }
  if (value.contains("live_cards") && !value.at("live_cards").is_null()) {
    const auto& item = value.at("live_cards");
    out.live_cards = check_range<long long>(
        decode_field<long long>(item, "live_cards"),
        "live_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("live_cards is required and must not be null");
  }
  if (value.contains("counted_cards") && !value.at("counted_cards").is_null()) {
    const auto& item = value.at("counted_cards");
    out.counted_cards = check_range<long long>(
        decode_field<long long>(item, "counted_cards"),
        "counted_cards",
        0,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("counted_cards is required and must not be null");
  }
  if (value.contains("complete") && !value.at("complete").is_null()) {
    const auto& item = value.at("complete");
    out.complete = decode_field<bool>(item, "complete");
  } else {
    throw std::invalid_argument("complete is required and must not be null");
  }
  if (value.contains("tags") && !value.at("tags").is_null()) {
    const auto& item = value.at("tags");
    out.tags = decode_field<std::vector<holder::contract::SuggestedTag>>(item, "tags");
  } else {
    throw std::invalid_argument("tags is required and must not be null");
  }
  if (value.contains("links") && !value.at("links").is_null()) {
    const auto& item = value.at("links");
    out.links = decode_field<std::vector<holder::contract::SuggestedLink>>(item, "links");
  } else {
    throw std::invalid_argument("links is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::HomeDevice>::encode(const holder::contract::HomeDevice& value) {
  json result = json::object();
  result["device_id"] = codec<std::string>::encode(value.device_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["added_at"] = codec<long long>::encode(value.added_at);
  result["joined_at"] = value.joined_at ? codec<long long>::encode(*value.joined_at)
                                        : json(nullptr);
  result["ssh_key"] = value.ssh_key ? codec<std::string>::encode(*value.ssh_key) : json(nullptr);
  result["this_device"] = codec<bool>::encode(value.this_device);
  return result;
}
inline holder::contract::HomeDevice codec<holder::contract::HomeDevice>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a HomeDevice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "device_id" && it.key() != "name" && it.key() != "added_at" &&
        it.key() != "joined_at" && it.key() != "ssh_key" && it.key() != "this_device")
      throw std::invalid_argument("HomeDevice has no field " + it.key());
  holder::contract::HomeDevice out;
  if (value.contains("device_id") && !value.at("device_id").is_null()) {
    const auto& item = value.at("device_id");
    out.device_id = check_text(
        decode_field<std::string>(item, "device_id"),
        "device_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("device_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("added_at") && !value.at("added_at").is_null()) {
    const auto& item = value.at("added_at");
    out.added_at = decode_field<long long>(item, "added_at");
  } else {
    throw std::invalid_argument("added_at is required and must not be null");
  }
  if (value.contains("joined_at") && !value.at("joined_at").is_null()) {
    const auto& item = value.at("joined_at");
    out.joined_at = decode_field<long long>(item, "joined_at");
  } else if (!value.contains("joined_at")) {
    throw std::invalid_argument("joined_at is required");
  }
  if (value.contains("ssh_key") && !value.at("ssh_key").is_null()) {
    const auto& item = value.at("ssh_key");
    out.ssh_key = check_text(
        decode_field<std::string>(item, "ssh_key"),
        "ssh_key",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("ssh_key")) {
    throw std::invalid_argument("ssh_key is required");
  }
  if (value.contains("this_device") && !value.at("this_device").is_null()) {
    const auto& item = value.at("this_device");
    out.this_device = decode_field<bool>(item, "this_device");
  } else {
    throw std::invalid_argument("this_device is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::HomeToJoin>::encode(const holder::contract::HomeToJoin& value) {
  json result = json::object();
  result["address"] = codec<std::string>::encode(value.address);
  result["server"] = codec<std::string>::encode(value.server);
  result["account"] = value.account ? codec<std::string>::encode(*value.account) : json(nullptr);
  result["computer"] = value.computer ? codec<std::string>::encode(*value.computer) : json(nullptr);
  result["home_code"] = value.home_code ? codec<std::string>::encode(*value.home_code)
                                        : json(nullptr);
  return result;
}
inline holder::contract::HomeToJoin codec<holder::contract::HomeToJoin>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a HomeToJoin object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "address" && it.key() != "server" && it.key() != "account" &&
        it.key() != "computer" && it.key() != "home_code")
      throw std::invalid_argument("HomeToJoin has no field " + it.key());
  holder::contract::HomeToJoin out;
  if (value.contains("address") && !value.at("address").is_null()) {
    const auto& item = value.at("address");
    out.address = check_text(
        decode_field<std::string>(item, "address"),
        "address",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("address is required and must not be null");
  }
  if (value.contains("server") && !value.at("server").is_null()) {
    const auto& item = value.at("server");
    out.server = check_text(
        decode_field<std::string>(item, "server"),
        "server",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("server is required and must not be null");
  }
  if (value.contains("account") && !value.at("account").is_null()) {
    const auto& item = value.at("account");
    out.account = check_text(
        decode_field<std::string>(item, "account"),
        "account",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("account")) {
    throw std::invalid_argument("account is required");
  }
  if (value.contains("computer") && !value.at("computer").is_null()) {
    const auto& item = value.at("computer");
    out.computer = check_text(
        decode_field<std::string>(item, "computer"),
        "computer",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("computer")) {
    throw std::invalid_argument("computer is required");
  }
  if (value.contains("home_code") && !value.at("home_code").is_null()) {
    const auto& item = value.at("home_code");
    out.home_code = check_text(
        decode_field<std::string>(item, "home_code"),
        "home_code",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("home_code")) {
    throw std::invalid_argument("home_code is required");
  }
  return out;
}

inline json codec<holder::contract::HomeJoinProgress>::encode(
    const holder::contract::HomeJoinProgress& value
) {
  json result = json::object();
  result["number"] = value.number ? codec<std::string>::encode(*value.number) : json(nullptr);
  result["needs_confirming"] = codec<bool>::encode(value.needs_confirming);
  result["project"] = value.project ? codec<holder::contract::Project>::encode(*value.project)
                                    : json(nullptr);
  return result;
}
inline holder::contract::HomeJoinProgress codec<holder::contract::HomeJoinProgress>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HomeJoinProgress object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "number" && it.key() != "needs_confirming" && it.key() != "project")
      throw std::invalid_argument("HomeJoinProgress has no field " + it.key());
  holder::contract::HomeJoinProgress out;
  if (value.contains("number") && !value.at("number").is_null()) {
    const auto& item = value.at("number");
    out.number = check_text(
        decode_field<std::string>(item, "number"),
        "number",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("number")) {
    throw std::invalid_argument("number is required");
  }
  if (value.contains("needs_confirming") && !value.at("needs_confirming").is_null()) {
    const auto& item = value.at("needs_confirming");
    out.needs_confirming = decode_field<bool>(item, "needs_confirming");
  } else {
    throw std::invalid_argument("needs_confirming is required and must not be null");
  }
  if (value.contains("project") && !value.at("project").is_null()) {
    const auto& item = value.at("project");
    out.project = codec<holder::contract::Project>::decode(item);
  } else if (!value.contains("project")) {
    throw std::invalid_argument("project is required");
  }
  return out;
}

inline json codec<holder::contract::LanguageSample>::encode(
    const holder::contract::LanguageSample& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::LanguageSampleKind>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  return result;
}
inline holder::contract::LanguageSample codec<holder::contract::LanguageSample>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a LanguageSample object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("LanguageSample has no field " + it.key());
  holder::contract::LanguageSample out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::LanguageSampleKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = check_text(
        decode_field<std::string>(item, "value"),
        "value",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SourceLanguage>::encode(
    const holder::contract::SourceLanguage& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::SourceLanguageKind>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  return result;
}
inline holder::contract::SourceLanguage codec<holder::contract::SourceLanguage>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SourceLanguage object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("SourceLanguage has no field " + it.key());
  holder::contract::SourceLanguage out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::SourceLanguageKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = check_text(
        decode_field<std::string>(item, "value"),
        "value",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::OcrConfiguration>::encode(
    const holder::contract::OcrConfiguration& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::OcrConfigurationKind>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  return result;
}
inline holder::contract::OcrConfiguration codec<holder::contract::OcrConfiguration>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a OcrConfiguration object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("OcrConfiguration has no field " + it.key());
  holder::contract::OcrConfiguration out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::OcrConfigurationKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = check_text(
        decode_field<std::string>(item, "value"),
        "value",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::UsableTitle>::encode(const holder::contract::UsableTitle& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::UsableTitleKind>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  return result;
}
inline holder::contract::UsableTitle codec<holder::contract::UsableTitle>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a UsableTitle object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("UsableTitle has no field " + it.key());
  holder::contract::UsableTitle out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::UsableTitleKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = check_text(
        decode_field<std::string>(item, "value"),
        "value",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SourceTextAvailable>::encode(
    const holder::contract::SourceTextAvailable& value
) {
  json result = json::object();
  result["kind"] = codec<holder::contract::SourceTextAvailableKind>::encode(value.kind);
  result["value"] = codec<bool>::encode(value.value);
  return result;
}
inline holder::contract::SourceTextAvailable codec<holder::contract::SourceTextAvailable>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SourceTextAvailable object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("SourceTextAvailable has no field " + it.key());
  holder::contract::SourceTextAvailable out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::SourceTextAvailableKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = decode_field<bool>(item, "value");
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ReadyModel>::encode(const holder::contract::ReadyModel& value) {
  json result = json::object();
  result["kind"] = codec<holder::contract::ReadyModelKind>::encode(value.kind);
  result["value"] = codec<std::string>::encode(value.value);
  return result;
}
inline holder::contract::ReadyModel codec<holder::contract::ReadyModel>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ReadyModel object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "kind" && it.key() != "value")
      throw std::invalid_argument("ReadyModel has no field " + it.key());
  holder::contract::ReadyModel out;
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = decode_field<holder::contract::ReadyModelKind>(item, "kind");
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = check_text(
        decode_field<std::string>(item, "value"),
        "value",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::State>::encode(const holder::contract::State& value) {
  json result = json::object();
  result["facts"] = codec<std::vector<holder::contract::Fact>>::encode(value.facts);
  return result;
}
inline holder::contract::State codec<holder::contract::State>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a State object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "facts") throw std::invalid_argument("State has no field " + it.key());
  holder::contract::State out;
  if (value.contains("facts") && !value.at("facts").is_null()) {
    const auto& item = value.at("facts");
    out.facts = decode_field<std::vector<holder::contract::Fact>>(item, "facts");
  } else {
    throw std::invalid_argument("facts is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Known>::encode(const holder::contract::Known& value) {
  json result = json::object();
  result["fact_kind"] = codec<holder::contract::KnownFactKind>::encode(value.fact_kind);
  return result;
}
inline holder::contract::Known codec<holder::contract::Known>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Known object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "fact_kind") throw std::invalid_argument("Known has no field " + it.key());
  holder::contract::Known out;
  if (value.contains("fact_kind") && !value.at("fact_kind").is_null()) {
    const auto& item = value.at("fact_kind");
    out.fact_kind = decode_field<holder::contract::KnownFactKind>(item, "fact_kind");
  } else {
    throw std::invalid_argument("fact_kind is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Condition>::encode(const holder::contract::Condition& value) {
  json result = json::object();
  result["exact"] = value.exact ? codec<holder::contract::Fact>::encode(*value.exact)
                                : json(nullptr);
  result["known"] = value.known ? codec<holder::contract::Known>::encode(*value.known)
                                : json(nullptr);
  return result;
}
inline holder::contract::Condition codec<holder::contract::Condition>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Condition object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "exact" && it.key() != "known")
      throw std::invalid_argument("Condition has no field " + it.key());
  holder::contract::Condition out;
  if (value.contains("exact") && !value.at("exact").is_null()) {
    const auto& item = value.at("exact");
    out.exact = decode_field<holder::contract::Fact>(item, "exact");
  }
  if (value.contains("known") && !value.at("known").is_null()) {
    const auto& item = value.at("known");
    out.known = codec<holder::contract::Known>::decode(item);
  }
  return out;
}

inline json codec<holder::contract::Goal>::encode(const holder::contract::Goal& value) {
  json result = json::object();
  result["conditions"] = codec<std::vector<holder::contract::Condition>>::encode(value.conditions);
  return result;
}
inline holder::contract::Goal codec<holder::contract::Goal>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Goal object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "conditions") throw std::invalid_argument("Goal has no field " + it.key());
  holder::contract::Goal out;
  if (value.contains("conditions") && !value.at("conditions").is_null()) {
    const auto& item = value.at("conditions");
    out.conditions = decode_field<std::vector<holder::contract::Condition>>(item, "conditions");
  } else {
    throw std::invalid_argument("conditions is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Observe>::encode(const holder::contract::Observe& value) {
  json result = json::object();
  result["fact_kind"] = codec<holder::contract::ObserveFactKind>::encode(value.fact_kind);
  return result;
}
inline holder::contract::Observe codec<holder::contract::Observe>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Observe object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "fact_kind") throw std::invalid_argument("Observe has no field " + it.key());
  holder::contract::Observe out;
  if (value.contains("fact_kind") && !value.at("fact_kind").is_null()) {
    const auto& item = value.at("fact_kind");
    out.fact_kind = decode_field<holder::contract::ObserveFactKind>(item, "fact_kind");
  } else {
    throw std::invalid_argument("fact_kind is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::Effect>::encode(const holder::contract::Effect& value) {
  json result = json::object();
  result["assign"] = value.assign ? codec<holder::contract::Fact>::encode(*value.assign)
                                  : json(nullptr);
  result["observe"] = value.observe ? codec<holder::contract::Observe>::encode(*value.observe)
                                    : json(nullptr);
  return result;
}
inline holder::contract::Effect codec<holder::contract::Effect>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Effect object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "assign" && it.key() != "observe")
      throw std::invalid_argument("Effect has no field " + it.key());
  holder::contract::Effect out;
  if (value.contains("assign") && !value.at("assign").is_null()) {
    const auto& item = value.at("assign");
    out.assign = decode_field<holder::contract::Fact>(item, "assign");
  }
  if (value.contains("observe") && !value.at("observe").is_null()) {
    const auto& item = value.at("observe");
    out.observe = codec<holder::contract::Observe>::decode(item);
  }
  return out;
}

inline json codec<holder::contract::Action>::encode(const holder::contract::Action& value) {
  json result = json::object();
  result["action_id"] = codec<std::string>::encode(value.action_id);
  result["preconditions"] = codec<std::vector<holder::contract::Condition>>::encode(
      value.preconditions
  );
  result["effects"] = codec<std::vector<holder::contract::Effect>>::encode(value.effects);
  result["cost"] = codec<std::int32_t>::encode(value.cost);
  return result;
}
inline holder::contract::Action codec<holder::contract::Action>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a Action object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "action_id" && it.key() != "preconditions" && it.key() != "effects" &&
        it.key() != "cost")
      throw std::invalid_argument("Action has no field " + it.key());
  holder::contract::Action out;
  if (value.contains("action_id") && !value.at("action_id").is_null()) {
    const auto& item = value.at("action_id");
    out.action_id = check_text(
        decode_field<std::string>(item, "action_id"),
        "action_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("action_id is required and must not be null");
  }
  if (value.contains("preconditions") && !value.at("preconditions").is_null()) {
    const auto& item = value.at("preconditions");
    out.preconditions =
        decode_field<std::vector<holder::contract::Condition>>(item, "preconditions");
  } else {
    throw std::invalid_argument("preconditions is required and must not be null");
  }
  if (value.contains("effects") && !value.at("effects").is_null()) {
    const auto& item = value.at("effects");
    out.effects = decode_field<std::vector<holder::contract::Effect>>(item, "effects");
  } else {
    throw std::invalid_argument("effects is required and must not be null");
  }
  if (value.contains("cost") && !value.at("cost").is_null()) {
    const auto& item = value.at("cost");
    out.cost = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "cost"),
        "cost",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("cost is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PlanningRequest>::encode(
    const holder::contract::PlanningRequest& value
) {
  json result = json::object();
  result["state"] = codec<holder::contract::State>::encode(value.state);
  result["goal"] = codec<holder::contract::Goal>::encode(value.goal);
  result["actions"] = codec<std::vector<holder::contract::Action>>::encode(value.actions);
  result["max_expansions"] = codec<std::int32_t>::encode(value.max_expansions);
  return result;
}
inline holder::contract::PlanningRequest codec<holder::contract::PlanningRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PlanningRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "state" && it.key() != "goal" && it.key() != "actions" &&
        it.key() != "max_expansions")
      throw std::invalid_argument("PlanningRequest has no field " + it.key());
  holder::contract::PlanningRequest out;
  if (value.contains("state") && !value.at("state").is_null()) {
    const auto& item = value.at("state");
    out.state = codec<holder::contract::State>::decode(item);
  } else {
    throw std::invalid_argument("state is required and must not be null");
  }
  if (value.contains("goal") && !value.at("goal").is_null()) {
    const auto& item = value.at("goal");
    out.goal = codec<holder::contract::Goal>::decode(item);
  } else {
    throw std::invalid_argument("goal is required and must not be null");
  }
  if (value.contains("actions") && !value.at("actions").is_null()) {
    const auto& item = value.at("actions");
    out.actions = decode_field<std::vector<holder::contract::Action>>(item, "actions");
  } else {
    throw std::invalid_argument("actions is required and must not be null");
  }
  if (value.contains("max_expansions") && !value.at("max_expansions").is_null()) {
    const auto& item = value.at("max_expansions");
    out.max_expansions = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "max_expansions"),
        "max_expansions",
        1,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("max_expansions is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TokenizeRequest>::encode(
    const holder::contract::TokenizeRequest& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["scheme"] = codec<holder::contract::TokenizeRequestScheme>::encode(value.scheme);
  return result;
}
inline holder::contract::TokenizeRequest codec<holder::contract::TokenizeRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a TokenizeRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "language" && it.key() != "scheme")
      throw std::invalid_argument("TokenizeRequest has no field " + it.key());
  holder::contract::TokenizeRequest out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("scheme") && !value.at("scheme").is_null()) {
    const auto& item = value.at("scheme");
    out.scheme = decode_field<holder::contract::TokenizeRequestScheme>(item, "scheme");
  } else {
    throw std::invalid_argument("scheme is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SegmentRequest>::encode(
    const holder::contract::SegmentRequest& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  return result;
}
inline holder::contract::SegmentRequest codec<holder::contract::SegmentRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SegmentRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "language")
      throw std::invalid_argument("SegmentRequest has no field " + it.key());
  holder::contract::SegmentRequest out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  return out;
}

inline json codec<holder::contract::MergeTextRequest>::encode(
    const holder::contract::MergeTextRequest& value
) {
  json result = json::object();
  result["base"] = codec<std::string>::encode(value.base);
  result["mine"] = codec<std::string>::encode(value.mine);
  result["theirs"] = codec<std::string>::encode(value.theirs);
  return result;
}
inline holder::contract::MergeTextRequest codec<holder::contract::MergeTextRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MergeTextRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "base" && it.key() != "mine" && it.key() != "theirs")
      throw std::invalid_argument("MergeTextRequest has no field " + it.key());
  holder::contract::MergeTextRequest out;
  if (value.contains("base") && !value.at("base").is_null()) {
    const auto& item = value.at("base");
    out.base = check_text(
        decode_field<std::string>(item, "base"),
        "base",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("base is required and must not be null");
  }
  if (value.contains("mine") && !value.at("mine").is_null()) {
    const auto& item = value.at("mine");
    out.mine = check_text(
        decode_field<std::string>(item, "mine"),
        "mine",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("mine is required and must not be null");
  }
  if (value.contains("theirs") && !value.at("theirs").is_null()) {
    const auto& item = value.at("theirs");
    out.theirs = check_text(
        decode_field<std::string>(item, "theirs"),
        "theirs",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("theirs is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::KeyphraseRequest>::encode(
    const holder::contract::KeyphraseRequest& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["format"] = codec<holder::contract::KeyphraseRequestFormat>::encode(value.format);
  result["limit"] = codec<std::int32_t>::encode(value.limit);
  result["max_words"] = codec<std::int32_t>::encode(value.max_words);
  return result;
}
inline holder::contract::KeyphraseRequest codec<holder::contract::KeyphraseRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a KeyphraseRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text" && it.key() != "language" && it.key() != "format" &&
        it.key() != "limit" && it.key() != "max_words")
      throw std::invalid_argument("KeyphraseRequest has no field " + it.key());
  holder::contract::KeyphraseRequest out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("format") && !value.at("format").is_null()) {
    const auto& item = value.at("format");
    out.format = decode_field<holder::contract::KeyphraseRequestFormat>(item, "format");
  } else {
    throw std::invalid_argument("format is required and must not be null");
  }
  if (value.contains("limit") && !value.at("limit").is_null()) {
    const auto& item = value.at("limit");
    out.limit =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "limit"), "limit", 1, 100);
  } else if (value.contains("limit")) {
    throw std::invalid_argument("limit must not be null");
  }
  if (value.contains("max_words") && !value.at("max_words").is_null()) {
    const auto& item = value.at("max_words");
    out.max_words =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "max_words"), "max_words", 1, 5);
  } else if (value.contains("max_words")) {
    throw std::invalid_argument("max_words must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewStorageLocation>::encode(
    const holder::contract::NewStorageLocation& value
) {
  json result = json::object();
  if (value.location_id) result["location_id"] = codec<std::string>::encode(*value.location_id);
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["provider"] = codec<holder::contract::NewStorageLocationProvider>::encode(value.provider);
  if (value.configuration)
    result["configuration"] = codec<std::map<std::string, std::string>>::encode(*value.configuration
    );
  if (value.created_at) result["created_at"] = codec<long long>::encode(*value.created_at);
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  return result;
}
inline holder::contract::NewStorageLocation codec<holder::contract::NewStorageLocation>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewStorageLocation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "location_id" && it.key() != "project_id" && it.key() != "name" &&
        it.key() != "provider" && it.key() != "configuration" && it.key() != "created_at" &&
        it.key() != "updated_at")
      throw std::invalid_argument("NewStorageLocation has no field " + it.key());
  holder::contract::NewStorageLocation out;
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("location_id")) {
    throw std::invalid_argument("location_id must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("provider") && !value.at("provider").is_null()) {
    const auto& item = value.at("provider");
    out.provider = decode_field<holder::contract::NewStorageLocationProvider>(item, "provider");
  } else {
    throw std::invalid_argument("provider is required and must not be null");
  }
  if (value.contains("configuration") && !value.at("configuration").is_null()) {
    const auto& item = value.at("configuration");
    out.configuration = check_text_entries(
        decode_field<std::map<std::string, std::string>>(item, "configuration"),
        "configuration"
    );
  } else if (value.contains("configuration")) {
    throw std::invalid_argument("configuration must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else if (value.contains("created_at")) {
    throw std::invalid_argument("created_at must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::StorageLocationUpdate>::encode(
    const holder::contract::StorageLocationUpdate& value
) {
  json result = json::object();
  if (value.name) result["name"] = codec<std::string>::encode(*value.name);
  if (value.configuration)
    result["configuration"] = codec<std::map<std::string, std::string>>::encode(*value.configuration
    );
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  return result;
}
inline holder::contract::StorageLocationUpdate codec<
    holder::contract::StorageLocationUpdate>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a StorageLocationUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "name" && it.key() != "configuration" && it.key() != "updated_at")
      throw std::invalid_argument("StorageLocationUpdate has no field " + it.key());
  holder::contract::StorageLocationUpdate out;
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("name")) {
    throw std::invalid_argument("name must not be null");
  }
  if (value.contains("configuration") && !value.at("configuration").is_null()) {
    const auto& item = value.at("configuration");
    out.configuration = check_text_entries(
        decode_field<std::map<std::string, std::string>>(item, "configuration"),
        "configuration"
    );
  } else if (value.contains("configuration")) {
    throw std::invalid_argument("configuration must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardReferenceResolveRequest>::encode(
    const holder::contract::CardReferenceResolveRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["reference"] = codec<std::string>::encode(value.reference);
  result["scope"] = codec<holder::contract::CardReferenceResolveRequestScope>::encode(value.scope);
  return result;
}
inline holder::contract::CardReferenceResolveRequest codec<
    holder::contract::CardReferenceResolveRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a CardReferenceResolveRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "reference" && it.key() != "scope")
      throw std::invalid_argument("CardReferenceResolveRequest has no field " + it.key());
  holder::contract::CardReferenceResolveRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("reference") && !value.at("reference").is_null()) {
    const auto& item = value.at("reference");
    out.reference = check_text(
        decode_field<std::string>(item, "reference"),
        "reference",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("reference is required and must not be null");
  }
  if (value.contains("scope") && !value.at("scope").is_null()) {
    const auto& item = value.at("scope");
    out.scope = decode_field<holder::contract::CardReferenceResolveRequestScope>(item, "scope");
  } else {
    throw std::invalid_argument("scope is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardReferenceCandidatesRequest>::encode(
    const holder::contract::CardReferenceCandidatesRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["reference"] = codec<std::string>::encode(value.reference);
  result["match_kind"] = codec<holder::contract::CardReferenceCandidatesRequestMatchKind>::encode(
      value.match_kind
  );
  result["limit"] = codec<std::int32_t>::encode(value.limit);
  result["offset"] = codec<std::int32_t>::encode(value.offset);
  return result;
}
inline holder::contract::CardReferenceCandidatesRequest codec<
    holder::contract::CardReferenceCandidatesRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a CardReferenceCandidatesRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "reference" && it.key() != "match_kind" &&
        it.key() != "limit" && it.key() != "offset")
      throw std::invalid_argument("CardReferenceCandidatesRequest has no field " + it.key());
  holder::contract::CardReferenceCandidatesRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("reference") && !value.at("reference").is_null()) {
    const auto& item = value.at("reference");
    out.reference = check_text(
        decode_field<std::string>(item, "reference"),
        "reference",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("reference is required and must not be null");
  }
  if (value.contains("match_kind") && !value.at("match_kind").is_null()) {
    const auto& item = value.at("match_kind");
    out.match_kind =
        decode_field<holder::contract::CardReferenceCandidatesRequestMatchKind>(item, "match_kind");
  } else {
    throw std::invalid_argument("match_kind is required and must not be null");
  }
  if (value.contains("limit") && !value.at("limit").is_null()) {
    const auto& item = value.at("limit");
    out.limit =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "limit"), "limit", 1, 50);
  } else if (value.contains("limit")) {
    throw std::invalid_argument("limit must not be null");
  }
  if (value.contains("offset") && !value.at("offset").is_null()) {
    const auto& item = value.at("offset");
    out.offset = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "offset"),
        "offset",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else if (value.contains("offset")) {
    throw std::invalid_argument("offset must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewCard>::encode(const holder::contract::NewCard& value) {
  json result = json::object();
  result["title"] = codec<std::string>::encode(value.title);
  result["content"] = codec<std::string>::encode(value.content);
  result["parent_card_id"] = value.parent_card_id
                                 ? codec<std::string>::encode(*value.parent_card_id)
                                 : json(nullptr);
  if (value.sort_key) result["sort_key"] = codec<double>::encode(*value.sort_key);
  if (value.created_at) result["created_at"] = codec<long long>::encode(*value.created_at);
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  result["written_by_ai"] = codec<bool>::encode(value.written_by_ai);
  result["card_type"] = codec<holder::contract::NewCardCardType>::encode(value.card_type);
  return result;
}
inline holder::contract::NewCard codec<holder::contract::NewCard>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewCard object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "title" && it.key() != "content" && it.key() != "parent_card_id" &&
        it.key() != "sort_key" && it.key() != "created_at" && it.key() != "updated_at" &&
        it.key() != "written_by_ai" && it.key() != "card_type")
      throw std::invalid_argument("NewCard has no field " + it.key());
  holder::contract::NewCard out;
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("content")) {
    throw std::invalid_argument("content must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else if (value.contains("sort_key")) {
    throw std::invalid_argument("sort_key must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else if (value.contains("created_at")) {
    throw std::invalid_argument("created_at must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  if (value.contains("written_by_ai") && !value.at("written_by_ai").is_null()) {
    const auto& item = value.at("written_by_ai");
    out.written_by_ai = decode_field<bool>(item, "written_by_ai");
  } else if (value.contains("written_by_ai")) {
    throw std::invalid_argument("written_by_ai must not be null");
  }
  if (value.contains("card_type") && !value.at("card_type").is_null()) {
    const auto& item = value.at("card_type");
    out.card_type = decode_field<holder::contract::NewCardCardType>(item, "card_type");
  } else if (value.contains("card_type")) {
    throw std::invalid_argument("card_type must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardUpdate>::encode(const holder::contract::CardUpdate& value) {
  json result = json::object();
  if (value.title) result["title"] = codec<std::string>::encode(*value.title);
  if (value.content) result["content"] = codec<std::string>::encode(*value.content);
  if (value.parent_card_id)
    result["parent_card_id"] = *value.parent_card_id
                                   ? codec<std::string>::encode(**value.parent_card_id)
                                   : json(nullptr);
  if (value.sort_key) result["sort_key"] = codec<double>::encode(*value.sort_key);
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  if (value.base_revision)
    result["base_revision"] = codec<std::string>::encode(*value.base_revision);
  result["overwrite"] = codec<bool>::encode(value.overwrite);
  return result;
}
inline holder::contract::CardUpdate codec<holder::contract::CardUpdate>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "title" && it.key() != "content" && it.key() != "parent_card_id" &&
        it.key() != "sort_key" && it.key() != "updated_at" && it.key() != "base_revision" &&
        it.key() != "overwrite")
      throw std::invalid_argument("CardUpdate has no field " + it.key());
  holder::contract::CardUpdate out;
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("title")) {
    throw std::invalid_argument("title must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("content")) {
    throw std::invalid_argument("content must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("parent_card_id")) {
    out.parent_card_id.emplace();
  }
  if (value.contains("sort_key") && !value.at("sort_key").is_null()) {
    const auto& item = value.at("sort_key");
    out.sort_key = decode_field<double>(item, "sort_key");
  } else if (value.contains("sort_key")) {
    throw std::invalid_argument("sort_key must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  if (value.contains("base_revision") && !value.at("base_revision").is_null()) {
    const auto& item = value.at("base_revision");
    out.base_revision =
        check_text(decode_field<std::string>(item, "base_revision"), "base_revision", 40, 40);
  } else if (value.contains("base_revision")) {
    throw std::invalid_argument("base_revision must not be null");
  }
  if (value.contains("overwrite") && !value.at("overwrite").is_null()) {
    const auto& item = value.at("overwrite");
    out.overwrite = decode_field<bool>(item, "overwrite");
  } else if (value.contains("overwrite")) {
    throw std::invalid_argument("overwrite must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardVersionToKeep>::encode(
    const holder::contract::CardVersionToKeep& value
) {
  json result = json::object();
  result["replaced_revision"] = codec<std::string>::encode(value.replaced_revision);
  if (value.title) result["title"] = codec<std::string>::encode(*value.title);
  result["content"] = codec<std::string>::encode(value.content);
  return result;
}
inline holder::contract::CardVersionToKeep codec<holder::contract::CardVersionToKeep>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardVersionToKeep object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "replaced_revision" && it.key() != "title" && it.key() != "content")
      throw std::invalid_argument("CardVersionToKeep has no field " + it.key());
  holder::contract::CardVersionToKeep out;
  if (value.contains("replaced_revision") && !value.at("replaced_revision").is_null()) {
    const auto& item = value.at("replaced_revision");
    out.replaced_revision = check_text(
        decode_field<std::string>(item, "replaced_revision"),
        "replaced_revision",
        40,
        40
    );
  } else {
    throw std::invalid_argument("replaced_revision is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("title")) {
    throw std::invalid_argument("title must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("content is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardMove>::encode(const holder::contract::CardMove& value) {
  json result = json::object();
  result["intent"] = codec<holder::contract::CardMoveIntent>::encode(value.intent);
  if (value.target_card_id)
    result["target_card_id"] = codec<std::string>::encode(*value.target_card_id);
  if (value.parent_card_id)
    result["parent_card_id"] = *value.parent_card_id
                                   ? codec<std::string>::encode(**value.parent_card_id)
                                   : json(nullptr);
  return result;
}
inline holder::contract::CardMove codec<holder::contract::CardMove>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardMove object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "intent" && it.key() != "target_card_id" && it.key() != "parent_card_id")
      throw std::invalid_argument("CardMove has no field " + it.key());
  holder::contract::CardMove out;
  if (value.contains("intent") && !value.at("intent").is_null()) {
    const auto& item = value.at("intent");
    out.intent = decode_field<holder::contract::CardMoveIntent>(item, "intent");
  } else {
    throw std::invalid_argument("intent is required and must not be null");
  }
  if (value.contains("target_card_id") && !value.at("target_card_id").is_null()) {
    const auto& item = value.at("target_card_id");
    out.target_card_id = check_text(
        decode_field<std::string>(item, "target_card_id"),
        "target_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("target_card_id")) {
    throw std::invalid_argument("target_card_id must not be null");
  }
  if (value.contains("parent_card_id") && !value.at("parent_card_id").is_null()) {
    const auto& item = value.at("parent_card_id");
    out.parent_card_id = check_text(
        decode_field<std::string>(item, "parent_card_id"),
        "parent_card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("parent_card_id")) {
    out.parent_card_id.emplace();
  }
  return out;
}

inline json codec<holder::contract::CardMoveToProject>::encode(
    const holder::contract::CardMoveToProject& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  if (value.location_id) result["location_id"] = codec<std::string>::encode(*value.location_id);
  return result;
}
inline holder::contract::CardMoveToProject codec<holder::contract::CardMoveToProject>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardMoveToProject object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "location_id")
      throw std::invalid_argument("CardMoveToProject has no field " + it.key());
  holder::contract::CardMoveToProject out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("location_id")) {
    throw std::invalid_argument("location_id must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewLink>::encode(const holder::contract::NewLink& value) {
  json result = json::object();
  result["target_type"] = codec<holder::contract::NewLinkTargetType>::encode(value.target_type);
  result["target_id"] = codec<std::string>::encode(value.target_id);
  if (value.target_project_id)
    result["target_project_id"] = codec<std::string>::encode(*value.target_project_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  result["label"] = value.label ? codec<std::string>::encode(*value.label) : json(nullptr);
  if (value.created_at) result["created_at"] = codec<long long>::encode(*value.created_at);
  if (value.if_absent) result["if_absent"] = codec<bool>::encode(*value.if_absent);
  return result;
}
inline holder::contract::NewLink codec<holder::contract::NewLink>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewLink object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "target_type" && it.key() != "target_id" && it.key() != "target_project_id" &&
        it.key() != "kind" && it.key() != "label" && it.key() != "created_at" &&
        it.key() != "if_absent")
      throw std::invalid_argument("NewLink has no field " + it.key());
  holder::contract::NewLink out;
  if (value.contains("target_type") && !value.at("target_type").is_null()) {
    const auto& item = value.at("target_type");
    out.target_type = decode_field<holder::contract::NewLinkTargetType>(item, "target_type");
  } else {
    throw std::invalid_argument("target_type is required and must not be null");
  }
  if (value.contains("target_id") && !value.at("target_id").is_null()) {
    const auto& item = value.at("target_id");
    out.target_id = check_text(
        decode_field<std::string>(item, "target_id"),
        "target_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_id is required and must not be null");
  }
  if (value.contains("target_project_id") && !value.at("target_project_id").is_null()) {
    const auto& item = value.at("target_project_id");
    out.target_project_id = check_text(
        decode_field<std::string>(item, "target_project_id"),
        "target_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("target_project_id")) {
    throw std::invalid_argument("target_project_id must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("kind")) {
    throw std::invalid_argument("kind must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else if (value.contains("created_at")) {
    throw std::invalid_argument("created_at must not be null");
  }
  if (value.contains("if_absent") && !value.at("if_absent").is_null()) {
    const auto& item = value.at("if_absent");
    out.if_absent = decode_field<bool>(item, "if_absent");
  } else if (value.contains("if_absent")) {
    throw std::invalid_argument("if_absent must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewMilestone>::encode(
    const holder::contract::NewMilestone& value
) {
  json result = json::object();
  result["dates"] = codec<std::vector<holder::contract::MilestoneDate>>::encode(value.dates);
  result["kind"] = value.kind ? codec<std::string>::encode(*value.kind) : json(nullptr);
  result["description"] = value.description ? codec<std::string>::encode(*value.description)
                                            : json(nullptr);
  if (value.people)
    result["people"] = codec<std::vector<holder::contract::MilestonePerson>>::encode(*value.people);
  if (value.resolution)
    result["resolution"] = codec<holder::contract::MilestoneResolution>::encode(*value.resolution);
  return result;
}
inline holder::contract::NewMilestone codec<holder::contract::NewMilestone>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewMilestone object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "dates" && it.key() != "kind" && it.key() != "description" &&
        it.key() != "people" && it.key() != "resolution")
      throw std::invalid_argument("NewMilestone has no field " + it.key());
  holder::contract::NewMilestone out;
  if (value.contains("dates") && !value.at("dates").is_null()) {
    const auto& item = value.at("dates");
    out.dates = decode_field<std::vector<holder::contract::MilestoneDate>>(item, "dates");
  } else {
    throw std::invalid_argument("dates is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("description") && !value.at("description").is_null()) {
    const auto& item = value.at("description");
    out.description = check_text(
        decode_field<std::string>(item, "description"),
        "description",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("people") && !value.at("people").is_null()) {
    const auto& item = value.at("people");
    out.people = decode_field<std::vector<holder::contract::MilestonePerson>>(item, "people");
  } else if (value.contains("people")) {
    throw std::invalid_argument("people must not be null");
  }
  if (value.contains("resolution") && !value.at("resolution").is_null()) {
    const auto& item = value.at("resolution");
    out.resolution = codec<holder::contract::MilestoneResolution>::decode(item);
  } else if (value.contains("resolution")) {
    throw std::invalid_argument("resolution must not be null");
  }
  return out;
}

inline json codec<holder::contract::MilestoneUpdate>::encode(
    const holder::contract::MilestoneUpdate& value
) {
  json result = json::object();
  if (value.dates)
    result["dates"] = codec<std::vector<holder::contract::MilestoneDate>>::encode(*value.dates);
  if (value.kind)
    result["kind"] = *value.kind ? codec<std::string>::encode(**value.kind) : json(nullptr);
  if (value.description)
    result["description"] = *value.description ? codec<std::string>::encode(**value.description)
                                               : json(nullptr);
  if (value.people)
    result["people"] = codec<std::vector<holder::contract::MilestonePerson>>::encode(*value.people);
  if (value.resolution)
    result["resolution"] = codec<holder::contract::MilestoneResolution>::encode(*value.resolution);
  return result;
}
inline holder::contract::MilestoneUpdate codec<holder::contract::MilestoneUpdate>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MilestoneUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "dates" && it.key() != "kind" && it.key() != "description" &&
        it.key() != "people" && it.key() != "resolution")
      throw std::invalid_argument("MilestoneUpdate has no field " + it.key());
  holder::contract::MilestoneUpdate out;
  if (value.contains("dates") && !value.at("dates").is_null()) {
    const auto& item = value.at("dates");
    out.dates = decode_field<std::vector<holder::contract::MilestoneDate>>(item, "dates");
  } else if (value.contains("dates")) {
    throw std::invalid_argument("dates must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("kind")) {
    out.kind.emplace();
  }
  if (value.contains("description") && !value.at("description").is_null()) {
    const auto& item = value.at("description");
    out.description = check_text(
        decode_field<std::string>(item, "description"),
        "description",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("description")) {
    out.description.emplace();
  }
  if (value.contains("people") && !value.at("people").is_null()) {
    const auto& item = value.at("people");
    out.people = decode_field<std::vector<holder::contract::MilestonePerson>>(item, "people");
  } else if (value.contains("people")) {
    throw std::invalid_argument("people must not be null");
  }
  if (value.contains("resolution") && !value.at("resolution").is_null()) {
    const auto& item = value.at("resolution");
    out.resolution = codec<holder::contract::MilestoneResolution>::decode(item);
  } else if (value.contains("resolution")) {
    throw std::invalid_argument("resolution must not be null");
  }
  return out;
}

inline json codec<holder::contract::AssetImportRequest>::encode(
    const holder::contract::AssetImportRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["location_id"] = codec<std::string>::encode(value.location_id);
  result["source_path"] = codec<std::string>::encode(value.source_path);
  return result;
}
inline holder::contract::AssetImportRequest codec<holder::contract::AssetImportRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a AssetImportRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "location_id" &&
        it.key() != "source_path")
      throw std::invalid_argument("AssetImportRequest has no field " + it.key());
  holder::contract::AssetImportRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("location_id") && !value.at("location_id").is_null()) {
    const auto& item = value.at("location_id");
    out.location_id = check_text(
        decode_field<std::string>(item, "location_id"),
        "location_id",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("location_id is required and must not be null");
  }
  if (value.contains("source_path") && !value.at("source_path").is_null()) {
    const auto& item = value.at("source_path");
    out.source_path = check_text(
        decode_field<std::string>(item, "source_path"),
        "source_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("source_path is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewResource>::encode(const holder::contract::NewResource& value
) {
  json result = json::object();
  if (value.resource_id) result["resource_id"] = codec<std::string>::encode(*value.resource_id);
  result["type"] = codec<std::string>::encode(value.type);
  result["label"] = codec<std::string>::encode(value.label);
  if (value.metadata)
    result["metadata"] = codec<std::map<std::string, std::vector<std::string>>>::encode(
        *value.metadata
    );
  if (value.created_at) result["created_at"] = codec<long long>::encode(*value.created_at);
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  return result;
}
inline holder::contract::NewResource codec<holder::contract::NewResource>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewResource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "resource_id" && it.key() != "type" && it.key() != "label" &&
        it.key() != "metadata" && it.key() != "created_at" && it.key() != "updated_at")
      throw std::invalid_argument("NewResource has no field " + it.key());
  holder::contract::NewResource out;
  if (value.contains("resource_id") && !value.at("resource_id").is_null()) {
    const auto& item = value.at("resource_id");
    out.resource_id = check_text(
        decode_field<std::string>(item, "resource_id"),
        "resource_id",
        4,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("resource_id")) {
    throw std::invalid_argument("resource_id must not be null");
  }
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = check_text(
        decode_field<std::string>(item, "type"),
        "type",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("type is required and must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("label is required and must not be null");
  }
  if (value.contains("metadata") && !value.at("metadata").is_null()) {
    const auto& item = value.at("metadata");
    out.metadata = check_text_entries(
        decode_field<std::map<std::string, std::vector<std::string>>>(item, "metadata"),
        "metadata"
    );
  } else if (value.contains("metadata")) {
    throw std::invalid_argument("metadata must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = decode_field<long long>(item, "created_at");
  } else if (value.contains("created_at")) {
    throw std::invalid_argument("created_at must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::ResourceUpdate>::encode(
    const holder::contract::ResourceUpdate& value
) {
  json result = json::object();
  if (value.type) result["type"] = codec<std::string>::encode(*value.type);
  if (value.label) result["label"] = codec<std::string>::encode(*value.label);
  if (value.metadata)
    result["metadata"] = codec<std::map<std::string, std::vector<std::string>>>::encode(
        *value.metadata
    );
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  return result;
}
inline holder::contract::ResourceUpdate codec<holder::contract::ResourceUpdate>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "type" && it.key() != "label" && it.key() != "metadata" &&
        it.key() != "updated_at")
      throw std::invalid_argument("ResourceUpdate has no field " + it.key());
  holder::contract::ResourceUpdate out;
  if (value.contains("type") && !value.at("type").is_null()) {
    const auto& item = value.at("type");
    out.type = check_text(
        decode_field<std::string>(item, "type"),
        "type",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("type")) {
    throw std::invalid_argument("type must not be null");
  }
  if (value.contains("label") && !value.at("label").is_null()) {
    const auto& item = value.at("label");
    out.label = check_text(
        decode_field<std::string>(item, "label"),
        "label",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("label")) {
    throw std::invalid_argument("label must not be null");
  }
  if (value.contains("metadata") && !value.at("metadata").is_null()) {
    const auto& item = value.at("metadata");
    out.metadata = check_text_entries(
        decode_field<std::map<std::string, std::vector<std::string>>>(item, "metadata"),
        "metadata"
    );
  } else if (value.contains("metadata")) {
    throw std::invalid_argument("metadata must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = decode_field<long long>(item, "updated_at");
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewTranslation>::encode(
    const holder::contract::NewTranslation& value
) {
  json result = json::object();
  result["source"] = codec<holder::contract::DocumentRevision>::encode(value.source);
  result["target_language"] = codec<std::string>::encode(value.target_language);
  result["pages"] = codec<std::vector<holder::contract::TranslationPage>>::encode(value.pages);
  result["provenance"] = codec<holder::contract::TranslationProvenance>::encode(value.provenance);
  result["title"] = value.title ? codec<std::string>::encode(*value.title) : json(nullptr);
  result["source_title"] = value.source_title ? codec<std::string>::encode(*value.source_title)
                                              : json(nullptr);
  return result;
}
inline holder::contract::NewTranslation codec<holder::contract::NewTranslation>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewTranslation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source" && it.key() != "target_language" && it.key() != "pages" &&
        it.key() != "provenance" && it.key() != "title" && it.key() != "source_title")
      throw std::invalid_argument("NewTranslation has no field " + it.key());
  holder::contract::NewTranslation out;
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::DocumentRevision>::decode(item);
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("target_language") && !value.at("target_language").is_null()) {
    const auto& item = value.at("target_language");
    out.target_language = check_text(
        decode_field<std::string>(item, "target_language"),
        "target_language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_language is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::TranslationPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  if (value.contains("provenance") && !value.at("provenance").is_null()) {
    const auto& item = value.at("provenance");
    out.provenance = codec<holder::contract::TranslationProvenance>::decode(item);
  } else {
    throw std::invalid_argument("provenance is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source_title") && !value.at("source_title").is_null()) {
    const auto& item = value.at("source_title");
    out.source_title = check_text(
        decode_field<std::string>(item, "source_title"),
        "source_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::AutomaticExtraction>::encode(
    const holder::contract::AutomaticExtraction& value
) {
  json result = json::object();
  result["source"] = codec<holder::contract::ExtractionSource>::encode(value.source);
  result["provenance"] = codec<holder::contract::ExtractionProvenance>::encode(value.provenance);
  result["pages"] = codec<std::vector<holder::contract::ExtractionPage>>::encode(value.pages);
  result["ocr"] = value.ocr ? codec<holder::contract::OcrProvenance>::encode(*value.ocr)
                            : json(nullptr);
  result["defer_blank_pdf_pages"] = value.defer_blank_pdf_pages
                                        ? codec<bool>::encode(*value.defer_blank_pdf_pages)
                                        : json(nullptr);
  result["base_revision"] = value.base_revision ? codec<std::string>::encode(*value.base_revision)
                                                : json(nullptr);
  result["page_layout_title"] = value.page_layout_title
                                    ? codec<std::string>::encode(*value.page_layout_title)
                                    : json(nullptr);
  return result;
}
inline holder::contract::AutomaticExtraction codec<holder::contract::AutomaticExtraction>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a AutomaticExtraction object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source" && it.key() != "provenance" && it.key() != "pages" &&
        it.key() != "ocr" && it.key() != "defer_blank_pdf_pages" && it.key() != "base_revision" &&
        it.key() != "page_layout_title")
      throw std::invalid_argument("AutomaticExtraction has no field " + it.key());
  holder::contract::AutomaticExtraction out;
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ExtractionSource>::decode(item);
  } else {
    throw std::invalid_argument("source is required and must not be null");
  }
  if (value.contains("provenance") && !value.at("provenance").is_null()) {
    const auto& item = value.at("provenance");
    out.provenance = codec<holder::contract::ExtractionProvenance>::decode(item);
  } else {
    throw std::invalid_argument("provenance is required and must not be null");
  }
  if (value.contains("pages") && !value.at("pages").is_null()) {
    const auto& item = value.at("pages");
    out.pages = decode_field<std::vector<holder::contract::ExtractionPage>>(item, "pages");
  } else {
    throw std::invalid_argument("pages is required and must not be null");
  }
  if (value.contains("ocr") && !value.at("ocr").is_null()) {
    const auto& item = value.at("ocr");
    out.ocr = codec<holder::contract::OcrProvenance>::decode(item);
  } else if (!value.contains("ocr")) {
    throw std::invalid_argument("ocr is required");
  }
  if (value.contains("defer_blank_pdf_pages") && !value.at("defer_blank_pdf_pages").is_null()) {
    const auto& item = value.at("defer_blank_pdf_pages");
    out.defer_blank_pdf_pages = decode_field<bool>(item, "defer_blank_pdf_pages");
  }
  if (value.contains("base_revision") && !value.at("base_revision").is_null()) {
    const auto& item = value.at("base_revision");
    out.base_revision = check_text(
        decode_field<std::string>(item, "base_revision"),
        "base_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("page_layout_title") && !value.at("page_layout_title").is_null()) {
    const auto& item = value.at("page_layout_title");
    out.page_layout_title = check_text(
        decode_field<std::string>(item, "page_layout_title"),
        "page_layout_title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::NewProject>::encode(const holder::contract::NewProject& value) {
  json result = json::object();
  if (value.project_id) result["project_id"] = codec<std::string>::encode(*value.project_id);
  result["name"] = codec<std::string>::encode(value.name);
  if (value.root_path) result["root_path"] = codec<std::string>::encode(*value.root_path);
  result["git_remote_url"] = value.git_remote_url
                                 ? codec<std::string>::encode(*value.git_remote_url)
                                 : json(nullptr);
  result["git_provider"] = value.git_provider ? codec<std::string>::encode(*value.git_provider)
                                              : json(nullptr);
  result["privacy_mode"] = codec<holder::contract::NewProjectPrivacyMode>::encode(value.privacy_mode
  );
  if (value.created_at) result["created_at"] = codec<long long>::encode(*value.created_at);
  if (value.updated_at) result["updated_at"] = codec<long long>::encode(*value.updated_at);
  result["id_scheme"] = codec<holder::contract::NewProjectIdScheme>::encode(value.id_scheme);
  return result;
}
inline holder::contract::NewProject codec<holder::contract::NewProject>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewProject object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "name" && it.key() != "root_path" &&
        it.key() != "git_remote_url" && it.key() != "git_provider" && it.key() != "privacy_mode" &&
        it.key() != "created_at" && it.key() != "updated_at" && it.key() != "id_scheme")
      throw std::invalid_argument("NewProject has no field " + it.key());
  holder::contract::NewProject out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("project_id")) {
    throw std::invalid_argument("project_id must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("root_path") && !value.at("root_path").is_null()) {
    const auto& item = value.at("root_path");
    out.root_path = check_text(
        decode_field<std::string>(item, "root_path"),
        "root_path",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("root_path")) {
    throw std::invalid_argument("root_path must not be null");
  }
  if (value.contains("git_remote_url") && !value.at("git_remote_url").is_null()) {
    const auto& item = value.at("git_remote_url");
    out.git_remote_url = check_text(
        decode_field<std::string>(item, "git_remote_url"),
        "git_remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("git_provider") && !value.at("git_provider").is_null()) {
    const auto& item = value.at("git_provider");
    out.git_provider = check_text(
        decode_field<std::string>(item, "git_provider"),
        "git_provider",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode = decode_field<holder::contract::NewProjectPrivacyMode>(item, "privacy_mode");
  } else if (value.contains("privacy_mode")) {
    throw std::invalid_argument("privacy_mode must not be null");
  }
  if (value.contains("created_at") && !value.at("created_at").is_null()) {
    const auto& item = value.at("created_at");
    out.created_at = check_range<long long>(
        decode_field<long long>(item, "created_at"),
        "created_at",
        1,
        std::numeric_limits<long long>::max()
    );
  } else if (value.contains("created_at")) {
    throw std::invalid_argument("created_at must not be null");
  }
  if (value.contains("updated_at") && !value.at("updated_at").is_null()) {
    const auto& item = value.at("updated_at");
    out.updated_at = check_range<long long>(
        decode_field<long long>(item, "updated_at"),
        "updated_at",
        1,
        std::numeric_limits<long long>::max()
    );
  } else if (value.contains("updated_at")) {
    throw std::invalid_argument("updated_at must not be null");
  }
  if (value.contains("id_scheme") && !value.at("id_scheme").is_null()) {
    const auto& item = value.at("id_scheme");
    out.id_scheme = decode_field<holder::contract::NewProjectIdScheme>(item, "id_scheme");
  } else if (value.contains("id_scheme")) {
    throw std::invalid_argument("id_scheme must not be null");
  }
  return out;
}

inline json codec<holder::contract::ProjectUpdate>::encode(
    const holder::contract::ProjectUpdate& value
) {
  json result = json::object();
  if (value.name) result["name"] = codec<std::string>::encode(*value.name);
  if (value.git_remote_url)
    result["git_remote_url"] = *value.git_remote_url
                                   ? codec<std::string>::encode(**value.git_remote_url)
                                   : json(nullptr);
  if (value.git_provider)
    result["git_provider"] = *value.git_provider ? codec<std::string>::encode(**value.git_provider)
                                                 : json(nullptr);
  return result;
}
inline holder::contract::ProjectUpdate codec<holder::contract::ProjectUpdate>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "name" && it.key() != "git_remote_url" && it.key() != "git_provider")
      throw std::invalid_argument("ProjectUpdate has no field " + it.key());
  holder::contract::ProjectUpdate out;
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("name")) {
    throw std::invalid_argument("name must not be null");
  }
  if (value.contains("git_remote_url") && !value.at("git_remote_url").is_null()) {
    const auto& item = value.at("git_remote_url");
    out.git_remote_url = check_text(
        decode_field<std::string>(item, "git_remote_url"),
        "git_remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("git_remote_url")) {
    out.git_remote_url.emplace();
  }
  if (value.contains("git_provider") && !value.at("git_provider").is_null()) {
    const auto& item = value.at("git_provider");
    out.git_provider = check_text(
        decode_field<std::string>(item, "git_provider"),
        "git_provider",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("git_provider")) {
    out.git_provider.emplace();
  }
  return out;
}

inline json codec<holder::contract::ProjectSettingsUpdate>::encode(
    const holder::contract::ProjectSettingsUpdate& value
) {
  json result = json::object();
  if (value.card_titles_in_git_history)
    result["card_titles_in_git_history"] = codec<bool>::encode(*value.card_titles_in_git_history);
  return result;
}
inline holder::contract::ProjectSettingsUpdate codec<
    holder::contract::ProjectSettingsUpdate>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ProjectSettingsUpdate object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_titles_in_git_history")
      throw std::invalid_argument("ProjectSettingsUpdate has no field " + it.key());
  holder::contract::ProjectSettingsUpdate out;
  if (value.contains("card_titles_in_git_history") &&
      !value.at("card_titles_in_git_history").is_null()) {
    const auto& item = value.at("card_titles_in_git_history");
    out.card_titles_in_git_history = decode_field<bool>(item, "card_titles_in_git_history");
  } else if (value.contains("card_titles_in_git_history")) {
    throw std::invalid_argument("card_titles_in_git_history must not be null");
  }
  return out;
}

inline json codec<holder::contract::HierarchyRepairRequest>::encode(
    const holder::contract::HierarchyRepairRequest& value
) {
  json result = json::object();
  result["apply"] = codec<bool>::encode(value.apply);
  return result;
}
inline holder::contract::HierarchyRepairRequest codec<
    holder::contract::HierarchyRepairRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a HierarchyRepairRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "apply")
      throw std::invalid_argument("HierarchyRepairRequest has no field " + it.key());
  holder::contract::HierarchyRepairRequest out;
  if (value.contains("apply") && !value.at("apply").is_null()) {
    const auto& item = value.at("apply");
    out.apply = decode_field<bool>(item, "apply");
  } else if (value.contains("apply")) {
    throw std::invalid_argument("apply must not be null");
  }
  return out;
}

inline json codec<holder::contract::RebuildRequest>::encode(
    const holder::contract::RebuildRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  return result;
}
inline holder::contract::RebuildRequest codec<holder::contract::RebuildRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RebuildRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id")
      throw std::invalid_argument("RebuildRequest has no field " + it.key());
  holder::contract::RebuildRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoverySnapshotRestore>::encode(
    const holder::contract::RecoverySnapshotRestore& value
) {
  json result = json::object();
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["privacy_mode"] = codec<holder::contract::RecoverySnapshotRestorePrivacyMode>::encode(
      value.privacy_mode
  );
  result["snapshot"] = codec<std::string>::encode(value.snapshot);
  result["commit_message"] = codec<std::string>::encode(value.commit_message);
  return result;
}
inline holder::contract::RecoverySnapshotRestore codec<
    holder::contract::RecoverySnapshotRestore>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a RecoverySnapshotRestore object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_name" && it.key() != "privacy_mode" && it.key() != "snapshot" &&
        it.key() != "commit_message")
      throw std::invalid_argument("RecoverySnapshotRestore has no field " + it.key());
  holder::contract::RecoverySnapshotRestore out;
  if (value.contains("project_name") && !value.at("project_name").is_null()) {
    const auto& item = value.at("project_name");
    out.project_name = check_text(
        decode_field<std::string>(item, "project_name"),
        "project_name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_name is required and must not be null");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode =
        decode_field<holder::contract::RecoverySnapshotRestorePrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("snapshot") && !value.at("snapshot").is_null()) {
    const auto& item = value.at("snapshot");
    out.snapshot = check_text(
        decode_field<std::string>(item, "snapshot"),
        "snapshot",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snapshot is required and must not be null");
  }
  if (value.contains("commit_message") && !value.at("commit_message").is_null()) {
    const auto& item = value.at("commit_message");
    out.commit_message = check_text(
        decode_field<std::string>(item, "commit_message"),
        "commit_message",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("commit_message is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::BackupRestore>::encode(
    const holder::contract::BackupRestore& value
) {
  json result = json::object();
  result["project_name"] = codec<std::string>::encode(value.project_name);
  result["privacy_mode"] = codec<holder::contract::BackupRestorePrivacyMode>::encode(
      value.privacy_mode
  );
  result["is_home"] = codec<bool>::encode(value.is_home);
  result["snapshot"] = codec<std::string>::encode(value.snapshot);
  result["commit"] = value.commit ? codec<std::string>::encode(*value.commit) : json(nullptr);
  result["synced_commit"] = value.synced_commit ? codec<std::string>::encode(*value.synced_commit)
                                                : json(nullptr);
  result["commit_message"] = codec<std::string>::encode(value.commit_message);
  return result;
}
inline holder::contract::BackupRestore codec<holder::contract::BackupRestore>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a BackupRestore object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_name" && it.key() != "privacy_mode" && it.key() != "is_home" &&
        it.key() != "snapshot" && it.key() != "commit" && it.key() != "synced_commit" &&
        it.key() != "commit_message")
      throw std::invalid_argument("BackupRestore has no field " + it.key());
  holder::contract::BackupRestore out;
  if (value.contains("project_name") && !value.at("project_name").is_null()) {
    const auto& item = value.at("project_name");
    out.project_name = check_text(
        decode_field<std::string>(item, "project_name"),
        "project_name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_name is required and must not be null");
  }
  if (value.contains("privacy_mode") && !value.at("privacy_mode").is_null()) {
    const auto& item = value.at("privacy_mode");
    out.privacy_mode =
        decode_field<holder::contract::BackupRestorePrivacyMode>(item, "privacy_mode");
  } else {
    throw std::invalid_argument("privacy_mode is required and must not be null");
  }
  if (value.contains("is_home") && !value.at("is_home").is_null()) {
    const auto& item = value.at("is_home");
    out.is_home = decode_field<bool>(item, "is_home");
  } else {
    throw std::invalid_argument("is_home is required and must not be null");
  }
  if (value.contains("snapshot") && !value.at("snapshot").is_null()) {
    const auto& item = value.at("snapshot");
    out.snapshot = check_text(
        decode_field<std::string>(item, "snapshot"),
        "snapshot",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("snapshot is required and must not be null");
  }
  if (value.contains("commit") && !value.at("commit").is_null()) {
    const auto& item = value.at("commit");
    out.commit = check_text(
        decode_field<std::string>(item, "commit"),
        "commit",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("commit")) {
    throw std::invalid_argument("commit is required");
  }
  if (value.contains("synced_commit") && !value.at("synced_commit").is_null()) {
    const auto& item = value.at("synced_commit");
    out.synced_commit = check_text(
        decode_field<std::string>(item, "synced_commit"),
        "synced_commit",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("synced_commit")) {
    throw std::invalid_argument("synced_commit is required");
  }
  if (value.contains("commit_message") && !value.at("commit_message").is_null()) {
    const auto& item = value.at("commit_message");
    out.commit_message = check_text(
        decode_field<std::string>(item, "commit_message"),
        "commit_message",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("commit_message is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoveryTokenExportRequest>::encode(
    const holder::contract::RecoveryTokenExportRequest& value
) {
  json result = json::object();
  result["pin"] = codec<std::string>::encode(value.pin);
  result["purpose"] = codec<holder::contract::RecoveryTokenExportRequestPurpose>::encode(
      value.purpose
  );
  return result;
}
inline holder::contract::RecoveryTokenExportRequest codec<
    holder::contract::RecoveryTokenExportRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a RecoveryTokenExportRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pin" && it.key() != "purpose")
      throw std::invalid_argument("RecoveryTokenExportRequest has no field " + it.key());
  holder::contract::RecoveryTokenExportRequest out;
  if (value.contains("pin") && !value.at("pin").is_null()) {
    const auto& item = value.at("pin");
    out.pin = check_text(
        decode_field<std::string>(item, "pin"),
        "pin",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("pin is required and must not be null");
  }
  if (value.contains("purpose") && !value.at("purpose").is_null()) {
    const auto& item = value.at("purpose");
    out.purpose =
        decode_field<holder::contract::RecoveryTokenExportRequestPurpose>(item, "purpose");
  } else if (value.contains("purpose")) {
    throw std::invalid_argument("purpose must not be null");
  }
  return out;
}

inline json codec<holder::contract::RecoveryTokenImportRequest>::encode(
    const holder::contract::RecoveryTokenImportRequest& value
) {
  json result = json::object();
  result["pin"] = codec<std::string>::encode(value.pin);
  result["recovery_token"] = codec<std::string>::encode(value.recovery_token);
  return result;
}
inline holder::contract::RecoveryTokenImportRequest codec<
    holder::contract::RecoveryTokenImportRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a RecoveryTokenImportRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "pin" && it.key() != "recovery_token")
      throw std::invalid_argument("RecoveryTokenImportRequest has no field " + it.key());
  holder::contract::RecoveryTokenImportRequest out;
  if (value.contains("pin") && !value.at("pin").is_null()) {
    const auto& item = value.at("pin");
    out.pin = check_text(
        decode_field<std::string>(item, "pin"),
        "pin",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("pin is required and must not be null");
  }
  if (value.contains("recovery_token") && !value.at("recovery_token").is_null()) {
    const auto& item = value.at("recovery_token");
    out.recovery_token = check_text(
        decode_field<std::string>(item, "recovery_token"),
        "recovery_token",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("recovery_token is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::HolderMessageRead>::encode(
    const holder::contract::HolderMessageRead& value
) {
  json result = json::object();
  result["message"] = codec<std::string>::encode(value.message);
  return result;
}
inline holder::contract::HolderMessageRead codec<holder::contract::HolderMessageRead>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a HolderMessageRead object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "message")
      throw std::invalid_argument("HolderMessageRead has no field " + it.key());
  holder::contract::HolderMessageRead out;
  if (value.contains("message") && !value.at("message").is_null()) {
    const auto& item = value.at("message");
    out.message = check_text(
        decode_field<std::string>(item, "message"),
        "message",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("message is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestMessageRequest>::encode(
    const holder::contract::DeviceRequestMessageRequest& value
) {
  json result = json::object();
  result["request"] = codec<holder::contract::DeviceRequest>::encode(value.request);
  if (value.project_id) result["project_id"] = codec<std::string>::encode(*value.project_id);
  if (value.project_name) result["project_name"] = codec<std::string>::encode(*value.project_name);
  return result;
}
inline holder::contract::DeviceRequestMessageRequest codec<
    holder::contract::DeviceRequestMessageRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a DeviceRequestMessageRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "request" && it.key() != "project_id" && it.key() != "project_name")
      throw std::invalid_argument("DeviceRequestMessageRequest has no field " + it.key());
  holder::contract::DeviceRequestMessageRequest out;
  if (value.contains("request") && !value.at("request").is_null()) {
    const auto& item = value.at("request");
    out.request = codec<holder::contract::DeviceRequest>::decode(item);
  } else {
    throw std::invalid_argument("request is required and must not be null");
  }
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("project_id")) {
    throw std::invalid_argument("project_id must not be null");
  }
  if (value.contains("project_name") && !value.at("project_name").is_null()) {
    const auto& item = value.at("project_name");
    out.project_name = check_text(
        decode_field<std::string>(item, "project_name"),
        "project_name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("project_name")) {
    throw std::invalid_argument("project_name must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestText>::encode(
    const holder::contract::DeviceRequestText& value
) {
  json result = json::object();
  result["text"] = codec<std::string>::encode(value.text);
  return result;
}
inline holder::contract::DeviceRequestText codec<holder::contract::DeviceRequestText>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestText object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "text")
      throw std::invalid_argument("DeviceRequestText has no field " + it.key());
  holder::contract::DeviceRequestText out;
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestIssue>::encode(
    const holder::contract::DeviceRequestIssue& value
) {
  json result = json::object();
  result["author_id"] = codec<long long>::encode(value.author_id);
  result["open"] = codec<bool>::encode(value.open);
  result["labels"] = codec<std::vector<std::string>>::encode(value.labels);
  result["body"] = codec<std::string>::encode(value.body);
  return result;
}
inline holder::contract::DeviceRequestIssue codec<holder::contract::DeviceRequestIssue>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestIssue object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "author_id" && it.key() != "open" && it.key() != "labels" && it.key() != "body")
      throw std::invalid_argument("DeviceRequestIssue has no field " + it.key());
  holder::contract::DeviceRequestIssue out;
  if (value.contains("author_id") && !value.at("author_id").is_null()) {
    const auto& item = value.at("author_id");
    out.author_id = check_range<long long>(
        decode_field<long long>(item, "author_id"),
        "author_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("author_id is required and must not be null");
  }
  if (value.contains("open") && !value.at("open").is_null()) {
    const auto& item = value.at("open");
    out.open = decode_field<bool>(item, "open");
  } else {
    throw std::invalid_argument("open is required and must not be null");
  }
  if (value.contains("labels") && !value.at("labels").is_null()) {
    const auto& item = value.at("labels");
    out.labels = check_text_items(decode_field<std::vector<std::string>>(item, "labels"), "labels");
  } else {
    throw std::invalid_argument("labels is required and must not be null");
  }
  if (value.contains("body") && !value.at("body").is_null()) {
    const auto& item = value.at("body");
    out.body = check_text(
        decode_field<std::string>(item, "body"),
        "body",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("body is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceRequestCheck>::encode(
    const holder::contract::DeviceRequestCheck& value
) {
  json result = json::object();
  result["repository"] = codec<std::string>::encode(value.repository);
  result["shown_author_id"] = codec<long long>::encode(value.shown_author_id);
  result["shown_request"] = codec<holder::contract::DeviceRequest>::encode(value.shown_request);
  result["issue"] = codec<holder::contract::DeviceRequestIssue>::encode(value.issue);
  result["automatic"] = codec<bool>::encode(value.automatic);
  result["edited"] = value.edited ? codec<bool>::encode(*value.edited) : json(nullptr);
  result["permission"] = value.permission ? codec<std::string>::encode(*value.permission)
                                          : json(nullptr);
  return result;
}
inline holder::contract::DeviceRequestCheck codec<holder::contract::DeviceRequestCheck>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a DeviceRequestCheck object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "repository" && it.key() != "shown_author_id" && it.key() != "shown_request" &&
        it.key() != "issue" && it.key() != "automatic" && it.key() != "edited" &&
        it.key() != "permission")
      throw std::invalid_argument("DeviceRequestCheck has no field " + it.key());
  holder::contract::DeviceRequestCheck out;
  if (value.contains("repository") && !value.at("repository").is_null()) {
    const auto& item = value.at("repository");
    out.repository = check_text(
        decode_field<std::string>(item, "repository"),
        "repository",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("repository is required and must not be null");
  }
  if (value.contains("shown_author_id") && !value.at("shown_author_id").is_null()) {
    const auto& item = value.at("shown_author_id");
    out.shown_author_id = check_range<long long>(
        decode_field<long long>(item, "shown_author_id"),
        "shown_author_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("shown_author_id is required and must not be null");
  }
  if (value.contains("shown_request") && !value.at("shown_request").is_null()) {
    const auto& item = value.at("shown_request");
    out.shown_request = codec<holder::contract::DeviceRequest>::decode(item);
  } else {
    throw std::invalid_argument("shown_request is required and must not be null");
  }
  if (value.contains("issue") && !value.at("issue").is_null()) {
    const auto& item = value.at("issue");
    out.issue = codec<holder::contract::DeviceRequestIssue>::decode(item);
  } else {
    throw std::invalid_argument("issue is required and must not be null");
  }
  if (value.contains("automatic") && !value.at("automatic").is_null()) {
    const auto& item = value.at("automatic");
    out.automatic = decode_field<bool>(item, "automatic");
  } else {
    throw std::invalid_argument("automatic is required and must not be null");
  }
  if (value.contains("edited") && !value.at("edited").is_null()) {
    const auto& item = value.at("edited");
    out.edited = decode_field<bool>(item, "edited");
  } else if (!value.contains("edited")) {
    throw std::invalid_argument("edited is required");
  }
  if (value.contains("permission") && !value.at("permission").is_null()) {
    const auto& item = value.at("permission");
    out.permission = check_text(
        decode_field<std::string>(item, "permission"),
        "permission",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("permission")) {
    throw std::invalid_argument("permission is required");
  }
  return out;
}

inline json codec<holder::contract::GitHostAccount>::encode(
    const holder::contract::GitHostAccount& value
) {
  json result = json::object();
  result["account_id"] = codec<long long>::encode(value.account_id);
  result["login"] = codec<std::string>::encode(value.login);
  return result;
}
inline holder::contract::GitHostAccount codec<holder::contract::GitHostAccount>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitHostAccount object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "account_id" && it.key() != "login")
      throw std::invalid_argument("GitHostAccount has no field " + it.key());
  holder::contract::GitHostAccount out;
  if (value.contains("account_id") && !value.at("account_id").is_null()) {
    const auto& item = value.at("account_id");
    out.account_id = check_range<long long>(
        decode_field<long long>(item, "account_id"),
        "account_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("account_id is required and must not be null");
  }
  if (value.contains("login") && !value.at("login").is_null()) {
    const auto& item = value.at("login");
    out.login = check_text(
        decode_field<std::string>(item, "login"),
        "login",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("login is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::DeviceKeyDescriptionRequest>::encode(
    const holder::contract::DeviceKeyDescriptionRequest& value
) {
  json result = json::object();
  result["request"] = codec<holder::contract::DeviceRequest>::encode(value.request);
  result["repository"] = codec<std::string>::encode(value.repository);
  result["account"] = value.account
                          ? codec<holder::contract::GitHostAccount>::encode(*value.account)
                          : json(nullptr);
  return result;
}
inline holder::contract::DeviceKeyDescriptionRequest codec<
    holder::contract::DeviceKeyDescriptionRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a DeviceKeyDescriptionRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "request" && it.key() != "repository" && it.key() != "account")
      throw std::invalid_argument("DeviceKeyDescriptionRequest has no field " + it.key());
  holder::contract::DeviceKeyDescriptionRequest out;
  if (value.contains("request") && !value.at("request").is_null()) {
    const auto& item = value.at("request");
    out.request = codec<holder::contract::DeviceRequest>::decode(item);
  } else {
    throw std::invalid_argument("request is required and must not be null");
  }
  if (value.contains("repository") && !value.at("repository").is_null()) {
    const auto& item = value.at("repository");
    out.repository = check_text(
        decode_field<std::string>(item, "repository"),
        "repository",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("repository is required and must not be null");
  }
  if (value.contains("account") && !value.at("account").is_null()) {
    const auto& item = value.at("account");
    out.account = codec<holder::contract::GitHostAccount>::decode(item);
  } else if (!value.contains("account")) {
    throw std::invalid_argument("account is required");
  }
  return out;
}

inline json codec<holder::contract::RepositoryDeviceKey>::encode(
    const holder::contract::RepositoryDeviceKey& value
) {
  json result = json::object();
  result["deploy_key_id"] = codec<long long>::encode(value.deploy_key_id);
  result["title"] = codec<std::string>::encode(value.title);
  return result;
}
inline holder::contract::RepositoryDeviceKey codec<holder::contract::RepositoryDeviceKey>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RepositoryDeviceKey object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "deploy_key_id" && it.key() != "title")
      throw std::invalid_argument("RepositoryDeviceKey has no field " + it.key());
  holder::contract::RepositoryDeviceKey out;
  if (value.contains("deploy_key_id") && !value.at("deploy_key_id").is_null()) {
    const auto& item = value.at("deploy_key_id");
    out.deploy_key_id = check_range<long long>(
        decode_field<long long>(item, "deploy_key_id"),
        "deploy_key_id",
        1,
        std::numeric_limits<long long>::max()
    );
  } else {
    throw std::invalid_argument("deploy_key_id is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::RepositoryDeviceKeys>::encode(
    const holder::contract::RepositoryDeviceKeys& value
) {
  json result = json::object();
  result["keys"] = codec<std::vector<holder::contract::RepositoryDeviceKey>>::encode(value.keys);
  return result;
}
inline holder::contract::RepositoryDeviceKeys codec<holder::contract::RepositoryDeviceKeys>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a RepositoryDeviceKeys object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "keys")
      throw std::invalid_argument("RepositoryDeviceKeys has no field " + it.key());
  holder::contract::RepositoryDeviceKeys out;
  if (value.contains("keys") && !value.at("keys").is_null()) {
    const auto& item = value.at("keys");
    out.keys = decode_field<std::vector<holder::contract::RepositoryDeviceKey>>(item, "keys");
  } else {
    throw std::invalid_argument("keys is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::LeftoverDeviceKeySearch>::encode(
    const holder::contract::LeftoverDeviceKeySearch& value
) {
  json result = json::object();
  result["keys"] = codec<std::vector<holder::contract::RepositoryDeviceKey>>::encode(value.keys);
  result["members"] = codec<std::vector<holder::contract::GitHostAccount>>::encode(value.members);
  return result;
}
inline holder::contract::LeftoverDeviceKeySearch codec<
    holder::contract::LeftoverDeviceKeySearch>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a LeftoverDeviceKeySearch object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "keys" && it.key() != "members")
      throw std::invalid_argument("LeftoverDeviceKeySearch has no field " + it.key());
  holder::contract::LeftoverDeviceKeySearch out;
  if (value.contains("keys") && !value.at("keys").is_null()) {
    const auto& item = value.at("keys");
    out.keys = decode_field<std::vector<holder::contract::RepositoryDeviceKey>>(item, "keys");
  } else {
    throw std::invalid_argument("keys is required and must not be null");
  }
  if (value.contains("members") && !value.at("members").is_null()) {
    const auto& item = value.at("members");
    out.members = decode_field<std::vector<holder::contract::GitHostAccount>>(item, "members");
  } else {
    throw std::invalid_argument("members is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictResolution>::encode(
    const holder::contract::ConflictResolution& value
) {
  json result = json::object();
  result["review_token"] = codec<std::string>::encode(value.review_token);
  result["title"] = codec<std::string>::encode(value.title);
  result["content"] = codec<std::string>::encode(value.content);
  return result;
}
inline holder::contract::ConflictResolution codec<holder::contract::ConflictResolution>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictResolution object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "review_token" && it.key() != "title" && it.key() != "content")
      throw std::invalid_argument("ConflictResolution has no field " + it.key());
  holder::contract::ConflictResolution out;
  if (value.contains("review_token") && !value.at("review_token").is_null()) {
    const auto& item = value.at("review_token");
    out.review_token =
        check_text(decode_field<std::string>(item, "review_token"), "review_token", 1, 256);
  } else {
    throw std::invalid_argument("review_token is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  if (value.contains("content") && !value.at("content").is_null()) {
    const auto& item = value.at("content");
    out.content = check_text(
        decode_field<std::string>(item, "content"),
        "content",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("content is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::SeparateConflictCopyRequest>::encode(
    const holder::contract::SeparateConflictCopyRequest& value
) {
  json result = json::object();
  result["review_token"] = codec<std::string>::encode(value.review_token);
  result["title"] = codec<std::string>::encode(value.title);
  return result;
}
inline holder::contract::SeparateConflictCopyRequest codec<
    holder::contract::SeparateConflictCopyRequest>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a SeparateConflictCopyRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "review_token" && it.key() != "title")
      throw std::invalid_argument("SeparateConflictCopyRequest has no field " + it.key());
  holder::contract::SeparateConflictCopyRequest out;
  if (value.contains("review_token") && !value.at("review_token").is_null()) {
    const auto& item = value.at("review_token");
    out.review_token =
        check_text(decode_field<std::string>(item, "review_token"), "review_token", 1, 256);
  } else {
    throw std::invalid_argument("review_token is required and must not be null");
  }
  if (value.contains("title") && !value.at("title").is_null()) {
    const auto& item = value.at("title");
    out.title = check_text(
        decode_field<std::string>(item, "title"),
        "title",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("title is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyLinkTarget>::encode(
    const holder::contract::ConflictCopyLinkTarget& value
) {
  json result = json::object();
  result["target_project_id"] = codec<std::string>::encode(value.target_project_id);
  result["target_type"] = codec<holder::contract::ConflictCopyLinkTargetTargetType>::encode(
      value.target_type
  );
  result["target_id"] = codec<std::string>::encode(value.target_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  return result;
}
inline holder::contract::ConflictCopyLinkTarget codec<
    holder::contract::ConflictCopyLinkTarget>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictCopyLinkTarget object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "target_project_id" && it.key() != "target_type" && it.key() != "target_id" &&
        it.key() != "kind")
      throw std::invalid_argument("ConflictCopyLinkTarget has no field " + it.key());
  holder::contract::ConflictCopyLinkTarget out;
  if (value.contains("target_project_id") && !value.at("target_project_id").is_null()) {
    const auto& item = value.at("target_project_id");
    out.target_project_id = check_text(
        decode_field<std::string>(item, "target_project_id"),
        "target_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_project_id is required and must not be null");
  }
  if (value.contains("target_type") && !value.at("target_type").is_null()) {
    const auto& item = value.at("target_type");
    out.target_type =
        decode_field<holder::contract::ConflictCopyLinkTargetTargetType>(item, "target_type");
  } else {
    throw std::invalid_argument("target_type is required and must not be null");
  }
  if (value.contains("target_id") && !value.at("target_id").is_null()) {
    const auto& item = value.at("target_id");
    out.target_id = check_text(
        decode_field<std::string>(item, "target_id"),
        "target_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("target_id is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyMilestoneChoice>::encode(
    const holder::contract::ConflictCopyMilestoneChoice& value
) {
  json result = json::object();
  result["milestone_id"] = codec<std::string>::encode(value.milestone_id);
  return result;
}
inline holder::contract::ConflictCopyMilestoneChoice codec<
    holder::contract::ConflictCopyMilestoneChoice>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ConflictCopyMilestoneChoice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "milestone_id")
      throw std::invalid_argument("ConflictCopyMilestoneChoice has no field " + it.key());
  holder::contract::ConflictCopyMilestoneChoice out;
  if (value.contains("milestone_id") && !value.at("milestone_id").is_null()) {
    const auto& item = value.at("milestone_id");
    out.milestone_id = check_text(
        decode_field<std::string>(item, "milestone_id"),
        "milestone_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("milestone_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyTagChoice>::encode(
    const holder::contract::ConflictCopyTagChoice& value
) {
  json result = json::object();
  result["tag"] = codec<std::string>::encode(value.tag);
  return result;
}
inline holder::contract::ConflictCopyTagChoice codec<
    holder::contract::ConflictCopyTagChoice>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictCopyTagChoice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "tag")
      throw std::invalid_argument("ConflictCopyTagChoice has no field " + it.key());
  holder::contract::ConflictCopyTagChoice out;
  if (value.contains("tag") && !value.at("tag").is_null()) {
    const auto& item = value.at("tag");
    out.tag = check_text(
        decode_field<std::string>(item, "tag"),
        "tag",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("tag is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyChildChoice>::encode(
    const holder::contract::ConflictCopyChildChoice& value
) {
  json result = json::object();
  result["card_id"] = codec<std::string>::encode(value.card_id);
  return result;
}
inline holder::contract::ConflictCopyChildChoice codec<
    holder::contract::ConflictCopyChildChoice>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a ConflictCopyChildChoice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "card_id")
      throw std::invalid_argument("ConflictCopyChildChoice has no field " + it.key());
  holder::contract::ConflictCopyChildChoice out;
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::ConflictCopyBacklinkSource>::encode(
    const holder::contract::ConflictCopyBacklinkSource& value
) {
  json result = json::object();
  result["source_project_id"] = codec<std::string>::encode(value.source_project_id);
  result["source_id"] = codec<std::string>::encode(value.source_id);
  result["kind"] = codec<std::string>::encode(value.kind);
  return result;
}
inline holder::contract::ConflictCopyBacklinkSource codec<
    holder::contract::ConflictCopyBacklinkSource>::decode(const json& value) {
  if (!value.is_object())
    throw std::invalid_argument("expected a ConflictCopyBacklinkSource object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "source_project_id" && it.key() != "source_id" && it.key() != "kind")
      throw std::invalid_argument("ConflictCopyBacklinkSource has no field " + it.key());
  holder::contract::ConflictCopyBacklinkSource out;
  if (value.contains("source_project_id") && !value.at("source_project_id").is_null()) {
    const auto& item = value.at("source_project_id");
    out.source_project_id = check_text(
        decode_field<std::string>(item, "source_project_id"),
        "source_project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("source_project_id is required and must not be null");
  }
  if (value.contains("source_id") && !value.at("source_id").is_null()) {
    const auto& item = value.at("source_id");
    out.source_id = check_text(
        decode_field<std::string>(item, "source_id"),
        "source_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("source_id is required and must not be null");
  }
  if (value.contains("kind") && !value.at("kind").is_null()) {
    const auto& item = value.at("kind");
    out.kind = check_text(
        decode_field<std::string>(item, "kind"),
        "kind",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("kind is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::TrashConflictCopyRequest>::encode(
    const holder::contract::TrashConflictCopyRequest& value
) {
  json result = json::object();
  result["cleanup_token"] = codec<std::string>::encode(value.cleanup_token);
  if (value.carry_links)
    result["carry_links"] = codec<std::vector<holder::contract::ConflictCopyLinkTarget>>::encode(
        *value.carry_links
    );
  if (value.carry_milestones)
    result["carry_milestones"] =
        codec<std::vector<holder::contract::ConflictCopyMilestoneChoice>>::encode(
            *value.carry_milestones
        );
  if (value.carry_tags)
    result["carry_tags"] = codec<std::vector<holder::contract::ConflictCopyTagChoice>>::encode(
        *value.carry_tags
    );
  if (value.adopt_children)
    result["adopt_children"] =
        codec<std::vector<holder::contract::ConflictCopyChildChoice>>::encode(*value.adopt_children
        );
  if (value.retarget_backlinks)
    result["retarget_backlinks"] =
        codec<std::vector<holder::contract::ConflictCopyBacklinkSource>>::encode(
            *value.retarget_backlinks
        );
  return result;
}
inline holder::contract::TrashConflictCopyRequest codec<
    holder::contract::TrashConflictCopyRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a TrashConflictCopyRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "cleanup_token" && it.key() != "carry_links" &&
        it.key() != "carry_milestones" && it.key() != "carry_tags" &&
        it.key() != "adopt_children" && it.key() != "retarget_backlinks")
      throw std::invalid_argument("TrashConflictCopyRequest has no field " + it.key());
  holder::contract::TrashConflictCopyRequest out;
  if (value.contains("cleanup_token") && !value.at("cleanup_token").is_null()) {
    const auto& item = value.at("cleanup_token");
    out.cleanup_token =
        check_text(decode_field<std::string>(item, "cleanup_token"), "cleanup_token", 1, 256);
  } else {
    throw std::invalid_argument("cleanup_token is required and must not be null");
  }
  if (value.contains("carry_links") && !value.at("carry_links").is_null()) {
    const auto& item = value.at("carry_links");
    out.carry_links =
        decode_field<std::vector<holder::contract::ConflictCopyLinkTarget>>(item, "carry_links");
  } else if (value.contains("carry_links")) {
    throw std::invalid_argument("carry_links must not be null");
  }
  if (value.contains("carry_milestones") && !value.at("carry_milestones").is_null()) {
    const auto& item = value.at("carry_milestones");
    out.carry_milestones = decode_field<std::vector<holder::contract::ConflictCopyMilestoneChoice>>(
        item,
        "carry_milestones"
    );
  } else if (value.contains("carry_milestones")) {
    throw std::invalid_argument("carry_milestones must not be null");
  }
  if (value.contains("carry_tags") && !value.at("carry_tags").is_null()) {
    const auto& item = value.at("carry_tags");
    out.carry_tags =
        decode_field<std::vector<holder::contract::ConflictCopyTagChoice>>(item, "carry_tags");
  } else if (value.contains("carry_tags")) {
    throw std::invalid_argument("carry_tags must not be null");
  }
  if (value.contains("adopt_children") && !value.at("adopt_children").is_null()) {
    const auto& item = value.at("adopt_children");
    out.adopt_children = decode_field<std::vector<holder::contract::ConflictCopyChildChoice>>(
        item,
        "adopt_children"
    );
  } else if (value.contains("adopt_children")) {
    throw std::invalid_argument("adopt_children must not be null");
  }
  if (value.contains("retarget_backlinks") && !value.at("retarget_backlinks").is_null()) {
    const auto& item = value.at("retarget_backlinks");
    out.retarget_backlinks =
        decode_field<std::vector<holder::contract::ConflictCopyBacklinkSource>>(
            item,
            "retarget_backlinks"
        );
  } else if (value.contains("retarget_backlinks")) {
    throw std::invalid_argument("retarget_backlinks must not be null");
  }
  return out;
}

inline json codec<holder::contract::PushOptions>::encode(const holder::contract::PushOptions& value
) {
  json result = json::object();
  if (value.branch) result["branch"] = codec<std::string>::encode(*value.branch);
  result["set_upstream"] = codec<bool>::encode(value.set_upstream);
  return result;
}
inline holder::contract::PushOptions codec<holder::contract::PushOptions>::decode(const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PushOptions object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "branch" && it.key() != "set_upstream")
      throw std::invalid_argument("PushOptions has no field " + it.key());
  holder::contract::PushOptions out;
  if (value.contains("branch") && !value.at("branch").is_null()) {
    const auto& item = value.at("branch");
    out.branch = check_text(
        decode_field<std::string>(item, "branch"),
        "branch",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("branch")) {
    throw std::invalid_argument("branch must not be null");
  }
  if (value.contains("set_upstream") && !value.at("set_upstream").is_null()) {
    const auto& item = value.at("set_upstream");
    out.set_upstream = decode_field<bool>(item, "set_upstream");
  } else if (value.contains("set_upstream")) {
    throw std::invalid_argument("set_upstream must not be null");
  }
  return out;
}

inline json codec<holder::contract::RemoteTest>::encode(const holder::contract::RemoteTest& value) {
  json result = json::object();
  if (value.remote_url) result["remote_url"] = codec<std::string>::encode(*value.remote_url);
  return result;
}
inline holder::contract::RemoteTest codec<holder::contract::RemoteTest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a RemoteTest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "remote_url")
      throw std::invalid_argument("RemoteTest has no field " + it.key());
  holder::contract::RemoteTest out;
  if (value.contains("remote_url") && !value.at("remote_url").is_null()) {
    const auto& item = value.at("remote_url");
    out.remote_url = check_text(
        decode_field<std::string>(item, "remote_url"),
        "remote_url",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (value.contains("remote_url")) {
    throw std::invalid_argument("remote_url must not be null");
  }
  return out;
}

inline json codec<holder::contract::MyIdentityChoice>::encode(
    const holder::contract::MyIdentityChoice& value
) {
  json result = json::object();
  result["expected_identity_id"] = value.expected_identity_id
                                       ? codec<std::string>::encode(*value.expected_identity_id)
                                       : json(nullptr);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  return result;
}
inline holder::contract::MyIdentityChoice codec<holder::contract::MyIdentityChoice>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MyIdentityChoice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "expected_identity_id" && it.key() != "identity_id")
      throw std::invalid_argument("MyIdentityChoice has no field " + it.key());
  holder::contract::MyIdentityChoice out;
  if (value.contains("expected_identity_id") && !value.at("expected_identity_id").is_null()) {
    const auto& item = value.at("expected_identity_id");
    out.expected_identity_id = check_text(
        decode_field<std::string>(item, "expected_identity_id"),
        "expected_identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("expected_identity_id")) {
    throw std::invalid_argument("expected_identity_id is required");
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("identity_id")) {
    throw std::invalid_argument("identity_id is required");
  }
  return out;
}

inline json codec<holder::contract::MyCommitAuthorChoice>::encode(
    const holder::contract::MyCommitAuthorChoice& value
) {
  json result = json::object();
  result["expected_revision"] = value.expected_revision
                                    ? codec<std::string>::encode(*value.expected_revision)
                                    : json(nullptr);
  result["mode"] = codec<holder::contract::MyCommitAuthorChoiceMode>::encode(value.mode);
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  return result;
}
inline holder::contract::MyCommitAuthorChoice codec<holder::contract::MyCommitAuthorChoice>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a MyCommitAuthorChoice object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "expected_revision" && it.key() != "mode" && it.key() != "name" &&
        it.key() != "email")
      throw std::invalid_argument("MyCommitAuthorChoice has no field " + it.key());
  holder::contract::MyCommitAuthorChoice out;
  if (value.contains("expected_revision") && !value.at("expected_revision").is_null()) {
    const auto& item = value.at("expected_revision");
    out.expected_revision = check_text(
        decode_field<std::string>(item, "expected_revision"),
        "expected_revision",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("expected_revision")) {
    throw std::invalid_argument("expected_revision is required");
  }
  if (value.contains("mode") && !value.at("mode").is_null()) {
    const auto& item = value.at("mode");
    out.mode = decode_field<holder::contract::MyCommitAuthorChoiceMode>(item, "mode");
  } else {
    throw std::invalid_argument("mode is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        0,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::PreferredName>::encode(
    const holder::contract::PreferredName& value
) {
  json result = json::object();
  result["expected_claim_id"] = value.expected_claim_id
                                    ? codec<std::string>::encode(*value.expected_claim_id)
                                    : json(nullptr);
  result["claim_id"] = value.claim_id ? codec<std::string>::encode(*value.claim_id) : json(nullptr);
  return result;
}
inline holder::contract::PreferredName codec<holder::contract::PreferredName>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a PreferredName object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "expected_claim_id" && it.key() != "claim_id")
      throw std::invalid_argument("PreferredName has no field " + it.key());
  holder::contract::PreferredName out;
  if (value.contains("expected_claim_id") && !value.at("expected_claim_id").is_null()) {
    const auto& item = value.at("expected_claim_id");
    out.expected_claim_id = check_text(
        decode_field<std::string>(item, "expected_claim_id"),
        "expected_claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("expected_claim_id")) {
    throw std::invalid_argument("expected_claim_id is required");
  }
  if (value.contains("claim_id") && !value.at("claim_id").is_null()) {
    const auto& item = value.at("claim_id");
    out.claim_id = check_text(
        decode_field<std::string>(item, "claim_id"),
        "claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("claim_id")) {
    throw std::invalid_argument("claim_id is required");
  }
  return out;
}

inline json codec<holder::contract::NewClaim>::encode(const holder::contract::NewClaim& value) {
  json result = json::object();
  result["subject"] = codec<holder::contract::ClaimReference>::encode(value.subject);
  result["property"] = codec<std::string>::encode(value.property);
  result["value"] = codec<holder::contract::ClaimValue>::encode(value.value);
  result["validity"] = value.validity
                           ? codec<holder::contract::ClaimValidity>::encode(*value.validity)
                           : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["corrects"] = value.corrects ? codec<std::string>::encode(*value.corrects) : json(nullptr);
  return result;
}
inline holder::contract::NewClaim codec<holder::contract::NewClaim>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewClaim object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "subject" && it.key() != "property" && it.key() != "value" &&
        it.key() != "validity" && it.key() != "asserted_by" && it.key() != "source" &&
        it.key() != "corrects")
      throw std::invalid_argument("NewClaim has no field " + it.key());
  holder::contract::NewClaim out;
  if (value.contains("subject") && !value.at("subject").is_null()) {
    const auto& item = value.at("subject");
    out.subject = codec<holder::contract::ClaimReference>::decode(item);
  } else {
    throw std::invalid_argument("subject is required and must not be null");
  }
  if (value.contains("property") && !value.at("property").is_null()) {
    const auto& item = value.at("property");
    out.property = check_text(
        decode_field<std::string>(item, "property"),
        "property",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("property is required and must not be null");
  }
  if (value.contains("value") && !value.at("value").is_null()) {
    const auto& item = value.at("value");
    out.value = decode_field<holder::contract::ClaimValue>(item, "value");
  } else {
    throw std::invalid_argument("value is required and must not be null");
  }
  if (value.contains("validity") && !value.at("validity").is_null()) {
    const auto& item = value.at("validity");
    out.validity = decode_field<holder::contract::ClaimValidity>(item, "validity");
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  if (value.contains("corrects") && !value.at("corrects").is_null()) {
    const auto& item = value.at("corrects");
    out.corrects = check_text(
        decode_field<std::string>(item, "corrects"),
        "corrects",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::GitAuthorConfirmation>::encode(
    const holder::contract::GitAuthorConfirmation& value
) {
  json result = json::object();
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  result["validity"] = value.validity
                           ? codec<holder::contract::ClaimValidity>::encode(*value.validity)
                           : json(nullptr);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  return result;
}
inline holder::contract::GitAuthorConfirmation codec<
    holder::contract::GitAuthorConfirmation>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitAuthorConfirmation object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "identity_id" && it.key() != "name" && it.key() != "email" &&
        it.key() != "validity" && it.key() != "source" && it.key() != "asserted_by")
      throw std::invalid_argument("GitAuthorConfirmation has no field " + it.key());
  holder::contract::GitAuthorConfirmation out;
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  if (value.contains("validity") && !value.at("validity").is_null()) {
    const auto& item = value.at("validity");
    out.validity = decode_field<holder::contract::ClaimValidity>(item, "validity");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::ReviewedGitAuthor>::encode(
    const holder::contract::ReviewedGitAuthor& value
) {
  json result = json::object();
  result["name"] = codec<std::string>::encode(value.name);
  result["email"] = codec<std::string>::encode(value.email);
  result["expected_claim_ids"] = codec<std::vector<std::string>>::encode(value.expected_claim_ids);
  return result;
}
inline holder::contract::ReviewedGitAuthor codec<holder::contract::ReviewedGitAuthor>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ReviewedGitAuthor object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "name" && it.key() != "email" && it.key() != "expected_claim_ids")
      throw std::invalid_argument("ReviewedGitAuthor has no field " + it.key());
  holder::contract::ReviewedGitAuthor out;
  if (value.contains("name") && !value.at("name").is_null()) {
    const auto& item = value.at("name");
    out.name = check_text(
        decode_field<std::string>(item, "name"),
        "name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("name is required and must not be null");
  }
  if (value.contains("email") && !value.at("email").is_null()) {
    const auto& item = value.at("email");
    out.email = check_text(
        decode_field<std::string>(item, "email"),
        "email",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("email is required and must not be null");
  }
  if (value.contains("expected_claim_ids") && !value.at("expected_claim_ids").is_null()) {
    const auto& item = value.at("expected_claim_ids");
    out.expected_claim_ids = check_text_items(
        decode_field<std::vector<std::string>>(item, "expected_claim_ids"),
        "expected_claim_ids"
    );
  } else {
    throw std::invalid_argument("expected_claim_ids is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::GitAuthorReview>::encode(
    const holder::contract::GitAuthorReview& value
) {
  json result = json::object();
  result["action"] = codec<holder::contract::GitAuthorReviewAction>::encode(value.action);
  result["expected_head_oid"] = codec<std::string>::encode(value.expected_head_oid);
  result["authors"] = codec<std::vector<holder::contract::ReviewedGitAuthor>>::encode(value.authors
  );
  result["previous_claim_id"] = value.previous_claim_id
                                    ? codec<std::string>::encode(*value.previous_claim_id)
                                    : json(nullptr);
  result["identity_id"] = value.identity_id ? codec<std::string>::encode(*value.identity_id)
                                            : json(nullptr);
  result["new_name"] = value.new_name ? codec<std::string>::encode(*value.new_name) : json(nullptr);
  result["validity"] = value.validity
                           ? codec<holder::contract::ClaimValidity>::encode(*value.validity)
                           : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  return result;
}
inline holder::contract::GitAuthorReview codec<holder::contract::GitAuthorReview>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a GitAuthorReview object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "action" && it.key() != "expected_head_oid" && it.key() != "authors" &&
        it.key() != "previous_claim_id" && it.key() != "identity_id" && it.key() != "new_name" &&
        it.key() != "validity" && it.key() != "asserted_by" && it.key() != "source")
      throw std::invalid_argument("GitAuthorReview has no field " + it.key());
  holder::contract::GitAuthorReview out;
  if (value.contains("action") && !value.at("action").is_null()) {
    const auto& item = value.at("action");
    out.action = decode_field<holder::contract::GitAuthorReviewAction>(item, "action");
  } else {
    throw std::invalid_argument("action is required and must not be null");
  }
  if (value.contains("expected_head_oid") && !value.at("expected_head_oid").is_null()) {
    const auto& item = value.at("expected_head_oid");
    out.expected_head_oid = check_text(
        decode_field<std::string>(item, "expected_head_oid"),
        "expected_head_oid",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("expected_head_oid is required and must not be null");
  }
  if (value.contains("authors") && !value.at("authors").is_null()) {
    const auto& item = value.at("authors");
    out.authors = decode_field<std::vector<holder::contract::ReviewedGitAuthor>>(item, "authors");
  } else {
    throw std::invalid_argument("authors is required and must not be null");
  }
  if (value.contains("previous_claim_id") && !value.at("previous_claim_id").is_null()) {
    const auto& item = value.at("previous_claim_id");
    out.previous_claim_id = check_text(
        decode_field<std::string>(item, "previous_claim_id"),
        "previous_claim_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("new_name") && !value.at("new_name").is_null()) {
    const auto& item = value.at("new_name");
    out.new_name = check_text(
        decode_field<std::string>(item, "new_name"),
        "new_name",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("validity") && !value.at("validity").is_null()) {
    const auto& item = value.at("validity");
    out.validity = decode_field<holder::contract::ClaimValidity>(item, "validity");
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  return out;
}

inline json codec<holder::contract::IdentityMatchProposal>::encode(
    const holder::contract::IdentityMatchProposal& value
) {
  json result = json::object();
  result["other_id"] = codec<std::string>::encode(value.other_id);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  return result;
}
inline holder::contract::IdentityMatchProposal codec<
    holder::contract::IdentityMatchProposal>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityMatchProposal object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "other_id" && it.key() != "source" && it.key() != "asserted_by")
      throw std::invalid_argument("IdentityMatchProposal has no field " + it.key());
  holder::contract::IdentityMatchProposal out;
  if (value.contains("other_id") && !value.at("other_id").is_null()) {
    const auto& item = value.at("other_id");
    out.other_id = check_text(
        decode_field<std::string>(item, "other_id"),
        "other_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("other_id is required and must not be null");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::IdentityMatchReview>::encode(
    const holder::contract::IdentityMatchReview& value
) {
  json result = json::object();
  result["decision"] = codec<holder::contract::IdentityMatchReviewDecision>::encode(value.decision);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  return result;
}
inline holder::contract::IdentityMatchReview codec<holder::contract::IdentityMatchReview>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a IdentityMatchReview object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "decision" && it.key() != "source" && it.key() != "asserted_by")
      throw std::invalid_argument("IdentityMatchReview has no field " + it.key());
  holder::contract::IdentityMatchReview out;
  if (value.contains("decision") && !value.at("decision").is_null()) {
    const auto& item = value.at("decision");
    out.decision = decode_field<holder::contract::IdentityMatchReviewDecision>(item, "decision");
  } else {
    throw std::invalid_argument("decision is required and must not be null");
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::ResourceCredit>::encode(
    const holder::contract::ResourceCredit& value
) {
  json result = json::object();
  result["field"] = codec<std::string>::encode(value.field);
  result["index"] = codec<std::int32_t>::encode(value.index);
  result["text"] = codec<std::string>::encode(value.text);
  return result;
}
inline holder::contract::ResourceCredit codec<holder::contract::ResourceCredit>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a ResourceCredit object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "field" && it.key() != "index" && it.key() != "text")
      throw std::invalid_argument("ResourceCredit has no field " + it.key());
  holder::contract::ResourceCredit out;
  if (value.contains("field") && !value.at("field").is_null()) {
    const auto& item = value.at("field");
    out.field = check_text(
        decode_field<std::string>(item, "field"),
        "field",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("field is required and must not be null");
  }
  if (value.contains("index") && !value.at("index").is_null()) {
    const auto& item = value.at("index");
    out.index = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "index"),
        "index",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
  } else {
    throw std::invalid_argument("index is required and must not be null");
  }
  if (value.contains("text") && !value.at("text").is_null()) {
    const auto& item = value.at("text");
    out.text = check_text(
        decode_field<std::string>(item, "text"),
        "text",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("text is required and must not be null");
  }
  return out;
}

inline json codec<holder::contract::NewResourceAttribution>::encode(
    const holder::contract::NewResourceAttribution& value
) {
  json result = json::object();
  result["identity_id"] = codec<std::string>::encode(value.identity_id);
  result["role"] = codec<holder::contract::NewResourceAttributionRole>::encode(value.role);
  result["credit"] = value.credit ? codec<holder::contract::ResourceCredit>::encode(*value.credit)
                                  : json(nullptr);
  result["source"] = value.source ? codec<holder::contract::ClaimReference>::encode(*value.source)
                                  : json(nullptr);
  result["asserted_by"] = value.asserted_by ? codec<std::string>::encode(*value.asserted_by)
                                            : json(nullptr);
  result["replaces"] = value.replaces ? codec<std::string>::encode(*value.replaces) : json(nullptr);
  return result;
}
inline holder::contract::NewResourceAttribution codec<
    holder::contract::NewResourceAttribution>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a NewResourceAttribution object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "identity_id" && it.key() != "role" && it.key() != "credit" &&
        it.key() != "source" && it.key() != "asserted_by" && it.key() != "replaces")
      throw std::invalid_argument("NewResourceAttribution has no field " + it.key());
  holder::contract::NewResourceAttribution out;
  if (value.contains("identity_id") && !value.at("identity_id").is_null()) {
    const auto& item = value.at("identity_id");
    out.identity_id = check_text(
        decode_field<std::string>(item, "identity_id"),
        "identity_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("identity_id is required and must not be null");
  }
  if (value.contains("role") && !value.at("role").is_null()) {
    const auto& item = value.at("role");
    out.role = decode_field<holder::contract::NewResourceAttributionRole>(item, "role");
  } else {
    throw std::invalid_argument("role is required and must not be null");
  }
  if (value.contains("credit") && !value.at("credit").is_null()) {
    const auto& item = value.at("credit");
    out.credit = codec<holder::contract::ResourceCredit>::decode(item);
  }
  if (value.contains("source") && !value.at("source").is_null()) {
    const auto& item = value.at("source");
    out.source = codec<holder::contract::ClaimReference>::decode(item);
  }
  if (value.contains("asserted_by") && !value.at("asserted_by").is_null()) {
    const auto& item = value.at("asserted_by");
    out.asserted_by = check_text(
        decode_field<std::string>(item, "asserted_by"),
        "asserted_by",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  if (value.contains("replaces") && !value.at("replaces").is_null()) {
    const auto& item = value.at("replaces");
    out.replaces = check_text(
        decode_field<std::string>(item, "replaces"),
        "replaces",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  }
  return out;
}

inline json codec<holder::contract::TermStatisticsRequest>::encode(
    const holder::contract::TermStatisticsRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["terms"] = codec<std::vector<std::string>>::encode(value.terms);
  result["budget_ms"] = codec<std::int32_t>::encode(value.budget_ms);
  return result;
}
inline holder::contract::TermStatisticsRequest codec<
    holder::contract::TermStatisticsRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a TermStatisticsRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "language" && it.key() != "terms" &&
        it.key() != "budget_ms")
      throw std::invalid_argument("TermStatisticsRequest has no field " + it.key());
  holder::contract::TermStatisticsRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("terms") && !value.at("terms").is_null()) {
    const auto& item = value.at("terms");
    out.terms = check_text_items(decode_field<std::vector<std::string>>(item, "terms"), "terms");
  } else {
    throw std::invalid_argument("terms is required and must not be null");
  }
  if (value.contains("budget_ms") && !value.at("budget_ms").is_null()) {
    const auto& item = value.at("budget_ms");
    out.budget_ms = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "budget_ms"),
        "budget_ms",
        0,
        2000
    );
  } else if (value.contains("budget_ms")) {
    throw std::invalid_argument("budget_ms must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardKeyphrasesRequest>::encode(
    const holder::contract::CardKeyphrasesRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["limit"] = codec<std::int32_t>::encode(value.limit);
  result["max_words"] = codec<std::int32_t>::encode(value.max_words);
  result["budget_ms"] = codec<std::int32_t>::encode(value.budget_ms);
  return result;
}
inline holder::contract::CardKeyphrasesRequest codec<
    holder::contract::CardKeyphrasesRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardKeyphrasesRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "language" &&
        it.key() != "limit" && it.key() != "max_words" && it.key() != "budget_ms")
      throw std::invalid_argument("CardKeyphrasesRequest has no field " + it.key());
  holder::contract::CardKeyphrasesRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("limit") && !value.at("limit").is_null()) {
    const auto& item = value.at("limit");
    out.limit =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "limit"), "limit", 1, 100);
  } else if (value.contains("limit")) {
    throw std::invalid_argument("limit must not be null");
  }
  if (value.contains("max_words") && !value.at("max_words").is_null()) {
    const auto& item = value.at("max_words");
    out.max_words =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "max_words"), "max_words", 1, 5);
  } else if (value.contains("max_words")) {
    throw std::invalid_argument("max_words must not be null");
  }
  if (value.contains("budget_ms") && !value.at("budget_ms").is_null()) {
    const auto& item = value.at("budget_ms");
    out.budget_ms = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "budget_ms"),
        "budget_ms",
        0,
        2000
    );
  } else if (value.contains("budget_ms")) {
    throw std::invalid_argument("budget_ms must not be null");
  }
  return out;
}

inline json codec<holder::contract::SimilarCardsRequest>::encode(
    const holder::contract::SimilarCardsRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["limit"] = codec<std::int32_t>::encode(value.limit);
  result["budget_ms"] = codec<std::int32_t>::encode(value.budget_ms);
  return result;
}
inline holder::contract::SimilarCardsRequest codec<holder::contract::SimilarCardsRequest>::decode(
    const json& value
) {
  if (!value.is_object()) throw std::invalid_argument("expected a SimilarCardsRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "language" &&
        it.key() != "limit" && it.key() != "budget_ms")
      throw std::invalid_argument("SimilarCardsRequest has no field " + it.key());
  holder::contract::SimilarCardsRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("limit") && !value.at("limit").is_null()) {
    const auto& item = value.at("limit");
    out.limit =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "limit"), "limit", 1, 50);
  } else if (value.contains("limit")) {
    throw std::invalid_argument("limit must not be null");
  }
  if (value.contains("budget_ms") && !value.at("budget_ms").is_null()) {
    const auto& item = value.at("budget_ms");
    out.budget_ms = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "budget_ms"),
        "budget_ms",
        0,
        2000
    );
  } else if (value.contains("budget_ms")) {
    throw std::invalid_argument("budget_ms must not be null");
  }
  return out;
}

inline json codec<holder::contract::CardConnectionsRequest>::encode(
    const holder::contract::CardConnectionsRequest& value
) {
  json result = json::object();
  result["project_id"] = codec<std::string>::encode(value.project_id);
  result["card_id"] = codec<std::string>::encode(value.card_id);
  result["language"] = value.language ? codec<std::string>::encode(*value.language) : json(nullptr);
  result["limit"] = codec<std::int32_t>::encode(value.limit);
  result["budget_ms"] = codec<std::int32_t>::encode(value.budget_ms);
  return result;
}
inline holder::contract::CardConnectionsRequest codec<
    holder::contract::CardConnectionsRequest>::decode(const json& value) {
  if (!value.is_object()) throw std::invalid_argument("expected a CardConnectionsRequest object");
  for (auto it = value.begin(); it != value.end(); ++it)
    if (it.key() != "project_id" && it.key() != "card_id" && it.key() != "language" &&
        it.key() != "limit" && it.key() != "budget_ms")
      throw std::invalid_argument("CardConnectionsRequest has no field " + it.key());
  holder::contract::CardConnectionsRequest out;
  if (value.contains("project_id") && !value.at("project_id").is_null()) {
    const auto& item = value.at("project_id");
    out.project_id = check_text(
        decode_field<std::string>(item, "project_id"),
        "project_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("project_id is required and must not be null");
  }
  if (value.contains("card_id") && !value.at("card_id").is_null()) {
    const auto& item = value.at("card_id");
    out.card_id = check_text(
        decode_field<std::string>(item, "card_id"),
        "card_id",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else {
    throw std::invalid_argument("card_id is required and must not be null");
  }
  if (value.contains("language") && !value.at("language").is_null()) {
    const auto& item = value.at("language");
    out.language = check_text(
        decode_field<std::string>(item, "language"),
        "language",
        1,
        std::numeric_limits<std::size_t>::max()
    );
  } else if (!value.contains("language")) {
    throw std::invalid_argument("language is required");
  }
  if (value.contains("limit") && !value.at("limit").is_null()) {
    const auto& item = value.at("limit");
    out.limit =
        check_range<std::int32_t>(decode_field<std::int32_t>(item, "limit"), "limit", 1, 50);
  } else if (value.contains("limit")) {
    throw std::invalid_argument("limit must not be null");
  }
  if (value.contains("budget_ms") && !value.at("budget_ms").is_null()) {
    const auto& item = value.at("budget_ms");
    out.budget_ms = check_range<std::int32_t>(
        decode_field<std::int32_t>(item, "budget_ms"),
        "budget_ms",
        0,
        2000
    );
  } else if (value.contains("budget_ms")) {
    throw std::invalid_argument("budget_ms must not be null");
  }
  return out;
}

template <typename T> json encode(const T& value) { return codec<T>::encode(value); }
template <typename T> T decode(const json& value) { return codec<T>::decode(value); }
} // namespace contract_json
