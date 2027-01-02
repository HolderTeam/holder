// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The C entry points: argument checks, conversions and error codes.
#include "Contract.h"
#include "holder/holder_api.h"
#include "privacy/ProjectKeyScope.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace contract = holder::contract;

struct holder_arena {
  std::vector<std::unique_ptr<std::byte[]>> blocks;
};

namespace {

template <class T> T* make(holder_arena* arena, std::size_t count = 1) {
  if (count == 0) return nullptr;
  auto block = std::make_unique<std::byte[]>(sizeof(T) * count);
  T* items = reinterpret_cast<T*>(block.get());
  std::uninitialized_value_construct_n(items, count);
  arena->blocks.push_back(std::move(block));
  return items;
}

const char* copy(holder_arena* arena, const std::string& text) {
  char* out = make<char>(arena, text.size() + 1);
  std::memcpy(out, text.data(), text.size());
  return out;
}

template <class C, class T>
const C* copy_value(holder_arena* arena, const std::optional<T>& value) {
  if (!value) return nullptr;
  C* out = make<C>(arena);
  *out = static_cast<C>(*value);
  return out;
}

template <class C, class T, class Convert>
const C* copy_optional(holder_arena* arena, const std::optional<T>& value, Convert convert) {
  if (!value) return nullptr;
  C* out = make<C>(arena);
  *out = convert(*value);
  return out;
}

const char* copy_text(holder_arena* arena, const std::optional<std::string>& value) {
  return value ? copy(arena, *value) : nullptr;
}

holder_string_list copy_strings(holder_arena* arena, const std::vector<std::string>& values) {
  auto* items = make<const char*>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = copy(arena, values[i]);
  return {items, values.size()};
}

struct ArgumentError : std::invalid_argument {
  using std::invalid_argument::invalid_argument;
};

void require(bool ok, const std::string& message) {
  if (!ok) throw ArgumentError(message);
}

// The number of characters in text, or nothing when it is not well-formed UTF-8: no overlong
// forms, surrogates or code points above U+10FFFF.
std::optional<std::size_t> utf8_length(const std::string& text) {
  std::size_t count = 0;
  for (std::size_t i = 0; i < text.size(); ++count) {
    const auto lead = static_cast<unsigned char>(text[i]);
    std::size_t size = 1;
    char32_t point = lead;
    if (lead >= 0xC2 && lead <= 0xDF) {
      size = 2, point = lead & 0x1F;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
      size = 3, point = lead & 0x0F;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
      size = 4, point = lead & 0x07;
    } else if (lead >= 0x80) {
      return std::nullopt;
    }
    if (text.size() - i < size) return std::nullopt;
    for (std::size_t k = 1; k < size; ++k) {
      const auto next = static_cast<unsigned char>(text[i + k]);
      if ((next & 0xC0) != 0x80) return std::nullopt;
      point = (point << 6) | (next & 0x3F);
    }
    if ((size == 3 && (point < 0x800 || (point >= 0xD800 && point <= 0xDFFF))) ||
        (size == 4 && (point < 0x10000 || point > 0x10FFFF)))
      return std::nullopt;
    i += size;
  }
  return count;
}

// Lengths count characters, as the contract does.
std::string text(
    const char* value,
    const char* name,
    std::size_t min_length,
    std::size_t max_length
) {
  require(value != nullptr, std::string(name) + " must not be null");
  std::string out(value);
  const auto length = utf8_length(out);
  require(length.has_value(), std::string(name) + " must be UTF-8");
  require(
      *length >= min_length,
      std::string(name) + (min_length == 1
                               ? " must not be empty"
                               : " must be at least " + std::to_string(min_length) + " characters")
  );
  require(
      *length <= max_length,
      std::string(name) + " must be at most " + std::to_string(max_length) + " characters"
  );
  return out;
}

std::optional<std::string> optional_text(
    const char* value,
    const char* name,
    std::size_t min_length,
    std::size_t max_length
) {
  if (value == nullptr) return std::nullopt;
  return text(value, name, min_length, max_length);
}

std::vector<std::string> strings(
    const holder_string_list& value,
    const char* name,
    std::size_t max_items,
    std::size_t min_length,
    std::size_t max_length
) {
  require(
      value.items != nullptr || value.count == 0,
      std::string(name) + ".items must not be null"
  );
  require(
      value.count <= max_items,
      std::string(name) + " must have at most " + std::to_string(max_items) + " items"
  );
  std::vector<std::string> out;
  out.reserve(value.count);
  for (std::size_t i = 0; i < value.count; ++i)
    out.push_back(text(value.items[i], name, min_length, max_length));
  return out;
}

template <class T> T in_range(T value, const char* name, T minimum, T maximum) {
  require(
      value >= minimum && value <= maximum,
      std::string(name) + " must be from " + std::to_string(minimum) + " to " +
          std::to_string(maximum)
  );
  return value;
}

double finite(double value, const char* name) {
  require(std::isfinite(value), std::string(name) + " must be a finite number");
  return value;
}

template <class Body> int run_guarded(holder_error** out_error, Body&& body) {
  if (out_error != nullptr) *out_error = nullptr;
  // One keyring lookup per project key for the whole call, however many files it encrypts.
  const holder::privacy::ProjectKeyScope project_keys;
  try {
    body();
    return HOLDER_OK;
  } catch (const ArgumentError& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, e.what());
  } catch (const contract::InvalidArgument& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_INVALID_ARGUMENT, e.what());
  } catch (const contract::NotFound& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_NOT_FOUND, e.what());
  } catch (const contract::Conflict& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_CONFLICT, e.what());
  } catch (const contract::AccessDenied& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_ACCESS_DENIED, e.what());
  } catch (const contract::KeyringUnavailable& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_KEYRING_UNAVAILABLE, e.what());
  } catch (const contract::KeyMissing& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_KEY_MISSING, e.what());
  } catch (const contract::DataCorrupted& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_DATA_CORRUPTED, e.what());
  } catch (const contract::RepositoryLocked& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_REPOSITORY_LOCKED, e.what());
  } catch (const contract::InvalidMove& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_INVALID_MOVE, e.what());
  } catch (const contract::HierarchyInvalid& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_HIERARCHY_INVALID, e.what());
  } catch (const contract::HistoryUnavailable& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_HISTORY_UNAVAILABLE, e.what());
  } catch (const contract::HistoryKeyUnavailable& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, e.what());
  } catch (const contract::RevisionAmbiguous& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_REVISION_AMBIGUOUS, e.what());
  } catch (const contract::HistoryResponseTooLarge& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE, e.what());
  } catch (const contract::RebuildFailed& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_REBUILD_FAILED, e.what());
  } catch (const contract::RecoveryTokenFromAnotherVersion& e) {
    return contract::detail::fail(
        out_error,
        HOLDER_ERROR_RECOVERY_TOKEN_FROM_ANOTHER_VERSION,
        e.what()
    );
  } catch (const contract::RecoveryTokenInvalid& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_RECOVERY_TOKEN_INVALID, e.what());
  } catch (const contract::NotTrashed& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_NOT_TRASHED, e.what());
  } catch (const std::bad_alloc&) {
    return contract::detail::fail(out_error, HOLDER_ERROR_ALLOCATION, "allocation failed");
  } catch (const std::exception& e) {
    return contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, e.what());
  } catch (...) {
    return contract::detail::fail(out_error, HOLDER_ERROR_RUNTIME, "unknown failure");
  }
}

// Runs body as guarded does, for an operation that writes its result into an arena.
template <class Body> int guarded(holder_arena* arena, holder_error** out_error, Body&& body) {
  if (arena == nullptr) {
    if (out_error != nullptr) *out_error = nullptr;
    return contract::detail::fail(
        out_error,
        HOLDER_ERROR_INVALID_ARGUMENT,
        "arena must not be null"
    );
  }
  return run_guarded(out_error, std::forward<Body>(body));
}

// A partial update's text field: kept, set to its value, or cleared.
contract::Change<std::string> changed_text(
    const holder_string_change& value,
    const char* name,
    std::size_t min_length,
    std::size_t max_length
) {
  switch (value.change) {
  case HOLDER_KEEP:
    return std::nullopt;
  case HOLDER_SET:
    return text(value.value, (std::string(name) + ".value").c_str(), min_length, max_length);
  case HOLDER_CLEAR:
    return std::optional<std::string>{};
  default:
    throw ArgumentError(std::string(name) + ".change is not a holder_change value");
  }
}

holder_location_configuration to_c_location_configuration(
    holder_arena* arena,
    const std::map<std::string, std::string>& value
) {
  auto* items = make<holder_location_configuration_entry>(arena, value.size());
  std::size_t i = 0;
  for (const auto& [key, text] : value)
    items[i++] = {copy(arena, key), copy(arena, text)};
  return {items, value.size()};
}

std::map<std::string, std::string> from_c_location_configuration(
    const holder_location_configuration& value,
    const char* name
) {
  require(
      value.items != nullptr || value.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::map<std::string, std::string> out;
  for (std::size_t i = 0; i < value.count; ++i) {
    const auto& entry = value.items[i];
    auto key = text(entry.key, (std::string(name) + " key").c_str(), 0, SIZE_MAX);
    auto value_text = text(entry.values, (std::string(name) + "." + key).c_str(), 0, SIZE_MAX);
    require(
        out.emplace(std::move(key), std::move(value_text)).second,
        std::string(name) + " repeats a key"
    );
  }
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

holder_resource_metadata to_c_resource_metadata(
    holder_arena* arena,
    const std::map<std::string, std::vector<std::string>>& value
) {
  auto* items = make<holder_resource_metadata_entry>(arena, value.size());
  std::size_t i = 0;
  for (const auto& [key, values] : value)
    items[i++] = {copy(arena, key), copy_strings(arena, values)};
  return {items, value.size()};
}

std::map<std::string, std::vector<std::string>> from_c_resource_metadata(
    const holder_resource_metadata& value,
    const char* name
) {
  require(
      value.items != nullptr || value.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::map<std::string, std::vector<std::string>> out;
  for (std::size_t i = 0; i < value.count; ++i) {
    const auto& entry = value.items[i];
    auto key = text(entry.key, (std::string(name) + " key").c_str(), 0, SIZE_MAX);
    const auto& list = entry.values;
    require(
        list.items != nullptr || list.count == 0,
        std::string(name) + "." + key + ".items must not be null"
    );
    std::vector<std::string> values;
    for (std::size_t k = 0; k < list.count; ++k)
      values.push_back(text(list.items[k], (std::string(name) + "." + key).c_str(), 0, SIZE_MAX));
    require(
        out.emplace(std::move(key), std::move(values)).second,
        std::string(name) + " repeats a key"
    );
  }
  return out;
}

holder_plan_status to_c_enum(contract::PlanStatus value) {
  switch (value) {
  case contract::PlanStatus::Found:
    return HOLDER_PLAN_STATUS_FOUND;
  case contract::PlanStatus::Unreachable:
    return HOLDER_PLAN_STATUS_UNREACHABLE;
  case contract::PlanStatus::BudgetExhausted:
    return HOLDER_PLAN_STATUS_BUDGET_EXHAUSTED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::PlanStatus value");
  // LCOV_EXCL_STOP
}

holder_token_kind to_c_enum(contract::TokenKind value) {
  switch (value) {
  case contract::TokenKind::Word:
    return HOLDER_TOKEN_KIND_WORD;
  case contract::TokenKind::Number:
    return HOLDER_TOKEN_KIND_NUMBER;
  case contract::TokenKind::Punctuation:
    return HOLDER_TOKEN_KIND_PUNCTUATION;
  case contract::TokenKind::Symbol:
    return HOLDER_TOKEN_KIND_SYMBOL;
  case contract::TokenKind::Emoji:
    return HOLDER_TOKEN_KIND_EMOJI;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::TokenKind value");
  // LCOV_EXCL_STOP
}

holder_tokenization_scheme to_c_enum(contract::TokenizationScheme value) {
  switch (value) {
  case contract::TokenizationScheme::Index:
    return HOLDER_TOKENIZATION_SCHEME_INDEX;
  case contract::TokenizationScheme::Segments:
    return HOLDER_TOKENIZATION_SCHEME_SEGMENTS;
  case contract::TokenizationScheme::Stems:
    return HOLDER_TOKENIZATION_SCHEME_STEMS;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::TokenizationScheme value");
  // LCOV_EXCL_STOP
}

holder_project_storage_location_provider to_c_enum(contract::ProjectStorageLocationProvider value) {
  switch (value) {
  case contract::ProjectStorageLocationProvider::LocalDirectory:
    return HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY;
  case contract::ProjectStorageLocationProvider::S3Compatible:
    return HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_S3_COMPATIBLE;
  case contract::ProjectStorageLocationProvider::GoogleDrive:
    return HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_GOOGLE_DRIVE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ProjectStorageLocationProvider value");
  // LCOV_EXCL_STOP
}

holder_card_breadcrumb_kind to_c_enum(contract::CardBreadcrumbKind value) {
  switch (value) {
  case contract::CardBreadcrumbKind::Project:
    return HOLDER_CARD_BREADCRUMB_KIND_PROJECT;
  case contract::CardBreadcrumbKind::Card:
    return HOLDER_CARD_BREADCRUMB_KIND_CARD;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::CardBreadcrumbKind value");
  // LCOV_EXCL_STOP
}

holder_card_reference_resolve_data_status to_c_enum(contract::CardReferenceResolveDataStatus value
) {
  switch (value) {
  case contract::CardReferenceResolveDataStatus::Resolved:
    return HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_RESOLVED;
  case contract::CardReferenceResolveDataStatus::Ambiguous:
    return HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_AMBIGUOUS;
  case contract::CardReferenceResolveDataStatus::NotFound:
    return HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_NOT_FOUND;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::CardReferenceResolveDataStatus value");
  // LCOV_EXCL_STOP
}

holder_link_source_type to_c_enum(contract::LinkSourceType value) {
  switch (value) {
  case contract::LinkSourceType::Card:
    return HOLDER_LINK_SOURCE_TYPE_CARD;
  case contract::LinkSourceType::AiMessage:
    return HOLDER_LINK_SOURCE_TYPE_AI_MESSAGE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::LinkSourceType value");
  // LCOV_EXCL_STOP
}

holder_link_target_type to_c_enum(contract::LinkTargetType value) {
  switch (value) {
  case contract::LinkTargetType::Card:
    return HOLDER_LINK_TARGET_TYPE_CARD;
  case contract::LinkTargetType::AiMessage:
    return HOLDER_LINK_TARGET_TYPE_AI_MESSAGE;
  case contract::LinkTargetType::AiThread:
    return HOLDER_LINK_TARGET_TYPE_AI_THREAD;
  case contract::LinkTargetType::Resource:
    return HOLDER_LINK_TARGET_TYPE_RESOURCE;
  case contract::LinkTargetType::Identity:
    return HOLDER_LINK_TARGET_TYPE_IDENTITY;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::LinkTargetType value");
  // LCOV_EXCL_STOP
}

holder_milestone_person_role to_c_enum(contract::MilestonePersonRole value) {
  switch (value) {
  case contract::MilestonePersonRole::Participant:
    return HOLDER_MILESTONE_PERSON_ROLE_PARTICIPANT;
  case contract::MilestonePersonRole::Responsible:
    return HOLDER_MILESTONE_PERSON_ROLE_RESPONSIBLE;
  case contract::MilestonePersonRole::PromisedTo:
    return HOLDER_MILESTONE_PERSON_ROLE_PROMISED_TO;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::MilestonePersonRole value");
  // LCOV_EXCL_STOP
}

holder_milestone_resolution_outcome to_c_enum(contract::MilestoneResolutionOutcome value) {
  switch (value) {
  case contract::MilestoneResolutionOutcome::Outstanding:
    return HOLDER_MILESTONE_RESOLUTION_OUTCOME_OUTSTANDING;
  case contract::MilestoneResolutionOutcome::Completed:
    return HOLDER_MILESTONE_RESOLUTION_OUTCOME_COMPLETED;
  case contract::MilestoneResolutionOutcome::Cancelled:
    return HOLDER_MILESTONE_RESOLUTION_OUTCOME_CANCELLED;
  case contract::MilestoneResolutionOutcome::Skipped:
    return HOLDER_MILESTONE_RESOLUTION_OUTCOME_SKIPPED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::MilestoneResolutionOutcome value");
  // LCOV_EXCL_STOP
}

holder_asset_placement_encoding to_c_enum(contract::AssetPlacementEncoding value) {
  switch (value) {
  case contract::AssetPlacementEncoding::Plain:
    return HOLDER_ASSET_PLACEMENT_ENCODING_PLAIN;
  case contract::AssetPlacementEncoding::HolderAssetV1:
    return HOLDER_ASSET_PLACEMENT_ENCODING_HOLDER_ASSET_V1;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::AssetPlacementEncoding value");
  // LCOV_EXCL_STOP
}

holder_project_privacy_mode to_c_enum(contract::ProjectPrivacyMode value) {
  switch (value) {
  case contract::ProjectPrivacyMode::EncryptedGit:
    return HOLDER_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT;
  case contract::ProjectPrivacyMode::Plain:
    return HOLDER_PROJECT_PRIVACY_MODE_PLAIN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ProjectPrivacyMode value");
  // LCOV_EXCL_STOP
}

holder_missing_project_reason to_c_enum(contract::MissingProjectReason value) {
  switch (value) {
  case contract::MissingProjectReason::RemovedHere:
    return HOLDER_MISSING_PROJECT_REASON_REMOVED_HERE;
  case contract::MissingProjectReason::NeverSynced:
    return HOLDER_MISSING_PROJECT_REASON_NEVER_SYNCED;
  case contract::MissingProjectReason::NotFetched:
    return HOLDER_MISSING_PROJECT_REASON_NOT_FETCHED;
  case contract::MissingProjectReason::CannotOpen:
    return HOLDER_MISSING_PROJECT_REASON_CANNOT_OPEN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::MissingProjectReason value");
  // LCOV_EXCL_STOP
}

holder_project_encryption_check_privacy_mode to_c_enum(
    contract::ProjectEncryptionCheckPrivacyMode value
) {
  switch (value) {
  case contract::ProjectEncryptionCheckPrivacyMode::EncryptedGit:
    return HOLDER_PROJECT_ENCRYPTION_CHECK_PRIVACY_MODE_ENCRYPTED_GIT;
  case contract::ProjectEncryptionCheckPrivacyMode::Plain:
    return HOLDER_PROJECT_ENCRYPTION_CHECK_PRIVACY_MODE_PLAIN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ProjectEncryptionCheckPrivacyMode value");
  // LCOV_EXCL_STOP
}

holder_recovery_snapshot_link_target_type to_c_enum(contract::RecoverySnapshotLinkTargetType value
) {
  switch (value) {
  case contract::RecoverySnapshotLinkTargetType::Card:
    return HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_CARD;
  case contract::RecoverySnapshotLinkTargetType::AiMessage:
    return HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_MESSAGE;
  case contract::RecoverySnapshotLinkTargetType::AiThread:
    return HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_THREAD;
  case contract::RecoverySnapshotLinkTargetType::Resource:
    return HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_RESOURCE;
  case contract::RecoverySnapshotLinkTargetType::Identity:
    return HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_IDENTITY;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RecoverySnapshotLinkTargetType value");
  // LCOV_EXCL_STOP
}

holder_recovery_snapshot_placement_encoding to_c_enum(
    contract::RecoverySnapshotPlacementEncoding value
) {
  switch (value) {
  case contract::RecoverySnapshotPlacementEncoding::Plain:
    return HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_PLAIN;
  case contract::RecoverySnapshotPlacementEncoding::HolderAssetV1:
    return HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_HOLDER_ASSET_V1;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RecoverySnapshotPlacementEncoding value");
  // LCOV_EXCL_STOP
}

holder_recovery_snapshot_location_provider to_c_enum(
    contract::RecoverySnapshotLocationProvider value
) {
  switch (value) {
  case contract::RecoverySnapshotLocationProvider::LocalDirectory:
    return HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_LOCAL_DIRECTORY;
  case contract::RecoverySnapshotLocationProvider::S3Compatible:
    return HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_S3_COMPATIBLE;
  case contract::RecoverySnapshotLocationProvider::GoogleDrive:
    return HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_GOOGLE_DRIVE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RecoverySnapshotLocationProvider value");
  // LCOV_EXCL_STOP
}

holder_recovery_snapshot_card_privacy_mode to_c_enum(contract::RecoverySnapshotCardPrivacyMode value
) {
  switch (value) {
  case contract::RecoverySnapshotCardPrivacyMode::EncryptedGit:
    return HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_ENCRYPTED_GIT;
  case contract::RecoverySnapshotCardPrivacyMode::Plain:
    return HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_PLAIN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RecoverySnapshotCardPrivacyMode value");
  // LCOV_EXCL_STOP
}

holder_recovery_token_global_import_result_pull_status to_c_enum(
    contract::RecoveryTokenGlobalImportResultPullStatus value
) {
  switch (value) {
  case contract::RecoveryTokenGlobalImportResultPullStatus::NotAttempted:
    return HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_NOT_ATTEMPTED;
  case contract::RecoveryTokenGlobalImportResultPullStatus::Succeeded:
    return HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED;
  case contract::RecoveryTokenGlobalImportResultPullStatus::Failed:
    return HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RecoveryTokenGlobalImportResultPullStatus value");
  // LCOV_EXCL_STOP
}

holder_holder_message_summary_type to_c_enum(contract::HolderMessageSummaryType value) {
  switch (value) {
  case contract::HolderMessageSummaryType::RecoveryKey:
    return HOLDER_HOLDER_MESSAGE_SUMMARY_TYPE_RECOVERY_KEY;
  case contract::HolderMessageSummaryType::DeviceRequest:
    return HOLDER_HOLDER_MESSAGE_SUMMARY_TYPE_DEVICE_REQUEST;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::HolderMessageSummaryType value");
  // LCOV_EXCL_STOP
}

holder_device_request_reading_status to_c_enum(contract::DeviceRequestReadingStatus value) {
  switch (value) {
  case contract::DeviceRequestReadingStatus::Found:
    return HOLDER_DEVICE_REQUEST_READING_STATUS_FOUND;
  case contract::DeviceRequestReadingStatus::NoKey:
    return HOLDER_DEVICE_REQUEST_READING_STATUS_NO_KEY;
  case contract::DeviceRequestReadingStatus::Ambiguous:
    return HOLDER_DEVICE_REQUEST_READING_STATUS_AMBIGUOUS;
  case contract::DeviceRequestReadingStatus::Incomplete:
    return HOLDER_DEVICE_REQUEST_READING_STATUS_INCOMPLETE;
  case contract::DeviceRequestReadingStatus::InvalidDetails:
    return HOLDER_DEVICE_REQUEST_READING_STATUS_INVALID_DETAILS;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::DeviceRequestReadingStatus value");
  // LCOV_EXCL_STOP
}

holder_device_request_verdict_decision to_c_enum(contract::DeviceRequestVerdictDecision value) {
  switch (value) {
  case contract::DeviceRequestVerdictDecision::Approve:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_APPROVE;
  case contract::DeviceRequestVerdictDecision::Unreadable:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_UNREADABLE;
  case contract::DeviceRequestVerdictDecision::Changed:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_CHANGED;
  case contract::DeviceRequestVerdictDecision::Edited:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_EDITED;
  case contract::DeviceRequestVerdictDecision::NotAllowed:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_NOT_ALLOWED;
  case contract::DeviceRequestVerdictDecision::Unconfirmed:
    return HOLDER_DEVICE_REQUEST_VERDICT_DECISION_UNCONFIRMED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::DeviceRequestVerdictDecision value");
  // LCOV_EXCL_STOP
}

holder_pull_clash_kind to_c_enum(contract::PullClashKind value) {
  switch (value) {
  case contract::PullClashKind::Card:
    return HOLDER_PULL_CLASH_KIND_CARD;
  case contract::PullClashKind::Resource:
    return HOLDER_PULL_CLASH_KIND_RESOURCE;
  case contract::PullClashKind::Location:
    return HOLDER_PULL_CLASH_KIND_LOCATION;
  case contract::PullClashKind::AiData:
    return HOLDER_PULL_CLASH_KIND_AI_DATA;
  case contract::PullClashKind::ProjectSettings:
    return HOLDER_PULL_CLASH_KIND_PROJECT_SETTINGS;
  case contract::PullClashKind::Unknown:
    return HOLDER_PULL_CLASH_KIND_UNKNOWN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::PullClashKind value");
  // LCOV_EXCL_STOP
}

holder_pull_clash_kept to_c_enum(contract::PullClashKept value) {
  switch (value) {
  case contract::PullClashKept::ThisDevice:
    return HOLDER_PULL_CLASH_KEPT_THIS_DEVICE;
  case contract::PullClashKept::AnotherDevice:
    return HOLDER_PULL_CLASH_KEPT_ANOTHER_DEVICE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::PullClashKept value");
  // LCOV_EXCL_STOP
}

holder_conflict_comparison_original_edited_on to_c_enum(
    contract::ConflictComparisonOriginalEditedOn value
) {
  switch (value) {
  case contract::ConflictComparisonOriginalEditedOn::ThisDevice:
    return HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_THIS_DEVICE;
  case contract::ConflictComparisonOriginalEditedOn::AnotherDevice:
    return HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_ANOTHER_DEVICE;
  case contract::ConflictComparisonOriginalEditedOn::Unknown:
    return HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_UNKNOWN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ConflictComparisonOriginalEditedOn value");
  // LCOV_EXCL_STOP
}

holder_conflict_comparison_copy_edited_on to_c_enum(contract::ConflictComparisonCopyEditedOn value
) {
  switch (value) {
  case contract::ConflictComparisonCopyEditedOn::ThisDevice:
    return HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_THIS_DEVICE;
  case contract::ConflictComparisonCopyEditedOn::AnotherDevice:
    return HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_ANOTHER_DEVICE;
  case contract::ConflictComparisonCopyEditedOn::Unknown:
    return HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_UNKNOWN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ConflictComparisonCopyEditedOn value");
  // LCOV_EXCL_STOP
}

holder_pull_phase_status to_c_enum(contract::PullPhaseStatus value) {
  switch (value) {
  case contract::PullPhaseStatus::NotAttempted:
    return HOLDER_PULL_PHASE_STATUS_NOT_ATTEMPTED;
  case contract::PullPhaseStatus::Succeeded:
    return HOLDER_PULL_PHASE_STATUS_SUCCEEDED;
  case contract::PullPhaseStatus::RemoteUnset:
    return HOLDER_PULL_PHASE_STATUS_REMOTE_UNSET;
  case contract::PullPhaseStatus::Failed:
    return HOLDER_PULL_PHASE_STATUS_FAILED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::PullPhaseStatus value");
  // LCOV_EXCL_STOP
}

holder_push_phase_status to_c_enum(contract::PushPhaseStatus value) {
  switch (value) {
  case contract::PushPhaseStatus::NotAttempted:
    return HOLDER_PUSH_PHASE_STATUS_NOT_ATTEMPTED;
  case contract::PushPhaseStatus::Pushed:
    return HOLDER_PUSH_PHASE_STATUS_PUSHED;
  case contract::PushPhaseStatus::UpToDate:
    return HOLDER_PUSH_PHASE_STATUS_UP_TO_DATE;
  case contract::PushPhaseStatus::AuthFailed:
    return HOLDER_PUSH_PHASE_STATUS_AUTH_FAILED;
  case contract::PushPhaseStatus::NotFound:
    return HOLDER_PUSH_PHASE_STATUS_NOT_FOUND;
  case contract::PushPhaseStatus::NetworkError:
    return HOLDER_PUSH_PHASE_STATUS_NETWORK_ERROR;
  case contract::PushPhaseStatus::NonFastForward:
    return HOLDER_PUSH_PHASE_STATUS_NON_FAST_FORWARD;
  case contract::PushPhaseStatus::RemoteUnset:
    return HOLDER_PUSH_PHASE_STATUS_REMOTE_UNSET;
  case contract::PushPhaseStatus::UnknownError:
    return HOLDER_PUSH_PHASE_STATUS_UNKNOWN_ERROR;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::PushPhaseStatus value");
  // LCOV_EXCL_STOP
}

holder_sync_result_status to_c_enum(contract::SyncResultStatus value) {
  switch (value) {
  case contract::SyncResultStatus::Succeeded:
    return HOLDER_SYNC_RESULT_STATUS_SUCCEEDED;
  case contract::SyncResultStatus::Failed:
    return HOLDER_SYNC_RESULT_STATUS_FAILED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::SyncResultStatus value");
  // LCOV_EXCL_STOP
}

holder_remote_test_result_status to_c_enum(contract::RemoteTestResultStatus value) {
  switch (value) {
  case contract::RemoteTestResultStatus::Reachable:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_REACHABLE;
  case contract::RemoteTestResultStatus::AuthFailed:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_AUTH_FAILED;
  case contract::RemoteTestResultStatus::NotFound:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_NOT_FOUND;
  case contract::RemoteTestResultStatus::NetworkError:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_NETWORK_ERROR;
  case contract::RemoteTestResultStatus::InvalidRemoteUrl:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_INVALID_REMOTE_URL;
  case contract::RemoteTestResultStatus::RemoteUnset:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_REMOTE_UNSET;
  case contract::RemoteTestResultStatus::UnknownError:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_UNKNOWN_ERROR;
  case contract::RemoteTestResultStatus::UnknownServer:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_UNKNOWN_SERVER;
  case contract::RemoteTestResultStatus::ServerChanged:
    return HOLDER_REMOTE_TEST_RESULT_STATUS_SERVER_CHANGED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::RemoteTestResultStatus value");
  // LCOV_EXCL_STOP
}

holder_history_attribution_state to_c_enum(contract::HistoryAttributionState value) {
  switch (value) {
  case contract::HistoryAttributionState::Resolved:
    return HOLDER_HISTORY_ATTRIBUTION_STATE_RESOLVED;
  case contract::HistoryAttributionState::Ambiguous:
    return HOLDER_HISTORY_ATTRIBUTION_STATE_AMBIGUOUS;
  case contract::HistoryAttributionState::Unknown:
    return HOLDER_HISTORY_ATTRIBUTION_STATE_UNKNOWN;
  case contract::HistoryAttributionState::Mixed:
    return HOLDER_HISTORY_ATTRIBUTION_STATE_MIXED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::HistoryAttributionState value");
  // LCOV_EXCL_STOP
}

holder_history_affected_object_kind to_c_enum(contract::HistoryAffectedObjectKind value) {
  switch (value) {
  case contract::HistoryAffectedObjectKind::Card:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_CARD;
  case contract::HistoryAffectedObjectKind::Resource:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_RESOURCE;
  case contract::HistoryAffectedObjectKind::Location:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_LOCATION;
  case contract::HistoryAffectedObjectKind::AiData:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_AI_DATA;
  case contract::HistoryAffectedObjectKind::ProjectSettings:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_PROJECT_SETTINGS;
  case contract::HistoryAffectedObjectKind::Unknown:
    return HOLDER_HISTORY_AFFECTED_OBJECT_KIND_UNKNOWN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::HistoryAffectedObjectKind value");
  // LCOV_EXCL_STOP
}

holder_my_commit_author_mode to_c_enum(contract::MyCommitAuthorMode value) {
  switch (value) {
  case contract::MyCommitAuthorMode::Automatic:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_AUTOMATIC;
  case contract::MyCommitAuthorMode::Anonymous:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_ANONYMOUS;
  case contract::MyCommitAuthorMode::Git:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_GIT;
  case contract::MyCommitAuthorMode::Github:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_GITHUB;
  case contract::MyCommitAuthorMode::Custom:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_CUSTOM;
  case contract::MyCommitAuthorMode::Pseudonym:
    return HOLDER_MY_COMMIT_AUTHOR_MODE_PSEUDONYM;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::MyCommitAuthorMode value");
  // LCOV_EXCL_STOP
}

holder_my_commit_author_source to_c_enum(contract::MyCommitAuthorSource value) {
  switch (value) {
  case contract::MyCommitAuthorSource::Host:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_HOST;
  case contract::MyCommitAuthorSource::Git:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_GIT;
  case contract::MyCommitAuthorSource::Github:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_GITHUB;
  case contract::MyCommitAuthorSource::Custom:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_CUSTOM;
  case contract::MyCommitAuthorSource::Pseudonym:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_PSEUDONYM;
  case contract::MyCommitAuthorSource::Anonymous:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_ANONYMOUS;
  case contract::MyCommitAuthorSource::Unavailable:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_UNAVAILABLE;
  case contract::MyCommitAuthorSource::Invalid:
    return HOLDER_MY_COMMIT_AUTHOR_SOURCE_INVALID;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::MyCommitAuthorSource value");
  // LCOV_EXCL_STOP
}

holder_claim_reference_object_type to_c_enum(contract::ClaimReferenceObjectType value) {
  switch (value) {
  case contract::ClaimReferenceObjectType::Identity:
    return HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_IDENTITY;
  case contract::ClaimReferenceObjectType::Card:
    return HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CARD;
  case contract::ClaimReferenceObjectType::Resource:
    return HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_RESOURCE;
  case contract::ClaimReferenceObjectType::Claim:
    return HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CLAIM;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimReferenceObjectType value");
  // LCOV_EXCL_STOP
}

holder_claim_text_kind to_c_enum(contract::ClaimTextKind value) {
  switch (value) {
  case contract::ClaimTextKind::Text:
    return HOLDER_CLAIM_TEXT_KIND_TEXT;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimTextKind value");
  // LCOV_EXCL_STOP
}

holder_claim_account_kind to_c_enum(contract::ClaimAccountKind value) {
  switch (value) {
  case contract::ClaimAccountKind::Account:
    return HOLDER_CLAIM_ACCOUNT_KIND_ACCOUNT;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimAccountKind value");
  // LCOV_EXCL_STOP
}

holder_claim_account_identifier_type to_c_enum(contract::ClaimAccountIdentifierType value) {
  switch (value) {
  case contract::ClaimAccountIdentifierType::Id:
    return HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_ID;
  case contract::ClaimAccountIdentifierType::Login:
    return HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_LOGIN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimAccountIdentifierType value");
  // LCOV_EXCL_STOP
}

holder_claim_relationship_kind to_c_enum(contract::ClaimRelationshipKind value) {
  switch (value) {
  case contract::ClaimRelationshipKind::Reference:
    return HOLDER_CLAIM_RELATIONSHIP_KIND_REFERENCE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimRelationshipKind value");
  // LCOV_EXCL_STOP
}

holder_claim_from_kind to_c_enum(contract::ClaimFromKind value) {
  switch (value) {
  case contract::ClaimFromKind::From:
    return HOLDER_CLAIM_FROM_KIND_FROM;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimFromKind value");
  // LCOV_EXCL_STOP
}

holder_claim_until_kind to_c_enum(contract::ClaimUntilKind value) {
  switch (value) {
  case contract::ClaimUntilKind::Until:
    return HOLDER_CLAIM_UNTIL_KIND_UNTIL;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::ClaimUntilKind value");
  // LCOV_EXCL_STOP
}

holder_git_contributor_state to_c_enum(contract::GitContributorState value) {
  switch (value) {
  case contract::GitContributorState::Resolved:
    return HOLDER_GIT_CONTRIBUTOR_STATE_RESOLVED;
  case contract::GitContributorState::Ambiguous:
    return HOLDER_GIT_CONTRIBUTOR_STATE_AMBIGUOUS;
  case contract::GitContributorState::Unknown:
    return HOLDER_GIT_CONTRIBUTOR_STATE_UNKNOWN;
  case contract::GitContributorState::Fallback:
    return HOLDER_GIT_CONTRIBUTOR_STATE_FALLBACK;
  case contract::GitContributorState::Invalid:
    return HOLDER_GIT_CONTRIBUTOR_STATE_INVALID;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::GitContributorState value");
  // LCOV_EXCL_STOP
}

holder_git_author_resolution_state to_c_enum(contract::GitAuthorResolutionState value) {
  switch (value) {
  case contract::GitAuthorResolutionState::Resolved:
    return HOLDER_GIT_AUTHOR_RESOLUTION_STATE_RESOLVED;
  case contract::GitAuthorResolutionState::Ambiguous:
    return HOLDER_GIT_AUTHOR_RESOLUTION_STATE_AMBIGUOUS;
  case contract::GitAuthorResolutionState::Unknown:
    return HOLDER_GIT_AUTHOR_RESOLUTION_STATE_UNKNOWN;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::GitAuthorResolutionState value");
  // LCOV_EXCL_STOP
}

holder_git_author_resolution_reason to_c_enum(contract::GitAuthorResolutionReason value) {
  switch (value) {
  case contract::GitAuthorResolutionReason::ExactAuthor:
    return HOLDER_GIT_AUTHOR_RESOLUTION_REASON_EXACT_AUTHOR;
  case contract::GitAuthorResolutionReason::CompetingIdentities:
    return HOLDER_GIT_AUTHOR_RESOLUTION_REASON_COMPETING_IDENTITIES;
  case contract::GitAuthorResolutionReason::NoMatchingClaim:
    return HOLDER_GIT_AUTHOR_RESOLUTION_REASON_NO_MATCHING_CLAIM;
  case contract::GitAuthorResolutionReason::HolderFallback:
    return HOLDER_GIT_AUTHOR_RESOLUTION_REASON_HOLDER_FALLBACK;
  case contract::GitAuthorResolutionReason::InvalidAuthor:
    return HOLDER_GIT_AUTHOR_RESOLUTION_REASON_INVALID_AUTHOR;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::GitAuthorResolutionReason value");
  // LCOV_EXCL_STOP
}

holder_identity_match_state to_c_enum(contract::IdentityMatchState value) {
  switch (value) {
  case contract::IdentityMatchState::Proposed:
    return HOLDER_IDENTITY_MATCH_STATE_PROPOSED;
  case contract::IdentityMatchState::Confirmed:
    return HOLDER_IDENTITY_MATCH_STATE_CONFIRMED;
  case contract::IdentityMatchState::Declined:
    return HOLDER_IDENTITY_MATCH_STATE_DECLINED;
  case contract::IdentityMatchState::Disputed:
    return HOLDER_IDENTITY_MATCH_STATE_DISPUTED;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::IdentityMatchState value");
  // LCOV_EXCL_STOP
}

holder_trash_item_type to_c_enum(contract::TrashItemType value) {
  switch (value) {
  case contract::TrashItemType::Card:
    return HOLDER_TRASH_ITEM_TYPE_CARD;
  case contract::TrashItemType::AiMessage:
    return HOLDER_TRASH_ITEM_TYPE_AI_MESSAGE;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::TrashItemType value");
  // LCOV_EXCL_STOP
}

holder_suggested_tag_found_by to_c_enum(contract::SuggestedTagFoundBy value) {
  switch (value) {
  case contract::SuggestedTagFoundBy::Vocabulary:
    return HOLDER_SUGGESTED_TAG_FOUND_BY_VOCABULARY;
  case contract::SuggestedTagFoundBy::Similar:
    return HOLDER_SUGGESTED_TAG_FOUND_BY_SIMILAR;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::SuggestedTagFoundBy value");
  // LCOV_EXCL_STOP
}

holder_suggested_link_found_by to_c_enum(contract::SuggestedLinkFoundBy value) {
  switch (value) {
  case contract::SuggestedLinkFoundBy::Vocabulary:
    return HOLDER_SUGGESTED_LINK_FOUND_BY_VOCABULARY;
  }
  // LCOV_EXCL_START - internal output enum: all declared values handled above.
  throw std::logic_error("not a contract::SuggestedLinkFoundBy value");
  // LCOV_EXCL_STOP
}

contract::LanguageSample from_c(const holder_language_sample& value);
contract::SourceLanguage from_c(const holder_source_language& value);
contract::OcrConfiguration from_c(const holder_ocr_configuration& value);
contract::UsableTitle from_c(const holder_usable_title& value);
contract::SourceTextAvailable from_c(const holder_source_text_available& value);
contract::ReadyModel from_c(const holder_ready_model& value);
contract::State from_c(const holder_state& value);
contract::Known from_c(const holder_known& value);
contract::Condition from_c(const holder_condition& value);
contract::Goal from_c(const holder_goal& value);
contract::Observe from_c(const holder_observe& value);
contract::Effect from_c(const holder_effect& value);
contract::Action from_c(const holder_action& value);
contract::PlanningRequest from_c(const holder_planning_request& value);
contract::TokenizeRequest from_c(const holder_tokenize_request& value);
contract::SegmentRequest from_c(const holder_segment_request& value);
contract::MergeTextRequest from_c(const holder_merge_text_request& value);
contract::KeyphraseRequest from_c(const holder_keyphrase_request& value);
contract::NewStorageLocation from_c(const holder_new_storage_location& value);
contract::StorageLocationUpdate from_c(const holder_storage_location_update& value);
contract::CardReferenceResolveRequest from_c(const holder_card_reference_resolve_request& value);
contract::CardReferenceCandidatesRequest from_c(
    const holder_card_reference_candidates_request& value
);
contract::NewCard from_c(const holder_new_card& value);
contract::CardUpdate from_c(const holder_card_update& value);
contract::CardVersionToKeep from_c(const holder_card_version_to_keep& value);
contract::CardMove from_c(const holder_card_move& value);
contract::CardMoveToProject from_c(const holder_card_move_to_project& value);
contract::NewLink from_c(const holder_new_link& value);
contract::MilestoneDate from_c(const holder_milestone_date& value);
contract::MilestonePerson from_c(const holder_milestone_person& value);
contract::MilestoneResolution from_c(const holder_milestone_resolution& value);
contract::NewMilestone from_c(const holder_new_milestone& value);
contract::MilestoneUpdate from_c(const holder_milestone_update& value);
contract::AssetImportRequest from_c(const holder_asset_import_request& value);
contract::NewResource from_c(const holder_new_resource& value);
contract::ResourceUpdate from_c(const holder_resource_update& value);
contract::DocumentRevision from_c(const holder_document_revision& value);
contract::TranslationPage from_c(const holder_translation_page& value);
contract::TranslationProvenance from_c(const holder_translation_provenance& value);
contract::NewTranslation from_c(const holder_new_translation& value);
contract::ExtractionSource from_c(const holder_extraction_source& value);
contract::ExtractionProvenance from_c(const holder_extraction_provenance& value);
contract::ExtractionPage from_c(const holder_extraction_page& value);
contract::OcrPage from_c(const holder_ocr_page& value);
contract::OcrProvenance from_c(const holder_ocr_provenance& value);
contract::AutomaticExtraction from_c(const holder_automatic_extraction& value);
contract::NewProject from_c(const holder_new_project& value);
contract::ProjectUpdate from_c(const holder_project_update& value);
contract::ProjectSettingsUpdate from_c(const holder_project_settings_update& value);
contract::ProjectDevice from_c(const holder_project_device& value);
contract::HierarchyRepairRequest from_c(const holder_hierarchy_repair_request& value);
contract::RebuildRequest from_c(const holder_rebuild_request& value);
contract::RecoverySnapshotRestore from_c(const holder_recovery_snapshot_restore& value);
contract::BackupRestore from_c(const holder_backup_restore& value);
contract::RecoveryTokenExportRequest from_c(const holder_recovery_token_export_request& value);
contract::RecoveryTokenImportRequest from_c(const holder_recovery_token_import_request& value);
contract::HolderMessageRead from_c(const holder_holder_message_read& value);
contract::DeviceRequest from_c(const holder_device_request& value);
contract::DeviceRequestMessageRequest from_c(const holder_device_request_message_request& value);
contract::DeviceRequestText from_c(const holder_device_request_text& value);
contract::DeviceRequestIssue from_c(const holder_device_request_issue& value);
contract::DeviceRequestCheck from_c(const holder_device_request_check& value);
contract::GitHostAccount from_c(const holder_git_host_account& value);
contract::DeviceKeyDescriptionRequest from_c(const holder_device_key_description_request& value);
contract::RepositoryDeviceKey from_c(const holder_repository_device_key& value);
contract::RepositoryDeviceKeys from_c(const holder_repository_device_keys& value);
contract::LeftoverDeviceKeySearch from_c(const holder_leftover_device_key_search& value);
contract::ConflictResolution from_c(const holder_conflict_resolution& value);
contract::SeparateConflictCopyRequest from_c(const holder_separate_conflict_copy_request& value);
contract::ConflictCopyLinkTarget from_c(const holder_conflict_copy_link_target& value);
contract::ConflictCopyMilestoneChoice from_c(const holder_conflict_copy_milestone_choice& value);
contract::ConflictCopyTagChoice from_c(const holder_conflict_copy_tag_choice& value);
contract::ConflictCopyChildChoice from_c(const holder_conflict_copy_child_choice& value);
contract::ConflictCopyBacklinkSource from_c(const holder_conflict_copy_backlink_source& value);
contract::TrashConflictCopyRequest from_c(const holder_trash_conflict_copy_request& value);
contract::PushOptions from_c(const holder_push_options& value);
contract::RemoteTest from_c(const holder_remote_test& value);
contract::MyIdentityChoice from_c(const holder_my_identity_choice& value);
contract::MyCommitAuthorChoice from_c(const holder_my_commit_author_choice& value);
contract::PreferredName from_c(const holder_preferred_name& value);
contract::ClaimReference from_c(const holder_claim_reference& value);
contract::ClaimText from_c(const holder_claim_text& value);
contract::ClaimAccount from_c(const holder_claim_account& value);
contract::ClaimRelationship from_c(const holder_claim_relationship& value);
contract::ClaimFrom from_c(const holder_claim_from& value);
contract::ClaimUntil from_c(const holder_claim_until& value);
contract::NewClaim from_c(const holder_new_claim& value);
contract::GitAuthorConfirmation from_c(const holder_git_author_confirmation& value);
contract::ReviewedGitAuthor from_c(const holder_reviewed_git_author& value);
contract::GitAuthorReview from_c(const holder_git_author_review& value);
contract::IdentityMatchProposal from_c(const holder_identity_match_proposal& value);
contract::IdentityMatchReview from_c(const holder_identity_match_review& value);
contract::ResourceCredit from_c(const holder_resource_credit& value);
contract::NewResourceAttribution from_c(const holder_new_resource_attribution& value);
contract::TermStatisticsRequest from_c(const holder_term_statistics_request& value);
contract::CardKeyphrasesRequest from_c(const holder_card_keyphrases_request& value);
contract::SimilarCardsRequest from_c(const holder_similar_cards_request& value);
contract::CardConnectionsRequest from_c(const holder_card_connections_request& value);
contract::Span from_c(const holder_span& value);
contract::Segmentation from_c(const holder_segmentation& value);
holder_claim_value to_c(holder_arena* arena, const contract::ClaimValue& value);
holder_claim_validity to_c(holder_arena* arena, const contract::ClaimValidity& value);
contract::Fact from_c(const holder_fact& value);
std::vector<contract::Fact> from_c_list(const holder_fact_list& values, const char* label);
contract::ClaimValue from_c(const holder_claim_value& value);
contract::ClaimValidity from_c(const holder_claim_validity& value);
holder_core_version to_c(holder_arena* arena, const contract::CoreVersion& value);
holder_database_rebuild_report to_c(
    holder_arena* arena,
    const contract::DatabaseRebuildReport& value
);
holder_plan to_c(holder_arena* arena, const contract::Plan& value);
holder_token to_c(holder_arena* arena, const contract::Token& value);
holder_token_list to_c_list(holder_arena* arena, const std::vector<contract::Token>& values);
holder_span to_c(holder_arena* arena, const contract::Span& value);
holder_span_list to_c_list(holder_arena* arena, const std::vector<contract::Span>& values);
holder_tokenization to_c(holder_arena* arena, const contract::Tokenization& value);
holder_segmentation to_c(holder_arena* arena, const contract::Segmentation& value);
holder_merged_text to_c(holder_arena* arena, const contract::MergedText& value);
holder_keyphrase to_c(holder_arena* arena, const contract::Keyphrase& value);
holder_keyphrase_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Keyphrase>& values
);
holder_keyphrases to_c(holder_arena* arena, const contract::Keyphrases& value);
holder_project_storage_location to_c(
    holder_arena* arena,
    const contract::ProjectStorageLocation& value
);
holder_project_storage_location_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectStorageLocation>& values
);
holder_storage_location_list to_c(holder_arena* arena, const contract::StorageLocationList& value);
holder_location_delete_result to_c(
    holder_arena* arena,
    const contract::LocationDeleteResult& value
);
holder_tag_occurrence to_c(holder_arena* arena, const contract::TagOccurrence& value);
holder_tag_occurrence_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TagOccurrence>& values
);
holder_card_prompt to_c(holder_arena* arena, const contract::CardPrompt& value);
holder_card to_c(holder_arena* arena, const contract::Card& value);
holder_card_metadata to_c(holder_arena* arena, const contract::CardMetadata& value);
holder_card_metadata_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardMetadata>& values
);
holder_card_breadcrumb to_c(holder_arena* arena, const contract::CardBreadcrumb& value);
holder_card_breadcrumb_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardBreadcrumb>& values
);
holder_card_summary to_c(holder_arena* arena, const contract::CardSummary& value);
holder_card_summary_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardSummary>& values
);
holder_card_neighbours to_c(holder_arena* arena, const contract::CardNeighbours& value);
holder_card_reference_candidate to_c(
    holder_arena* arena,
    const contract::CardReferenceCandidate& value
);
holder_card_reference_candidate_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardReferenceCandidate>& values
);
holder_card_reference_resolve_data to_c(
    holder_arena* arena,
    const contract::CardReferenceResolveData& value
);
holder_card_reference_candidate_page to_c(
    holder_arena* arena,
    const contract::CardReferenceCandidatePage& value
);
holder_card_list_item to_c(holder_arena* arena, const contract::CardListItem& value);
holder_card_list_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardListItem>& values
);
holder_card_list_item_page to_c(
    holder_arena* arena,
    const contract::Page<contract::CardListItem>& value
);
holder_kept_card_versions to_c(holder_arena* arena, const contract::KeptCardVersions& value);
holder_moved_card to_c(holder_arena* arena, const contract::MovedCard& value);
holder_moved_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MovedCard>& values
);
holder_cards_moved to_c(holder_arena* arena, const contract::CardsMoved& value);
holder_tag_count to_c(holder_arena* arena, const contract::TagCount& value);
holder_tag_count_list to_c_list(holder_arena* arena, const std::vector<contract::TagCount>& values);
holder_link_kind_labels to_c(holder_arena* arena, const contract::LinkKindLabels& value);
holder_link_kind_labels_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::LinkKindLabels>& values
);
holder_link to_c(holder_arena* arena, const contract::Link& value);
holder_link_list to_c_list(holder_arena* arena, const std::vector<contract::Link>& values);
holder_milestone_date to_c(holder_arena* arena, const contract::MilestoneDate& value);
holder_milestone_date_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MilestoneDate>& values
);
holder_milestone_person to_c(holder_arena* arena, const contract::MilestonePerson& value);
holder_milestone_person_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MilestonePerson>& values
);
holder_milestone_resolution to_c(holder_arena* arena, const contract::MilestoneResolution& value);
holder_milestone to_c(holder_arena* arena, const contract::Milestone& value);
holder_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Milestone>& values
);
holder_milestone_page to_c(holder_arena* arena, const contract::Page<contract::Milestone>& value);
holder_calendar_milestone to_c(holder_arena* arena, const contract::CalendarMilestone& value);
holder_calendar_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CalendarMilestone>& values
);
holder_calendar to_c(holder_arena* arena, const contract::Calendar& value);
holder_asset_import to_c(holder_arena* arena, const contract::AssetImport& value);
holder_asset_file to_c(holder_arena* arena, const contract::AssetFile& value);
holder_asset_placement to_c(holder_arena* arena, const contract::AssetPlacement& value);
holder_asset_placement_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AssetPlacement>& values
);
holder_resource_asset to_c(holder_arena* arena, const contract::ResourceAsset& value);
holder_resource_asset_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ResourceAsset>& values
);
holder_resource to_c(holder_arena* arena, const contract::Resource& value);
holder_resource_list to_c_list(holder_arena* arena, const std::vector<contract::Resource>& values);
holder_document_revision to_c(holder_arena* arena, const contract::DocumentRevision& value);
holder_translation_page to_c(holder_arena* arena, const contract::TranslationPage& value);
holder_translation_page_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TranslationPage>& values
);
holder_translation_provenance to_c(
    holder_arena* arena,
    const contract::TranslationProvenance& value
);
holder_translation to_c(holder_arena* arena, const contract::Translation& value);
holder_translation_reference to_c(holder_arena* arena, const contract::TranslationReference& value);
holder_translation_reference_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TranslationReference>& values
);
holder_extraction_save_result to_c(
    holder_arena* arena,
    const contract::ExtractionSaveResult& value
);
holder_ocr_page to_c(holder_arena* arena, const contract::OcrPage& value);
holder_ocr_page_list to_c_list(holder_arena* arena, const std::vector<contract::OcrPage>& values);
holder_deferred_pdf_ocr to_c(holder_arena* arena, const contract::DeferredPdfOcr& value);
holder_extraction_page to_c(holder_arena* arena, const contract::ExtractionPage& value);
holder_extraction_page_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ExtractionPage>& values
);
holder_pinned_extraction to_c(holder_arena* arena, const contract::PinnedExtraction& value);
holder_automatic_translation_source to_c(
    holder_arena* arena,
    const contract::AutomaticTranslationSource& value
);
holder_automatic_translation_save to_c(
    holder_arena* arena,
    const contract::AutomaticTranslationSave& value
);
holder_attachment_translation to_c(
    holder_arena* arena,
    const contract::AttachmentTranslation& value
);
holder_attachment_translation_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AttachmentTranslation>& values
);
holder_attachment_summary to_c(holder_arena* arena, const contract::AttachmentSummary& value);
holder_attachment_summary_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AttachmentSummary>& values
);
holder_extraction_source to_c(holder_arena* arena, const contract::ExtractionSource& value);
holder_extraction_provenance to_c(holder_arena* arena, const contract::ExtractionProvenance& value);
holder_document_title to_c(holder_arena* arena, const contract::DocumentTitle& value);
holder_extraction to_c(holder_arena* arena, const contract::Extraction& value);
holder_extraction_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Extraction>& values
);
holder_ocr_provenance to_c(holder_arena* arena, const contract::OcrProvenance& value);
holder_project to_c(holder_arena* arena, const contract::Project& value);
holder_home_project to_c(holder_arena* arena, const contract::HomeProject& value);
holder_project_list_item to_c(holder_arena* arena, const contract::ProjectListItem& value);
holder_project_list_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectListItem>& values
);
holder_project_card_activity to_c(holder_arena* arena, const contract::ProjectCardActivity& value);
holder_project_card_activity_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectCardActivity>& values
);
holder_missing_project to_c(holder_arena* arena, const contract::MissingProject& value);
holder_missing_project_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MissingProject>& values
);
holder_project_settings to_c(holder_arena* arena, const contract::ProjectSettings& value);
holder_project_device to_c(holder_arena* arena, const contract::ProjectDevice& value);
holder_project_device_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectDevice>& values
);
holder_encryption_safety_check to_c(
    holder_arena* arena,
    const contract::EncryptionSafetyCheck& value
);
holder_project_encryption_check to_c(
    holder_arena* arena,
    const contract::ProjectEncryptionCheck& value
);
holder_hierarchy_repair_move to_c(holder_arena* arena, const contract::HierarchyRepairMove& value);
holder_hierarchy_repair_move_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HierarchyRepairMove>& values
);
holder_hierarchy_repair to_c(holder_arena* arena, const contract::HierarchyRepair& value);
holder_rebuild_result to_c(holder_arena* arena, const contract::RebuildResult& value);
holder_reindex_result to_c(holder_arena* arena, const contract::ReindexResult& value);
holder_recovery_snapshot_link to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotLink& value
);
holder_recovery_snapshot_link_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotLink>& values
);
holder_recovery_snapshot_milestone to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotMilestone& value
);
holder_recovery_snapshot_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotMilestone>& values
);
holder_recovery_snapshot_placement to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotPlacement& value
);
holder_recovery_snapshot_placement_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotPlacement>& values
);
holder_recovery_snapshot_asset to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotAsset& value
);
holder_recovery_snapshot_asset_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotAsset>& values
);
holder_recovery_snapshot_resource to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotResource& value
);
holder_recovery_snapshot_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotResource>& values
);
holder_recovery_snapshot_location to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotLocation& value
);
holder_recovery_snapshot_location_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotLocation>& values
);
holder_recovery_snapshot_card to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotCard& value
);
holder_recovery_snapshot_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotCard>& values
);
holder_recovery_snapshot_page to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotPage& value
);
holder_restored_backup to_c(holder_arena* arena, const contract::RestoredBackup& value);
holder_generated_password to_c(holder_arena* arena, const contract::GeneratedPassword& value);
holder_project_recovery_token_export_result to_c(
    holder_arena* arena,
    const contract::ProjectRecoveryTokenExportResult& value
);
holder_project_recovery_token_import_result to_c(
    holder_arena* arena,
    const contract::ProjectRecoveryTokenImportResult& value
);
holder_recovery_token_global_import_result to_c(
    holder_arena* arena,
    const contract::RecoveryTokenGlobalImportResult& value
);
holder_device_request to_c(holder_arena* arena, const contract::DeviceRequest& value);
holder_holder_message_summary to_c(
    holder_arena* arena,
    const contract::HolderMessageSummary& value
);
holder_holder_message_file to_c(holder_arena* arena, const contract::HolderMessageFile& value);
holder_device_request_reading to_c(
    holder_arena* arena,
    const contract::DeviceRequestReading& value
);
holder_device_request_issue_text to_c(
    holder_arena* arena,
    const contract::DeviceRequestIssueText& value
);
holder_device_request_verdict to_c(
    holder_arena* arena,
    const contract::DeviceRequestVerdict& value
);
holder_push_permission to_c(holder_arena* arena, const contract::PushPermission& value);
holder_device_key_description to_c(
    holder_arena* arena,
    const contract::DeviceKeyDescription& value
);
holder_device_key_owner to_c(holder_arena* arena, const contract::DeviceKeyOwner& value);
holder_device_key_owner_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::DeviceKeyOwner>& values
);
holder_pull_clash to_c(holder_arena* arena, const contract::PullClash& value);
holder_pull_clash_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::PullClash>& values
);
holder_last_pull_changes to_c(holder_arena* arena, const contract::LastPullChanges& value);
holder_conflict_copy to_c(holder_arena* arena, const contract::ConflictCopy& value);
holder_conflict_copy_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ConflictCopy>& values
);
holder_sync_state to_c(holder_arena* arena, const contract::SyncState& value);
holder_conflict_changed_line to_c(holder_arena* arena, const contract::ConflictChangedLine& value);
holder_conflict_changed_line_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ConflictChangedLine>& values
);
holder_conflict_comparison to_c(holder_arena* arena, const contract::ConflictComparison& value);
holder_conflict_copy_cleanup_review to_c(
    holder_arena* arena,
    const contract::ConflictCopyCleanupReview& value
);
holder_conflict_resolution_result to_c(
    holder_arena* arena,
    const contract::ConflictResolutionResult& value
);
holder_pull_changes to_c(holder_arena* arena, const contract::PullChanges& value);
holder_pull_phase to_c(holder_arena* arena, const contract::PullPhase& value);
holder_push_phase to_c(holder_arena* arena, const contract::PushPhase& value);
holder_sync_result to_c(holder_arena* arena, const contract::SyncResult& value);
holder_due_sync_result to_c(holder_arena* arena, const contract::DueSyncResult& value);
holder_cleared_git_locks to_c(holder_arena* arena, const contract::ClearedGitLocks& value);
holder_git_server_key to_c(holder_arena* arena, const contract::GitServerKey& value);
holder_remote_test_result to_c(holder_arena* arena, const contract::RemoteTestResult& value);
holder_history_attribution to_c(holder_arena* arena, const contract::HistoryAttribution& value);
holder_history_author to_c(holder_arena* arena, const contract::HistoryAuthor& value);
holder_history_affected_path to_c(holder_arena* arena, const contract::HistoryAffectedPath& value);
holder_history_affected_path_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HistoryAffectedPath>& values
);
holder_history_affected_object to_c(
    holder_arena* arena,
    const contract::HistoryAffectedObject& value
);
holder_history_affected_object_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HistoryAffectedObject>& values
);
holder_project_activity to_c(holder_arena* arena, const contract::ProjectActivity& value);
holder_project_activity_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectActivity>& values
);
holder_project_history_page to_c(holder_arena* arena, const contract::ProjectHistoryPage& value);
holder_card_history_save to_c(holder_arena* arena, const contract::CardHistorySave& value);
holder_card_history_save_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistorySave>& values
);
holder_card_history_entry to_c(holder_arena* arena, const contract::CardHistoryEntry& value);
holder_card_history_entry_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistoryEntry>& values
);
holder_card_history_page to_c(holder_arena* arena, const contract::CardHistoryPage& value);
holder_card_history_version to_c(holder_arena* arena, const contract::CardHistoryVersion& value);
holder_card_history_diff_line to_c(holder_arena* arena, const contract::CardHistoryDiffLine& value);
holder_card_history_diff_line_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistoryDiffLine>& values
);
holder_card_history_comparison to_c(
    holder_arena* arena,
    const contract::CardHistoryComparison& value
);
holder_card_history_snapshot to_c(holder_arena* arena, const contract::CardHistorySnapshot& value);
holder_card_history_restore_result to_c(
    holder_arena* arena,
    const contract::CardHistoryRestoreResult& value
);
holder_resource_history_revision to_c(
    holder_arena* arena,
    const contract::ResourceHistoryRevision& value
);
holder_resource_history_revision_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ResourceHistoryRevision>& values
);
holder_resource_history_page to_c(holder_arena* arena, const contract::ResourceHistoryPage& value);
holder_resource_history_metadata to_c(
    holder_arena* arena,
    const contract::ResourceHistoryMetadata& value
);
holder_resource_history_snapshot to_c(
    holder_arena* arena,
    const contract::ResourceHistorySnapshot& value
);
holder_resource_history_restore_result to_c(
    holder_arena* arena,
    const contract::ResourceHistoryRestoreResult& value
);
holder_my_identity to_c(holder_arena* arena, const contract::MyIdentity& value);
holder_my_commit_author to_c(holder_arena* arena, const contract::MyCommitAuthor& value);
holder_identity to_c(holder_arena* arena, const contract::Identity& value);
holder_identity_list to_c_list(holder_arena* arena, const std::vector<contract::Identity>& values);
holder_identity_page to_c(holder_arena* arena, const contract::Page<contract::Identity>& value);
holder_identity_name_match to_c(holder_arena* arena, const contract::IdentityNameMatch& value);
holder_identity_card_match to_c(holder_arena* arena, const contract::IdentityCardMatch& value);
holder_identity_card_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentityCardMatch>& values
);
holder_identity_search_hit to_c(holder_arena* arena, const contract::IdentitySearchHit& value);
holder_identity_search_hit_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentitySearchHit>& values
);
holder_identity_search_hit_page to_c(
    holder_arena* arena,
    const contract::Page<contract::IdentitySearchHit>& value
);
holder_briefing_card to_c(holder_arena* arena, const contract::BriefingCard& value);
holder_briefing_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::BriefingCard>& values
);
holder_briefing_resource to_c(holder_arena* arena, const contract::BriefingResource& value);
holder_briefing_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::BriefingResource>& values
);
holder_identity_briefing to_c(holder_arena* arena, const contract::IdentityBriefing& value);
holder_claim_reference to_c(holder_arena* arena, const contract::ClaimReference& value);
holder_claim_text to_c(holder_arena* arena, const contract::ClaimText& value);
holder_claim_account to_c(holder_arena* arena, const contract::ClaimAccount& value);
holder_claim_relationship to_c(holder_arena* arena, const contract::ClaimRelationship& value);
holder_claim_from to_c(holder_arena* arena, const contract::ClaimFrom& value);
holder_claim_until to_c(holder_arena* arena, const contract::ClaimUntil& value);
holder_claim to_c(holder_arena* arena, const contract::Claim& value);
holder_claim_list to_c_list(holder_arena* arena, const std::vector<contract::Claim>& values);
holder_claim_page to_c(holder_arena* arena, const contract::Page<contract::Claim>& value);
holder_git_author_observation to_c(
    holder_arena* arena,
    const contract::GitAuthorObservation& value
);
holder_git_author_observation_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitAuthorObservation>& values
);
holder_git_author_observation_page to_c(
    holder_arena* arena,
    const contract::Page<contract::GitAuthorObservation>& value
);
holder_git_contributor_author to_c(
    holder_arena* arena,
    const contract::GitContributorAuthor& value
);
holder_git_contributor_author_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitContributorAuthor>& values
);
holder_git_contributor to_c(holder_arena* arena, const contract::GitContributor& value);
holder_git_contributor_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitContributor>& values
);
holder_git_contributor_page to_c(holder_arena* arena, const contract::GitContributorPage& value);
holder_git_author_review_result to_c(
    holder_arena* arena,
    const contract::GitAuthorReviewResult& value
);
holder_git_author_resolution to_c(holder_arena* arena, const contract::GitAuthorResolution& value);
holder_identity_match to_c(holder_arena* arena, const contract::IdentityMatch& value);
holder_identity_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentityMatch>& values
);
holder_identity_group to_c(holder_arena* arena, const contract::IdentityGroup& value);
holder_trash_item to_c(holder_arena* arena, const contract::TrashItem& value);
holder_trash_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TrashItem>& values
);
holder_trash_empty_result to_c(holder_arena* arena, const contract::TrashEmptyResult& value);
holder_trash_delete_result to_c(holder_arena* arena, const contract::TrashDeleteResult& value);
holder_search_card to_c(holder_arena* arena, const contract::SearchCard& value);
holder_search_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchCard>& values
);
holder_search_message to_c(holder_arena* arena, const contract::SearchMessage& value);
holder_search_message_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchMessage>& values
);
holder_search_resource to_c(holder_arena* arena, const contract::SearchResource& value);
holder_search_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchResource>& values
);
holder_search_pdf_page to_c(holder_arena* arena, const contract::SearchPdfPage& value);
holder_search_text_range to_c(holder_arena* arena, const contract::SearchTextRange& value);
holder_search_text_range_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchTextRange>& values
);
holder_search_pdf_match to_c(holder_arena* arena, const contract::SearchPdfMatch& value);
holder_search_pdf_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchPdfMatch>& values
);
holder_term_statistic to_c(holder_arena* arena, const contract::TermStatistic& value);
holder_term_statistic_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TermStatistic>& values
);
holder_term_statistics to_c(holder_arena* arena, const contract::TermStatistics& value);
holder_card_keyphrase to_c(holder_arena* arena, const contract::CardKeyphrase& value);
holder_card_keyphrase_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardKeyphrase>& values
);
holder_card_keyphrases to_c(holder_arena* arena, const contract::CardKeyphrases& value);
holder_similar_card to_c(holder_arena* arena, const contract::SimilarCard& value);
holder_similar_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SimilarCard>& values
);
holder_similar_cards to_c(holder_arena* arena, const contract::SimilarCards& value);
holder_suggested_tag to_c(holder_arena* arena, const contract::SuggestedTag& value);
holder_suggested_tag_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SuggestedTag>& values
);
holder_suggested_link to_c(holder_arena* arena, const contract::SuggestedLink& value);
holder_suggested_link_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SuggestedLink>& values
);
holder_card_connections to_c(holder_arena* arena, const contract::CardConnections& value);
holder_home_device to_c(holder_arena* arena, const contract::HomeDevice& value);
holder_home_device_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HomeDevice>& values
);
holder_home_to_join to_c(holder_arena* arena, const contract::HomeToJoin& value);
holder_home_join_progress to_c(holder_arena* arena, const contract::HomeJoinProgress& value);

holder_core_version to_c(holder_arena* arena, const contract::CoreVersion& value) {
  holder_core_version out{};
  out.version = copy(arena, value.version);
  out.major = value.major;
  out.minor = value.minor;
  out.patch = value.patch;
  return out;
}

holder_database_rebuild_report to_c(
    holder_arena* arena,
    const contract::DatabaseRebuildReport& value
) {
  holder_database_rebuild_report out{};
  out.dry_run = value.dry_run;
  out.previous_health = copy(arena, value.previous_health);
  out.projects = value.projects;
  out.cards = value.cards;
  out.ai_threads = value.ai_threads;
  out.ai_messages = value.ai_messages;
  out.resources = value.resources;
  out.assets = value.assets;
  out.placements = value.placements;
  out.locations = value.locations;
  out.quarantined_cards = value.quarantined_cards;
  out.backup_path = copy_text(arena, value.backup_path);
  return out;
}

holder_plan to_c(holder_arena* arena, const contract::Plan& value) {
  holder_plan out{};
  out.status = to_c_enum(value.status);
  out.action_ids = copy_strings(arena, value.action_ids);
  return out;
}

holder_token to_c(holder_arena* arena, const contract::Token& value) {
  holder_token out{};
  out.start = value.start;
  out.end = value.end;
  out.text = copy(arena, value.text);
  out.kind = to_c_enum(value.kind);
  out.normalized = copy(arena, value.normalized);
  out.stopword = value.stopword;
  return out;
}

holder_token_list to_c_list(holder_arena* arena, const std::vector<contract::Token>& values) {
  auto* items = make<holder_token>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_span to_c(holder_arena*, const contract::Span& value) {
  holder_span out{};
  out.start = value.start;
  out.end = value.end;
  return out;
}

holder_span_list to_c_list(holder_arena* arena, const std::vector<contract::Span>& values) {
  auto* items = make<holder_span>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_tokenization to_c(holder_arena* arena, const contract::Tokenization& value) {
  holder_tokenization out{};
  out.scheme = to_c_enum(value.scheme);
  out.language = copy_text(arena, value.language);
  out.stemmer = copy_text(arena, value.stemmer);
  out.stopwords = copy_text(arena, value.stopwords);
  out.segmenter = copy_text(arena, value.segmenter);
  out.version = value.version;
  out.unicode_version = copy(arena, value.unicode_version);
  out.tokens = to_c_list(arena, value.tokens);
  out.sentences = copy_optional<holder_span_list>(arena, value.sentences, [&](const auto& items) {
    return to_c_list(arena, items);
  });
  return out;
}

holder_segmentation to_c(holder_arena* arena, const contract::Segmentation& value) {
  holder_segmentation out{};
  out.segmenter = copy(arena, value.segmenter);
  out.tokens = to_c_list(arena, value.tokens);
  out.sentences = to_c_list(arena, value.sentences);
  return out;
}

holder_merged_text to_c(holder_arena* arena, const contract::MergedText& value) {
  holder_merged_text out{};
  out.text = copy_text(arena, value.text);
  return out;
}

holder_keyphrase to_c(holder_arena* arena, const contract::Keyphrase& value) {
  holder_keyphrase out{};
  out.text = copy(arena, value.text);
  out.key = copy(arena, value.key);
  out.score = value.score;
  out.occurrences = to_c_list(arena, value.occurrences);
  return out;
}

holder_keyphrase_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Keyphrase>& values
) {
  auto* items = make<holder_keyphrase>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_keyphrases to_c(holder_arena* arena, const contract::Keyphrases& value) {
  holder_keyphrases out{};
  out.language = copy_text(arena, value.language);
  out.stemmer = copy_text(arena, value.stemmer);
  out.stopwords = copy_text(arena, value.stopwords);
  out.segmenter = copy(arena, value.segmenter);
  out.version = value.version;
  out.text_version = value.text_version;
  out.unicode_version = copy(arena, value.unicode_version);
  out.keyphrases = to_c_list(arena, value.keyphrases);
  return out;
}

holder_project_storage_location to_c(
    holder_arena* arena,
    const contract::ProjectStorageLocation& value
) {
  holder_project_storage_location out{};
  out.location_id = copy(arena, value.location_id);
  out.project_id = copy(arena, value.project_id);
  out.name = copy(arena, value.name);
  out.provider = to_c_enum(value.provider);
  out.configuration = to_c_location_configuration(arena, value.configuration);
  out.bound = value.bound;
  out.binding_preview = copy_text(arena, value.binding_preview);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_project_storage_location_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectStorageLocation>& values
) {
  auto* items = make<holder_project_storage_location>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_storage_location_list to_c(holder_arena* arena, const contract::StorageLocationList& value) {
  holder_storage_location_list out{};
  out.data = to_c_list(arena, value.data);
  out.preferred_location_id = copy_text(arena, value.preferred_location_id);
  return out;
}

holder_location_delete_result to_c(
    holder_arena* arena,
    const contract::LocationDeleteResult& value
) {
  holder_location_delete_result out{};
  out.location_id = copy(arena, value.location_id);
  return out;
}

holder_tag_occurrence to_c(holder_arena* arena, const contract::TagOccurrence& value) {
  holder_tag_occurrence out{};
  out.tag = copy(arena, value.tag);
  out.byte_start = value.byte_start;
  out.byte_end = value.byte_end;
  return out;
}

holder_tag_occurrence_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TagOccurrence>& values
) {
  auto* items = make<holder_tag_occurrence>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_prompt to_c(holder_arena* arena, const contract::CardPrompt& value) {
  holder_card_prompt out{};
  out.prompt = copy(arena, value.prompt);
  out.provider = copy_text(arena, value.provider);
  out.model = copy_text(arena, value.model);
  out.outcome = copy_text(arena, value.outcome);
  out.failure = copy_text(arena, value.failure);
  out.proposal = copy_text(arena, value.proposal);
  return out;
}

holder_card to_c(holder_arena* arena, const contract::Card& value) {
  holder_card out{};
  out.card_id = copy(arena, value.card_id);
  out.project_id = copy(arena, value.project_id);
  out.title = copy(arena, value.title);
  out.rel_path = copy(arena, value.rel_path);
  out.parent_card_id = copy_text(arena, value.parent_card_id);
  out.sort_key = value.sort_key;
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  out.card_type = copy_text(arena, value.card_type);
  out.content = copy(arena, value.content);
  out.revision = copy(arena, value.revision);
  out.tags = copy_strings(arena, value.tags);
  out.tag_occurrences = to_c_list(arena, value.tag_occurrences);
  out.removable_tags = copy_strings(arena, value.removable_tags);
  out.prompted = copy_optional<holder_card_prompt>(arena, value.prompted, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.written_by_ai = value.written_by_ai;
  return out;
}

holder_card_metadata to_c(holder_arena* arena, const contract::CardMetadata& value) {
  holder_card_metadata out{};
  out.card_id = copy(arena, value.card_id);
  out.project_id = copy(arena, value.project_id);
  out.title = copy(arena, value.title);
  out.rel_path = copy(arena, value.rel_path);
  out.parent_card_id = copy_text(arena, value.parent_card_id);
  out.sort_key = value.sort_key;
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  out.card_type = copy_text(arena, value.card_type);
  return out;
}

holder_card_metadata_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardMetadata>& values
) {
  auto* items = make<holder_card_metadata>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_breadcrumb to_c(holder_arena* arena, const contract::CardBreadcrumb& value) {
  holder_card_breadcrumb out{};
  out.kind = to_c_enum(value.kind);
  out.id = copy(arena, value.id);
  out.title = copy(arena, value.title);
  return out;
}

holder_card_breadcrumb_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardBreadcrumb>& values
) {
  auto* items = make<holder_card_breadcrumb>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_summary to_c(holder_arena* arena, const contract::CardSummary& value) {
  holder_card_summary out{};
  out.card_id = copy(arena, value.card_id);
  out.title = copy(arena, value.title);
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  return out;
}

holder_card_summary_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardSummary>& values
) {
  auto* items = make<holder_card_summary>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_neighbours to_c(holder_arena* arena, const contract::CardNeighbours& value) {
  holder_card_neighbours out{};
  out.newer = copy_optional<holder_card_summary>(arena, value.newer, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.older = copy_optional<holder_card_summary>(arena, value.older, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.next_sibling =
      copy_optional<holder_card_summary>(arena, value.next_sibling, [&](const auto& item) {
        return to_c(arena, item);
      });
  out.previous_sibling =
      copy_optional<holder_card_summary>(arena, value.previous_sibling, [&](const auto& item) {
        return to_c(arena, item);
      });
  return out;
}

holder_card_reference_candidate to_c(
    holder_arena* arena,
    const contract::CardReferenceCandidate& value
) {
  holder_card_reference_candidate out{};
  out.card_id = copy(arena, value.card_id);
  out.title = copy(arena, value.title);
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  return out;
}

holder_card_reference_candidate_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardReferenceCandidate>& values
) {
  auto* items = make<holder_card_reference_candidate>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_reference_resolve_data to_c(
    holder_arena* arena,
    const contract::CardReferenceResolveData& value
) {
  holder_card_reference_resolve_data out{};
  out.status = to_c_enum(value.status);
  out.match_kind = copy_text(arena, value.match_kind);
  out.card =
      copy_optional<holder_card_reference_candidate>(arena, value.card, [&](const auto& item) {
        return to_c(arena, item);
      });
  out.candidates = copy_optional<holder_card_reference_candidate_list>(
      arena,
      value.candidates,
      [&](const auto& items) {
        return to_c_list(arena, items);
      }
  );
  return out;
}

holder_card_reference_candidate_page to_c(
    holder_arena* arena,
    const contract::CardReferenceCandidatePage& value
) {
  holder_card_reference_candidate_page out{};
  out.candidates = to_c_list(arena, value.candidates);
  out.next_offset = copy_value<int32_t>(arena, value.next_offset);
  return out;
}

holder_card_list_item to_c(holder_arena* arena, const contract::CardListItem& value) {
  holder_card_list_item out{};
  out.card_id = copy(arena, value.card_id);
  out.project_id = copy(arena, value.project_id);
  out.title = copy(arena, value.title);
  out.rel_path = copy(arena, value.rel_path);
  out.parent_card_id = copy_text(arena, value.parent_card_id);
  out.sort_key = value.sort_key;
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  out.card_type = copy_text(arena, value.card_type);
  out.child_count = copy_value<int32_t>(arena, value.child_count);
  out.content = copy_text(arena, value.content);
  out.revision = copy_text(arena, value.revision);
  out.prompted = copy_optional<holder_card_prompt>(arena, value.prompted, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_card_list_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardListItem>& values
) {
  auto* items = make<holder_card_list_item>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_list_item_page to_c(
    holder_arena* arena,
    const contract::Page<contract::CardListItem>& value
) {
  holder_card_list_item_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_kept_card_versions to_c(holder_arena* arena, const contract::KeptCardVersions& value) {
  holder_kept_card_versions out{};
  out.card = to_c(arena, value.card);
  out.copy_card = copy_optional<holder_card>(arena, value.copy_card, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_moved_card to_c(holder_arena* arena, const contract::MovedCard& value) {
  holder_moved_card out{};
  out.old_card_id = copy(arena, value.old_card_id);
  out.new_card_id = copy(arena, value.new_card_id);
  return out;
}

holder_moved_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MovedCard>& values
) {
  auto* items = make<holder_moved_card>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_cards_moved to_c(holder_arena* arena, const contract::CardsMoved& value) {
  holder_cards_moved out{};
  out.card = to_c(arena, value.card);
  out.moved = to_c_list(arena, value.moved);
  out.people_left_behind = copy_strings(arena, value.people_left_behind);
  out.text_links_left_behind = value.text_links_left_behind;
  return out;
}

holder_tag_count to_c(holder_arena* arena, const contract::TagCount& value) {
  holder_tag_count out{};
  out.tag = copy(arena, value.tag);
  out.card_count = value.card_count;
  return out;
}

holder_tag_count_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TagCount>& values
) {
  auto* items = make<holder_tag_count>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_link_kind_labels to_c(holder_arena* arena, const contract::LinkKindLabels& value) {
  holder_link_kind_labels out{};
  out.kind = copy(arena, value.kind);
  out.forward_label = copy(arena, value.forward_label);
  out.reverse_label = copy(arena, value.reverse_label);
  return out;
}

holder_link_kind_labels_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::LinkKindLabels>& values
) {
  auto* items = make<holder_link_kind_labels>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_link to_c(holder_arena* arena, const contract::Link& value) {
  holder_link out{};
  out.source_project_id = copy(arena, value.source_project_id);
  out.source_type = to_c_enum(value.source_type);
  out.source_id = copy(arena, value.source_id);
  out.target_project_id = copy(arena, value.target_project_id);
  out.target_type = to_c_enum(value.target_type);
  out.target_id = copy(arena, value.target_id);
  out.kind = copy(arena, value.kind);
  out.label = copy_text(arena, value.label);
  out.created_at = value.created_at;
  return out;
}

holder_link_list to_c_list(holder_arena* arena, const std::vector<contract::Link>& values) {
  auto* items = make<holder_link>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_milestone_date to_c(holder_arena* arena, const contract::MilestoneDate& value) {
  holder_milestone_date out{};
  out.role = copy(arena, value.role);
  out.date = copy_text(arena, value.date);
  out.datetime = copy_text(arena, value.datetime);
  return out;
}

holder_milestone_date_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MilestoneDate>& values
) {
  auto* items = make<holder_milestone_date>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_milestone_person to_c(holder_arena* arena, const contract::MilestonePerson& value) {
  holder_milestone_person out{};
  out.identity_id = copy(arena, value.identity_id);
  out.role = to_c_enum(value.role);
  return out;
}

holder_milestone_person_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MilestonePerson>& values
) {
  auto* items = make<holder_milestone_person>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_milestone_resolution to_c(holder_arena*, const contract::MilestoneResolution& value) {
  holder_milestone_resolution out{};
  out.outcome = to_c_enum(value.outcome);
  return out;
}

holder_milestone to_c(holder_arena* arena, const contract::Milestone& value) {
  holder_milestone out{};
  out.milestone_id = copy(arena, value.milestone_id);
  out.project_id = copy(arena, value.project_id);
  out.card_id = copy(arena, value.card_id);
  out.dates = to_c_list(arena, value.dates);
  out.kind = copy_text(arena, value.kind);
  out.description = copy_text(arena, value.description);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.people = to_c_list(arena, value.people);
  out.resolution = to_c(arena, value.resolution);
  return out;
}

holder_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Milestone>& values
) {
  auto* items = make<holder_milestone>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_milestone_page to_c(holder_arena* arena, const contract::Page<contract::Milestone>& value) {
  holder_milestone_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_calendar_milestone to_c(holder_arena* arena, const contract::CalendarMilestone& value) {
  holder_calendar_milestone out{};
  out.milestone_id = copy(arena, value.milestone_id);
  out.project_id = copy(arena, value.project_id);
  out.card_id = copy(arena, value.card_id);
  out.dates = to_c_list(arena, value.dates);
  out.kind = copy_text(arena, value.kind);
  out.description = copy_text(arena, value.description);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.people = to_c_list(arena, value.people);
  out.resolution = to_c(arena, value.resolution);
  out.card_title = copy(arena, value.card_title);
  return out;
}

holder_calendar_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CalendarMilestone>& values
) {
  auto* items = make<holder_calendar_milestone>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_calendar to_c(holder_arena* arena, const contract::Calendar& value) {
  holder_calendar out{};
  out.milestones = to_c_list(arena, value.milestones);
  out.created_cards = to_c_list(arena, value.created_cards);
  out.updated_cards = to_c_list(arena, value.updated_cards);
  return out;
}

holder_asset_import to_c(holder_arena* arena, const contract::AssetImport& value) {
  holder_asset_import out{};
  out.resource_id = copy(arena, value.resource_id);
  out.asset_id = copy(arena, value.asset_id);
  out.duplicate_reused = value.duplicate_reused;
  out.link_created = value.link_created;
  return out;
}

holder_asset_file to_c(holder_arena* arena, const contract::AssetFile& value) {
  holder_asset_file out{};
  out.path = copy(arena, value.path);
  out.original_filename = copy(arena, value.original_filename);
  out.media_type = copy(arena, value.media_type);
  out.byte_size = value.byte_size;
  return out;
}

holder_asset_placement to_c(holder_arena* arena, const contract::AssetPlacement& value) {
  holder_asset_placement out{};
  out.placement_id = copy(arena, value.placement_id);
  out.location_id = copy(arena, value.location_id);
  out.encoding = to_c_enum(value.encoding);
  out.stored_byte_size = value.stored_byte_size;
  out.created_at = value.created_at;
  return out;
}

holder_asset_placement_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AssetPlacement>& values
) {
  auto* items = make<holder_asset_placement>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_resource_asset to_c(holder_arena* arena, const contract::ResourceAsset& value) {
  holder_resource_asset out{};
  out.asset_id = copy(arena, value.asset_id);
  out.original_filename = copy(arena, value.original_filename);
  out.media_type = copy(arena, value.media_type);
  out.byte_size = value.byte_size;
  out.plaintext_sha256 = copy(arena, value.plaintext_sha256);
  out.placements = to_c_list(arena, value.placements);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_resource_asset_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ResourceAsset>& values
) {
  auto* items = make<holder_resource_asset>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_resource to_c(holder_arena* arena, const contract::Resource& value) {
  holder_resource out{};
  out.resource_id = copy(arena, value.resource_id);
  out.project_id = copy(arena, value.project_id);
  out.type = copy(arena, value.type);
  out.label = copy(arena, value.label);
  out.metadata = to_c_resource_metadata(arena, value.metadata);
  out.assets = to_c_list(arena, value.assets);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_resource_list to_c_list(holder_arena* arena, const std::vector<contract::Resource>& values) {
  auto* items = make<holder_resource>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_document_revision to_c(holder_arena* arena, const contract::DocumentRevision& value) {
  holder_document_revision out{};
  out.resource_id = copy(arena, value.resource_id);
  out.revision_oid = copy(arena, value.revision_oid);
  return out;
}

holder_translation_page to_c(holder_arena* arena, const contract::TranslationPage& value) {
  holder_translation_page out{};
  out.source_page_number = value.source_page_number;
  out.text = copy(arena, value.text);
  out.language_unclassified = copy_value<bool>(arena, value.language_unclassified);
  return out;
}

holder_translation_page_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TranslationPage>& values
) {
  auto* items = make<holder_translation_page>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_translation_provenance to_c(
    holder_arena* arena,
    const contract::TranslationProvenance& value
) {
  holder_translation_provenance out{};
  out.processor = copy(arena, value.processor);
  out.processor_version = copy(arena, value.processor_version);
  out.model = copy_text(arena, value.model);
  out.instructions = copy_text(arena, value.instructions);
  out.source_language = copy_text(arena, value.source_language);
  return out;
}

holder_translation to_c(holder_arena* arena, const contract::Translation& value) {
  holder_translation out{};
  out.source = to_c(arena, value.source);
  out.target_language = copy(arena, value.target_language);
  out.pages = to_c_list(arena, value.pages);
  out.provenance = to_c(arena, value.provenance);
  out.title = copy_text(arena, value.title);
  out.source_title = copy_text(arena, value.source_title);
  out.resource_id = copy(arena, value.resource_id);
  out.project_id = copy(arena, value.project_id);
  out.created_at = value.created_at;
  out.current_source_title = copy_text(arena, value.current_source_title);
  return out;
}

holder_translation_reference to_c(
    holder_arena* arena,
    const contract::TranslationReference& value
) {
  holder_translation_reference out{};
  out.resource_id = copy(arena, value.resource_id);
  out.label = copy(arena, value.label);
  out.created_at = value.created_at;
  out.automatic = value.automatic;
  out.source_is_current = copy_value<bool>(arena, value.source_is_current);
  return out;
}

holder_translation_reference_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TranslationReference>& values
) {
  auto* items = make<holder_translation_reference>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_extraction_save_result to_c(holder_arena*, const contract::ExtractionSaveResult& value) {
  holder_extraction_save_result out{};
  out.saved = value.saved;
  return out;
}

holder_ocr_page to_c(holder_arena*, const contract::OcrPage& value) {
  holder_ocr_page out{};
  out.page_number = value.page_number;
  return out;
}

holder_ocr_page_list to_c_list(holder_arena* arena, const std::vector<contract::OcrPage>& values) {
  auto* items = make<holder_ocr_page>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_deferred_pdf_ocr to_c(holder_arena* arena, const contract::DeferredPdfOcr& value) {
  holder_deferred_pdf_ocr out{};
  out.revision = copy_text(arena, value.revision);
  out.pages = to_c_list(arena, value.pages);
  return out;
}

holder_extraction_page to_c(holder_arena* arena, const contract::ExtractionPage& value) {
  holder_extraction_page out{};
  out.page_number = value.page_number;
  out.text = copy(arena, value.text);
  return out;
}

holder_extraction_page_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ExtractionPage>& values
) {
  auto* items = make<holder_extraction_page>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_pinned_extraction to_c(holder_arena* arena, const contract::PinnedExtraction& value) {
  holder_pinned_extraction out{};
  out.source = to_c(arena, value.source);
  out.pages = to_c_list(arena, value.pages);
  out.title = copy_text(arena, value.title);
  return out;
}

holder_automatic_translation_source to_c(
    holder_arena* arena,
    const contract::AutomaticTranslationSource& value
) {
  holder_automatic_translation_source out{};
  out.pinned = copy_optional<holder_pinned_extraction>(arena, value.pinned, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_automatic_translation_save to_c(
    holder_arena* arena,
    const contract::AutomaticTranslationSave& value
) {
  holder_automatic_translation_save out{};
  out.saved = copy_optional<holder_translation>(arena, value.saved, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_attachment_translation to_c(
    holder_arena* arena,
    const contract::AttachmentTranslation& value
) {
  holder_attachment_translation out{};
  out.resource_id = copy(arena, value.resource_id);
  out.target_language = copy(arena, value.target_language);
  out.source_language = copy_text(arena, value.source_language);
  out.title = copy_text(arena, value.title);
  out.processor = copy(arena, value.processor);
  out.automatic = value.automatic;
  out.source_is_current = copy_value<bool>(arena, value.source_is_current);
  return out;
}

holder_attachment_translation_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AttachmentTranslation>& values
) {
  auto* items = make<holder_attachment_translation>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_attachment_summary to_c(holder_arena* arena, const contract::AttachmentSummary& value) {
  holder_attachment_summary out{};
  out.resource_id = copy(arena, value.resource_id);
  out.asset_id = copy(arena, value.asset_id);
  out.file_name = copy(arena, value.file_name);
  out.media_type = copy(arena, value.media_type);
  out.title = copy_text(arena, value.title);
  out.page_count = copy_value<int32_t>(arena, value.page_count);
  out.extraction_id = copy_text(arena, value.extraction_id);
  out.translations = to_c_list(arena, value.translations);
  return out;
}

holder_attachment_summary_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::AttachmentSummary>& values
) {
  auto* items = make<holder_attachment_summary>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_extraction_source to_c(holder_arena* arena, const contract::ExtractionSource& value) {
  holder_extraction_source out{};
  out.resource_id = copy(arena, value.resource_id);
  out.asset_id = copy(arena, value.asset_id);
  out.plaintext_sha256 = copy(arena, value.plaintext_sha256);
  return out;
}

holder_extraction_provenance to_c(
    holder_arena* arena,
    const contract::ExtractionProvenance& value
) {
  holder_extraction_provenance out{};
  out.operation = copy(arena, value.operation);
  out.processor = copy(arena, value.processor);
  out.processor_version = copy(arena, value.processor_version);
  out.text_layout = copy(arena, value.text_layout);
  return out;
}

holder_document_title to_c(holder_arena* arena, const contract::DocumentTitle& value) {
  holder_document_title out{};
  out.text = copy(arena, value.text);
  out.method = copy(arena, value.method);
  return out;
}

holder_extraction to_c(holder_arena* arena, const contract::Extraction& value) {
  holder_extraction out{};
  out.extraction_id = copy(arena, value.extraction_id);
  out.project_id = copy(arena, value.project_id);
  out.source = to_c(arena, value.source);
  out.provenance = to_c(arena, value.provenance);
  out.pages = to_c_list(arena, value.pages);
  out.created_at = value.created_at;
  out.title = copy_optional<holder_document_title>(arena, value.title, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_extraction_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::Extraction>& values
) {
  auto* items = make<holder_extraction>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_ocr_provenance to_c(holder_arena* arena, const contract::OcrProvenance& value) {
  holder_ocr_provenance out{};
  out.processor_version = copy(arena, value.processor_version);
  out.language = copy(arena, value.language);
  out.pages = to_c_list(arena, value.pages);
  return out;
}

holder_project to_c(holder_arena* arena, const contract::Project& value) {
  holder_project out{};
  out.project_id = copy(arena, value.project_id);
  out.name = copy(arena, value.name);
  out.root_path = copy(arena, value.root_path);
  out.git_remote_url = copy_text(arena, value.git_remote_url);
  out.git_provider = copy_text(arena, value.git_provider);
  out.privacy_mode = to_c_enum(value.privacy_mode);
  out.project_key_id = copy_text(arena, value.project_key_id);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.is_home = value.is_home;
  out.can_be_shared = value.can_be_shared;
  return out;
}

holder_home_project to_c(holder_arena* arena, const contract::HomeProject& value) {
  holder_home_project out{};
  out.project = copy_optional<holder_project>(arena, value.project, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_project_list_item to_c(holder_arena* arena, const contract::ProjectListItem& value) {
  holder_project_list_item out{};
  out.project_id = copy(arena, value.project_id);
  out.name = copy(arena, value.name);
  out.root_path = copy(arena, value.root_path);
  out.git_remote_url = copy_text(arena, value.git_remote_url);
  out.git_provider = copy_text(arena, value.git_provider);
  out.privacy_mode = to_c_enum(value.privacy_mode);
  out.project_key_id = copy_text(arena, value.project_key_id);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.is_home = value.is_home;
  out.can_be_shared = value.can_be_shared;
  out.card_count = copy_value<int32_t>(arena, value.card_count);
  out.root_card_count = copy_value<int32_t>(arena, value.root_card_count);
  return out;
}

holder_project_list_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectListItem>& values
) {
  auto* items = make<holder_project_list_item>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_project_card_activity to_c(holder_arena* arena, const contract::ProjectCardActivity& value) {
  holder_project_card_activity out{};
  out.project_id = copy(arena, value.project_id);
  out.card_count = value.card_count;
  out.last_card_change_at = copy_value<int64_t>(arena, value.last_card_change_at);
  return out;
}

holder_project_card_activity_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectCardActivity>& values
) {
  auto* items = make<holder_project_card_activity>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_missing_project to_c(holder_arena* arena, const contract::MissingProject& value) {
  holder_missing_project out{};
  out.project_id = copy(arena, value.project_id);
  out.name = copy_text(arena, value.name);
  out.reason = to_c_enum(value.reason);
  out.can_be_opened = value.can_be_opened;
  out.error = copy_text(arena, value.error);
  return out;
}

holder_missing_project_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::MissingProject>& values
) {
  auto* items = make<holder_missing_project>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_project_settings to_c(holder_arena*, const contract::ProjectSettings& value) {
  holder_project_settings out{};
  out.card_titles_in_git_history = value.card_titles_in_git_history;
  return out;
}

holder_project_device to_c(holder_arena* arena, const contract::ProjectDevice& value) {
  holder_project_device out{};
  out.deploy_key_id = value.deploy_key_id;
  out.key_fingerprint = copy(arena, value.key_fingerprint);
  out.repository = copy_text(arena, value.repository);
  out.device_name = copy_text(arena, value.device_name);
  out.host_user_id = copy_value<int64_t>(arena, value.host_user_id);
  out.host_login = copy_text(arena, value.host_login);
  out.request_number = copy_value<int32_t>(arena, value.request_number);
  out.added_at = value.added_at;
  out.added_by = copy_text(arena, value.added_by);
  return out;
}

holder_project_device_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectDevice>& values
) {
  auto* items = make<holder_project_device>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_encryption_safety_check to_c(
    holder_arena* arena,
    const contract::EncryptionSafetyCheck& value
) {
  holder_encryption_safety_check out{};
  out.ok = value.ok;
  out.checked_files = value.checked_files;
  out.unsafe_files = value.unsafe_files;
  out.unsafe_paths = copy_strings(arena, value.unsafe_paths);
  out.message = copy(arena, value.message);
  return out;
}

holder_project_encryption_check to_c(
    holder_arena* arena,
    const contract::ProjectEncryptionCheck& value
) {
  holder_project_encryption_check out{};
  out.project_id = copy(arena, value.project_id);
  out.privacy_mode = to_c_enum(value.privacy_mode);
  out.check = to_c(arena, value.check);
  return out;
}

holder_hierarchy_repair_move to_c(holder_arena* arena, const contract::HierarchyRepairMove& value) {
  holder_hierarchy_repair_move out{};
  out.card_id = copy(arena, value.card_id);
  out.parent_card_id = copy_text(arena, value.parent_card_id);
  return out;
}

holder_hierarchy_repair_move_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HierarchyRepairMove>& values
) {
  auto* items = make<holder_hierarchy_repair_move>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_hierarchy_repair to_c(holder_arena* arena, const contract::HierarchyRepair& value) {
  holder_hierarchy_repair out{};
  out.applied = value.applied;
  out.moved = to_c_list(arena, value.moved);
  out.changed_card_count = value.changed_card_count;
  out.cycle_card_ids = copy_strings(arena, value.cycle_card_ids);
  return out;
}

holder_rebuild_result to_c(holder_arena* arena, const contract::RebuildResult& value) {
  holder_rebuild_result out{};
  out.project_id = copy(arena, value.project_id);
  out.cards = value.cards;
  out.ai_messages = value.ai_messages;
  out.ai_threads = value.ai_threads;
  out.links = value.links;
  return out;
}

holder_reindex_result to_c(holder_arena* arena, const contract::ReindexResult& value) {
  holder_reindex_result out{};
  out.message = copy(arena, value.message);
  return out;
}

holder_recovery_snapshot_link to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotLink& value
) {
  holder_recovery_snapshot_link out{};
  out.target_type = to_c_enum(value.target_type);
  out.target_id = copy(arena, value.target_id);
  out.target_project_id = copy_text(arena, value.target_project_id);
  out.kind = copy(arena, value.kind);
  out.label = copy_text(arena, value.label);
  return out;
}

holder_recovery_snapshot_link_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotLink>& values
) {
  auto* items = make<holder_recovery_snapshot_link>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_milestone to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotMilestone& value
) {
  holder_recovery_snapshot_milestone out{};
  out.dates = to_c_list(arena, value.dates);
  out.kind = copy_text(arena, value.kind);
  out.description = copy_text(arena, value.description);
  out.people = to_c_list(arena, value.people);
  out.resolution = to_c(arena, value.resolution);
  return out;
}

holder_recovery_snapshot_milestone_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotMilestone>& values
) {
  auto* items = make<holder_recovery_snapshot_milestone>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_placement to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotPlacement& value
) {
  holder_recovery_snapshot_placement out{};
  out.placement_id = copy(arena, value.placement_id);
  out.location_id = copy(arena, value.location_id);
  out.object_key = copy(arena, value.object_key);
  out.encoding = to_c_enum(value.encoding);
  out.stored_byte_size = value.stored_byte_size;
  out.stored_sha256 = copy(arena, value.stored_sha256);
  out.created_at = value.created_at;
  return out;
}

holder_recovery_snapshot_placement_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotPlacement>& values
) {
  auto* items = make<holder_recovery_snapshot_placement>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_asset to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotAsset& value
) {
  holder_recovery_snapshot_asset out{};
  out.asset_id = copy(arena, value.asset_id);
  out.original_filename = copy(arena, value.original_filename);
  out.media_type = copy(arena, value.media_type);
  out.byte_size = value.byte_size;
  out.plaintext_sha256 = copy(arena, value.plaintext_sha256);
  out.placements = to_c_list(arena, value.placements);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_recovery_snapshot_asset_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotAsset>& values
) {
  auto* items = make<holder_recovery_snapshot_asset>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_resource to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotResource& value
) {
  holder_recovery_snapshot_resource out{};
  out.resource_id = copy(arena, value.resource_id);
  out.type = copy(arena, value.type);
  out.label = copy(arena, value.label);
  out.metadata = to_c_resource_metadata(arena, value.metadata);
  out.assets = to_c_list(arena, value.assets);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_recovery_snapshot_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotResource>& values
) {
  auto* items = make<holder_recovery_snapshot_resource>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_location to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotLocation& value
) {
  holder_recovery_snapshot_location out{};
  out.location_id = copy(arena, value.location_id);
  out.name = copy(arena, value.name);
  out.provider = to_c_enum(value.provider);
  out.configuration = to_c_location_configuration(arena, value.configuration);
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  return out;
}

holder_recovery_snapshot_location_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotLocation>& values
) {
  auto* items = make<holder_recovery_snapshot_location>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_card to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotCard& value
) {
  holder_recovery_snapshot_card out{};
  out.card_id = copy(arena, value.card_id);
  out.project_id = copy(arena, value.project_id);
  out.project_name = copy(arena, value.project_name);
  out.privacy_mode = to_c_enum(value.privacy_mode);
  out.title = copy(arena, value.title);
  out.content = copy(arena, value.content);
  out.tags = copy_strings(arena, value.tags);
  out.card_type = copy_text(arena, value.card_type);
  out.prompted = copy_optional<holder_card_prompt>(arena, value.prompted, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.parent_card_id = copy_text(arena, value.parent_card_id);
  out.sort_key = value.sort_key;
  out.created_at = value.created_at;
  out.updated_at = value.updated_at;
  out.links = to_c_list(arena, value.links);
  out.milestones = to_c_list(arena, value.milestones);
  out.resources = to_c_list(arena, value.resources);
  out.locations = to_c_list(arena, value.locations);
  out.written_by_ai = value.written_by_ai;
  return out;
}

holder_recovery_snapshot_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::RecoverySnapshotCard>& values
) {
  auto* items = make<holder_recovery_snapshot_card>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_recovery_snapshot_page to_c(
    holder_arena* arena,
    const contract::RecoverySnapshotPage& value
) {
  holder_recovery_snapshot_page out{};
  out.cards = to_c_list(arena, value.cards);
  out.lines = copy_strings(arena, value.lines);
  out.next_cursor = copy_text(arena, value.next_cursor);
  out.commit = copy_text(arena, value.commit);
  out.synced_commit = copy_text(arena, value.synced_commit);
  return out;
}

holder_restored_backup to_c(holder_arena* arena, const contract::RestoredBackup& value) {
  holder_restored_backup out{};
  out.project = to_c(arena, value.project);
  out.added_cards = value.added_cards;
  return out;
}

holder_generated_password to_c(holder_arena* arena, const contract::GeneratedPassword& value) {
  holder_generated_password out{};
  out.password = copy(arena, value.password);
  return out;
}

holder_project_recovery_token_export_result to_c(
    holder_arena* arena,
    const contract::ProjectRecoveryTokenExportResult& value
) {
  holder_project_recovery_token_export_result out{};
  out.project_id = copy(arena, value.project_id);
  out.key_id = copy(arena, value.key_id);
  out.recovery_token = copy(arena, value.recovery_token);
  return out;
}

holder_project_recovery_token_import_result to_c(
    holder_arena* arena,
    const contract::ProjectRecoveryTokenImportResult& value
) {
  holder_project_recovery_token_import_result out{};
  out.project_id = copy(arena, value.project_id);
  return out;
}

holder_recovery_token_global_import_result to_c(
    holder_arena* arena,
    const contract::RecoveryTokenGlobalImportResult& value
) {
  holder_recovery_token_global_import_result out{};
  out.project_id = copy(arena, value.project_id);
  out.project_created = value.project_created;
  out.remote_hint_present = value.remote_hint_present;
  out.remote_configured = value.remote_configured;
  out.remote_error = copy_text(arena, value.remote_error);
  out.pull_status = to_c_enum(value.pull_status);
  out.pull_error = copy_text(arena, value.pull_error);
  return out;
}

holder_device_request to_c(holder_arena* arena, const contract::DeviceRequest& value) {
  holder_device_request out{};
  out.public_key = copy(arena, value.public_key);
  out.device_name = copy_text(arena, value.device_name);
  out.repository = copy_text(arena, value.repository);
  return out;
}

holder_holder_message_summary to_c(
    holder_arena* arena,
    const contract::HolderMessageSummary& value
) {
  holder_holder_message_summary out{};
  out.id = copy(arena, value.id);
  out.type = to_c_enum(value.type);
  out.created_at = value.created_at;
  out.project_id = copy_text(arena, value.project_id);
  out.project_name = copy_text(arena, value.project_name);
  out.from_device = copy_text(arena, value.from_device);
  out.device_request =
      copy_optional<holder_device_request>(arena, value.device_request, [&](const auto& item) {
        return to_c(arena, item);
      });
  return out;
}

holder_holder_message_file to_c(holder_arena* arena, const contract::HolderMessageFile& value) {
  holder_holder_message_file out{};
  out.id = copy(arena, value.id);
  out.message = copy(arena, value.message);
  out.file_name = copy(arena, value.file_name);
  return out;
}

holder_device_request_reading to_c(
    holder_arena* arena,
    const contract::DeviceRequestReading& value
) {
  holder_device_request_reading out{};
  out.status = to_c_enum(value.status);
  out.request = copy_optional<holder_device_request>(arena, value.request, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_device_request_issue_text to_c(
    holder_arena* arena,
    const contract::DeviceRequestIssueText& value
) {
  holder_device_request_issue_text out{};
  out.text = copy(arena, value.text);
  out.title = copy(arena, value.title);
  out.body = copy(arena, value.body);
  out.label = copy(arena, value.label);
  return out;
}

holder_device_request_verdict to_c(holder_arena*, const contract::DeviceRequestVerdict& value) {
  holder_device_request_verdict out{};
  out.decision = to_c_enum(value.decision);
  return out;
}

holder_push_permission to_c(holder_arena*, const contract::PushPermission& value) {
  holder_push_permission out{};
  out.can_push = value.can_push;
  return out;
}

holder_device_key_description to_c(
    holder_arena* arena,
    const contract::DeviceKeyDescription& value
) {
  holder_device_key_description out{};
  out.title = copy(arena, value.title);
  out.key_fingerprint = copy(arena, value.key_fingerprint);
  return out;
}

holder_device_key_owner to_c(holder_arena* arena, const contract::DeviceKeyOwner& value) {
  holder_device_key_owner out{};
  out.deploy_key_id = value.deploy_key_id;
  out.account_id = copy_value<int64_t>(arena, value.account_id);
  out.login = copy_text(arena, value.login);
  out.device_name = copy_text(arena, value.device_name);
  return out;
}

holder_device_key_owner_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::DeviceKeyOwner>& values
) {
  auto* items = make<holder_device_key_owner>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_pull_clash to_c(holder_arena* arena, const contract::PullClash& value) {
  holder_pull_clash out{};
  out.kind = to_c_enum(value.kind);
  out.path = copy(arena, value.path);
  out.label = copy_text(arena, value.label);
  out.field = copy_text(arena, value.field);
  out.kept = to_c_enum(value.kept);
  out.dropped_text = copy_text(arena, value.dropped_text);
  return out;
}

holder_pull_clash_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::PullClash>& values
) {
  auto* items = make<holder_pull_clash>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_last_pull_changes to_c(holder_arena* arena, const contract::LastPullChanges& value) {
  holder_last_pull_changes out{};
  out.merged_card_ids = copy_strings(arena, value.merged_card_ids);
  out.kept_out_of_trash_card_ids = copy_strings(arena, value.kept_out_of_trash_card_ids);
  out.restored_from_trash_card_ids = copy_strings(arena, value.restored_from_trash_card_ids);
  out.conflict_copy_ids = copy_strings(arena, value.conflict_copy_ids);
  out.hidden_cards_repaired = value.hidden_cards_repaired;
  out.clashes = to_c_list(arena, value.clashes);
  out.pulled_at = value.pulled_at;
  return out;
}

holder_conflict_copy to_c(holder_arena* arena, const contract::ConflictCopy& value) {
  holder_conflict_copy out{};
  out.original_card_id = copy(arena, value.original_card_id);
  out.original = copy_optional<holder_card_summary>(arena, value.original, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.copy_card = to_c(arena, value.copy_card);
  return out;
}

holder_conflict_copy_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ConflictCopy>& values
) {
  auto* items = make<holder_conflict_copy>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_sync_state to_c(holder_arena* arena, const contract::SyncState& value) {
  holder_sync_state out{};
  out.project_id = copy(arena, value.project_id);
  out.last_commit_at = copy_value<int64_t>(arena, value.last_commit_at);
  out.last_push_at = copy_value<int64_t>(arena, value.last_push_at);
  out.last_pull_at = copy_value<int64_t>(arena, value.last_pull_at);
  out.uncommitted_changes_count = value.uncommitted_changes_count;
  out.unpushed_commits_count = value.unpushed_commits_count;
  out.last_push_status = copy_text(arena, value.last_push_status);
  out.last_pull_status = copy_text(arena, value.last_pull_status);
  out.last_sync_error = copy_text(arena, value.last_sync_error);
  out.last_sync_error_at = copy_value<int64_t>(arena, value.last_sync_error_at);
  out.retry_count = value.retry_count;
  out.next_retry_at = copy_value<int64_t>(arena, value.next_retry_at);
  out.pull_retry_count = value.pull_retry_count;
  out.next_pull_retry_at = copy_value<int64_t>(arena, value.next_pull_retry_at);
  out.updated_at = copy_value<int64_t>(arena, value.updated_at);
  out.last_pull_changes = copy_optional<holder_last_pull_changes>(
      arena,
      value.last_pull_changes,
      [&](const auto& item) {
        return to_c(arena, item);
      }
  );
  out.conflict_copies = copy_optional<holder_conflict_copy_list>(
      arena,
      value.conflict_copies,
      [&](const auto& items) {
        return to_c_list(arena, items);
      }
  );
  return out;
}

holder_conflict_changed_line to_c(holder_arena*, const contract::ConflictChangedLine& value) {
  holder_conflict_changed_line out{};
  out.line = value.line;
  return out;
}

holder_conflict_changed_line_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ConflictChangedLine>& values
) {
  auto* items = make<holder_conflict_changed_line>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_conflict_comparison to_c(holder_arena* arena, const contract::ConflictComparison& value) {
  holder_conflict_comparison out{};
  out.original = to_c(arena, value.original);
  out.copy_card = to_c(arena, value.copy_card);
  out.original_changed_lines = to_c_list(arena, value.original_changed_lines);
  out.copy_changed_lines = to_c_list(arena, value.copy_changed_lines);
  out.truncated = value.truncated;
  out.original_edited_on = to_c_enum(value.original_edited_on);
  out.copy_edited_on = to_c_enum(value.copy_edited_on);
  out.review_token = copy(arena, value.review_token);
  return out;
}

holder_conflict_copy_cleanup_review to_c(
    holder_arena* arena,
    const contract::ConflictCopyCleanupReview& value
) {
  holder_conflict_copy_cleanup_review out{};
  out.cleanup_token = copy(arena, value.cleanup_token);
  out.copy_links = to_c_list(arena, value.copy_links);
  out.copy_milestones = to_c_list(arena, value.copy_milestones);
  out.backlinks = to_c_list(arena, value.backlinks);
  out.children = to_c_list(arena, value.children);
  out.promotion_parent =
      copy_optional<holder_card_summary>(arena, value.promotion_parent, [&](const auto& item) {
        return to_c(arena, item);
      });
  out.placement_differs = value.placement_differs;
  out.preserves_original = value.preserves_original;
  out.copy_tags = copy_strings(arena, value.copy_tags);
  return out;
}

holder_conflict_resolution_result to_c(
    holder_arena* arena,
    const contract::ConflictResolutionResult& value
) {
  holder_conflict_resolution_result out{};
  out.card = to_c(arena, value.card);
  out.cleanup = to_c(arena, value.cleanup);
  return out;
}

holder_pull_changes to_c(holder_arena* arena, const contract::PullChanges& value) {
  holder_pull_changes out{};
  out.merged_card_ids = copy_strings(arena, value.merged_card_ids);
  out.kept_out_of_trash_card_ids = copy_strings(arena, value.kept_out_of_trash_card_ids);
  out.restored_from_trash_card_ids = copy_strings(arena, value.restored_from_trash_card_ids);
  out.conflict_copy_ids = copy_strings(arena, value.conflict_copy_ids);
  out.hidden_cards_repaired = value.hidden_cards_repaired;
  out.clashes = to_c_list(arena, value.clashes);
  return out;
}

holder_pull_phase to_c(holder_arena* arena, const contract::PullPhase& value) {
  holder_pull_phase out{};
  out.attempted = value.attempted;
  out.status = to_c_enum(value.status);
  out.conflicts_resolved = value.conflicts_resolved;
  out.hidden_cards_repaired = value.hidden_cards_repaired;
  out.changes = to_c(arena, value.changes);
  out.error_message = copy_text(arena, value.error_message);
  return out;
}

holder_push_phase to_c(holder_arena* arena, const contract::PushPhase& value) {
  holder_push_phase out{};
  out.attempted = value.attempted;
  out.status = to_c_enum(value.status);
  out.ahead_count = value.ahead_count;
  out.behind_count = value.behind_count;
  out.local_head_commit = copy_text(arena, value.local_head_commit);
  out.error_message = copy_text(arena, value.error_message);
  return out;
}

holder_sync_result to_c(holder_arena* arena, const contract::SyncResult& value) {
  holder_sync_result out{};
  out.project_id = copy(arena, value.project_id);
  out.status = to_c_enum(value.status);
  out.remote_url = copy_text(arena, value.remote_url);
  out.pull = to_c(arena, value.pull);
  out.push = to_c(arena, value.push);
  return out;
}

holder_due_sync_result to_c(holder_arena* arena, const contract::DueSyncResult& value) {
  holder_due_sync_result out{};
  out.project_id = copy(arena, value.project_id);
  out.remote_url = copy_text(arena, value.remote_url);
  out.pull = to_c(arena, value.pull);
  out.push = to_c(arena, value.push);
  return out;
}

holder_cleared_git_locks to_c(holder_arena* arena, const contract::ClearedGitLocks& value) {
  holder_cleared_git_locks out{};
  out.removed = copy_strings(arena, value.removed);
  return out;
}

holder_git_server_key to_c(holder_arena* arena, const contract::GitServerKey& value) {
  holder_git_server_key out{};
  out.host = copy(arena, value.host);
  out.port = value.port;
  out.key = copy(arena, value.key);
  out.fingerprint = copy(arena, value.fingerprint);
  out.trusted_elsewhere = value.trusted_elsewhere;
  return out;
}

holder_remote_test_result to_c(holder_arena* arena, const contract::RemoteTestResult& value) {
  holder_remote_test_result out{};
  out.project_id = copy(arena, value.project_id);
  out.status = to_c_enum(value.status);
  out.remote_url = copy_text(arena, value.remote_url);
  out.remote_has_head = value.remote_has_head;
  out.error_message = copy_text(arena, value.error_message);
  out.server = copy_optional<holder_git_server_key>(arena, value.server, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

holder_history_attribution to_c(holder_arena* arena, const contract::HistoryAttribution& value) {
  holder_history_attribution out{};
  out.state = to_c_enum(value.state);
  out.identity_id = copy_text(arena, value.identity_id);
  out.display_name = copy_text(arena, value.display_name);
  return out;
}

holder_history_author to_c(holder_arena* arena, const contract::HistoryAuthor& value) {
  holder_history_author out{};
  out.name = copy(arena, value.name);
  out.email = copy(arena, value.email);
  out.username = copy_text(arena, value.username);
  out.attribution =
      copy_optional<holder_history_attribution>(arena, value.attribution, [&](const auto& item) {
        return to_c(arena, item);
      });
  return out;
}

holder_history_affected_path to_c(holder_arena* arena, const contract::HistoryAffectedPath& value) {
  holder_history_affected_path out{};
  out.path = copy(arena, value.path);
  out.title = copy_text(arena, value.title);
  out.detail = copy_text(arena, value.detail);
  return out;
}

holder_history_affected_path_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HistoryAffectedPath>& values
) {
  auto* items = make<holder_history_affected_path>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_history_affected_object to_c(
    holder_arena* arena,
    const contract::HistoryAffectedObject& value
) {
  holder_history_affected_object out{};
  out.kind = to_c_enum(value.kind);
  out.paths = copy_strings(arena, value.paths);
  out.items = to_c_list(arena, value.items);
  return out;
}

holder_history_affected_object_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HistoryAffectedObject>& values
) {
  auto* items = make<holder_history_affected_object>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_project_activity to_c(holder_arena* arena, const contract::ProjectActivity& value) {
  holder_project_activity out{};
  out.oid = copy(arena, value.oid);
  out.parent_oids = copy_strings(arena, value.parent_oids);
  out.author = to_c(arena, value.author);
  out.authored_at = value.authored_at;
  out.committed_at = value.committed_at;
  out.message = copy(arena, value.message);
  out.affected_objects = to_c_list(arena, value.affected_objects);
  out.is_merge = value.is_merge;
  return out;
}

holder_project_activity_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ProjectActivity>& values
) {
  auto* items = make<holder_project_activity>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_project_history_page to_c(holder_arena* arena, const contract::ProjectHistoryPage& value) {
  holder_project_history_page out{};
  out.head_oid = copy_text(arena, value.head_oid);
  out.activities = to_c_list(arena, value.activities);
  out.next_cursor = copy_text(arena, value.next_cursor);
  out.scan_limited = value.scan_limited;
  return out;
}

holder_card_history_save to_c(holder_arena* arena, const contract::CardHistorySave& value) {
  holder_card_history_save out{};
  out.oid = copy(arena, value.oid);
  out.parent_oids = copy_strings(arena, value.parent_oids);
  out.authored_at = value.authored_at;
  out.committed_at = value.committed_at;
  out.message = copy(arena, value.message);
  out.attribution =
      copy_optional<holder_history_attribution>(arena, value.attribution, [&](const auto& item) {
        return to_c(arena, item);
      });
  return out;
}

holder_card_history_save_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistorySave>& values
) {
  auto* items = make<holder_card_history_save>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_history_entry to_c(holder_arena* arena, const contract::CardHistoryEntry& value) {
  holder_card_history_entry out{};
  out.first_oid = copy(arena, value.first_oid);
  out.last_oid = copy(arena, value.last_oid);
  out.parent_oids = copy_strings(arena, value.parent_oids);
  out.visible_parent_oids = copy_strings(arena, value.visible_parent_oids);
  out.author = to_c(arena, value.author);
  out.started_at = value.started_at;
  out.ended_at = value.ended_at;
  out.kind = copy(arena, value.kind);
  out.summary = copy(arena, value.summary);
  out.commit_count = value.commit_count;
  out.is_merge = value.is_merge;
  out.saves = to_c_list(arena, value.saves);
  out.resource_id = copy_text(arena, value.resource_id);
  out.linked_resource_id = copy_text(arena, value.linked_resource_id);
  out.resource_title = copy_text(arena, value.resource_title);
  out.language = copy_text(arena, value.language);
  return out;
}

holder_card_history_entry_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistoryEntry>& values
) {
  auto* items = make<holder_card_history_entry>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_history_page to_c(holder_arena* arena, const contract::CardHistoryPage& value) {
  holder_card_history_page out{};
  out.head_oid = copy_text(arena, value.head_oid);
  out.entries = to_c_list(arena, value.entries);
  out.next_cursor = copy_text(arena, value.next_cursor);
  out.scan_limited = value.scan_limited;
  return out;
}

holder_card_history_version to_c(holder_arena* arena, const contract::CardHistoryVersion& value) {
  holder_card_history_version out{};
  out.exists = value.exists;
  out.oid = copy(arena, value.oid);
  out.title = copy(arena, value.title);
  out.body = copy(arena, value.body);
  return out;
}

holder_card_history_diff_line to_c(
    holder_arena* arena,
    const contract::CardHistoryDiffLine& value
) {
  holder_card_history_diff_line out{};
  out.origin = copy(arena, value.origin);
  out.text = copy(arena, value.text);
  out.old_line = copy_value<int64_t>(arena, value.old_line);
  out.new_line = copy_value<int64_t>(arena, value.new_line);
  return out;
}

holder_card_history_diff_line_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardHistoryDiffLine>& values
) {
  auto* items = make<holder_card_history_diff_line>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_history_comparison to_c(
    holder_arena* arena,
    const contract::CardHistoryComparison& value
) {
  holder_card_history_comparison out{};
  out.before = to_c(arena, value.before);
  out.after = to_c(arena, value.after);
  out.summary = copy(arena, value.summary);
  out.added_tags = copy_strings(arena, value.added_tags);
  out.removed_tags = copy_strings(arena, value.removed_tags);
  out.lines = to_c_list(arena, value.lines);
  out.truncated = value.truncated;
  return out;
}

holder_card_history_snapshot to_c(holder_arena* arena, const contract::CardHistorySnapshot& value) {
  holder_card_history_snapshot out{};
  out.card_id = copy(arena, value.card_id);
  out.snapshot = to_c(arena, value.snapshot);
  return out;
}

holder_card_history_restore_result to_c(
    holder_arena* arena,
    const contract::CardHistoryRestoreResult& value
) {
  holder_card_history_restore_result out{};
  out.card_id = copy(arena, value.card_id);
  out.restored_from_oid = copy(arena, value.restored_from_oid);
  out.result_oid = copy(arena, value.result_oid);
  out.title = copy(arena, value.title);
  out.updated_at = value.updated_at;
  out.deleted_at = copy_value<int64_t>(arena, value.deleted_at);
  return out;
}

holder_resource_history_revision to_c(
    holder_arena* arena,
    const contract::ResourceHistoryRevision& value
) {
  holder_resource_history_revision out{};
  out.oid = copy(arena, value.oid);
  out.author = to_c(arena, value.author);
  out.committed_at = value.committed_at;
  out.message = copy(arena, value.message);
  out.authored_at = copy_value<int64_t>(arena, value.authored_at);
  return out;
}

holder_resource_history_revision_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::ResourceHistoryRevision>& values
) {
  auto* items = make<holder_resource_history_revision>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_resource_history_page to_c(holder_arena* arena, const contract::ResourceHistoryPage& value) {
  holder_resource_history_page out{};
  out.head_oid = copy_text(arena, value.head_oid);
  out.revisions = to_c_list(arena, value.revisions);
  out.next_cursor = copy_text(arena, value.next_cursor);
  out.scan_limited = value.scan_limited;
  return out;
}

holder_resource_history_metadata to_c(
    holder_arena* arena,
    const contract::ResourceHistoryMetadata& value
) {
  holder_resource_history_metadata out{};
  out.type = copy(arena, value.type);
  out.label = copy(arena, value.label);
  out.metadata = to_c_resource_metadata(arena, value.metadata);
  return out;
}

holder_resource_history_snapshot to_c(
    holder_arena* arena,
    const contract::ResourceHistorySnapshot& value
) {
  holder_resource_history_snapshot out{};
  out.resource_id = copy(arena, value.resource_id);
  out.oid = copy(arena, value.oid);
  out.snapshot =
      copy_optional<holder_resource_history_metadata>(arena, value.snapshot, [&](const auto& item) {
        return to_c(arena, item);
      });
  return out;
}

holder_resource_history_restore_result to_c(
    holder_arena* arena,
    const contract::ResourceHistoryRestoreResult& value
) {
  holder_resource_history_restore_result out{};
  out.resource_id = copy(arena, value.resource_id);
  out.restored_from_oid = copy(arena, value.restored_from_oid);
  out.result_oid = copy(arena, value.result_oid);
  return out;
}

holder_my_identity to_c(holder_arena* arena, const contract::MyIdentity& value) {
  holder_my_identity out{};
  out.project_id = copy(arena, value.project_id);
  out.identity_id = copy_text(arena, value.identity_id);
  out.available = value.available;
  return out;
}

holder_my_commit_author to_c(holder_arena* arena, const contract::MyCommitAuthor& value) {
  holder_my_commit_author out{};
  out.project_id = copy(arena, value.project_id);
  out.revision = copy_text(arena, value.revision);
  out.mode = to_c_enum(value.mode);
  out.source = to_c_enum(value.source);
  out.name = copy(arena, value.name);
  out.email = copy(arena, value.email);
  return out;
}

holder_identity to_c(holder_arena* arena, const contract::Identity& value) {
  holder_identity out{};
  out.project_id = copy(arena, value.project_id);
  out.identity_id = copy(arena, value.identity_id);
  out.created_at = value.created_at;
  out.preferred_name_claim_id = copy_text(arena, value.preferred_name_claim_id);
  return out;
}

holder_identity_list to_c_list(holder_arena* arena, const std::vector<contract::Identity>& values) {
  auto* items = make<holder_identity>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_identity_page to_c(holder_arena* arena, const contract::Page<contract::Identity>& value) {
  holder_identity_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_identity_name_match to_c(holder_arena* arena, const contract::IdentityNameMatch& value) {
  holder_identity_name_match out{};
  out.claim_id = copy(arena, value.claim_id);
  out.name = copy(arena, value.name);
  out.preferred = value.preferred;
  out.spelling_variant = value.spelling_variant;
  return out;
}

holder_identity_card_match to_c(holder_arena* arena, const contract::IdentityCardMatch& value) {
  holder_identity_card_match out{};
  out.card_id = copy(arena, value.card_id);
  out.title = copy(arena, value.title);
  out.excerpt = copy(arena, value.excerpt);
  out.roles = copy_strings(arena, value.roles);
  out.role_count = value.role_count;
  out.phrase_match = value.phrase_match;
  return out;
}

holder_identity_card_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentityCardMatch>& values
) {
  auto* items = make<holder_identity_card_match>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_identity_search_hit to_c(holder_arena* arena, const contract::IdentitySearchHit& value) {
  holder_identity_search_hit out{};
  out.identity_id = copy(arena, value.identity_id);
  out.preferred_name = copy_text(arena, value.preferred_name);
  out.matched_name =
      copy_optional<holder_identity_name_match>(arena, value.matched_name, [&](const auto& item) {
        return to_c(arena, item);
      });
  out.cards = to_c_list(arena, value.cards);
  out.matching_card_count = value.matching_card_count;
  return out;
}

holder_identity_search_hit_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentitySearchHit>& values
) {
  auto* items = make<holder_identity_search_hit>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_identity_search_hit_page to_c(
    holder_arena* arena,
    const contract::Page<contract::IdentitySearchHit>& value
) {
  holder_identity_search_hit_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_briefing_card to_c(holder_arena* arena, const contract::BriefingCard& value) {
  holder_briefing_card out{};
  out.card_id = copy(arena, value.card_id);
  out.title = copy(arena, value.title);
  out.role = copy(arena, value.role);
  out.updated_at = value.updated_at;
  return out;
}

holder_briefing_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::BriefingCard>& values
) {
  auto* items = make<holder_briefing_card>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_briefing_resource to_c(holder_arena* arena, const contract::BriefingResource& value) {
  holder_briefing_resource out{};
  out.resource_id = copy(arena, value.resource_id);
  out.label = copy(arena, value.label);
  out.claim_id = copy(arena, value.claim_id);
  out.role = copy(arena, value.role);
  out.updated_at = value.updated_at;
  return out;
}

holder_briefing_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::BriefingResource>& values
) {
  auto* items = make<holder_briefing_resource>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_identity_briefing to_c(holder_arena* arena, const contract::IdentityBriefing& value) {
  holder_identity_briefing out{};
  out.project_id = copy(arena, value.project_id);
  out.identity_id = copy(arena, value.identity_id);
  out.viewer_id = copy_text(arena, value.viewer_id);
  out.recent_cards = to_c_list(arena, value.recent_cards);
  out.recent_resources = to_c_list(arena, value.recent_resources);
  out.recorded_days = to_c_list(arena, value.recorded_days);
  out.recorded_instants = to_c_list(arena, value.recorded_instants);
  out.unconfirmed_days = to_c_list(arena, value.unconfirmed_days);
  out.unconfirmed_instants = to_c_list(arena, value.unconfirmed_instants);
  out.upcoming_days = to_c_list(arena, value.upcoming_days);
  out.upcoming_instants = to_c_list(arena, value.upcoming_instants);
  out.responsible = to_c_list(arena, value.responsible);
  out.promised_to = to_c_list(arena, value.promised_to);
  out.more = copy_strings(arena, value.more);
  return out;
}

holder_claim_reference to_c(holder_arena* arena, const contract::ClaimReference& value) {
  holder_claim_reference out{};
  out.object_type = to_c_enum(value.object_type);
  out.object_id = copy(arena, value.object_id);
  return out;
}

holder_claim_text to_c(holder_arena* arena, const contract::ClaimText& value) {
  holder_claim_text out{};
  out.kind = to_c_enum(value.kind);
  out.text = copy(arena, value.text);
  return out;
}

holder_claim_account to_c(holder_arena* arena, const contract::ClaimAccount& value) {
  holder_claim_account out{};
  out.kind = to_c_enum(value.kind);
  out.service = copy(arena, value.service);
  out.host = copy(arena, value.host);
  out.identifier_type = to_c_enum(value.identifier_type);
  out.identifier = copy(arena, value.identifier);
  return out;
}

holder_claim_relationship to_c(holder_arena* arena, const contract::ClaimRelationship& value) {
  holder_claim_relationship out{};
  out.kind = to_c_enum(value.kind);
  out.target = to_c(arena, value.target);
  return out;
}

holder_claim_from to_c(holder_arena* arena, const contract::ClaimFrom& value) {
  holder_claim_from out{};
  out.kind = to_c_enum(value.kind);
  out.valid_from = value.valid_from;
  out.duration_seconds = copy_value<int64_t>(arena, value.duration_seconds);
  return out;
}

holder_claim_until to_c(holder_arena*, const contract::ClaimUntil& value) {
  holder_claim_until out{};
  out.kind = to_c_enum(value.kind);
  out.valid_until = value.valid_until;
  return out;
}

holder_claim to_c(holder_arena* arena, const contract::Claim& value) {
  holder_claim out{};
  out.project_id = copy(arena, value.project_id);
  out.claim_id = copy(arena, value.claim_id);
  out.subject = to_c(arena, value.subject);
  out.property = copy(arena, value.property);
  out.value = to_c(arena, value.value);
  out.validity = copy_optional<holder_claim_validity>(arena, value.validity, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.recorded_at = value.recorded_at;
  out.asserted_by = copy_text(arena, value.asserted_by);
  out.source = copy_optional<holder_claim_reference>(arena, value.source, [&](const auto& item) {
    return to_c(arena, item);
  });
  out.corrects = copy_text(arena, value.corrects);
  out.withdrawn = value.withdrawn;
  return out;
}

holder_claim_list to_c_list(holder_arena* arena, const std::vector<contract::Claim>& values) {
  auto* items = make<holder_claim>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_claim_page to_c(holder_arena* arena, const contract::Page<contract::Claim>& value) {
  holder_claim_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_git_author_observation to_c(
    holder_arena* arena,
    const contract::GitAuthorObservation& value
) {
  holder_git_author_observation out{};
  out.oid = copy(arena, value.oid);
  out.name = copy(arena, value.name);
  out.email = copy(arena, value.email);
  out.authored_at = value.authored_at;
  return out;
}

holder_git_author_observation_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitAuthorObservation>& values
) {
  auto* items = make<holder_git_author_observation>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_git_author_observation_page to_c(
    holder_arena* arena,
    const contract::Page<contract::GitAuthorObservation>& value
) {
  holder_git_author_observation_page out{};
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_git_contributor_author to_c(
    holder_arena* arena,
    const contract::GitContributorAuthor& value
) {
  holder_git_contributor_author out{};
  out.name = copy(arena, value.name);
  out.email = copy(arena, value.email);
  out.commit_count = value.commit_count;
  out.example_oid = copy(arena, value.example_oid);
  out.example_authored_at = value.example_authored_at;
  return out;
}

holder_git_contributor_author_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitContributorAuthor>& values
) {
  auto* items = make<holder_git_contributor_author>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_git_contributor to_c(holder_arena* arena, const contract::GitContributor& value) {
  holder_git_contributor out{};
  out.state = to_c_enum(value.state);
  out.identity_id = copy_text(arena, value.identity_id);
  out.display_name = copy_text(arena, value.display_name);
  out.commit_count = value.commit_count;
  out.first_authored_at = value.first_authored_at;
  out.last_authored_at = value.last_authored_at;
  out.authors = to_c_list(arena, value.authors);
  return out;
}

holder_git_contributor_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::GitContributor>& values
) {
  auto* items = make<holder_git_contributor>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_git_contributor_page to_c(holder_arena* arena, const contract::GitContributorPage& value) {
  holder_git_contributor_page out{};
  out.head_oid = copy_text(arena, value.head_oid);
  out.items = to_c_list(arena, value.items);
  out.next_cursor = copy_text(arena, value.next_cursor);
  return out;
}

holder_git_author_review_result to_c(
    holder_arena* arena,
    const contract::GitAuthorReviewResult& value
) {
  holder_git_author_review_result out{};
  out.changes = to_c_list(arena, value.changes);
  return out;
}

holder_git_author_resolution to_c(holder_arena* arena, const contract::GitAuthorResolution& value) {
  holder_git_author_resolution out{};
  out.state = to_c_enum(value.state);
  out.identity_id = copy_text(arena, value.identity_id);
  out.reason = to_c_enum(value.reason);
  out.claim_ids = copy_strings(arena, value.claim_ids);
  return out;
}

holder_identity_match to_c(holder_arena* arena, const contract::IdentityMatch& value) {
  holder_identity_match out{};
  out.first_id = copy(arena, value.first_id);
  out.second_id = copy(arena, value.second_id);
  out.state = to_c_enum(value.state);
  out.proposal_ids = copy_strings(arena, value.proposal_ids);
  out.confirmation_ids = copy_strings(arena, value.confirmation_ids);
  out.decline_ids = copy_strings(arena, value.decline_ids);
  return out;
}

holder_identity_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::IdentityMatch>& values
) {
  auto* items = make<holder_identity_match>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_identity_group to_c(holder_arena* arena, const contract::IdentityGroup& value) {
  holder_identity_group out{};
  out.project_id = copy(arena, value.project_id);
  out.identity_id = copy(arena, value.identity_id);
  out.identity_ids = copy_strings(arena, value.identity_ids);
  out.matches = to_c_list(arena, value.matches);
  return out;
}

holder_trash_item to_c(holder_arena* arena, const contract::TrashItem& value) {
  holder_trash_item out{};
  out.type = to_c_enum(value.type);
  out.project_id = copy(arena, value.project_id);
  out.card_id = copy_text(arena, value.card_id);
  out.message_id = copy_text(arena, value.message_id);
  out.thread_id = copy_text(arena, value.thread_id);
  out.title = copy_text(arena, value.title);
  out.role = copy_text(arena, value.role);
  out.deleted_at = value.deleted_at;
  out.created_at = copy_value<int64_t>(arena, value.created_at);
  out.rel_path = copy_text(arena, value.rel_path);
  return out;
}

holder_trash_item_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TrashItem>& values
) {
  auto* items = make<holder_trash_item>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_trash_empty_result to_c(holder_arena* arena, const contract::TrashEmptyResult& value) {
  holder_trash_empty_result out{};
  out.project_id = copy(arena, value.project_id);
  return out;
}

holder_trash_delete_result to_c(holder_arena* arena, const contract::TrashDeleteResult& value) {
  holder_trash_delete_result out{};
  out.card_id = copy_text(arena, value.card_id);
  out.message_id = copy_text(arena, value.message_id);
  return out;
}

holder_search_card to_c(holder_arena* arena, const contract::SearchCard& value) {
  holder_search_card out{};
  out.card_id = copy(arena, value.card_id);
  out.title = copy(arena, value.title);
  out.updated_at = value.updated_at;
  out.created_at = value.created_at;
  out.snippet = copy(arena, value.snippet);
  out.rank = value.rank;
  out.card_type = copy_text(arena, value.card_type);
  return out;
}

holder_search_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchCard>& values
) {
  auto* items = make<holder_search_card>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_search_message to_c(holder_arena* arena, const contract::SearchMessage& value) {
  holder_search_message out{};
  out.message_id = copy(arena, value.message_id);
  out.created_at = value.created_at;
  out.snippet = copy(arena, value.snippet);
  out.rank = value.rank;
  return out;
}

holder_search_message_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchMessage>& values
) {
  auto* items = make<holder_search_message>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_search_resource to_c(holder_arena* arena, const contract::SearchResource& value) {
  holder_search_resource out{};
  out.resource_id = copy(arena, value.resource_id);
  out.label = copy(arena, value.label);
  out.snippet = copy(arena, value.snippet);
  out.rank = value.rank;
  return out;
}

holder_search_resource_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchResource>& values
) {
  auto* items = make<holder_search_resource>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_search_pdf_page to_c(holder_arena* arena, const contract::SearchPdfPage& value) {
  holder_search_pdf_page out{};
  out.asset_id = copy(arena, value.asset_id);
  out.filename = copy(arena, value.filename);
  out.page_number = value.page_number;
  return out;
}

holder_search_text_range to_c(holder_arena*, const contract::SearchTextRange& value) {
  holder_search_text_range out{};
  out.start_byte = value.start_byte;
  out.end_byte = value.end_byte;
  return out;
}

holder_search_text_range_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchTextRange>& values
) {
  auto* items = make<holder_search_text_range>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_search_pdf_match to_c(holder_arena* arena, const contract::SearchPdfMatch& value) {
  holder_search_pdf_match out{};
  out.resource_id = copy(arena, value.resource_id);
  out.label = copy(arena, value.label);
  out.snippet = copy(arena, value.snippet);
  out.rank = value.rank;
  out.pdf_page = to_c(arena, value.pdf_page);
  out.extraction_id = copy(arena, value.extraction_id);
  out.page_text_sha256 = copy(arena, value.page_text_sha256);
  out.translation_id = copy_text(arena, value.translation_id);
  out.attachment_sha256 = copy_text(arena, value.attachment_sha256);
  out.snippet_ranges = to_c_list(arena, value.snippet_ranges);
  out.page_match_ranges = to_c_list(arena, value.page_match_ranges);
  return out;
}

holder_search_pdf_match_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SearchPdfMatch>& values
) {
  auto* items = make<holder_search_pdf_match>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_term_statistic to_c(holder_arena* arena, const contract::TermStatistic& value) {
  holder_term_statistic out{};
  out.term = copy(arena, value.term);
  out.cards = value.cards;
  out.occurrences = value.occurrences;
  return out;
}

holder_term_statistic_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::TermStatistic>& values
) {
  auto* items = make<holder_term_statistic>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_term_statistics to_c(holder_arena* arena, const contract::TermStatistics& value) {
  holder_term_statistics out{};
  out.language = copy_text(arena, value.language);
  out.segmenter = copy(arena, value.segmenter);
  out.stemmer = copy_text(arena, value.stemmer);
  out.version = value.version;
  out.unicode_version = copy(arena, value.unicode_version);
  out.live_cards = value.live_cards;
  out.counted_cards = value.counted_cards;
  out.distinct_terms = value.distinct_terms;
  out.occurrences = value.occurrences;
  out.complete = value.complete;
  out.terms = to_c_list(arena, value.terms);
  return out;
}

holder_card_keyphrase to_c(holder_arena* arena, const contract::CardKeyphrase& value) {
  holder_card_keyphrase out{};
  out.text = copy(arena, value.text);
  out.key = copy(arena, value.key);
  out.score = value.score;
  out.title = to_c_list(arena, value.title);
  out.body = to_c_list(arena, value.body);
  return out;
}

holder_card_keyphrase_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::CardKeyphrase>& values
) {
  auto* items = make<holder_card_keyphrase>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_keyphrases to_c(holder_arena* arena, const contract::CardKeyphrases& value) {
  holder_card_keyphrases out{};
  out.language = copy_text(arena, value.language);
  out.stemmer = copy_text(arena, value.stemmer);
  out.stopwords = copy_text(arena, value.stopwords);
  out.segmenter = copy(arena, value.segmenter);
  out.version = value.version;
  out.text_version = value.text_version;
  out.unicode_version = copy(arena, value.unicode_version);
  out.live_cards = value.live_cards;
  out.counted_cards = value.counted_cards;
  out.complete = value.complete;
  out.keyphrases = to_c_list(arena, value.keyphrases);
  return out;
}

holder_similar_card to_c(holder_arena* arena, const contract::SimilarCard& value) {
  holder_similar_card out{};
  out.card = to_c(arena, value.card);
  out.score = value.score;
  out.shared = copy_strings(arena, value.shared);
  return out;
}

holder_similar_card_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SimilarCard>& values
) {
  auto* items = make<holder_similar_card>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_similar_cards to_c(holder_arena* arena, const contract::SimilarCards& value) {
  holder_similar_cards out{};
  out.language = copy_text(arena, value.language);
  out.version = value.version;
  out.live_cards = value.live_cards;
  out.counted_cards = value.counted_cards;
  out.complete = value.complete;
  out.cards = to_c_list(arena, value.cards);
  return out;
}

holder_suggested_tag to_c(holder_arena* arena, const contract::SuggestedTag& value) {
  holder_suggested_tag out{};
  out.tag = copy(arena, value.tag);
  out.found_by = to_c_enum(value.found_by);
  out.exact = value.exact;
  out.score = value.score;
  out.title = to_c_list(arena, value.title);
  out.body = to_c_list(arena, value.body);
  out.similar_cards = to_c_list(arena, value.similar_cards);
  return out;
}

holder_suggested_tag_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SuggestedTag>& values
) {
  auto* items = make<holder_suggested_tag>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_suggested_link to_c(holder_arena* arena, const contract::SuggestedLink& value) {
  holder_suggested_link out{};
  out.card = to_c(arena, value.card);
  out.ambiguous = value.ambiguous;
  out.found_by = to_c_enum(value.found_by);
  out.exact = value.exact;
  out.score = value.score;
  out.title = to_c_list(arena, value.title);
  out.body = to_c_list(arena, value.body);
  return out;
}

holder_suggested_link_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::SuggestedLink>& values
) {
  auto* items = make<holder_suggested_link>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_card_connections to_c(holder_arena* arena, const contract::CardConnections& value) {
  holder_card_connections out{};
  out.language = copy_text(arena, value.language);
  out.version = value.version;
  out.live_cards = value.live_cards;
  out.counted_cards = value.counted_cards;
  out.complete = value.complete;
  out.tags = to_c_list(arena, value.tags);
  out.links = to_c_list(arena, value.links);
  return out;
}

holder_home_device to_c(holder_arena* arena, const contract::HomeDevice& value) {
  holder_home_device out{};
  out.device_id = copy(arena, value.device_id);
  out.name = copy(arena, value.name);
  out.added_at = value.added_at;
  out.joined_at = copy_value<int64_t>(arena, value.joined_at);
  out.ssh_key = copy_text(arena, value.ssh_key);
  out.this_device = value.this_device;
  return out;
}

holder_home_device_list to_c_list(
    holder_arena* arena,
    const std::vector<contract::HomeDevice>& values
) {
  auto* items = make<holder_home_device>(arena, values.size());
  for (std::size_t i = 0; i < values.size(); ++i)
    items[i] = to_c(arena, values[i]);
  return {items, values.size()};
}

holder_home_to_join to_c(holder_arena* arena, const contract::HomeToJoin& value) {
  holder_home_to_join out{};
  out.address = copy(arena, value.address);
  out.server = copy(arena, value.server);
  out.account = copy_text(arena, value.account);
  out.computer = copy_text(arena, value.computer);
  out.home_code = copy_text(arena, value.home_code);
  return out;
}

holder_home_join_progress to_c(holder_arena* arena, const contract::HomeJoinProgress& value) {
  holder_home_join_progress out{};
  out.number = copy_text(arena, value.number);
  out.needs_confirming = value.needs_confirming;
  out.project = copy_optional<holder_project>(arena, value.project, [&](const auto& item) {
    return to_c(arena, item);
  });
  return out;
}

contract::Fact from_c(const holder_fact& value) {
  switch (value.tag) {
  case HOLDER_FACT_LANGUAGE_SAMPLE:
    require(value.value.language_sample != nullptr, "Fact payload is required");
    return from_c(*value.value.language_sample);
  case HOLDER_FACT_SOURCE_LANGUAGE:
    require(value.value.source_language != nullptr, "Fact payload is required");
    return from_c(*value.value.source_language);
  case HOLDER_FACT_OCR_CONFIGURATION:
    require(value.value.ocr_configuration != nullptr, "Fact payload is required");
    return from_c(*value.value.ocr_configuration);
  case HOLDER_FACT_USABLE_TITLE:
    require(value.value.usable_title != nullptr, "Fact payload is required");
    return from_c(*value.value.usable_title);
  case HOLDER_FACT_SOURCE_TEXT_AVAILABLE:
    require(value.value.source_text_available != nullptr, "Fact payload is required");
    return from_c(*value.value.source_text_available);
  case HOLDER_FACT_READY_MODEL:
    require(value.value.ready_model != nullptr, "Fact payload is required");
    return from_c(*value.value.ready_model);
  default:
    throw ArgumentError("unknown Fact tag");
  }
}

std::vector<contract::Fact> from_c_list(const holder_fact_list& values, const char* label) {
  require(values.count == 0 || values.items != nullptr, std::string(label) + " has no items");
  std::vector<contract::Fact> result;
  result.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    result.push_back(from_c(values.items[i]));
  return result;
}

holder_claim_value to_c(holder_arena* arena, const contract::ClaimValue& value) {
  holder_claim_value out{};
  if (const auto* item = std::get_if<contract::ClaimText>(&value)) {
    auto* payload = make<holder_claim_text>(arena);
    *payload = to_c(arena, *item);
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_TEXT;
    out.value.claim_text = payload;
    return out;
  }
  if (const auto* item = std::get_if<contract::ClaimAccount>(&value)) {
    auto* payload = make<holder_claim_account>(arena);
    *payload = to_c(arena, *item);
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_ACCOUNT;
    out.value.claim_account = payload;
    return out;
  }
  if (const auto* item = std::get_if<contract::ClaimRelationship>(&value)) {
    auto* payload = make<holder_claim_relationship>(arena);
    *payload = to_c(arena, *item);
    out.tag = HOLDER_CLAIM_VALUE_CLAIM_RELATIONSHIP;
    out.value.claim_relationship = payload;
    return out;
  }
  throw std::logic_error("invalid discriminated union result");
}

contract::ClaimValue from_c(const holder_claim_value& value) {
  switch (value.tag) {
  case HOLDER_CLAIM_VALUE_CLAIM_TEXT:
    require(value.value.claim_text != nullptr, "ClaimValue payload is required");
    return from_c(*value.value.claim_text);
  case HOLDER_CLAIM_VALUE_CLAIM_ACCOUNT:
    require(value.value.claim_account != nullptr, "ClaimValue payload is required");
    return from_c(*value.value.claim_account);
  case HOLDER_CLAIM_VALUE_CLAIM_RELATIONSHIP:
    require(value.value.claim_relationship != nullptr, "ClaimValue payload is required");
    return from_c(*value.value.claim_relationship);
  default:
    throw ArgumentError("unknown ClaimValue tag");
  }
}

holder_claim_validity to_c(holder_arena* arena, const contract::ClaimValidity& value) {
  holder_claim_validity out{};
  if (const auto* item = std::get_if<contract::ClaimFrom>(&value)) {
    auto* payload = make<holder_claim_from>(arena);
    *payload = to_c(arena, *item);
    out.tag = HOLDER_CLAIM_VALIDITY_CLAIM_FROM;
    out.value.claim_from = payload;
    return out;
  }
  if (const auto* item = std::get_if<contract::ClaimUntil>(&value)) {
    auto* payload = make<holder_claim_until>(arena);
    *payload = to_c(arena, *item);
    out.tag = HOLDER_CLAIM_VALIDITY_CLAIM_UNTIL;
    out.value.claim_until = payload;
    return out;
  }
  throw std::logic_error("invalid discriminated union result");
}

contract::ClaimValidity from_c(const holder_claim_validity& value) {
  switch (value.tag) {
  case HOLDER_CLAIM_VALIDITY_CLAIM_FROM:
    require(value.value.claim_from != nullptr, "ClaimValidity payload is required");
    return from_c(*value.value.claim_from);
  case HOLDER_CLAIM_VALIDITY_CLAIM_UNTIL:
    require(value.value.claim_until != nullptr, "ClaimValidity payload is required");
    return from_c(*value.value.claim_until);
  default:
    throw ArgumentError("unknown ClaimValidity tag");
  }
}

contract::LanguageSample from_c(const holder_language_sample& value) {
  contract::LanguageSample out;
  switch (value.kind) {
  case HOLDER_LANGUAGE_SAMPLE_KIND_DEFAULT:
    break;
  case HOLDER_LANGUAGE_SAMPLE_KIND_DOCUMENT_LANGUAGE_SAMPLE:
    out.kind = contract::LanguageSampleKind::DocumentLanguageSample;
    break;
  default:
    throw ArgumentError("language_sample.kind is not a holder_language_sample_kind value");
  }
  out.value = text(value.value, "language_sample.value", 1, SIZE_MAX);
  return out;
}

contract::SourceLanguage from_c(const holder_source_language& value) {
  contract::SourceLanguage out;
  switch (value.kind) {
  case HOLDER_SOURCE_LANGUAGE_KIND_DEFAULT:
    break;
  case HOLDER_SOURCE_LANGUAGE_KIND_DOCUMENT_SOURCE_LANGUAGE:
    out.kind = contract::SourceLanguageKind::DocumentSourceLanguage;
    break;
  default:
    throw ArgumentError("source_language.kind is not a holder_source_language_kind value");
  }
  out.value = text(value.value, "source_language.value", 1, SIZE_MAX);
  return out;
}

contract::OcrConfiguration from_c(const holder_ocr_configuration& value) {
  contract::OcrConfiguration out;
  switch (value.kind) {
  case HOLDER_OCR_CONFIGURATION_KIND_DEFAULT:
    break;
  case HOLDER_OCR_CONFIGURATION_KIND_OCR_CONFIGURATION:
    out.kind = contract::OcrConfigurationKind::OcrConfiguration;
    break;
  default:
    throw ArgumentError("ocr_configuration.kind is not a holder_ocr_configuration_kind value");
  }
  out.value = text(value.value, "ocr_configuration.value", 1, SIZE_MAX);
  return out;
}

contract::UsableTitle from_c(const holder_usable_title& value) {
  contract::UsableTitle out;
  switch (value.kind) {
  case HOLDER_USABLE_TITLE_KIND_DEFAULT:
    break;
  case HOLDER_USABLE_TITLE_KIND_TITLE_USABLE:
    out.kind = contract::UsableTitleKind::TitleUsable;
    break;
  default:
    throw ArgumentError("usable_title.kind is not a holder_usable_title_kind value");
  }
  out.value = text(value.value, "usable_title.value", 1, SIZE_MAX);
  return out;
}

contract::SourceTextAvailable from_c(const holder_source_text_available& value) {
  contract::SourceTextAvailable out;
  switch (value.kind) {
  case HOLDER_SOURCE_TEXT_AVAILABLE_KIND_DEFAULT:
    break;
  case HOLDER_SOURCE_TEXT_AVAILABLE_KIND_SOURCE_TEXT_AVAILABLE:
    out.kind = contract::SourceTextAvailableKind::SourceTextAvailable;
    break;
  default:
    throw ArgumentError(
        "source_text_available.kind is not a holder_source_text_available_kind value"
    );
  }
  out.value = value.value;
  return out;
}

contract::ReadyModel from_c(const holder_ready_model& value) {
  contract::ReadyModel out;
  switch (value.kind) {
  case HOLDER_READY_MODEL_KIND_DEFAULT:
    break;
  case HOLDER_READY_MODEL_KIND_MODEL_READY:
    out.kind = contract::ReadyModelKind::ModelReady;
    break;
  default:
    throw ArgumentError("ready_model.kind is not a holder_ready_model_kind value");
  }
  out.value = text(value.value, "ready_model.value", 1, SIZE_MAX);
  return out;
}

contract::State from_c(const holder_state& value) {
  contract::State out;
  out.facts = from_c_list(value.facts, "state.facts");
  return out;
}

contract::Known from_c(const holder_known& value) {
  contract::Known out;
  switch (value.fact_kind) {
  case HOLDER_KNOWN_FACT_KIND_DOCUMENT_LANGUAGE_SAMPLE:
    out.fact_kind = contract::KnownFactKind::DocumentLanguageSample;
    break;
  case HOLDER_KNOWN_FACT_KIND_DOCUMENT_SOURCE_LANGUAGE:
    out.fact_kind = contract::KnownFactKind::DocumentSourceLanguage;
    break;
  case HOLDER_KNOWN_FACT_KIND_OCR_CONFIGURATION:
    out.fact_kind = contract::KnownFactKind::OcrConfiguration;
    break;
  case HOLDER_KNOWN_FACT_KIND_TITLE_USABLE:
    out.fact_kind = contract::KnownFactKind::TitleUsable;
    break;
  case HOLDER_KNOWN_FACT_KIND_SOURCE_TEXT_AVAILABLE:
    out.fact_kind = contract::KnownFactKind::SourceTextAvailable;
    break;
  case HOLDER_KNOWN_FACT_KIND_MODEL_READY:
    out.fact_kind = contract::KnownFactKind::ModelReady;
    break;
  default:
    throw ArgumentError("known.fact_kind is not a holder_known_fact_kind value");
  }
  return out;
}

contract::Condition from_c(const holder_condition& value) {
  contract::Condition out;
  out.exact = (value.exact ? std::optional<contract::Fact>(from_c(*value.exact)) : std::nullopt);
  out.known = (value.known ? std::optional<contract::Known>(from_c(*value.known)) : std::nullopt);
  return out;
}

std::vector<contract::Condition> from_c_list(
    const holder_condition_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::Condition> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::Goal from_c(const holder_goal& value) {
  contract::Goal out;
  out.conditions = from_c_list(value.conditions, "goal.conditions");
  return out;
}

contract::Observe from_c(const holder_observe& value) {
  contract::Observe out;
  switch (value.fact_kind) {
  case HOLDER_OBSERVE_FACT_KIND_DOCUMENT_LANGUAGE_SAMPLE:
    out.fact_kind = contract::ObserveFactKind::DocumentLanguageSample;
    break;
  case HOLDER_OBSERVE_FACT_KIND_DOCUMENT_SOURCE_LANGUAGE:
    out.fact_kind = contract::ObserveFactKind::DocumentSourceLanguage;
    break;
  case HOLDER_OBSERVE_FACT_KIND_OCR_CONFIGURATION:
    out.fact_kind = contract::ObserveFactKind::OcrConfiguration;
    break;
  case HOLDER_OBSERVE_FACT_KIND_TITLE_USABLE:
    out.fact_kind = contract::ObserveFactKind::TitleUsable;
    break;
  case HOLDER_OBSERVE_FACT_KIND_SOURCE_TEXT_AVAILABLE:
    out.fact_kind = contract::ObserveFactKind::SourceTextAvailable;
    break;
  case HOLDER_OBSERVE_FACT_KIND_MODEL_READY:
    out.fact_kind = contract::ObserveFactKind::ModelReady;
    break;
  default:
    throw ArgumentError("observe.fact_kind is not a holder_observe_fact_kind value");
  }
  return out;
}

contract::Effect from_c(const holder_effect& value) {
  contract::Effect out;
  out.assign = (value.assign ? std::optional<contract::Fact>(from_c(*value.assign)) : std::nullopt);
  out.observe =
      (value.observe ? std::optional<contract::Observe>(from_c(*value.observe)) : std::nullopt);
  return out;
}

std::vector<contract::Effect> from_c_list(const holder_effect_list& values, const char* name) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::Effect> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::Action from_c(const holder_action& value) {
  contract::Action out;
  out.action_id = text(value.action_id, "action.action_id", 1, SIZE_MAX);
  out.preconditions = from_c_list(value.preconditions, "action.preconditions");
  out.effects = from_c_list(value.effects, "action.effects");
  out.cost = in_range<std::int32_t>(
      value.cost,
      "action.cost",
      1,
      std::numeric_limits<std::int32_t>::max()
  );
  return out;
}

std::vector<contract::Action> from_c_list(const holder_action_list& values, const char* name) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::Action> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::PlanningRequest from_c(const holder_planning_request& value) {
  contract::PlanningRequest out;
  out.state = from_c(value.state);
  out.goal = from_c(value.goal);
  out.actions = from_c_list(value.actions, "planning_request.actions");
  out.max_expansions = in_range<std::int32_t>(
      value.max_expansions,
      "planning_request.max_expansions",
      1,
      std::numeric_limits<std::int32_t>::max()
  );
  return out;
}

contract::TokenizeRequest from_c(const holder_tokenize_request& value) {
  contract::TokenizeRequest out;
  out.text = text(value.text, "tokenize_request.text", 0, SIZE_MAX);
  out.language = optional_text(value.language, "tokenize_request.language", 1, SIZE_MAX);
  switch (value.scheme) {
  case HOLDER_TOKENIZE_REQUEST_SCHEME_INDEX:
    out.scheme = contract::TokenizeRequestScheme::Index;
    break;
  case HOLDER_TOKENIZE_REQUEST_SCHEME_SEGMENTS:
    out.scheme = contract::TokenizeRequestScheme::Segments;
    break;
  case HOLDER_TOKENIZE_REQUEST_SCHEME_STEMS:
    out.scheme = contract::TokenizeRequestScheme::Stems;
    break;
  default:
    throw ArgumentError("tokenize_request.scheme is not a holder_tokenize_request_scheme value");
  }
  return out;
}

contract::SegmentRequest from_c(const holder_segment_request& value) {
  contract::SegmentRequest out;
  out.text = text(value.text, "segment_request.text", 0, SIZE_MAX);
  out.language = optional_text(value.language, "segment_request.language", 1, SIZE_MAX);
  return out;
}

contract::MergeTextRequest from_c(const holder_merge_text_request& value) {
  contract::MergeTextRequest out;
  out.base = text(value.base, "merge_text_request.base", 0, SIZE_MAX);
  out.mine = text(value.mine, "merge_text_request.mine", 0, SIZE_MAX);
  out.theirs = text(value.theirs, "merge_text_request.theirs", 0, SIZE_MAX);
  return out;
}

contract::KeyphraseRequest from_c(const holder_keyphrase_request& value) {
  contract::KeyphraseRequest out;
  out.text = text(value.text, "keyphrase_request.text", 0, SIZE_MAX);
  out.language = optional_text(value.language, "keyphrase_request.language", 1, SIZE_MAX);
  switch (value.format) {
  case HOLDER_KEYPHRASE_REQUEST_FORMAT_PLAIN:
    out.format = contract::KeyphraseRequestFormat::Plain;
    break;
  case HOLDER_KEYPHRASE_REQUEST_FORMAT_MARKDOWN:
    out.format = contract::KeyphraseRequestFormat::Markdown;
    break;
  default:
    throw ArgumentError("keyphrase_request.format is not a holder_keyphrase_request_format value");
  }
  out.limit =
      (value.limit ? in_range<std::int32_t>(*value.limit, "keyphrase_request.limit", 1, 100)
                   : std::int32_t{10});
  out.max_words =
      (value.max_words
           ? in_range<std::int32_t>(*value.max_words, "keyphrase_request.max_words", 1, 5)
           : std::int32_t{3});
  return out;
}

contract::NewStorageLocation from_c(const holder_new_storage_location& value) {
  contract::NewStorageLocation out;
  out.location_id =
      optional_text(value.location_id, "new_storage_location.location_id", 0, SIZE_MAX);
  out.project_id = text(value.project_id, "new_storage_location.project_id", 1, SIZE_MAX);
  out.name = text(value.name, "new_storage_location.name", 1, SIZE_MAX);
  switch (value.provider) {
  case HOLDER_NEW_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY:
    out.provider = contract::NewStorageLocationProvider::LocalDirectory;
    break;
  case HOLDER_NEW_STORAGE_LOCATION_PROVIDER_S3_COMPATIBLE:
    out.provider = contract::NewStorageLocationProvider::S3Compatible;
    break;
  case HOLDER_NEW_STORAGE_LOCATION_PROVIDER_GOOGLE_DRIVE:
    out.provider = contract::NewStorageLocationProvider::GoogleDrive;
    break;
  default:
    throw ArgumentError(
        "new_storage_location.provider is not a holder_new_storage_location_provider value"
    );
  }
  out.configuration =
      (value.configuration
           ? std::optional<std::map<std::string, std::string>>(from_c_location_configuration(
                 *value.configuration,
                 "new_storage_location.configuration"
             ))
           : std::nullopt);
  out.created_at = (value.created_at ? std::optional<long long>(*value.created_at) : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  return out;
}

contract::StorageLocationUpdate from_c(const holder_storage_location_update& value) {
  contract::StorageLocationUpdate out;
  out.name = optional_text(value.name, "storage_location_update.name", 1, SIZE_MAX);
  out.configuration =
      (value.configuration
           ? std::optional<std::map<std::string, std::string>>(from_c_location_configuration(
                 *value.configuration,
                 "storage_location_update.configuration"
             ))
           : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::CardReferenceResolveRequest from_c(const holder_card_reference_resolve_request& value) {
  contract::CardReferenceResolveRequest out;
  out.project_id = text(value.project_id, "card_reference_resolve_request.project_id", 1, SIZE_MAX);
  out.reference = text(value.reference, "card_reference_resolve_request.reference", 1, SIZE_MAX);
  switch (value.scope) {
  case HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_LIVE:
    out.scope = contract::CardReferenceResolveRequestScope::Live;
    break;
  case HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_TRASHED:
    out.scope = contract::CardReferenceResolveRequestScope::Trashed;
    break;
  case HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_EITHER:
    out.scope = contract::CardReferenceResolveRequestScope::Either;
    break;
  default:
    throw ArgumentError(
        "card_reference_resolve_request.scope is not a holder_card_reference_resolve_request_scope value"
    );
  }
  return out;
}

contract::CardReferenceCandidatesRequest from_c(
    const holder_card_reference_candidates_request& value
) {
  contract::CardReferenceCandidatesRequest out;
  out.project_id =
      text(value.project_id, "card_reference_candidates_request.project_id", 1, SIZE_MAX);
  out.reference = text(value.reference, "card_reference_candidates_request.reference", 1, SIZE_MAX);
  switch (value.match_kind) {
  case HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_ID_PREFIX:
    out.match_kind = contract::CardReferenceCandidatesRequestMatchKind::IdPrefix;
    break;
  case HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_EXACT_TITLE:
    out.match_kind = contract::CardReferenceCandidatesRequestMatchKind::ExactTitle;
    break;
  case HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_TITLE_IGNORING_CASE:
    out.match_kind = contract::CardReferenceCandidatesRequestMatchKind::TitleIgnoringCase;
    break;
  default:
    throw ArgumentError(
        "card_reference_candidates_request.match_kind is not a holder_card_reference_candidates_request_match_kind value"
    );
  }
  out.limit =
      (value.limit
           ? in_range<std::int32_t>(*value.limit, "card_reference_candidates_request.limit", 1, 50)
           : std::int32_t{8});
  out.offset =
      (value.offset ? in_range<std::int32_t>(
                          *value.offset,
                          "card_reference_candidates_request.offset",
                          0,
                          std::numeric_limits<std::int32_t>::max()
                      )
                    : std::int32_t{0});
  return out;
}

contract::NewCard from_c(const holder_new_card& value) {
  contract::NewCard out;
  out.title = text(value.title, "new_card.title", 1, SIZE_MAX);
  out.content = optional_text(value.content, "new_card.content", 0, SIZE_MAX).value_or("");
  out.parent_card_id = optional_text(value.parent_card_id, "new_card.parent_card_id", 1, SIZE_MAX);
  out.sort_key =
      (value.sort_key ? std::optional<double>(finite(*value.sort_key, "new_card.sort_key"))
                      : std::nullopt);
  out.created_at = (value.created_at ? std::optional<long long>(*value.created_at) : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  out.written_by_ai = (value.written_by_ai ? *value.written_by_ai : bool{false});
  switch (value.card_type) {
  case HOLDER_NEW_CARD_CARD_TYPE_DEFAULT:
    break;
  case HOLDER_NEW_CARD_CARD_TYPE_PLAIN:
    out.card_type = contract::NewCardCardType::Plain;
    break;
  case HOLDER_NEW_CARD_CARD_TYPE_SCRIPT:
    out.card_type = contract::NewCardCardType::Script;
    break;
  default:
    throw ArgumentError("new_card.card_type is not a holder_new_card_card_type value");
  }
  return out;
}

contract::CardUpdate from_c(const holder_card_update& value) {
  contract::CardUpdate out;
  out.title = optional_text(value.title, "card_update.title", 1, SIZE_MAX);
  out.content = optional_text(value.content, "card_update.content", 0, SIZE_MAX);
  out.parent_card_id =
      changed_text(value.parent_card_id, "card_update.parent_card_id", 1, SIZE_MAX);
  out.sort_key =
      (value.sort_key ? std::optional<double>(finite(*value.sort_key, "card_update.sort_key"))
                      : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  out.base_revision = optional_text(value.base_revision, "card_update.base_revision", 40, 40);
  out.overwrite = (value.overwrite ? *value.overwrite : bool{false});
  return out;
}

contract::CardVersionToKeep from_c(const holder_card_version_to_keep& value) {
  contract::CardVersionToKeep out;
  out.replaced_revision =
      text(value.replaced_revision, "card_version_to_keep.replaced_revision", 40, 40);
  out.title = optional_text(value.title, "card_version_to_keep.title", 1, SIZE_MAX);
  out.content = text(value.content, "card_version_to_keep.content", 0, SIZE_MAX);
  return out;
}

contract::CardMove from_c(const holder_card_move& value) {
  contract::CardMove out;
  switch (value.intent) {
  case HOLDER_CARD_MOVE_INTENT_INTO:
    out.intent = contract::CardMoveIntent::Into;
    break;
  case HOLDER_CARD_MOVE_INTENT_BEFORE:
    out.intent = contract::CardMoveIntent::Before;
    break;
  case HOLDER_CARD_MOVE_INTENT_AFTER:
    out.intent = contract::CardMoveIntent::After;
    break;
  case HOLDER_CARD_MOVE_INTENT_LEFT:
    out.intent = contract::CardMoveIntent::Left;
    break;
  case HOLDER_CARD_MOVE_INTENT_RIGHT:
    out.intent = contract::CardMoveIntent::Right;
    break;
  case HOLDER_CARD_MOVE_INTENT_TO_START:
    out.intent = contract::CardMoveIntent::ToStart;
    break;
  case HOLDER_CARD_MOVE_INTENT_TO_END:
    out.intent = contract::CardMoveIntent::ToEnd;
    break;
  case HOLDER_CARD_MOVE_INTENT_UP_LEVEL:
    out.intent = contract::CardMoveIntent::UpLevel;
    break;
  default:
    throw ArgumentError("card_move.intent is not a holder_card_move_intent value");
  }
  out.target_card_id = optional_text(value.target_card_id, "card_move.target_card_id", 1, SIZE_MAX);
  out.parent_card_id = changed_text(value.parent_card_id, "card_move.parent_card_id", 1, SIZE_MAX);
  return out;
}

contract::CardMoveToProject from_c(const holder_card_move_to_project& value) {
  contract::CardMoveToProject out;
  out.project_id = text(value.project_id, "card_move_to_project.project_id", 1, SIZE_MAX);
  out.location_id =
      optional_text(value.location_id, "card_move_to_project.location_id", 1, SIZE_MAX);
  return out;
}

contract::NewLink from_c(const holder_new_link& value) {
  contract::NewLink out;
  switch (value.target_type) {
  case HOLDER_NEW_LINK_TARGET_TYPE_CARD:
    out.target_type = contract::NewLinkTargetType::Card;
    break;
  case HOLDER_NEW_LINK_TARGET_TYPE_AI_MESSAGE:
    out.target_type = contract::NewLinkTargetType::AiMessage;
    break;
  case HOLDER_NEW_LINK_TARGET_TYPE_AI_THREAD:
    out.target_type = contract::NewLinkTargetType::AiThread;
    break;
  case HOLDER_NEW_LINK_TARGET_TYPE_RESOURCE:
    out.target_type = contract::NewLinkTargetType::Resource;
    break;
  case HOLDER_NEW_LINK_TARGET_TYPE_IDENTITY:
    out.target_type = contract::NewLinkTargetType::Identity;
    break;
  default:
    throw ArgumentError("new_link.target_type is not a holder_new_link_target_type value");
  }
  out.target_id = text(value.target_id, "new_link.target_id", 1, SIZE_MAX);
  out.target_project_id =
      optional_text(value.target_project_id, "new_link.target_project_id", 1, SIZE_MAX);
  out.kind = optional_text(value.kind, "new_link.kind", 1, SIZE_MAX).value_or("ref");
  out.label = optional_text(value.label, "new_link.label", 0, SIZE_MAX);
  out.created_at = (value.created_at ? std::optional<long long>(*value.created_at) : std::nullopt);
  out.if_absent = (value.if_absent ? std::optional<bool>(*value.if_absent) : std::nullopt);
  return out;
}

contract::MilestoneDate from_c(const holder_milestone_date& value) {
  contract::MilestoneDate out;
  out.role = text(value.role, "milestone_date.role", 1, SIZE_MAX);
  out.date = optional_text(value.date, "milestone_date.date", 10, 10);
  out.datetime = optional_text(value.datetime, "milestone_date.datetime", 20, 25);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

std::vector<contract::MilestoneDate> from_c_list(
    const holder_milestone_date_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::MilestoneDate> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::MilestonePerson from_c(const holder_milestone_person& value) {
  contract::MilestonePerson out;
  out.identity_id = text(value.identity_id, "milestone_person.identity_id", 1, SIZE_MAX);
  switch (value.role) {
  case HOLDER_MILESTONE_PERSON_ROLE_PARTICIPANT:
    out.role = contract::MilestonePersonRole::Participant;
    break;
  case HOLDER_MILESTONE_PERSON_ROLE_RESPONSIBLE:
    out.role = contract::MilestonePersonRole::Responsible;
    break;
  case HOLDER_MILESTONE_PERSON_ROLE_PROMISED_TO:
    out.role = contract::MilestonePersonRole::PromisedTo;
    break;
  default:
    throw ArgumentError("milestone_person.role is not a holder_milestone_person_role value");
  }
  return out;
}

std::vector<contract::MilestonePerson> from_c_list(
    const holder_milestone_person_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::MilestonePerson> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::MilestoneResolution from_c(const holder_milestone_resolution& value) {
  contract::MilestoneResolution out;
  switch (value.outcome) {
  case HOLDER_MILESTONE_RESOLUTION_OUTCOME_OUTSTANDING:
    out.outcome = contract::MilestoneResolutionOutcome::Outstanding;
    break;
  case HOLDER_MILESTONE_RESOLUTION_OUTCOME_COMPLETED:
    out.outcome = contract::MilestoneResolutionOutcome::Completed;
    break;
  case HOLDER_MILESTONE_RESOLUTION_OUTCOME_CANCELLED:
    out.outcome = contract::MilestoneResolutionOutcome::Cancelled;
    break;
  case HOLDER_MILESTONE_RESOLUTION_OUTCOME_SKIPPED:
    out.outcome = contract::MilestoneResolutionOutcome::Skipped;
    break;
  default:
    throw ArgumentError(
        "milestone_resolution.outcome is not a holder_milestone_resolution_outcome value"
    );
  }
  return out;
}

contract::NewMilestone from_c(const holder_new_milestone& value) {
  contract::NewMilestone out;
  out.dates = from_c_list(value.dates, "new_milestone.dates");
  out.kind = optional_text(value.kind, "new_milestone.kind", 1, SIZE_MAX);
  out.description = optional_text(value.description, "new_milestone.description", 1, SIZE_MAX);
  out.people =
      (value.people ? std::optional<std::vector<contract::MilestonePerson>>(
                          from_c_list(*value.people, "new_milestone.people")
                      )
                    : std::nullopt);
  out.resolution =
      (value.resolution ? std::optional<contract::MilestoneResolution>(from_c(*value.resolution))
                        : std::nullopt);
  return out;
}

contract::MilestoneUpdate from_c(const holder_milestone_update& value) {
  contract::MilestoneUpdate out;
  out.dates =
      (value.dates ? std::optional<std::vector<contract::MilestoneDate>>(
                         from_c_list(*value.dates, "milestone_update.dates")
                     )
                   : std::nullopt);
  out.kind = changed_text(value.kind, "milestone_update.kind", 1, SIZE_MAX);
  out.description = changed_text(value.description, "milestone_update.description", 1, SIZE_MAX);
  out.people =
      (value.people ? std::optional<std::vector<contract::MilestonePerson>>(
                          from_c_list(*value.people, "milestone_update.people")
                      )
                    : std::nullopt);
  out.resolution =
      (value.resolution ? std::optional<contract::MilestoneResolution>(from_c(*value.resolution))
                        : std::nullopt);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::AssetImportRequest from_c(const holder_asset_import_request& value) {
  contract::AssetImportRequest out;
  out.project_id = text(value.project_id, "asset_import_request.project_id", 1, SIZE_MAX);
  out.card_id = text(value.card_id, "asset_import_request.card_id", 0, SIZE_MAX);
  out.location_id = text(value.location_id, "asset_import_request.location_id", 0, SIZE_MAX);
  out.source_path = text(value.source_path, "asset_import_request.source_path", 0, SIZE_MAX);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::NewResource from_c(const holder_new_resource& value) {
  contract::NewResource out;
  out.resource_id = optional_text(value.resource_id, "new_resource.resource_id", 4, SIZE_MAX);
  out.type = text(value.type, "new_resource.type", 1, SIZE_MAX);
  out.label = text(value.label, "new_resource.label", 1, SIZE_MAX);
  out.metadata =
      (value.metadata ? std::optional<std::map<std::string, std::vector<std::string>>>(
                            from_c_resource_metadata(*value.metadata, "new_resource.metadata")
                        )
                      : std::nullopt);
  out.created_at = (value.created_at ? std::optional<long long>(*value.created_at) : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::ResourceUpdate from_c(const holder_resource_update& value) {
  contract::ResourceUpdate out;
  out.type = optional_text(value.type, "resource_update.type", 1, SIZE_MAX);
  out.label = optional_text(value.label, "resource_update.label", 1, SIZE_MAX);
  out.metadata =
      (value.metadata ? std::optional<std::map<std::string, std::vector<std::string>>>(
                            from_c_resource_metadata(*value.metadata, "resource_update.metadata")
                        )
                      : std::nullopt);
  out.updated_at = (value.updated_at ? std::optional<long long>(*value.updated_at) : std::nullopt);
  return out;
}

contract::DocumentRevision from_c(const holder_document_revision& value) {
  contract::DocumentRevision out;
  out.resource_id = text(value.resource_id, "document_revision.resource_id", 4, SIZE_MAX);
  out.revision_oid = text(value.revision_oid, "document_revision.revision_oid", 40, 40);
  return out;
}

contract::TranslationPage from_c(const holder_translation_page& value) {
  contract::TranslationPage out;
  out.source_page_number = in_range<std::int32_t>(
      value.source_page_number,
      "translation_page.source_page_number",
      1,
      std::numeric_limits<std::int32_t>::max()
  );
  out.text = text(value.text, "translation_page.text", 0, SIZE_MAX);
  out.language_unclassified =
      (value.language_unclassified ? std::optional<bool>(*value.language_unclassified)
                                   : std::nullopt);
  return out;
}

std::vector<contract::TranslationPage> from_c_list(
    const holder_translation_page_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::TranslationPage> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::TranslationProvenance from_c(const holder_translation_provenance& value) {
  contract::TranslationProvenance out;
  out.processor = text(value.processor, "translation_provenance.processor", 0, SIZE_MAX);
  out.processor_version =
      text(value.processor_version, "translation_provenance.processor_version", 0, SIZE_MAX);
  out.model = optional_text(value.model, "translation_provenance.model", 0, SIZE_MAX);
  out.instructions =
      optional_text(value.instructions, "translation_provenance.instructions", 0, SIZE_MAX);
  out.source_language =
      optional_text(value.source_language, "translation_provenance.source_language", 1, SIZE_MAX);
  return out;
}

contract::NewTranslation from_c(const holder_new_translation& value) {
  contract::NewTranslation out;
  out.source = from_c(value.source);
  out.target_language = text(value.target_language, "new_translation.target_language", 1, SIZE_MAX);
  out.pages = from_c_list(value.pages, "new_translation.pages");
  out.provenance = from_c(value.provenance);
  out.title = optional_text(value.title, "new_translation.title", 0, SIZE_MAX);
  out.source_title = optional_text(value.source_title, "new_translation.source_title", 0, SIZE_MAX);
  return out;
}

contract::ExtractionSource from_c(const holder_extraction_source& value) {
  contract::ExtractionSource out;
  out.resource_id = text(value.resource_id, "extraction_source.resource_id", 4, SIZE_MAX);
  out.asset_id = text(value.asset_id, "extraction_source.asset_id", 1, SIZE_MAX);
  out.plaintext_sha256 = text(value.plaintext_sha256, "extraction_source.plaintext_sha256", 64, 64);
  return out;
}

contract::ExtractionProvenance from_c(const holder_extraction_provenance& value) {
  contract::ExtractionProvenance out;
  out.operation = text(value.operation, "extraction_provenance.operation", 0, SIZE_MAX);
  out.processor = text(value.processor, "extraction_provenance.processor", 0, SIZE_MAX);
  out.processor_version =
      text(value.processor_version, "extraction_provenance.processor_version", 0, SIZE_MAX);
  out.text_layout = text(value.text_layout, "extraction_provenance.text_layout", 0, SIZE_MAX);
  return out;
}

contract::ExtractionPage from_c(const holder_extraction_page& value) {
  contract::ExtractionPage out;
  out.page_number = in_range<std::int32_t>(
      value.page_number,
      "extraction_page.page_number",
      1,
      std::numeric_limits<std::int32_t>::max()
  );
  out.text = text(value.text, "extraction_page.text", 0, SIZE_MAX);
  return out;
}

std::vector<contract::ExtractionPage> from_c_list(
    const holder_extraction_page_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ExtractionPage> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::OcrPage from_c(const holder_ocr_page& value) {
  contract::OcrPage out;
  out.page_number = value.page_number;
  return out;
}

std::vector<contract::OcrPage> from_c_list(const holder_ocr_page_list& values, const char* name) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::OcrPage> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::OcrProvenance from_c(const holder_ocr_provenance& value) {
  contract::OcrProvenance out;
  out.processor_version =
      text(value.processor_version, "ocr_provenance.processor_version", 1, SIZE_MAX);
  out.language = text(value.language, "ocr_provenance.language", 1, SIZE_MAX);
  out.pages = from_c_list(value.pages, "ocr_provenance.pages");
  return out;
}

contract::AutomaticExtraction from_c(const holder_automatic_extraction& value) {
  contract::AutomaticExtraction out;
  out.source = from_c(value.source);
  out.provenance = from_c(value.provenance);
  out.pages = from_c_list(value.pages, "automatic_extraction.pages");
  out.ocr = (value.ocr ? std::optional<contract::OcrProvenance>(from_c(*value.ocr)) : std::nullopt);
  out.defer_blank_pdf_pages =
      (value.defer_blank_pdf_pages ? std::optional<bool>(*value.defer_blank_pdf_pages)
                                   : std::nullopt);
  out.base_revision =
      optional_text(value.base_revision, "automatic_extraction.base_revision", 0, SIZE_MAX);
  out.page_layout_title =
      optional_text(value.page_layout_title, "automatic_extraction.page_layout_title", 0, SIZE_MAX);
  return out;
}

contract::NewProject from_c(const holder_new_project& value) {
  contract::NewProject out;
  out.project_id = optional_text(value.project_id, "new_project.project_id", 1, SIZE_MAX);
  out.name = text(value.name, "new_project.name", 1, SIZE_MAX);
  out.root_path = optional_text(value.root_path, "new_project.root_path", 0, SIZE_MAX);
  out.git_remote_url =
      optional_text(value.git_remote_url, "new_project.git_remote_url", 1, SIZE_MAX);
  out.git_provider = optional_text(value.git_provider, "new_project.git_provider", 0, SIZE_MAX);
  switch (value.privacy_mode) {
  case HOLDER_NEW_PROJECT_PRIVACY_MODE_DEFAULT:
    break;
  case HOLDER_NEW_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT:
    out.privacy_mode = contract::NewProjectPrivacyMode::EncryptedGit;
    break;
  case HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN:
    out.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    break;
  default:
    throw ArgumentError("new_project.privacy_mode is not a holder_new_project_privacy_mode value");
  }
  out.created_at =
      (value.created_at ? std::optional<long long>(in_range<long long>(
                              *value.created_at,
                              "new_project.created_at",
                              1,
                              std::numeric_limits<long long>::max()
                          ))
                        : std::nullopt);
  out.updated_at =
      (value.updated_at ? std::optional<long long>(in_range<long long>(
                              *value.updated_at,
                              "new_project.updated_at",
                              1,
                              std::numeric_limits<long long>::max()
                          ))
                        : std::nullopt);
  switch (value.id_scheme) {
  case HOLDER_NEW_PROJECT_ID_SCHEME_DEFAULT:
    break;
  case HOLDER_NEW_PROJECT_ID_SCHEME_UUID7:
    out.id_scheme = contract::NewProjectIdScheme::Uuid7;
    break;
  case HOLDER_NEW_PROJECT_ID_SCHEME_UUID4:
    out.id_scheme = contract::NewProjectIdScheme::Uuid4;
    break;
  default:
    throw ArgumentError("new_project.id_scheme is not a holder_new_project_id_scheme value");
  }
  return out;
}

contract::ProjectUpdate from_c(const holder_project_update& value) {
  contract::ProjectUpdate out;
  out.name = optional_text(value.name, "project_update.name", 1, SIZE_MAX);
  out.git_remote_url =
      changed_text(value.git_remote_url, "project_update.git_remote_url", 1, SIZE_MAX);
  out.git_provider = changed_text(value.git_provider, "project_update.git_provider", 0, SIZE_MAX);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::ProjectSettingsUpdate from_c(const holder_project_settings_update& value) {
  contract::ProjectSettingsUpdate out;
  out.card_titles_in_git_history =
      (value.card_titles_in_git_history ? std::optional<bool>(*value.card_titles_in_git_history)
                                        : std::nullopt);
  return out;
}

contract::ProjectDevice from_c(const holder_project_device& value) {
  contract::ProjectDevice out;
  out.deploy_key_id = in_range<long long>(
      value.deploy_key_id,
      "project_device.deploy_key_id",
      1,
      std::numeric_limits<long long>::max()
  );
  out.key_fingerprint = text(value.key_fingerprint, "project_device.key_fingerprint", 1, SIZE_MAX);
  out.repository = optional_text(value.repository, "project_device.repository", 0, SIZE_MAX);
  out.device_name = optional_text(value.device_name, "project_device.device_name", 0, SIZE_MAX);
  out.host_user_id =
      (value.host_user_id ? std::optional<long long>(*value.host_user_id) : std::nullopt);
  out.host_login = optional_text(value.host_login, "project_device.host_login", 0, SIZE_MAX);
  out.request_number =
      (value.request_number ? std::optional<std::int32_t>(*value.request_number) : std::nullopt);
  out.added_at = value.added_at;
  out.added_by = optional_text(value.added_by, "project_device.added_by", 0, SIZE_MAX);
  return out;
}

contract::HierarchyRepairRequest from_c(const holder_hierarchy_repair_request& value) {
  contract::HierarchyRepairRequest out;
  out.apply = (value.apply ? *value.apply : bool{false});
  return out;
}

contract::RebuildRequest from_c(const holder_rebuild_request& value) {
  contract::RebuildRequest out;
  out.project_id = text(value.project_id, "rebuild_request.project_id", 1, SIZE_MAX);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::RecoverySnapshotRestore from_c(const holder_recovery_snapshot_restore& value) {
  contract::RecoverySnapshotRestore out;
  out.project_name =
      text(value.project_name, "recovery_snapshot_restore.project_name", 1, SIZE_MAX);
  switch (value.privacy_mode) {
  case HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_ENCRYPTED_GIT:
    out.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::EncryptedGit;
    break;
  case HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN:
    out.privacy_mode = contract::RecoverySnapshotRestorePrivacyMode::Plain;
    break;
  default:
    throw ArgumentError(
        "recovery_snapshot_restore.privacy_mode is not a holder_recovery_snapshot_restore_privacy_mode value"
    );
  }
  out.snapshot = text(value.snapshot, "recovery_snapshot_restore.snapshot", 0, SIZE_MAX);
  out.commit_message =
      text(value.commit_message, "recovery_snapshot_restore.commit_message", 1, SIZE_MAX);
  return out;
}

contract::BackupRestore from_c(const holder_backup_restore& value) {
  contract::BackupRestore out;
  out.project_name = text(value.project_name, "backup_restore.project_name", 1, SIZE_MAX);
  switch (value.privacy_mode) {
  case HOLDER_BACKUP_RESTORE_PRIVACY_MODE_ENCRYPTED_GIT:
    out.privacy_mode = contract::BackupRestorePrivacyMode::EncryptedGit;
    break;
  case HOLDER_BACKUP_RESTORE_PRIVACY_MODE_PLAIN:
    out.privacy_mode = contract::BackupRestorePrivacyMode::Plain;
    break;
  default:
    throw ArgumentError(
        "backup_restore.privacy_mode is not a holder_backup_restore_privacy_mode value"
    );
  }
  out.is_home = value.is_home;
  out.snapshot = text(value.snapshot, "backup_restore.snapshot", 1, SIZE_MAX);
  out.commit = optional_text(value.commit, "backup_restore.commit", 0, SIZE_MAX);
  out.synced_commit =
      optional_text(value.synced_commit, "backup_restore.synced_commit", 0, SIZE_MAX);
  out.commit_message = text(value.commit_message, "backup_restore.commit_message", 1, SIZE_MAX);
  return out;
}

contract::RecoveryTokenExportRequest from_c(const holder_recovery_token_export_request& value) {
  contract::RecoveryTokenExportRequest out;
  out.pin = text(value.pin, "recovery_token_export_request.pin", 0, SIZE_MAX);
  switch (value.purpose) {
  case HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_DEFAULT:
    break;
  case HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_SHARE:
    out.purpose = contract::RecoveryTokenExportRequestPurpose::Share;
    break;
  case HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_RECOVER:
    out.purpose = contract::RecoveryTokenExportRequestPurpose::Recover;
    break;
  default:
    throw ArgumentError(
        "recovery_token_export_request.purpose is not a holder_recovery_token_export_request_purpose value"
    );
  }
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::RecoveryTokenImportRequest from_c(const holder_recovery_token_import_request& value) {
  contract::RecoveryTokenImportRequest out;
  out.pin = text(value.pin, "recovery_token_import_request.pin", 0, SIZE_MAX);
  out.recovery_token =
      text(value.recovery_token, "recovery_token_import_request.recovery_token", 1, SIZE_MAX);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::HolderMessageRead from_c(const holder_holder_message_read& value) {
  contract::HolderMessageRead out;
  out.message = text(value.message, "holder_message_read.message", 1, SIZE_MAX);
  return out;
}

contract::DeviceRequest from_c(const holder_device_request& value) {
  contract::DeviceRequest out;
  out.public_key = text(value.public_key, "device_request.public_key", 1, SIZE_MAX);
  out.device_name = optional_text(value.device_name, "device_request.device_name", 0, SIZE_MAX);
  out.repository = optional_text(value.repository, "device_request.repository", 0, SIZE_MAX);
  return out;
}

contract::DeviceRequestMessageRequest from_c(const holder_device_request_message_request& value) {
  contract::DeviceRequestMessageRequest out;
  out.request = from_c(value.request);
  out.project_id =
      optional_text(value.project_id, "device_request_message_request.project_id", 1, SIZE_MAX);
  out.project_name =
      optional_text(value.project_name, "device_request_message_request.project_name", 0, SIZE_MAX);
  return out;
}

contract::DeviceRequestText from_c(const holder_device_request_text& value) {
  contract::DeviceRequestText out;
  out.text = text(value.text, "device_request_text.text", 0, SIZE_MAX);
  return out;
}

contract::DeviceRequestIssue from_c(const holder_device_request_issue& value) {
  contract::DeviceRequestIssue out;
  out.author_id = in_range<long long>(
      value.author_id,
      "device_request_issue.author_id",
      1,
      std::numeric_limits<long long>::max()
  );
  out.open = value.open;
  out.labels = strings(value.labels, "device_request_issue.labels", SIZE_MAX, 0, SIZE_MAX);
  out.body = text(value.body, "device_request_issue.body", 0, SIZE_MAX);
  return out;
}

contract::DeviceRequestCheck from_c(const holder_device_request_check& value) {
  contract::DeviceRequestCheck out;
  out.repository = text(value.repository, "device_request_check.repository", 1, SIZE_MAX);
  out.shown_author_id = in_range<long long>(
      value.shown_author_id,
      "device_request_check.shown_author_id",
      1,
      std::numeric_limits<long long>::max()
  );
  out.shown_request = from_c(value.shown_request);
  out.issue = from_c(value.issue);
  out.automatic = value.automatic;
  out.edited = (value.edited ? std::optional<bool>(*value.edited) : std::nullopt);
  out.permission = optional_text(value.permission, "device_request_check.permission", 0, SIZE_MAX);
  return out;
}

contract::GitHostAccount from_c(const holder_git_host_account& value) {
  contract::GitHostAccount out;
  out.account_id = in_range<long long>(
      value.account_id,
      "git_host_account.account_id",
      1,
      std::numeric_limits<long long>::max()
  );
  out.login = text(value.login, "git_host_account.login", 1, SIZE_MAX);
  return out;
}

std::vector<contract::GitHostAccount> from_c_list(
    const holder_git_host_account_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::GitHostAccount> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::DeviceKeyDescriptionRequest from_c(const holder_device_key_description_request& value) {
  contract::DeviceKeyDescriptionRequest out;
  out.request = from_c(value.request);
  out.repository = text(value.repository, "device_key_description_request.repository", 1, SIZE_MAX);
  out.account =
      (value.account ? std::optional<contract::GitHostAccount>(from_c(*value.account))
                     : std::nullopt);
  return out;
}

contract::RepositoryDeviceKey from_c(const holder_repository_device_key& value) {
  contract::RepositoryDeviceKey out;
  out.deploy_key_id = in_range<long long>(
      value.deploy_key_id,
      "repository_device_key.deploy_key_id",
      1,
      std::numeric_limits<long long>::max()
  );
  out.title = text(value.title, "repository_device_key.title", 0, SIZE_MAX);
  return out;
}

std::vector<contract::RepositoryDeviceKey> from_c_list(
    const holder_repository_device_key_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::RepositoryDeviceKey> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::RepositoryDeviceKeys from_c(const holder_repository_device_keys& value) {
  contract::RepositoryDeviceKeys out;
  out.keys = from_c_list(value.keys, "repository_device_keys.keys");
  return out;
}

contract::LeftoverDeviceKeySearch from_c(const holder_leftover_device_key_search& value) {
  contract::LeftoverDeviceKeySearch out;
  out.keys = from_c_list(value.keys, "leftover_device_key_search.keys");
  out.members = from_c_list(value.members, "leftover_device_key_search.members");
  return out;
}

contract::ConflictResolution from_c(const holder_conflict_resolution& value) {
  contract::ConflictResolution out;
  out.review_token = text(value.review_token, "conflict_resolution.review_token", 1, 256);
  out.title = text(value.title, "conflict_resolution.title", 1, SIZE_MAX);
  out.content = text(value.content, "conflict_resolution.content", 0, SIZE_MAX);
  return out;
}

contract::SeparateConflictCopyRequest from_c(const holder_separate_conflict_copy_request& value) {
  contract::SeparateConflictCopyRequest out;
  out.review_token =
      text(value.review_token, "separate_conflict_copy_request.review_token", 1, 256);
  out.title = text(value.title, "separate_conflict_copy_request.title", 1, SIZE_MAX);
  return out;
}

contract::ConflictCopyLinkTarget from_c(const holder_conflict_copy_link_target& value) {
  contract::ConflictCopyLinkTarget out;
  out.target_project_id =
      text(value.target_project_id, "conflict_copy_link_target.target_project_id", 1, SIZE_MAX);
  switch (value.target_type) {
  case HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_CARD:
    out.target_type = contract::ConflictCopyLinkTargetTargetType::Card;
    break;
  case HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_AI_MESSAGE:
    out.target_type = contract::ConflictCopyLinkTargetTargetType::AiMessage;
    break;
  case HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_AI_THREAD:
    out.target_type = contract::ConflictCopyLinkTargetTargetType::AiThread;
    break;
  case HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_RESOURCE:
    out.target_type = contract::ConflictCopyLinkTargetTargetType::Resource;
    break;
  case HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_IDENTITY:
    out.target_type = contract::ConflictCopyLinkTargetTargetType::Identity;
    break;
  default:
    throw ArgumentError(
        "conflict_copy_link_target.target_type is not a holder_conflict_copy_link_target_target_type value"
    );
  }
  out.target_id = text(value.target_id, "conflict_copy_link_target.target_id", 1, SIZE_MAX);
  out.kind = text(value.kind, "conflict_copy_link_target.kind", 1, SIZE_MAX);
  return out;
}

std::vector<contract::ConflictCopyLinkTarget> from_c_list(
    const holder_conflict_copy_link_target_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ConflictCopyLinkTarget> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::ConflictCopyMilestoneChoice from_c(const holder_conflict_copy_milestone_choice& value) {
  contract::ConflictCopyMilestoneChoice out;
  out.milestone_id =
      text(value.milestone_id, "conflict_copy_milestone_choice.milestone_id", 1, SIZE_MAX);
  return out;
}

std::vector<contract::ConflictCopyMilestoneChoice> from_c_list(
    const holder_conflict_copy_milestone_choice_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ConflictCopyMilestoneChoice> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::ConflictCopyTagChoice from_c(const holder_conflict_copy_tag_choice& value) {
  contract::ConflictCopyTagChoice out;
  out.tag = text(value.tag, "conflict_copy_tag_choice.tag", 1, SIZE_MAX);
  return out;
}

std::vector<contract::ConflictCopyTagChoice> from_c_list(
    const holder_conflict_copy_tag_choice_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ConflictCopyTagChoice> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::ConflictCopyChildChoice from_c(const holder_conflict_copy_child_choice& value) {
  contract::ConflictCopyChildChoice out;
  out.card_id = text(value.card_id, "conflict_copy_child_choice.card_id", 1, SIZE_MAX);
  return out;
}

std::vector<contract::ConflictCopyChildChoice> from_c_list(
    const holder_conflict_copy_child_choice_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ConflictCopyChildChoice> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::ConflictCopyBacklinkSource from_c(const holder_conflict_copy_backlink_source& value) {
  contract::ConflictCopyBacklinkSource out;
  out.source_project_id =
      text(value.source_project_id, "conflict_copy_backlink_source.source_project_id", 1, SIZE_MAX);
  out.source_id = text(value.source_id, "conflict_copy_backlink_source.source_id", 1, SIZE_MAX);
  out.kind = text(value.kind, "conflict_copy_backlink_source.kind", 1, SIZE_MAX);
  return out;
}

std::vector<contract::ConflictCopyBacklinkSource> from_c_list(
    const holder_conflict_copy_backlink_source_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ConflictCopyBacklinkSource> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::TrashConflictCopyRequest from_c(const holder_trash_conflict_copy_request& value) {
  contract::TrashConflictCopyRequest out;
  out.cleanup_token =
      text(value.cleanup_token, "trash_conflict_copy_request.cleanup_token", 1, 256);
  out.carry_links =
      (value.carry_links
           ? std::optional<std::vector<contract::ConflictCopyLinkTarget>>(
                 from_c_list(*value.carry_links, "trash_conflict_copy_request.carry_links")
             )
           : std::nullopt);
  out.carry_milestones =
      (value.carry_milestones
           ? std::optional<std::vector<contract::ConflictCopyMilestoneChoice>>(from_c_list(
                 *value.carry_milestones,
                 "trash_conflict_copy_request.carry_milestones"
             ))
           : std::nullopt);
  out.carry_tags =
      (value.carry_tags
           ? std::optional<std::vector<contract::ConflictCopyTagChoice>>(
                 from_c_list(*value.carry_tags, "trash_conflict_copy_request.carry_tags")
             )
           : std::nullopt);
  out.adopt_children =
      (value.adopt_children
           ? std::optional<std::vector<contract::ConflictCopyChildChoice>>(
                 from_c_list(*value.adopt_children, "trash_conflict_copy_request.adopt_children")
             )
           : std::nullopt);
  out.retarget_backlinks =
      (value.retarget_backlinks
           ? std::optional<std::vector<contract::ConflictCopyBacklinkSource>>(from_c_list(
                 *value.retarget_backlinks,
                 "trash_conflict_copy_request.retarget_backlinks"
             ))
           : std::nullopt);
  return out;
}

contract::PushOptions from_c(const holder_push_options& value) {
  contract::PushOptions out;
  out.branch = optional_text(value.branch, "push_options.branch", 1, SIZE_MAX);
  out.set_upstream = (value.set_upstream ? *value.set_upstream : bool{true});
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::RemoteTest from_c(const holder_remote_test& value) {
  contract::RemoteTest out;
  out.remote_url = optional_text(value.remote_url, "remote_test.remote_url", 1, SIZE_MAX);
  return out;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body and return remain measured.

contract::MyIdentityChoice from_c(const holder_my_identity_choice& value) {
  contract::MyIdentityChoice out;
  out.expected_identity_id = optional_text(
      value.expected_identity_id,
      "my_identity_choice.expected_identity_id",
      1,
      SIZE_MAX
  );
  out.identity_id = optional_text(value.identity_id, "my_identity_choice.identity_id", 1, SIZE_MAX);
  return out;
}

contract::MyCommitAuthorChoice from_c(const holder_my_commit_author_choice& value) {
  contract::MyCommitAuthorChoice out;
  out.expected_revision = optional_text(
      value.expected_revision,
      "my_commit_author_choice.expected_revision",
      0,
      SIZE_MAX
  );
  switch (value.mode) {
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_AUTOMATIC:
    out.mode = contract::MyCommitAuthorChoiceMode::Automatic;
    break;
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_ANONYMOUS:
    out.mode = contract::MyCommitAuthorChoiceMode::Anonymous;
    break;
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_GIT:
    out.mode = contract::MyCommitAuthorChoiceMode::Git;
    break;
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_GITHUB:
    out.mode = contract::MyCommitAuthorChoiceMode::Github;
    break;
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_CUSTOM:
    out.mode = contract::MyCommitAuthorChoiceMode::Custom;
    break;
  case HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_PSEUDONYM:
    out.mode = contract::MyCommitAuthorChoiceMode::Pseudonym;
    break;
  default:
    throw ArgumentError(
        "my_commit_author_choice.mode is not a holder_my_commit_author_choice_mode value"
    );
  }
  out.name = text(value.name, "my_commit_author_choice.name", 0, SIZE_MAX);
  out.email = text(value.email, "my_commit_author_choice.email", 0, SIZE_MAX);
  return out;
}

contract::PreferredName from_c(const holder_preferred_name& value) {
  contract::PreferredName out;
  out.expected_claim_id =
      optional_text(value.expected_claim_id, "preferred_name.expected_claim_id", 1, SIZE_MAX);
  out.claim_id = optional_text(value.claim_id, "preferred_name.claim_id", 1, SIZE_MAX);
  return out;
}

contract::ClaimReference from_c(const holder_claim_reference& value) {
  contract::ClaimReference out;
  switch (value.object_type) {
  case HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_IDENTITY:
    out.object_type = contract::ClaimReferenceObjectType::Identity;
    break;
  case HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CARD:
    out.object_type = contract::ClaimReferenceObjectType::Card;
    break;
  case HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_RESOURCE:
    out.object_type = contract::ClaimReferenceObjectType::Resource;
    break;
  case HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CLAIM:
    out.object_type = contract::ClaimReferenceObjectType::Claim;
    break;
  default:
    throw ArgumentError(
        "claim_reference.object_type is not a holder_claim_reference_object_type value"
    );
  }
  out.object_id = text(value.object_id, "claim_reference.object_id", 1, SIZE_MAX);
  return out;
}

contract::ClaimText from_c(const holder_claim_text& value) {
  contract::ClaimText out;
  switch (value.kind) {
  case HOLDER_CLAIM_TEXT_KIND_TEXT:
    out.kind = contract::ClaimTextKind::Text;
    break;
  default:
    throw ArgumentError("claim_text.kind is not a holder_claim_text_kind value");
  }
  out.text = text(value.text, "claim_text.text", 1, SIZE_MAX);
  return out;
}

contract::ClaimAccount from_c(const holder_claim_account& value) {
  contract::ClaimAccount out;
  switch (value.kind) {
  case HOLDER_CLAIM_ACCOUNT_KIND_ACCOUNT:
    out.kind = contract::ClaimAccountKind::Account;
    break;
  default:
    throw ArgumentError("claim_account.kind is not a holder_claim_account_kind value");
  }
  out.service = text(value.service, "claim_account.service", 1, SIZE_MAX);
  out.host = text(value.host, "claim_account.host", 1, SIZE_MAX);
  switch (value.identifier_type) {
  case HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_ID:
    out.identifier_type = contract::ClaimAccountIdentifierType::Id;
    break;
  case HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_LOGIN:
    out.identifier_type = contract::ClaimAccountIdentifierType::Login;
    break;
  default:
    throw ArgumentError(
        "claim_account.identifier_type is not a holder_claim_account_identifier_type value"
    );
  }
  out.identifier = text(value.identifier, "claim_account.identifier", 1, SIZE_MAX);
  return out;
}

contract::ClaimRelationship from_c(const holder_claim_relationship& value) {
  contract::ClaimRelationship out;
  switch (value.kind) {
  case HOLDER_CLAIM_RELATIONSHIP_KIND_REFERENCE:
    out.kind = contract::ClaimRelationshipKind::Reference;
    break;
  default:
    throw ArgumentError("claim_relationship.kind is not a holder_claim_relationship_kind value");
  }
  out.target = from_c(value.target);
  return out;
}

contract::ClaimFrom from_c(const holder_claim_from& value) {
  contract::ClaimFrom out;
  switch (value.kind) {
  case HOLDER_CLAIM_FROM_KIND_FROM:
    out.kind = contract::ClaimFromKind::From;
    break;
  default:
    throw ArgumentError("claim_from.kind is not a holder_claim_from_kind value");
  }
  out.valid_from = value.valid_from;
  out.duration_seconds =
      (value.duration_seconds ? std::optional<long long>(in_range<long long>(
                                    *value.duration_seconds,
                                    "claim_from.duration_seconds",
                                    1,
                                    std::numeric_limits<long long>::max()
                                ))
                              : std::nullopt);
  return out;
}

contract::ClaimUntil from_c(const holder_claim_until& value) {
  contract::ClaimUntil out;
  switch (value.kind) {
  case HOLDER_CLAIM_UNTIL_KIND_UNTIL:
    out.kind = contract::ClaimUntilKind::Until;
    break;
  default:
    throw ArgumentError("claim_until.kind is not a holder_claim_until_kind value");
  }
  out.valid_until = value.valid_until;
  return out;
}

contract::NewClaim from_c(const holder_new_claim& value) {
  contract::NewClaim out;
  out.subject = from_c(value.subject);
  out.property = text(value.property, "new_claim.property", 1, SIZE_MAX);
  out.value = from_c(value.value);
  out.validity =
      (value.validity ? std::optional<contract::ClaimValidity>(from_c(*value.validity))
                      : std::nullopt);
  out.asserted_by = optional_text(value.asserted_by, "new_claim.asserted_by", 1, SIZE_MAX);
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  out.corrects = optional_text(value.corrects, "new_claim.corrects", 1, SIZE_MAX);
  return out;
}

contract::GitAuthorConfirmation from_c(const holder_git_author_confirmation& value) {
  contract::GitAuthorConfirmation out;
  out.identity_id = text(value.identity_id, "git_author_confirmation.identity_id", 1, SIZE_MAX);
  out.name = text(value.name, "git_author_confirmation.name", 1, SIZE_MAX);
  out.email = text(value.email, "git_author_confirmation.email", 1, SIZE_MAX);
  out.validity =
      (value.validity ? std::optional<contract::ClaimValidity>(from_c(*value.validity))
                      : std::nullopt);
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  out.asserted_by =
      optional_text(value.asserted_by, "git_author_confirmation.asserted_by", 1, SIZE_MAX);
  return out;
}

contract::ReviewedGitAuthor from_c(const holder_reviewed_git_author& value) {
  contract::ReviewedGitAuthor out;
  out.name = text(value.name, "reviewed_git_author.name", 1, SIZE_MAX);
  out.email = text(value.email, "reviewed_git_author.email", 1, SIZE_MAX);
  out.expected_claim_ids = strings(
      value.expected_claim_ids,
      "reviewed_git_author.expected_claim_ids",
      SIZE_MAX,
      0,
      SIZE_MAX
  );
  return out;
}

std::vector<contract::ReviewedGitAuthor> from_c_list(
    const holder_reviewed_git_author_list& values,
    const char* name
) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::ReviewedGitAuthor> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::GitAuthorReview from_c(const holder_git_author_review& value) {
  contract::GitAuthorReview out;
  switch (value.action) {
  case HOLDER_GIT_AUTHOR_REVIEW_ACTION_LINK:
    out.action = contract::GitAuthorReviewAction::Link;
    break;
  case HOLDER_GIT_AUTHOR_REVIEW_ACTION_CORRECT:
    out.action = contract::GitAuthorReviewAction::Correct;
    break;
  case HOLDER_GIT_AUTHOR_REVIEW_ACTION_WITHDRAW:
    out.action = contract::GitAuthorReviewAction::Withdraw;
    break;
  default:
    throw ArgumentError("git_author_review.action is not a holder_git_author_review_action value");
  }
  out.expected_head_oid =
      text(value.expected_head_oid, "git_author_review.expected_head_oid", 1, SIZE_MAX);
  out.authors = from_c_list(value.authors, "git_author_review.authors");
  out.previous_claim_id =
      optional_text(value.previous_claim_id, "git_author_review.previous_claim_id", 1, SIZE_MAX);
  out.identity_id = optional_text(value.identity_id, "git_author_review.identity_id", 1, SIZE_MAX);
  out.new_name = optional_text(value.new_name, "git_author_review.new_name", 1, SIZE_MAX);
  out.validity =
      (value.validity ? std::optional<contract::ClaimValidity>(from_c(*value.validity))
                      : std::nullopt);
  out.asserted_by = optional_text(value.asserted_by, "git_author_review.asserted_by", 1, SIZE_MAX);
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  return out;
}

contract::IdentityMatchProposal from_c(const holder_identity_match_proposal& value) {
  contract::IdentityMatchProposal out;
  out.other_id = text(value.other_id, "identity_match_proposal.other_id", 1, SIZE_MAX);
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  out.asserted_by =
      optional_text(value.asserted_by, "identity_match_proposal.asserted_by", 1, SIZE_MAX);
  return out;
}

contract::IdentityMatchReview from_c(const holder_identity_match_review& value) {
  contract::IdentityMatchReview out;
  switch (value.decision) {
  case HOLDER_IDENTITY_MATCH_REVIEW_DECISION_CONFIRM:
    out.decision = contract::IdentityMatchReviewDecision::Confirm;
    break;
  case HOLDER_IDENTITY_MATCH_REVIEW_DECISION_DECLINE:
    out.decision = contract::IdentityMatchReviewDecision::Decline;
    break;
  default:
    throw ArgumentError(
        "identity_match_review.decision is not a holder_identity_match_review_decision value"
    );
  }
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  out.asserted_by =
      optional_text(value.asserted_by, "identity_match_review.asserted_by", 1, SIZE_MAX);
  return out;
}

contract::ResourceCredit from_c(const holder_resource_credit& value) {
  contract::ResourceCredit out;
  out.field = text(value.field, "resource_credit.field", 1, SIZE_MAX);
  out.index = in_range<std::int32_t>(
      value.index,
      "resource_credit.index",
      0,
      std::numeric_limits<std::int32_t>::max()
  );
  out.text = text(value.text, "resource_credit.text", 1, SIZE_MAX);
  return out;
}

contract::NewResourceAttribution from_c(const holder_new_resource_attribution& value) {
  contract::NewResourceAttribution out;
  out.identity_id = text(value.identity_id, "new_resource_attribution.identity_id", 1, SIZE_MAX);
  switch (value.role) {
  case HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_CREATOR:
    out.role = contract::NewResourceAttributionRole::Creator;
    break;
  case HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_SENDER:
    out.role = contract::NewResourceAttributionRole::Sender;
    break;
  case HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_RECIPIENT:
    out.role = contract::NewResourceAttributionRole::Recipient;
    break;
  case HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_DEPICTED_PERSON:
    out.role = contract::NewResourceAttributionRole::DepictedPerson;
    break;
  default:
    throw ArgumentError(
        "new_resource_attribution.role is not a holder_new_resource_attribution_role value"
    );
  }
  out.credit =
      (value.credit ? std::optional<contract::ResourceCredit>(from_c(*value.credit)) : std::nullopt
      );
  out.source =
      (value.source ? std::optional<contract::ClaimReference>(from_c(*value.source)) : std::nullopt
      );
  out.asserted_by =
      optional_text(value.asserted_by, "new_resource_attribution.asserted_by", 1, SIZE_MAX);
  out.replaces = optional_text(value.replaces, "new_resource_attribution.replaces", 1, SIZE_MAX);
  return out;
}

contract::TermStatisticsRequest from_c(const holder_term_statistics_request& value) {
  contract::TermStatisticsRequest out;
  out.project_id = text(value.project_id, "term_statistics_request.project_id", 1, SIZE_MAX);
  out.language = optional_text(value.language, "term_statistics_request.language", 1, SIZE_MAX);
  out.terms = strings(value.terms, "term_statistics_request.terms", 1000, 0, SIZE_MAX);
  out.budget_ms =
      (value.budget_ms
           ? in_range<std::int32_t>(*value.budget_ms, "term_statistics_request.budget_ms", 0, 2000)
           : std::int32_t{2000});
  return out;
}

contract::CardKeyphrasesRequest from_c(const holder_card_keyphrases_request& value) {
  contract::CardKeyphrasesRequest out;
  out.project_id = text(value.project_id, "card_keyphrases_request.project_id", 1, SIZE_MAX);
  out.card_id = text(value.card_id, "card_keyphrases_request.card_id", 1, SIZE_MAX);
  out.language = optional_text(value.language, "card_keyphrases_request.language", 1, SIZE_MAX);
  out.limit =
      (value.limit ? in_range<std::int32_t>(*value.limit, "card_keyphrases_request.limit", 1, 100)
                   : std::int32_t{10});
  out.max_words =
      (value.max_words
           ? in_range<std::int32_t>(*value.max_words, "card_keyphrases_request.max_words", 1, 5)
           : std::int32_t{3});
  out.budget_ms =
      (value.budget_ms
           ? in_range<std::int32_t>(*value.budget_ms, "card_keyphrases_request.budget_ms", 0, 2000)
           : std::int32_t{2000});
  return out;
}

contract::SimilarCardsRequest from_c(const holder_similar_cards_request& value) {
  contract::SimilarCardsRequest out;
  out.project_id = text(value.project_id, "similar_cards_request.project_id", 1, SIZE_MAX);
  out.card_id = text(value.card_id, "similar_cards_request.card_id", 1, SIZE_MAX);
  out.language = optional_text(value.language, "similar_cards_request.language", 1, SIZE_MAX);
  out.limit =
      (value.limit ? in_range<std::int32_t>(*value.limit, "similar_cards_request.limit", 1, 50)
                   : std::int32_t{10});
  out.budget_ms =
      (value.budget_ms
           ? in_range<std::int32_t>(*value.budget_ms, "similar_cards_request.budget_ms", 0, 2000)
           : std::int32_t{2000});
  return out;
}

contract::CardConnectionsRequest from_c(const holder_card_connections_request& value) {
  contract::CardConnectionsRequest out;
  out.project_id = text(value.project_id, "card_connections_request.project_id", 1, SIZE_MAX);
  out.card_id = text(value.card_id, "card_connections_request.card_id", 1, SIZE_MAX);
  out.language = optional_text(value.language, "card_connections_request.language", 1, SIZE_MAX);
  out.limit =
      (value.limit ? in_range<std::int32_t>(*value.limit, "card_connections_request.limit", 1, 50)
                   : std::int32_t{10});
  out.budget_ms =
      (value.budget_ms
           ? in_range<std::int32_t>(*value.budget_ms, "card_connections_request.budget_ms", 0, 2000)
           : std::int32_t{2000});
  return out;
}

contract::Span from_c(const holder_span& value) {
  contract::Span out;
  out.start = in_range<std::int32_t>(
      value.start,
      "span.start",
      0,
      std::numeric_limits<std::int32_t>::max()
  );
  out.end =
      in_range<std::int32_t>(value.end, "span.end", 0, std::numeric_limits<std::int32_t>::max());
  return out;
}

std::vector<contract::Span> from_c_list(const holder_span_list& values, const char* name) {
  require(
      values.items != nullptr || values.count == 0,
      std::string(name) + ".items must not be null"
  );
  std::vector<contract::Span> out;
  out.reserve(values.count);
  for (std::size_t i = 0; i < values.count; ++i)
    out.push_back(from_c(values.items[i]));
  return out;
}

contract::Segmentation from_c(const holder_segmentation& value) {
  contract::Segmentation out;
  out.segmenter = text(value.segmenter, "segmentation.segmenter", 1, SIZE_MAX);
  out.tokens = from_c_list(value.tokens, "segmentation.tokens");
  out.sentences = from_c_list(value.sentences, "segmentation.sentences");
  return out;
}

} // namespace

namespace holder::contract::detail {

contract::Segmentation host_result(const holder_segmentation& value) { return from_c(value); }

} // namespace holder::contract::detail

extern "C" {

holder_arena* holder_arena_new(void) { return new (std::nothrow) holder_arena; }
void holder_arena_free(holder_arena* arena) { delete arena; }

void* holder_arena_alloc(holder_arena* arena, size_t size) {
  constexpr std::size_t unit = sizeof(std::max_align_t);
  if (arena == nullptr || size > std::numeric_limits<std::size_t>::max() - unit) return nullptr;
  try {
    return make<std::max_align_t>(arena, size / unit + 1);
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}

int holder_version(
    holder_arena* arena,
    const holder_core_version** out_core_version,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_core_version != nullptr, "out_core_version must not be null");
    *out_core_version = nullptr;
    auto* out = make<holder_core_version>(arena);
    *out = to_c(arena, contract::version());
    *out_core_version = out;
  });
}

int holder_configure_git_home(const char* path, holder_error** out_error) {
  return run_guarded(out_error, [&] {
    const auto path_value = text(path, "path", 1, SIZE_MAX);
    contract::configure_git_home(path_value);
  });
}

int holder_configure_git_certificates(const char* path, holder_error** out_error) {
  return run_guarded(out_error, [&] {
    const auto path_value = text(path, "path", 1, SIZE_MAX);
    contract::configure_git_certificates(path_value);
  });
}

int holder_trust_git_server(
    const char* host,
    int32_t port,
    const char* key,
    holder_error** out_error
) {
  return run_guarded(out_error, [&] {
    const auto host_value = text(host, "host", 1, SIZE_MAX);
    const auto port_value = in_range<std::int32_t>(port, "port", 1, 65535);
    const auto key_value = text(key, "key", 1, SIZE_MAX);
    contract::trust_git_server(host_value, port_value, key_value);
  });
}

int holder_context_open(
    const char* data_dir,
    const char* schema_sql,
    holder_context** out_context,
    holder_error** out_error
) {
  return run_guarded(out_error, [&] {
    require(out_context != nullptr, "out_context must not be null");
    *out_context = nullptr;
    const auto data_dir_value = text(data_dir, "data_dir", 1, SIZE_MAX);
    const auto schema_sql_value = optional_text(schema_sql, "schema_sql", 0, SIZE_MAX);
    *out_context = contract::context_open(data_dir_value, schema_sql_value);
  });
}

void holder_context_destroy(holder_context* context) { contract::context_destroy(context); }

int holder_database_rebuild(
    const char* data_dir,
    const char* schema_sql,
    bool dry_run,
    holder_arena* arena,
    const holder_database_rebuild_report** out_database_rebuild_report,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_database_rebuild_report != nullptr, "out_database_rebuild_report must not be null");
    *out_database_rebuild_report = nullptr;
    const auto data_dir_value = text(data_dir, "data_dir", 1, SIZE_MAX);
    const auto schema_sql_value = text(schema_sql, "schema_sql", 1, SIZE_MAX);
    const auto dry_run_value = dry_run;
    auto* out = make<holder_database_rebuild_report>(arena);
    *out = to_c(arena, contract::database_rebuild(data_dir_value, schema_sql_value, dry_run_value));
    *out_database_rebuild_report = out;
  });
}

const char* holder_error_message(const holder_error* error) {
  return contract::error_message(error);
}

void holder_error_destroy(holder_error* error) { contract::error_destroy(error); }

int holder_plan_actions(
    const holder_planning_request* request,
    holder_arena* arena,
    const holder_plan** out_plan,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_plan != nullptr, "out_plan must not be null");
    *out_plan = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_plan>(arena);
    *out = to_c(arena, contract::plan_actions(request_value));
    *out_plan = out;
  });
}

int holder_tokenize(
    const holder_tokenize_request* request,
    holder_arena* arena,
    const holder_tokenization** out_tokenization,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_tokenization != nullptr, "out_tokenization must not be null");
    *out_tokenization = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_tokenization>(arena);
    *out = to_c(arena, contract::tokenize(request_value));
    *out_tokenization = out;
  });
}

int holder_segment(
    const holder_segment_request* request,
    holder_arena* arena,
    const holder_segmentation** out_segmentation,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_segmentation != nullptr, "out_segmentation must not be null");
    *out_segmentation = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_segmentation>(arena);
    *out = to_c(arena, contract::segment(request_value));
    *out_segmentation = out;
  });
}

int holder_merge_text(
    const holder_merge_text_request* request,
    holder_arena* arena,
    const holder_merged_text** out_merged_text,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_merged_text != nullptr, "out_merged_text must not be null");
    *out_merged_text = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_merged_text>(arena);
    *out = to_c(arena, contract::merge_text(request_value));
    *out_merged_text = out;
  });
}

int holder_extract_keyphrases(
    const holder_keyphrase_request* request,
    holder_arena* arena,
    const holder_keyphrases** out_keyphrases,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_keyphrases != nullptr, "out_keyphrases must not be null");
    *out_keyphrases = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_keyphrases>(arena);
    *out = to_c(arena, contract::extract_keyphrases(request_value));
    *out_keyphrases = out;
  });
}

int holder_list_storage_locations(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_storage_location_list** out_storage_location_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_storage_location_list != nullptr, "out_storage_location_list must not be null");
    *out_storage_location_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_storage_location_list>(arena);
    *out = to_c(arena, contract::list_storage_locations(*context, project_id_value));
    *out_storage_location_list = out;
  });
}

int holder_get_storage_location(
    holder_context* context,
    const char* location_id,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_storage_location != nullptr,
        "out_project_storage_location must not be null"
    );
    *out_project_storage_location = nullptr;
    const auto location_id_value = text(location_id, "location_id", 1, SIZE_MAX);
    auto* out = make<holder_project_storage_location>(arena);
    *out = to_c(arena, contract::get_storage_location(*context, location_id_value));
    *out_project_storage_location = out;
  });
}

int holder_create_storage_location(
    holder_context* context,
    const holder_new_storage_location* request,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_storage_location != nullptr,
        "out_project_storage_location must not be null"
    );
    *out_project_storage_location = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_project_storage_location>(arena);
    *out = to_c(arena, contract::create_storage_location(*context, request_value));
    *out_project_storage_location = out;
  });
}

int holder_update_storage_location(
    holder_context* context,
    const char* location_id,
    const holder_storage_location_update* request,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_storage_location != nullptr,
        "out_project_storage_location must not be null"
    );
    *out_project_storage_location = nullptr;
    const auto location_id_value = text(location_id, "location_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_project_storage_location>(arena);
    *out =
        to_c(arena, contract::update_storage_location(*context, location_id_value, request_value));
    *out_project_storage_location = out;
  });
}

int holder_delete_storage_location(
    holder_context* context,
    const char* location_id,
    holder_arena* arena,
    const holder_location_delete_result** out_location_delete_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_location_delete_result != nullptr, "out_location_delete_result must not be null");
    *out_location_delete_result = nullptr;
    const auto location_id_value = text(location_id, "location_id", 1, SIZE_MAX);
    auto* out = make<holder_location_delete_result>(arena);
    *out = to_c(arena, contract::delete_storage_location(*context, location_id_value));
    *out_location_delete_result = out;
  });
}

int holder_get_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card>(arena);
    *out = to_c(arena, contract::get_card(*context, project_id_value, card_id_value));
    *out_card = out;
  });
}

int holder_get_card_metadata(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_metadata != nullptr, "out_card_metadata must not be null");
    *out_card_metadata = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card_metadata>(arena);
    *out = to_c(arena, contract::get_card_metadata(*context, project_id_value, card_id_value));
    *out_card_metadata = out;
  });
}

int holder_get_card_any_state(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_metadata != nullptr, "out_card_metadata must not be null");
    *out_card_metadata = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card_metadata>(arena);
    *out = to_c(arena, contract::get_card_any_state(*context, project_id_value, card_id_value));
    *out_card_metadata = out;
  });
}

int holder_get_card_breadcrumbs(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_breadcrumb_list** out_card_breadcrumb_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_breadcrumb_list != nullptr, "out_card_breadcrumb_list must not be null");
    *out_card_breadcrumb_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card_breadcrumb_list>(arena);
    *out =
        to_c_list(arena, contract::get_card_breadcrumbs(*context, project_id_value, card_id_value));
    *out_card_breadcrumb_list = out;
  });
}

int holder_get_card_neighbours(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_neighbours** out_card_neighbours,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_neighbours != nullptr, "out_card_neighbours must not be null");
    *out_card_neighbours = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card_neighbours>(arena);
    *out = to_c(arena, contract::get_card_neighbours(*context, project_id_value, card_id_value));
    *out_card_neighbours = out;
  });
}

int holder_resolve_card_reference(
    holder_context* context,
    const holder_card_reference_resolve_request* request,
    holder_arena* arena,
    const holder_card_reference_resolve_data** out_card_reference_resolve_data,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_card_reference_resolve_data != nullptr,
        "out_card_reference_resolve_data must not be null"
    );
    *out_card_reference_resolve_data = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_card_reference_resolve_data>(arena);
    *out = to_c(arena, contract::resolve_card_reference(*context, request_value));
    *out_card_reference_resolve_data = out;
  });
}

int holder_list_card_reference_candidates(
    holder_context* context,
    const holder_card_reference_candidates_request* request,
    holder_arena* arena,
    const holder_card_reference_candidate_page** out_card_reference_candidate_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_card_reference_candidate_page != nullptr,
        "out_card_reference_candidate_page must not be null"
    );
    *out_card_reference_candidate_page = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_card_reference_candidate_page>(arena);
    *out = to_c(arena, contract::list_card_reference_candidates(*context, request_value));
    *out_card_reference_candidate_page = out;
  });
}

int holder_list_cards(
    holder_context* context,
    const char* project_id,
    holder_list_cards_parent parent,
    const char* tag,
    holder_list_cards_order order,
    const int32_t* limit,
    const char* cursor,
    bool include_content,
    bool include_child_count,
    holder_list_cards_card_type card_type,
    holder_arena* arena,
    const holder_card_list_item_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    std::optional<contract::ListCardsParent> parent_value;
    switch (parent.kind) {
    case HOLDER_LIST_CARDS_PARENT_NONE:
      break;
    case HOLDER_LIST_CARDS_PARENT_ROOTS:
      parent_value = contract::ListCardsParentRoots{};
      break;
    case HOLDER_LIST_CARDS_PARENT_CARD_ID:
      parent_value = text(parent.card_id, "parent.card_id", 1, SIZE_MAX);
      break;
    default:
      throw ArgumentError("parent.kind is not a holder_list_cards_parent_kind value");
    }
    const auto tag_value = optional_text(tag, "tag", 1, SIZE_MAX);
    contract::ListCardsOrder order_value;
    switch (order) {
    case HOLDER_LIST_CARDS_ORDER_DEFAULT:
      order_value = contract::ListCardsOrder::CardIdAsc;
      break;
    case HOLDER_LIST_CARDS_ORDER_CARD_ID_ASC:
      order_value = contract::ListCardsOrder::CardIdAsc;
      break;
    case HOLDER_LIST_CARDS_ORDER_UPDATED_DESC:
      order_value = contract::ListCardsOrder::UpdatedDesc;
      break;
    case HOLDER_LIST_CARDS_ORDER_SORT_KEY_ASC:
      order_value = contract::ListCardsOrder::SortKeyAsc;
      break;
    case HOLDER_LIST_CARDS_ORDER_CREATED_DESC:
      order_value = contract::ListCardsOrder::CreatedDesc;
      break;
    case HOLDER_LIST_CARDS_ORDER_TITLE_ASC:
      order_value = contract::ListCardsOrder::TitleAsc;
      break;
    default:
      throw ArgumentError("order is not a holder_list_cards_order value");
    }
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 5000) : std::int32_t{200});
    const auto cursor_value = optional_text(cursor, "cursor", 1, 8192);
    const auto include_content_value = include_content;
    const auto include_child_count_value = include_child_count;
    std::optional<contract::ListCardsCardType> card_type_value;
    switch (card_type) {
    case HOLDER_LIST_CARDS_CARD_TYPE_NONE:
      break;
    case HOLDER_LIST_CARDS_CARD_TYPE_ANY:
      card_type_value = contract::ListCardsCardType::Any;
      break;
    case HOLDER_LIST_CARDS_CARD_TYPE_AI:
      card_type_value = contract::ListCardsCardType::Ai;
      break;
    case HOLDER_LIST_CARDS_CARD_TYPE_THREAD:
      card_type_value = contract::ListCardsCardType::Thread;
      break;
    case HOLDER_LIST_CARDS_CARD_TYPE_SCRIPT:
      card_type_value = contract::ListCardsCardType::Script;
      break;
    default:
      throw ArgumentError("card_type is not a holder_list_cards_card_type value");
    }
    auto* out = make<holder_card_list_item_page>(arena);
    *out = to_c(
        arena,
        contract::list_cards(
            *context,
            project_id_value,
            parent_value,
            tag_value,
            order_value,
            limit_value,
            cursor_value,
            include_content_value,
            include_child_count_value,
            card_type_value
        )
    );
    *out_page = out;
  });
}

int holder_create_card(
    holder_context* context,
    const char* project_id,
    const holder_new_card* card,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(card != nullptr, "card must not be null");
    const auto card_value = from_c(*card);
    auto* out = make<holder_card>(arena);
    *out = to_c(arena, contract::create_card(*context, project_id_value, card_value));
    *out_card = out;
  });
}

int holder_update_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_update* update,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(update != nullptr, "update must not be null");
    const auto update_value = from_c(*update);
    auto* out = make<holder_card>(arena);
    *out =
        to_c(arena, contract::update_card(*context, project_id_value, card_id_value, update_value));
    *out_card = out;
  });
}

int holder_keep_both_card_versions(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_version_to_keep* version,
    holder_arena* arena,
    const holder_kept_card_versions** out_kept_card_versions,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_kept_card_versions != nullptr, "out_kept_card_versions must not be null");
    *out_kept_card_versions = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(version != nullptr, "version must not be null");
    const auto version_value = from_c(*version);
    auto* out = make<holder_kept_card_versions>(arena);
    *out = to_c(
        arena,
        contract::keep_both_card_versions(*context, project_id_value, card_id_value, version_value)
    );
    *out_kept_card_versions = out;
  });
}

int holder_trash_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_trash_card_children children,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    contract::TrashCardChildren children_value;
    switch (children) {
    case HOLDER_TRASH_CARD_CHILDREN_DEFAULT:
      children_value = contract::TrashCardChildren::Promote;
      break;
    case HOLDER_TRASH_CARD_CHILDREN_PROMOTE:
      children_value = contract::TrashCardChildren::Promote;
      break;
    case HOLDER_TRASH_CARD_CHILDREN_TRASH_SUBTREE:
      children_value = contract::TrashCardChildren::TrashSubtree;
      break;
    default:
      throw ArgumentError("children is not a holder_trash_card_children value");
    }
    auto* out = make<holder_card>(arena);
    *out = to_c(
        arena,
        contract::trash_card(*context, project_id_value, card_id_value, children_value)
    );
    *out_card = out;
  });
}

int holder_restore_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_card>(arena);
    *out = to_c(arena, contract::restore_card(*context, project_id_value, card_id_value));
    *out_card = out;
  });
}

int holder_move_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_move* move,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(move != nullptr, "move must not be null");
    const auto move_value = from_c(*move);
    auto* out = make<holder_card>(arena);
    *out = to_c(arena, contract::move_card(*context, project_id_value, card_id_value, move_value));
    *out_card = out;
  });
}

int holder_move_card_to_project(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_move_to_project* destination,
    holder_arena* arena,
    const holder_cards_moved** out_cards_moved,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_cards_moved != nullptr, "out_cards_moved must not be null");
    *out_cards_moved = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(destination != nullptr, "destination must not be null");
    const auto destination_value = from_c(*destination);
    auto* out = make<holder_cards_moved>(arena);
    *out = to_c(
        arena,
        contract::move_card_to_project(*context, project_id_value, card_id_value, destination_value)
    );
    *out_cards_moved = out;
  });
}

int holder_add_card_tag(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* tag,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto tag_value = text(tag, "tag", 1, SIZE_MAX);
    auto* out = make<holder_card>(arena);
    *out =
        to_c(arena, contract::add_card_tag(*context, project_id_value, card_id_value, tag_value));
    *out_card = out;
  });
}

int holder_remove_card_tag(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* tag,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto tag_value = text(tag, "tag", 1, SIZE_MAX);
    auto* out = make<holder_card>(arena);
    *out = to_c(
        arena,
        contract::remove_card_tag(*context, project_id_value, card_id_value, tag_value)
    );
    *out_card = out;
  });
}

int holder_list_project_tags(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_tag_count_list** out_tag_count_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_tag_count_list != nullptr, "out_tag_count_list must not be null");
    *out_tag_count_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_tag_count_list>(arena);
    *out = to_c_list(arena, contract::list_project_tags(*context, project_id_value));
    *out_tag_count_list = out;
  });
}

int holder_list_link_kinds(
    holder_context* context,
    holder_arena* arena,
    const holder_link_kind_labels_list** out_link_kind_labels_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_kind_labels_list != nullptr, "out_link_kind_labels_list must not be null");
    *out_link_kind_labels_list = nullptr;
    auto* out = make<holder_link_kind_labels_list>(arena);
    *out = to_c_list(arena, contract::list_link_kinds(*context));
    *out_link_kind_labels_list = out;
  });
}

int holder_list_card_links(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_list != nullptr, "out_link_list must not be null");
    *out_link_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto include_deleted_value = include_deleted;
    auto* out = make<holder_link_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_card_links(*context, project_id_value, card_id_value, include_deleted_value)
    );
    *out_link_list = out;
  });
}

int holder_list_card_backlinks(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_list_card_backlinks_scope scope,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_list != nullptr, "out_link_list must not be null");
    *out_link_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    contract::ListCardBacklinksScope scope_value;
    switch (scope) {
    case HOLDER_LIST_CARD_BACKLINKS_SCOPE_DEFAULT:
      scope_value = contract::ListCardBacklinksScope::Local;
      break;
    case HOLDER_LIST_CARD_BACKLINKS_SCOPE_LOCAL:
      scope_value = contract::ListCardBacklinksScope::Local;
      break;
    case HOLDER_LIST_CARD_BACKLINKS_SCOPE_EXTERNAL:
      scope_value = contract::ListCardBacklinksScope::External;
      break;
    case HOLDER_LIST_CARD_BACKLINKS_SCOPE_ALL_AVAILABLE:
      scope_value = contract::ListCardBacklinksScope::AllAvailable;
      break;
    default:
      throw ArgumentError("scope is not a holder_list_card_backlinks_scope value");
    }
    const auto include_deleted_value = include_deleted;
    auto* out = make<holder_link_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_card_backlinks(
            *context,
            project_id_value,
            card_id_value,
            scope_value,
            include_deleted_value
        )
    );
    *out_link_list = out;
  });
}

int holder_add_card_link(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_new_link* link,
    holder_arena* arena,
    const holder_link** out_link,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link != nullptr, "out_link must not be null");
    *out_link = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(link != nullptr, "link must not be null");
    const auto link_value = from_c(*link);
    auto* out = make<holder_link>(arena);
    *out =
        to_c(arena, contract::add_card_link(*context, project_id_value, card_id_value, link_value));
    *out_link = out;
  });
}

int holder_remove_card_link(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_remove_card_link_target_type target_type,
    const char* target_id,
    const char* kind,
    const char* target_project_id,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_list != nullptr, "out_link_list must not be null");
    *out_link_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    contract::RemoveCardLinkTargetType target_type_value;
    switch (target_type) {
    case HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_CARD:
      target_type_value = contract::RemoveCardLinkTargetType::Card;
      break;
    case HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_MESSAGE:
      target_type_value = contract::RemoveCardLinkTargetType::AiMessage;
      break;
    case HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_THREAD:
      target_type_value = contract::RemoveCardLinkTargetType::AiThread;
      break;
    case HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_RESOURCE:
      target_type_value = contract::RemoveCardLinkTargetType::Resource;
      break;
    case HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_IDENTITY:
      target_type_value = contract::RemoveCardLinkTargetType::Identity;
      break;
    default:
      throw ArgumentError("target_type is not a holder_remove_card_link_target_type value");
    }
    const auto target_id_value = text(target_id, "target_id", 1, SIZE_MAX);
    const auto kind_value = optional_text(kind, "kind", 1, SIZE_MAX).value_or("ref");
    const auto target_project_id_value =
        optional_text(target_project_id, "target_project_id", 1, SIZE_MAX);
    auto* out = make<holder_link_list>(arena);
    *out = to_c_list(
        arena,
        contract::remove_card_link(
            *context,
            project_id_value,
            card_id_value,
            target_type_value,
            target_id_value,
            kind_value,
            target_project_id_value
        )
    );
    *out_link_list = out;
  });
}

int holder_list_card_milestones(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone_list != nullptr, "out_milestone_list must not be null");
    *out_milestone_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_milestone_list>(arena);
    *out =
        to_c_list(arena, contract::list_card_milestones(*context, project_id_value, card_id_value));
    *out_milestone_list = out;
  });
}

int holder_add_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_new_milestone* milestone,
    holder_arena* arena,
    const holder_milestone** out_milestone,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone != nullptr, "out_milestone must not be null");
    *out_milestone = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    require(milestone != nullptr, "milestone must not be null");
    const auto milestone_value = from_c(*milestone);
    auto* out = make<holder_milestone>(arena);
    *out = to_c(
        arena,
        contract::add_card_milestone(*context, project_id_value, card_id_value, milestone_value)
    );
    *out_milestone = out;
  });
}

int holder_update_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* milestone_id,
    const holder_milestone_update* update,
    holder_arena* arena,
    const holder_milestone** out_milestone,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone != nullptr, "out_milestone must not be null");
    *out_milestone = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto milestone_id_value = text(milestone_id, "milestone_id", 1, SIZE_MAX);
    require(update != nullptr, "update must not be null");
    const auto update_value = from_c(*update);
    auto* out = make<holder_milestone>(arena);
    *out = to_c(
        arena,
        contract::update_card_milestone(
            *context,
            project_id_value,
            card_id_value,
            milestone_id_value,
            update_value
        )
    );
    *out_milestone = out;
  });
}

int holder_remove_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* milestone_id,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone_list != nullptr, "out_milestone_list must not be null");
    *out_milestone_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto milestone_id_value = text(milestone_id, "milestone_id", 1, SIZE_MAX);
    auto* out = make<holder_milestone_list>(arena);
    *out = to_c_list(
        arena,
        contract::remove_card_milestone(
            *context,
            project_id_value,
            card_id_value,
            milestone_id_value
        )
    );
    *out_milestone_list = out;
  });
}

int holder_list_identity_milestones(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_list_identity_milestones_role role,
    const char* counterpart_id,
    holder_list_identity_milestones_outcome outcome,
    const char* kind,
    const char* date_role,
    const char* first_day,
    const char* last_day,
    const int64_t* first_instant,
    const int64_t* last_instant,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_milestone_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    contract::ListIdentityMilestonesRole role_value;
    switch (role) {
    case HOLDER_LIST_IDENTITY_MILESTONES_ROLE_DEFAULT:
      role_value = contract::ListIdentityMilestonesRole::Any;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_ROLE_ANY:
      role_value = contract::ListIdentityMilestonesRole::Any;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PARTICIPANT:
      role_value = contract::ListIdentityMilestonesRole::Participant;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_ROLE_RESPONSIBLE:
      role_value = contract::ListIdentityMilestonesRole::Responsible;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PROMISED_TO:
      role_value = contract::ListIdentityMilestonesRole::PromisedTo;
      break;
    default:
      throw ArgumentError("role is not a holder_list_identity_milestones_role value");
    }
    const auto counterpart_id_value = optional_text(counterpart_id, "counterpart_id", 1, SIZE_MAX);
    contract::ListIdentityMilestonesOutcome outcome_value;
    switch (outcome) {
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_DEFAULT:
      outcome_value = contract::ListIdentityMilestonesOutcome::Any;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_ANY:
      outcome_value = contract::ListIdentityMilestonesOutcome::Any;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_OUTSTANDING:
      outcome_value = contract::ListIdentityMilestonesOutcome::Outstanding;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_COMPLETED:
      outcome_value = contract::ListIdentityMilestonesOutcome::Completed;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_CANCELLED:
      outcome_value = contract::ListIdentityMilestonesOutcome::Cancelled;
      break;
    case HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_SKIPPED:
      outcome_value = contract::ListIdentityMilestonesOutcome::Skipped;
      break;
    default:
      throw ArgumentError("outcome is not a holder_list_identity_milestones_outcome value");
    }
    const auto kind_value = optional_text(kind, "kind", 1, SIZE_MAX);
    const auto date_role_value = optional_text(date_role, "date_role", 1, SIZE_MAX);
    const auto first_day_value = optional_text(first_day, "first_day", 10, 10);
    const auto last_day_value = optional_text(last_day, "last_day", 10, 10);
    const auto first_instant_value =
        (first_instant ? std::optional<long long>(*first_instant) : std::nullopt);
    const auto last_instant_value =
        (last_instant ? std::optional<long long>(*last_instant) : std::nullopt);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_milestone_page>(arena);
    *out = to_c(
        arena,
        contract::list_identity_milestones(
            *context,
            project_id_value,
            identity_id_value,
            role_value,
            counterpart_id_value,
            outcome_value,
            kind_value,
            date_role_value,
            first_day_value,
            last_day_value,
            first_instant_value,
            last_instant_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_list_milestones_by_day(
    holder_context* context,
    const char* project_id,
    const char* first_day,
    const char* last_day,
    const char* role,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone_list != nullptr, "out_milestone_list must not be null");
    *out_milestone_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto first_day_value = text(first_day, "first_day", 10, 10);
    const auto last_day_value = text(last_day, "last_day", 10, 10);
    const auto role_value = optional_text(role, "role", 1, SIZE_MAX);
    auto* out = make<holder_milestone_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_milestones_by_day(
            *context,
            project_id_value,
            first_day_value,
            last_day_value,
            role_value
        )
    );
    *out_milestone_list = out;
  });
}

int holder_list_milestones_by_instant(
    holder_context* context,
    const char* project_id,
    int64_t first_instant,
    int64_t last_instant,
    const char* role,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_milestone_list != nullptr, "out_milestone_list must not be null");
    *out_milestone_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto first_instant_value = first_instant;
    const auto last_instant_value = last_instant;
    const auto role_value = optional_text(role, "role", 1, SIZE_MAX);
    auto* out = make<holder_milestone_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_milestones_by_instant(
            *context,
            project_id_value,
            first_instant_value,
            last_instant_value,
            role_value
        )
    );
    *out_milestone_list = out;
  });
}

int holder_get_calendar(
    holder_context* context,
    const char* project_id,
    const char* first_day,
    const char* last_day,
    const char* time_zone,
    const bool* include_cards,
    holder_arena* arena,
    const holder_calendar** out_calendar,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_calendar != nullptr, "out_calendar must not be null");
    *out_calendar = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto first_day_value = text(first_day, "first_day", 10, 10);
    const auto last_day_value = text(last_day, "last_day", 10, 10);
    const auto time_zone_value = optional_text(time_zone, "time_zone", 1, SIZE_MAX);
    const auto include_cards_value = (include_cards ? *include_cards : bool{true});
    auto* out = make<holder_calendar>(arena);
    *out = to_c(
        arena,
        contract::get_calendar(
            *context,
            project_id_value,
            first_day_value,
            last_day_value,
            time_zone_value,
            include_cards_value
        )
    );
    *out_calendar = out;
  });
}

int holder_import_asset_file(
    holder_context* context,
    const holder_asset_import_request* request,
    holder_arena* arena,
    const holder_asset_import** out_asset_import,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_asset_import != nullptr, "out_asset_import must not be null");
    *out_asset_import = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_asset_import>(arena);
    *out = to_c(arena, contract::import_asset_file(*context, request_value));
    *out_asset_import = out;
  });
}

int holder_retrieve_asset_file(
    holder_context* context,
    const char* resource_id,
    const char* asset_id,
    const char* placement_id,
    const char* destination_path,
    holder_arena* arena,
    const holder_asset_file** out_asset_file,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_asset_file != nullptr, "out_asset_file must not be null");
    *out_asset_file = nullptr;
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    const auto asset_id_value = text(asset_id, "asset_id", 1, SIZE_MAX);
    const auto placement_id_value = optional_text(placement_id, "placement_id", 1, SIZE_MAX);
    const auto destination_path_value = text(destination_path, "destination_path", 1, SIZE_MAX);
    auto* out = make<holder_asset_file>(arena);
    *out = to_c(
        arena,
        contract::retrieve_asset_file(
            *context,
            resource_id_value,
            asset_id_value,
            placement_id_value,
            destination_path_value
        )
    );
    *out_asset_file = out;
  });
}

int holder_list_resources(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource_list != nullptr, "out_resource_list must not be null");
    *out_resource_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_resource_list>(arena);
    *out = to_c_list(arena, contract::list_resources(*context, project_id_value));
    *out_resource_list = out;
  });
}

int holder_get_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource != nullptr, "out_resource must not be null");
    *out_resource = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_resource>(arena);
    *out = to_c(arena, contract::get_resource(*context, project_id_value, resource_id_value));
    *out_resource = out;
  });
}

int holder_create_resource(
    holder_context* context,
    const char* project_id,
    const holder_new_resource* resource,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource != nullptr, "out_resource must not be null");
    *out_resource = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(resource != nullptr, "resource must not be null");
    const auto resource_value = from_c(*resource);
    auto* out = make<holder_resource>(arena);
    *out = to_c(arena, contract::create_resource(*context, project_id_value, resource_value));
    *out_resource = out;
  });
}

int holder_update_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const holder_resource_update* update,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource != nullptr, "out_resource must not be null");
    *out_resource = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    require(update != nullptr, "update must not be null");
    const auto update_value = from_c(*update);
    auto* out = make<holder_resource>(arena);
    *out = to_c(
        arena,
        contract::update_resource(*context, project_id_value, resource_id_value, update_value)
    );
    *out_resource = out;
  });
}

int holder_delete_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource != nullptr, "out_resource must not be null");
    *out_resource = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_resource>(arena);
    *out = to_c(arena, contract::delete_resource(*context, project_id_value, resource_id_value));
    *out_resource = out;
  });
}

int holder_list_resource_backlinks(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_list != nullptr, "out_link_list must not be null");
    *out_link_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    const auto include_deleted_value = include_deleted;
    auto* out = make<holder_link_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_resource_backlinks(
            *context,
            project_id_value,
            resource_id_value,
            include_deleted_value
        )
    );
    *out_link_list = out;
  });
}

int holder_list_card_resources(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource_list != nullptr, "out_resource_list must not be null");
    *out_resource_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_resource_list>(arena);
    *out =
        to_c_list(arena, contract::list_card_resources(*context, project_id_value, card_id_value));
    *out_resource_list = out;
  });
}

int holder_attach_card_resource(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource_list != nullptr, "out_resource_list must not be null");
    *out_resource_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_resource_list>(arena);
    *out = to_c_list(
        arena,
        contract::attach_card_resource(*context, project_id_value, card_id_value, resource_id_value)
    );
    *out_resource_list = out;
  });
}

int holder_detach_card_resource(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource_list != nullptr, "out_resource_list must not be null");
    *out_resource_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_resource_list>(arena);
    *out = to_c_list(
        arena,
        contract::detach_card_resource(*context, project_id_value, card_id_value, resource_id_value)
    );
    *out_resource_list = out;
  });
}

int holder_create_translation(
    holder_context* context,
    const char* project_id,
    const holder_new_translation* translation,
    holder_arena* arena,
    const holder_translation** out_translation,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_translation != nullptr, "out_translation must not be null");
    *out_translation = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(translation != nullptr, "translation must not be null");
    const auto translation_value = from_c(*translation);
    auto* out = make<holder_translation>(arena);
    *out = to_c(arena, contract::create_translation(*context, project_id_value, translation_value));
    *out_translation = out;
  });
}

int holder_get_translation(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_translation** out_translation,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_translation != nullptr, "out_translation must not be null");
    *out_translation = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_translation>(arena);
    *out = to_c(arena, contract::get_translation(*context, project_id_value, resource_id_value));
    *out_translation = out;
  });
}

int holder_list_extraction_translations(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    const char* target_language,
    holder_arena* arena,
    const holder_translation_reference_list** out_translation_reference_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_translation_reference_list != nullptr,
        "out_translation_reference_list must not be null"
    );
    *out_translation_reference_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto extraction_id_value = text(extraction_id, "extraction_id", 4, SIZE_MAX);
    const auto target_language_value = text(target_language, "target_language", 1, SIZE_MAX);
    auto* out = make<holder_translation_reference_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_extraction_translations(
            *context,
            project_id_value,
            extraction_id_value,
            target_language_value
        )
    );
    *out_translation_reference_list = out;
  });
}

int holder_save_automatic_extraction(
    holder_context* context,
    const char* project_id,
    const holder_automatic_extraction* request,
    holder_arena* arena,
    const holder_extraction_save_result** out_extraction_save_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_extraction_save_result != nullptr, "out_extraction_save_result must not be null");
    *out_extraction_save_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_extraction_save_result>(arena);
    *out =
        to_c(arena, contract::save_automatic_extraction(*context, project_id_value, request_value));
    *out_extraction_save_result = out;
  });
}

int holder_get_deferred_pdf_ocr(
    holder_context* context,
    const char* project_id,
    const holder_extraction_source* source,
    holder_arena* arena,
    const holder_deferred_pdf_ocr** out_deferred_pdf_ocr,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_deferred_pdf_ocr != nullptr, "out_deferred_pdf_ocr must not be null");
    *out_deferred_pdf_ocr = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(source != nullptr, "source must not be null");
    const auto source_value = from_c(*source);
    auto* out = make<holder_deferred_pdf_ocr>(arena);
    *out = to_c(arena, contract::get_deferred_pdf_ocr(*context, project_id_value, source_value));
    *out_deferred_pdf_ocr = out;
  });
}

int holder_pin_extraction(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    holder_arena* arena,
    const holder_pinned_extraction** out_pinned_extraction,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_pinned_extraction != nullptr, "out_pinned_extraction must not be null");
    *out_pinned_extraction = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto extraction_id_value = text(extraction_id, "extraction_id", 4, SIZE_MAX);
    auto* out = make<holder_pinned_extraction>(arena);
    *out = to_c(arena, contract::pin_extraction(*context, project_id_value, extraction_id_value));
    *out_pinned_extraction = out;
  });
}

int holder_pending_automatic_translation(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    const char* target_language,
    holder_arena* arena,
    const holder_automatic_translation_source** out_automatic_translation_source,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_automatic_translation_source != nullptr,
        "out_automatic_translation_source must not be null"
    );
    *out_automatic_translation_source = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto extraction_id_value = text(extraction_id, "extraction_id", 4, SIZE_MAX);
    const auto target_language_value = text(target_language, "target_language", 1, SIZE_MAX);
    auto* out = make<holder_automatic_translation_source>(arena);
    *out = to_c(
        arena,
        contract::pending_automatic_translation(
            *context,
            project_id_value,
            extraction_id_value,
            target_language_value
        )
    );
    *out_automatic_translation_source = out;
  });
}

int holder_save_automatic_translation(
    holder_context* context,
    const char* project_id,
    const holder_new_translation* translation,
    holder_arena* arena,
    const holder_automatic_translation_save** out_automatic_translation_save,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_automatic_translation_save != nullptr,
        "out_automatic_translation_save must not be null"
    );
    *out_automatic_translation_save = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(translation != nullptr, "translation must not be null");
    const auto translation_value = from_c(*translation);
    auto* out = make<holder_automatic_translation_save>(arena);
    *out = to_c(
        arena,
        contract::save_automatic_translation(*context, project_id_value, translation_value)
    );
    *out_automatic_translation_save = out;
  });
}

int holder_list_card_attachments(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_attachment_summary_list** out_attachment_summary_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_attachment_summary_list != nullptr, "out_attachment_summary_list must not be null");
    *out_attachment_summary_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    auto* out = make<holder_attachment_summary_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_card_attachments(*context, project_id_value, card_id_value)
    );
    *out_attachment_summary_list = out;
  });
}

int holder_list_asset_translations(
    holder_context* context,
    const char* project_id,
    const holder_extraction_source* source,
    holder_arena* arena,
    const holder_translation_reference_list** out_translation_reference_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_translation_reference_list != nullptr,
        "out_translation_reference_list must not be null"
    );
    *out_translation_reference_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(source != nullptr, "source must not be null");
    const auto source_value = from_c(*source);
    auto* out = make<holder_translation_reference_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_asset_translations(*context, project_id_value, source_value)
    );
    *out_translation_reference_list = out;
  });
}

int holder_list_asset_extractions(
    holder_context* context,
    const char* project_id,
    const char* asset_id,
    holder_arena* arena,
    const holder_extraction_list** out_extraction_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_extraction_list != nullptr, "out_extraction_list must not be null");
    *out_extraction_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto asset_id_value = text(asset_id, "asset_id", 1, SIZE_MAX);
    auto* out = make<holder_extraction_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_asset_extractions(*context, project_id_value, asset_id_value)
    );
    *out_extraction_list = out;
  });
}

int holder_get_extraction_ocr(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_ocr_provenance** out_ocr_provenance,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_ocr_provenance != nullptr, "out_ocr_provenance must not be null");
    *out_ocr_provenance = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    auto* out = make<holder_ocr_provenance>(arena);
    *out = to_c(arena, contract::get_extraction_ocr(*context, project_id_value, resource_id_value));
    *out_ocr_provenance = out;
  });
}

int holder_ensure_home_project(
    holder_context* context,
    holder_arena* arena,
    const holder_home_project** out_home_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_project != nullptr, "out_home_project must not be null");
    *out_home_project = nullptr;
    auto* out = make<holder_home_project>(arena);
    *out = to_c(arena, contract::ensure_home_project(*context));
    *out_home_project = out;
  });
}

int holder_import_project(
    holder_context* context,
    const char* project_root,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_root_value = text(project_root, "project_root", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::import_project(*context, project_root_value));
    *out_project = out;
  });
}

int holder_list_projects(
    holder_context* context,
    const char* name,
    const int64_t* updated_after,
    const int64_t* updated_before,
    holder_list_projects_order order,
    const int32_t* limit,
    int32_t offset,
    bool include_card_counts,
    holder_arena* arena,
    const holder_project_list_item_list** out_project_list_item_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_list_item_list != nullptr, "out_project_list_item_list must not be null");
    *out_project_list_item_list = nullptr;
    const auto name_value = optional_text(name, "name", 1, SIZE_MAX);
    const auto updated_after_value =
        (updated_after ? std::optional<long long>(*updated_after) : std::nullopt);
    const auto updated_before_value =
        (updated_before ? std::optional<long long>(*updated_before) : std::nullopt);
    std::optional<contract::ListProjectsOrder> order_value;
    switch (order) {
    case HOLDER_LIST_PROJECTS_ORDER_NONE:
      break;
    case HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_DESC:
      order_value = contract::ListProjectsOrder::UpdatedAtDesc;
      break;
    case HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_ASC:
      order_value = contract::ListProjectsOrder::UpdatedAtAsc;
      break;
    case HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_DESC:
      order_value = contract::ListProjectsOrder::CreatedAtDesc;
      break;
    case HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_ASC:
      order_value = contract::ListProjectsOrder::CreatedAtAsc;
      break;
    case HOLDER_LIST_PROJECTS_ORDER_NAME_DESC:
      order_value = contract::ListProjectsOrder::NameDesc;
      break;
    case HOLDER_LIST_PROJECTS_ORDER_NAME_ASC:
      order_value = contract::ListProjectsOrder::NameAsc;
      break;
    default:
      throw ArgumentError("order is not a holder_list_projects_order value");
    }
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    const auto include_card_counts_value = include_card_counts;
    auto* out = make<holder_project_list_item_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_projects(
            *context,
            name_value,
            updated_after_value,
            updated_before_value,
            order_value,
            limit_value,
            offset_value,
            include_card_counts_value
        )
    );
    *out_project_list_item_list = out;
  });
}

int holder_list_project_activity(
    holder_context* context,
    holder_arena* arena,
    const holder_project_card_activity_list** out_project_card_activity_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_card_activity_list != nullptr,
        "out_project_card_activity_list must not be null"
    );
    *out_project_card_activity_list = nullptr;
    auto* out = make<holder_project_card_activity_list>(arena);
    *out = to_c_list(arena, contract::list_project_activity(*context));
    *out_project_card_activity_list = out;
  });
}

int holder_list_missing_projects(
    holder_context* context,
    bool removed,
    holder_arena* arena,
    const holder_missing_project_list** out_missing_project_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_missing_project_list != nullptr, "out_missing_project_list must not be null");
    *out_missing_project_list = nullptr;
    const auto removed_value = removed;
    auto* out = make<holder_missing_project_list>(arena);
    *out = to_c_list(arena, contract::list_missing_projects(*context, removed_value));
    *out_missing_project_list = out;
  });
}

int holder_open_missing_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::open_missing_project(*context, project_id_value));
    *out_project = out;
  });
}

int holder_remove_missing_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_missing_project** out_missing_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_missing_project != nullptr, "out_missing_project must not be null");
    *out_missing_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_missing_project>(arena);
    *out = to_c(arena, contract::remove_missing_project(*context, project_id_value));
    *out_missing_project = out;
  });
}

int holder_use_project_as_home(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::use_project_as_home(*context, project_id_value));
    *out_project = out;
  });
}

int holder_get_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::get_project(*context, project_id_value));
    *out_project = out;
  });
}

int holder_create_project(
    holder_context* context,
    const holder_new_project* project,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    require(project != nullptr, "project must not be null");
    const auto project_value = from_c(*project);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::create_project(*context, project_value));
    *out_project = out;
  });
}

int holder_update_project(
    holder_context* context,
    const char* project_id,
    const holder_project_update* update,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(update != nullptr, "update must not be null");
    const auto update_value = from_c(*update);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::update_project(*context, project_id_value, update_value));
    *out_project = out;
  });
}

int holder_get_project_settings(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_settings** out_project_settings,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_settings != nullptr, "out_project_settings must not be null");
    *out_project_settings = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project_settings>(arena);
    *out = to_c(arena, contract::get_project_settings(*context, project_id_value));
    *out_project_settings = out;
  });
}

int holder_update_project_settings(
    holder_context* context,
    const char* project_id,
    const holder_project_settings_update* update,
    holder_arena* arena,
    const holder_project_settings** out_project_settings,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_settings != nullptr, "out_project_settings must not be null");
    *out_project_settings = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(update != nullptr, "update must not be null");
    const auto update_value = from_c(*update);
    auto* out = make<holder_project_settings>(arena);
    *out = to_c(arena, contract::update_project_settings(*context, project_id_value, update_value));
    *out_project_settings = out;
  });
}

int holder_delete_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::delete_project(*context, project_id_value));
    *out_project = out;
  });
}

int holder_record_project_device(
    holder_context* context,
    const char* project_id,
    const holder_project_device* device,
    holder_arena* arena,
    const holder_project_device** out_project_device,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_device != nullptr, "out_project_device must not be null");
    *out_project_device = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(device != nullptr, "device must not be null");
    const auto device_value = from_c(*device);
    auto* out = make<holder_project_device>(arena);
    *out = to_c(arena, contract::record_project_device(*context, project_id_value, device_value));
    *out_project_device = out;
  });
}

int holder_list_project_devices(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_device_list** out_project_device_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_device_list != nullptr, "out_project_device_list must not be null");
    *out_project_device_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project_device_list>(arena);
    *out = to_c_list(arena, contract::list_project_devices(*context, project_id_value));
    *out_project_device_list = out;
  });
}

int holder_remove_project_device(
    holder_context* context,
    const char* project_id,
    int64_t deploy_key_id,
    holder_error** out_error
) {
  return run_guarded(out_error, [&] {
    require(context != nullptr, "context must not be null");
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto deploy_key_id_value = in_range<long long>(
        deploy_key_id,
        "deploy_key_id",
        1,
        std::numeric_limits<long long>::max()
    );
    contract::remove_project_device(*context, project_id_value, deploy_key_id_value);
  });
}

int holder_check_project_encryption(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_encryption_check** out_project_encryption_check,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_encryption_check != nullptr,
        "out_project_encryption_check must not be null"
    );
    *out_project_encryption_check = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_project_encryption_check>(arena);
    *out = to_c(arena, contract::check_project_encryption(*context, project_id_value));
    *out_project_encryption_check = out;
  });
}

int holder_repair_project_hierarchy(
    holder_context* context,
    const char* project_id,
    const holder_hierarchy_repair_request* request,
    holder_arena* arena,
    const holder_hierarchy_repair** out_hierarchy_repair,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_hierarchy_repair != nullptr, "out_hierarchy_repair must not be null");
    *out_hierarchy_repair = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_hierarchy_repair>(arena);
    *out =
        to_c(arena, contract::repair_project_hierarchy(*context, project_id_value, request_value));
    *out_hierarchy_repair = out;
  });
}

int holder_rebuild_project(
    holder_context* context,
    const holder_rebuild_request* request,
    holder_arena* arena,
    const holder_rebuild_result** out_rebuild_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_rebuild_result != nullptr, "out_rebuild_result must not be null");
    *out_rebuild_result = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_rebuild_result>(arena);
    *out = to_c(arena, contract::rebuild_project(*context, request_value));
    *out_rebuild_result = out;
  });
}

int holder_reindex_search(
    holder_context* context,
    holder_arena* arena,
    const holder_reindex_result** out_reindex_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_reindex_result != nullptr, "out_reindex_result must not be null");
    *out_reindex_result = nullptr;
    auto* out = make<holder_reindex_result>(arena);
    *out = to_c(arena, contract::reindex_search(*context));
    *out_reindex_result = out;
  });
}

int holder_read_recovery_snapshot(
    holder_context* context,
    const char* project_id,
    const char* cursor,
    const int32_t* limit,
    holder_arena* arena,
    const holder_recovery_snapshot_page** out_recovery_snapshot_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_recovery_snapshot_page != nullptr, "out_recovery_snapshot_page must not be null");
    *out_recovery_snapshot_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto cursor_value = optional_text(cursor, "cursor", 0, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 500) : std::int32_t{500});
    auto* out = make<holder_recovery_snapshot_page>(arena);
    *out = to_c(
        arena,
        contract::read_recovery_snapshot(*context, project_id_value, cursor_value, limit_value)
    );
    *out_recovery_snapshot_page = out;
  });
}

int holder_restore_recovery_snapshot(
    holder_context* context,
    const holder_recovery_snapshot_restore* request,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_project>(arena);
    *out = to_c(arena, contract::restore_recovery_snapshot(*context, request_value));
    *out_project = out;
  });
}

int holder_restore_backup(
    holder_context* context,
    const holder_backup_restore* request,
    holder_arena* arena,
    const holder_restored_backup** out_restored_backup,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_restored_backup != nullptr, "out_restored_backup must not be null");
    *out_restored_backup = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_restored_backup>(arena);
    *out = to_c(arena, contract::restore_backup(*context, request_value));
    *out_restored_backup = out;
  });
}

int holder_restore_recovery_bundle(
    holder_context* context,
    const holder_recovery_snapshot_restore* request,
    const char* asset_directory,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    const auto asset_directory_value = text(asset_directory, "asset_directory", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(
        arena,
        contract::restore_recovery_bundle(*context, request_value, asset_directory_value)
    );
    *out_project = out;
  });
}

int holder_restore_recovery_snapshot_file(
    holder_context* context,
    const char* snapshot_path,
    const char* project_name,
    const char* asset_directory,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project != nullptr, "out_project must not be null");
    *out_project = nullptr;
    const auto snapshot_path_value = text(snapshot_path, "snapshot_path", 1, SIZE_MAX);
    const auto project_name_value = text(project_name, "project_name", 1, SIZE_MAX);
    const auto asset_directory_value =
        optional_text(asset_directory, "asset_directory", 1, SIZE_MAX);
    auto* out = make<holder_project>(arena);
    *out = to_c(
        arena,
        contract::restore_recovery_snapshot_file(
            *context,
            snapshot_path_value,
            project_name_value,
            asset_directory_value
        )
    );
    *out_project = out;
  });
}

int holder_generate_password(
    holder_arena* arena,
    const holder_generated_password** out_generated_password,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_generated_password != nullptr, "out_generated_password must not be null");
    *out_generated_password = nullptr;
    auto* out = make<holder_generated_password>(arena);
    *out = to_c(arena, contract::generate_password());
    *out_generated_password = out;
  });
}

int holder_export_project_recovery_token(
    holder_context* context,
    const char* project_id,
    const holder_recovery_token_export_request* request,
    holder_arena* arena,
    const holder_project_recovery_token_export_result** out_project_recovery_token_export_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_recovery_token_export_result != nullptr,
        "out_project_recovery_token_export_result must not be null"
    );
    *out_project_recovery_token_export_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_project_recovery_token_export_result>(arena);
    *out = to_c(
        arena,
        contract::export_project_recovery_token(*context, project_id_value, request_value)
    );
    *out_project_recovery_token_export_result = out;
  });
}

int holder_import_project_recovery_token(
    holder_context* context,
    const char* project_id,
    const holder_recovery_token_import_request* request,
    holder_arena* arena,
    const holder_project_recovery_token_import_result** out_project_recovery_token_import_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_project_recovery_token_import_result != nullptr,
        "out_project_recovery_token_import_result must not be null"
    );
    *out_project_recovery_token_import_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_project_recovery_token_import_result>(arena);
    *out = to_c(
        arena,
        contract::import_project_recovery_token(*context, project_id_value, request_value)
    );
    *out_project_recovery_token_import_result = out;
  });
}

int holder_import_recovery_token_global(
    holder_context* context,
    const holder_recovery_token_import_request* request,
    holder_arena* arena,
    const holder_recovery_token_global_import_result** out_recovery_token_global_import_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_recovery_token_global_import_result != nullptr,
        "out_recovery_token_global_import_result must not be null"
    );
    *out_recovery_token_global_import_result = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_recovery_token_global_import_result>(arena);
    *out = to_c(arena, contract::import_recovery_token_global(*context, request_value));
    *out_recovery_token_global_import_result = out;
  });
}

int holder_read_holder_message(
    holder_context* context,
    const holder_holder_message_read* request,
    holder_arena* arena,
    const holder_holder_message_summary** out_holder_message_summary,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_holder_message_summary != nullptr, "out_holder_message_summary must not be null");
    *out_holder_message_summary = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_holder_message_summary>(arena);
    *out = to_c(arena, contract::read_holder_message(*context, request_value));
    *out_holder_message_summary = out;
  });
}

int holder_write_device_request_message(
    holder_context* context,
    const holder_device_request_message_request* request,
    holder_arena* arena,
    const holder_holder_message_file** out_holder_message_file,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_holder_message_file != nullptr, "out_holder_message_file must not be null");
    *out_holder_message_file = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_holder_message_file>(arena);
    *out = to_c(arena, contract::write_device_request_message(*context, request_value));
    *out_holder_message_file = out;
  });
}

int holder_read_device_request_text(
    const holder_device_request_text* request,
    holder_arena* arena,
    const holder_device_request_reading** out_device_request_reading,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_device_request_reading != nullptr, "out_device_request_reading must not be null");
    *out_device_request_reading = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_device_request_reading>(arena);
    *out = to_c(arena, contract::read_device_request_text(request_value));
    *out_device_request_reading = out;
  });
}

int holder_write_device_request_issue(
    const holder_device_request* request,
    holder_arena* arena,
    const holder_device_request_issue_text** out_device_request_issue_text,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(
        out_device_request_issue_text != nullptr,
        "out_device_request_issue_text must not be null"
    );
    *out_device_request_issue_text = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_device_request_issue_text>(arena);
    *out = to_c(arena, contract::write_device_request_issue(request_value));
    *out_device_request_issue_text = out;
  });
}

int holder_check_device_request(
    const holder_device_request_check* check,
    holder_arena* arena,
    const holder_device_request_verdict** out_device_request_verdict,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_device_request_verdict != nullptr, "out_device_request_verdict must not be null");
    *out_device_request_verdict = nullptr;
    require(check != nullptr, "check must not be null");
    const auto check_value = from_c(*check);
    auto* out = make<holder_device_request_verdict>(arena);
    *out = to_c(arena, contract::check_device_request(check_value));
    *out_device_request_verdict = out;
  });
}

int holder_read_push_permission(
    const char* permission,
    holder_arena* arena,
    const holder_push_permission** out_push_permission,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_push_permission != nullptr, "out_push_permission must not be null");
    *out_push_permission = nullptr;
    const auto permission_value = text(permission, "permission", 0, SIZE_MAX);
    auto* out = make<holder_push_permission>(arena);
    *out = to_c(arena, contract::read_push_permission(permission_value));
    *out_push_permission = out;
  });
}

int holder_describe_device_key(
    const holder_device_key_description_request* request,
    holder_arena* arena,
    const holder_device_key_description** out_device_key_description,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_device_key_description != nullptr, "out_device_key_description must not be null");
    *out_device_key_description = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_device_key_description>(arena);
    *out = to_c(arena, contract::describe_device_key(request_value));
    *out_device_key_description = out;
  });
}

int holder_read_device_key_owners(
    const holder_repository_device_keys* request,
    holder_arena* arena,
    const holder_device_key_owner_list** out_device_key_owner_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_device_key_owner_list != nullptr, "out_device_key_owner_list must not be null");
    *out_device_key_owner_list = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_device_key_owner_list>(arena);
    *out = to_c_list(arena, contract::read_device_key_owners(request_value));
    *out_device_key_owner_list = out;
  });
}

int holder_find_leftover_device_keys(
    const holder_leftover_device_key_search* request,
    holder_arena* arena,
    const holder_device_key_owner_list** out_device_key_owner_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(out_device_key_owner_list != nullptr, "out_device_key_owner_list must not be null");
    *out_device_key_owner_list = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_device_key_owner_list>(arena);
    *out = to_c_list(arena, contract::find_leftover_device_keys(request_value));
    *out_device_key_owner_list = out;
  });
}

int holder_get_project_sync_state(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_sync_state** out_sync_state,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_sync_state != nullptr, "out_sync_state must not be null");
    *out_sync_state = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_sync_state>(arena);
    *out = to_c(arena, contract::get_project_sync_state(*context, project_id_value));
    *out_sync_state = out;
  });
}

int holder_compare_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    holder_arena* arena,
    const holder_conflict_comparison** out_conflict_comparison,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_conflict_comparison != nullptr, "out_conflict_comparison must not be null");
    *out_conflict_comparison = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto copy_id_value = text(copy_id, "copy_id", 1, SIZE_MAX);
    auto* out = make<holder_conflict_comparison>(arena);
    *out = to_c(arena, contract::compare_conflict_copy(*context, project_id_value, copy_id_value));
    *out_conflict_comparison = out;
  });
}

int holder_resolve_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_conflict_resolution* resolution,
    holder_arena* arena,
    const holder_conflict_resolution_result** out_conflict_resolution_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_conflict_resolution_result != nullptr,
        "out_conflict_resolution_result must not be null"
    );
    *out_conflict_resolution_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto copy_id_value = text(copy_id, "copy_id", 1, SIZE_MAX);
    require(resolution != nullptr, "resolution must not be null");
    const auto resolution_value = from_c(*resolution);
    auto* out = make<holder_conflict_resolution_result>(arena);
    *out = to_c(
        arena,
        contract::resolve_conflict_copy(*context, project_id_value, copy_id_value, resolution_value)
    );
    *out_conflict_resolution_result = out;
  });
}

int holder_separate_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_separate_conflict_copy_request* request,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card != nullptr, "out_card must not be null");
    *out_card = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto copy_id_value = text(copy_id, "copy_id", 1, SIZE_MAX);
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_card>(arena);
    *out = to_c(
        arena,
        contract::separate_conflict_copy(*context, project_id_value, copy_id_value, request_value)
    );
    *out_card = out;
  });
}

int holder_trash_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_trash_conflict_copy_request* confirmation,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_metadata != nullptr, "out_card_metadata must not be null");
    *out_card_metadata = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto copy_id_value = text(copy_id, "copy_id", 1, SIZE_MAX);
    require(confirmation != nullptr, "confirmation must not be null");
    const auto confirmation_value = from_c(*confirmation);
    auto* out = make<holder_card_metadata>(arena);
    *out = to_c(
        arena,
        contract::trash_conflict_copy(*context, project_id_value, copy_id_value, confirmation_value)
    );
    *out_card_metadata = out;
  });
}

int holder_pull_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_sync_result != nullptr, "out_sync_result must not be null");
    *out_sync_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_sync_result>(arena);
    *out = to_c(arena, contract::pull_project(*context, project_id_value));
    *out_sync_result = out;
  });
}

int holder_push_project(
    holder_context* context,
    const char* project_id,
    const holder_push_options* options,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_sync_result != nullptr, "out_sync_result must not be null");
    *out_sync_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(options != nullptr, "options must not be null");
    const auto options_value = from_c(*options);
    auto* out = make<holder_sync_result>(arena);
    *out = to_c(arena, contract::push_project(*context, project_id_value, options_value));
    *out_sync_result = out;
  });
}

int holder_sync_project(
    holder_context* context,
    const char* project_id,
    const holder_push_options* options,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_sync_result != nullptr, "out_sync_result must not be null");
    *out_sync_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(options != nullptr, "options must not be null");
    const auto options_value = from_c(*options);
    auto* out = make<holder_sync_result>(arena);
    *out = to_c(arena, contract::sync_project(*context, project_id_value, options_value));
    *out_sync_result = out;
  });
}

int holder_sync_project_if_due(
    holder_context* context,
    const char* project_id,
    int32_t push_interval_seconds,
    int32_t pull_interval_seconds,
    holder_arena* arena,
    const holder_due_sync_result** out_due_sync_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_due_sync_result != nullptr, "out_due_sync_result must not be null");
    *out_due_sync_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto push_interval_seconds_value = in_range<std::int32_t>(
        push_interval_seconds,
        "push_interval_seconds",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    const auto pull_interval_seconds_value = in_range<std::int32_t>(
        pull_interval_seconds,
        "pull_interval_seconds",
        0,
        std::numeric_limits<std::int32_t>::max()
    );
    auto* out = make<holder_due_sync_result>(arena);
    *out = to_c(
        arena,
        contract::sync_project_if_due(
            *context,
            project_id_value,
            push_interval_seconds_value,
            pull_interval_seconds_value
        )
    );
    *out_due_sync_result = out;
  });
}

int holder_clear_git_locks(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_cleared_git_locks** out_cleared_git_locks,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_cleared_git_locks != nullptr, "out_cleared_git_locks must not be null");
    *out_cleared_git_locks = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_cleared_git_locks>(arena);
    *out = to_c(arena, contract::clear_git_locks(*context, project_id_value));
    *out_cleared_git_locks = out;
  });
}

int holder_test_project_remote(
    holder_context* context,
    const char* project_id,
    const holder_remote_test* remote,
    holder_arena* arena,
    const holder_remote_test_result** out_remote_test_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_remote_test_result != nullptr, "out_remote_test_result must not be null");
    *out_remote_test_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(remote != nullptr, "remote must not be null");
    const auto remote_value = from_c(*remote);
    auto* out = make<holder_remote_test_result>(arena);
    *out = to_c(arena, contract::test_project_remote(*context, project_id_value, remote_value));
    *out_remote_test_result = out;
  });
}

int holder_list_project_history(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_list_project_history_kind kind,
    holder_arena* arena,
    const holder_project_history_page** out_project_history_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_project_history_page != nullptr, "out_project_history_page must not be null");
    *out_project_history_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 200) : std::int32_t{50});
    const auto cursor_value = optional_text(cursor, "cursor", 0, SIZE_MAX);
    std::optional<contract::ListProjectHistoryKind> kind_value;
    switch (kind) {
    case HOLDER_LIST_PROJECT_HISTORY_KIND_NONE:
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_CARD:
      kind_value = contract::ListProjectHistoryKind::Card;
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_RESOURCE:
      kind_value = contract::ListProjectHistoryKind::Resource;
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_LOCATION:
      kind_value = contract::ListProjectHistoryKind::Location;
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_AI_DATA:
      kind_value = contract::ListProjectHistoryKind::AiData;
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_PROJECT_SETTINGS:
      kind_value = contract::ListProjectHistoryKind::ProjectSettings;
      break;
    case HOLDER_LIST_PROJECT_HISTORY_KIND_UNKNOWN:
      kind_value = contract::ListProjectHistoryKind::Unknown;
      break;
    default:
      throw ArgumentError("kind is not a holder_list_project_history_kind value");
    }
    auto* out = make<holder_project_history_page>(arena);
    *out = to_c(
        arena,
        contract::list_project_history(
            *context,
            project_id_value,
            limit_value,
            cursor_value,
            kind_value
        )
    );
    *out_project_history_page = out;
  });
}

int holder_list_card_history(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_card_history_page** out_card_history_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_history_page != nullptr, "out_card_history_page must not be null");
    *out_card_history_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 200) : std::int32_t{50});
    const auto cursor_value = optional_text(cursor, "cursor", 0, SIZE_MAX);
    auto* out = make<holder_card_history_page>(arena);
    *out = to_c(
        arena,
        contract::list_card_history(
            *context,
            project_id_value,
            card_id_value,
            limit_value,
            cursor_value
        )
    );
    *out_card_history_page = out;
  });
}

int holder_compare_card_history(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* to_oid,
    const char* from_oid,
    holder_compare_card_history_mode mode,
    holder_arena* arena,
    const holder_card_history_comparison** out_card_history_comparison,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_history_comparison != nullptr, "out_card_history_comparison must not be null");
    *out_card_history_comparison = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto to_oid_value = text(to_oid, "to_oid", 8, 40);
    const auto from_oid_value = optional_text(from_oid, "from_oid", 8, 40);
    contract::CompareCardHistoryMode mode_value;
    switch (mode) {
    case HOLDER_COMPARE_CARD_HISTORY_MODE_DEFAULT:
      mode_value = contract::CompareCardHistoryMode::Since;
      break;
    case HOLDER_COMPARE_CARD_HISTORY_MODE_SINCE:
      mode_value = contract::CompareCardHistoryMode::Since;
      break;
    case HOLDER_COMPARE_CARD_HISTORY_MODE_CHANGE:
      mode_value = contract::CompareCardHistoryMode::Change;
      break;
    default:
      throw ArgumentError("mode is not a holder_compare_card_history_mode value");
    }
    auto* out = make<holder_card_history_comparison>(arena);
    *out = to_c(
        arena,
        contract::compare_card_history(
            *context,
            project_id_value,
            card_id_value,
            to_oid_value,
            from_oid_value,
            mode_value
        )
    );
    *out_card_history_comparison = out;
  });
}

int holder_get_card_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* oid,
    holder_arena* arena,
    const holder_card_history_snapshot** out_card_history_snapshot,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_history_snapshot != nullptr, "out_card_history_snapshot must not be null");
    *out_card_history_snapshot = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto oid_value = text(oid, "oid", 8, 40);
    auto* out = make<holder_card_history_snapshot>(arena);
    *out = to_c(
        arena,
        contract::get_card_history_snapshot(*context, project_id_value, card_id_value, oid_value)
    );
    *out_card_history_snapshot = out;
  });
}

int holder_restore_card_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* oid,
    holder_arena* arena,
    const holder_card_history_restore_result** out_card_history_restore_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_card_history_restore_result != nullptr,
        "out_card_history_restore_result must not be null"
    );
    *out_card_history_restore_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto card_id_value = text(card_id, "card_id", 1, SIZE_MAX);
    const auto oid_value = text(oid, "oid", 8, 40);
    auto* out = make<holder_card_history_restore_result>(arena);
    *out = to_c(
        arena,
        contract::restore_card_history_snapshot(
            *context,
            project_id_value,
            card_id_value,
            oid_value
        )
    );
    *out_card_history_restore_result = out;
  });
}

int holder_list_resource_history(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_resource_history_page** out_resource_history_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_resource_history_page != nullptr, "out_resource_history_page must not be null");
    *out_resource_history_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 200) : std::int32_t{50});
    const auto cursor_value = optional_text(cursor, "cursor", 0, SIZE_MAX);
    auto* out = make<holder_resource_history_page>(arena);
    *out = to_c(
        arena,
        contract::list_resource_history(
            *context,
            project_id_value,
            resource_id_value,
            limit_value,
            cursor_value
        )
    );
    *out_resource_history_page = out;
  });
}

int holder_get_resource_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const char* oid,
    holder_arena* arena,
    const holder_resource_history_snapshot** out_resource_history_snapshot,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_resource_history_snapshot != nullptr,
        "out_resource_history_snapshot must not be null"
    );
    *out_resource_history_snapshot = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    const auto oid_value = text(oid, "oid", 8, 40);
    auto* out = make<holder_resource_history_snapshot>(arena);
    *out = to_c(
        arena,
        contract::get_resource_history_snapshot(
            *context,
            project_id_value,
            resource_id_value,
            oid_value
        )
    );
    *out_resource_history_snapshot = out;
  });
}

int holder_restore_resource_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const char* oid,
    holder_arena* arena,
    const holder_resource_history_restore_result** out_resource_history_restore_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_resource_history_restore_result != nullptr,
        "out_resource_history_restore_result must not be null"
    );
    *out_resource_history_restore_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    const auto oid_value = text(oid, "oid", 8, 40);
    auto* out = make<holder_resource_history_restore_result>(arena);
    *out = to_c(
        arena,
        contract::restore_resource_history_snapshot(
            *context,
            project_id_value,
            resource_id_value,
            oid_value
        )
    );
    *out_resource_history_restore_result = out;
  });
}

int holder_get_my_identity(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_my_identity** out_my_identity,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_my_identity != nullptr, "out_my_identity must not be null");
    *out_my_identity = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_my_identity>(arena);
    *out = to_c(arena, contract::get_my_identity(*context, project_id_value));
    *out_my_identity = out;
  });
}

int holder_set_my_identity(
    holder_context* context,
    const char* project_id,
    const holder_my_identity_choice* choice,
    holder_arena* arena,
    const holder_my_identity** out_my_identity,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_my_identity != nullptr, "out_my_identity must not be null");
    *out_my_identity = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(choice != nullptr, "choice must not be null");
    const auto choice_value = from_c(*choice);
    auto* out = make<holder_my_identity>(arena);
    *out = to_c(arena, contract::set_my_identity(*context, project_id_value, choice_value));
    *out_my_identity = out;
  });
}

int holder_get_my_commit_author(
    holder_context* context,
    const char* project_id,
    holder_get_my_commit_author_preview preview,
    holder_arena* arena,
    const holder_my_commit_author** out_my_commit_author,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_my_commit_author != nullptr, "out_my_commit_author must not be null");
    *out_my_commit_author = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    contract::GetMyCommitAuthorPreview preview_value;
    switch (preview) {
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_DEFAULT:
      preview_value = contract::GetMyCommitAuthorPreview::Current;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_CURRENT:
      preview_value = contract::GetMyCommitAuthorPreview::Current;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_AUTOMATIC:
      preview_value = contract::GetMyCommitAuthorPreview::Automatic;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_ANONYMOUS:
      preview_value = contract::GetMyCommitAuthorPreview::Anonymous;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_GIT:
      preview_value = contract::GetMyCommitAuthorPreview::Git;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_GITHUB:
      preview_value = contract::GetMyCommitAuthorPreview::Github;
      break;
    case HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_PSEUDONYM:
      preview_value = contract::GetMyCommitAuthorPreview::Pseudonym;
      break;
    default:
      throw ArgumentError("preview is not a holder_get_my_commit_author_preview value");
    }
    auto* out = make<holder_my_commit_author>(arena);
    *out = to_c(arena, contract::get_my_commit_author(*context, project_id_value, preview_value));
    *out_my_commit_author = out;
  });
}

int holder_set_my_commit_author(
    holder_context* context,
    const char* project_id,
    const holder_my_commit_author_choice* choice,
    holder_arena* arena,
    const holder_my_commit_author** out_my_commit_author,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_my_commit_author != nullptr, "out_my_commit_author must not be null");
    *out_my_commit_author = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(choice != nullptr, "choice must not be null");
    const auto choice_value = from_c(*choice);
    auto* out = make<holder_my_commit_author>(arena);
    *out = to_c(arena, contract::set_my_commit_author(*context, project_id_value, choice_value));
    *out_my_commit_author = out;
  });
}

int holder_create_identity(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_identity != nullptr, "out_identity must not be null");
    *out_identity = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    auto* out = make<holder_identity>(arena);
    *out = to_c(arena, contract::create_identity(*context, project_id_value));
    *out_identity = out;
  });
}

int holder_list_identities(
    holder_context* context,
    const char* project_id,
    const char* name,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_identity_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto name_value = optional_text(name, "name", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_identity_page>(arena);
    *out = to_c(
        arena,
        contract::list_identities(*context, project_id_value, name_value, limit_value, cursor_value)
    );
    *out_page = out;
  });
}

int holder_search_identities(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_identity_search_hit_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, 256);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 100) : std::int32_t{20});
    const auto cursor_value = optional_text(cursor, "cursor", 1, 8192);
    auto* out = make<holder_identity_search_hit_page>(arena);
    *out = to_c(
        arena,
        contract::search_identities(*context, project_id_value, q_value, limit_value, cursor_value)
    );
    *out_page = out;
  });
}

int holder_get_identity_briefing(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const char* since,
    const char* as_of,
    const char* until,
    const char* viewer_id,
    const int32_t* limit,
    holder_arena* arena,
    const holder_identity_briefing** out_identity_briefing,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_identity_briefing != nullptr, "out_identity_briefing must not be null");
    *out_identity_briefing = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    const auto since_value = text(since, "since", 20, 25);
    const auto as_of_value = text(as_of, "as_of", 20, 25);
    const auto until_value = text(until, "until", 20, 25);
    const auto viewer_id_value = optional_text(viewer_id, "viewer_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 20) : std::int32_t{5});
    auto* out = make<holder_identity_briefing>(arena);
    *out = to_c(
        arena,
        contract::get_identity_briefing(
            *context,
            project_id_value,
            identity_id_value,
            since_value,
            as_of_value,
            until_value,
            viewer_id_value,
            limit_value
        )
    );
    *out_identity_briefing = out;
  });
}

int holder_get_identity(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_identity != nullptr, "out_identity must not be null");
    *out_identity = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    auto* out = make<holder_identity>(arena);
    *out = to_c(arena, contract::get_identity(*context, project_id_value, identity_id_value));
    *out_identity = out;
  });
}

int holder_list_identity_backlinks(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_link_list != nullptr, "out_link_list must not be null");
    *out_link_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    const auto include_deleted_value = include_deleted;
    auto* out = make<holder_link_list>(arena);
    *out = to_c_list(
        arena,
        contract::list_identity_backlinks(
            *context,
            project_id_value,
            identity_id_value,
            include_deleted_value
        )
    );
    *out_link_list = out;
  });
}

int holder_set_preferred_name(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const holder_preferred_name* choice,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_identity != nullptr, "out_identity must not be null");
    *out_identity = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    require(choice != nullptr, "choice must not be null");
    const auto choice_value = from_c(*choice);
    auto* out = make<holder_identity>(arena);
    *out = to_c(
        arena,
        contract::set_preferred_name(*context, project_id_value, identity_id_value, choice_value)
    );
    *out_identity = out;
  });
}

int holder_add_claim(
    holder_context* context,
    const char* project_id,
    const holder_new_claim* claim,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(claim != nullptr, "claim must not be null");
    const auto claim_value = from_c(*claim);
    auto* out = make<holder_claim>(arena);
    *out = to_c(arena, contract::add_claim(*context, project_id_value, claim_value));
    *out_claim = out;
  });
}

int holder_get_claim(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto claim_id_value = text(claim_id, "claim_id", 1, SIZE_MAX);
    auto* out = make<holder_claim>(arena);
    *out = to_c(arena, contract::get_claim(*context, project_id_value, claim_id_value));
    *out_claim = out;
  });
}

int holder_list_claims(
    holder_context* context,
    const char* project_id,
    holder_list_claims_object_type object_type,
    const char* object_id,
    holder_list_claims_scope scope,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    contract::ListClaimsObjectType object_type_value;
    switch (object_type) {
    case HOLDER_LIST_CLAIMS_OBJECT_TYPE_IDENTITY:
      object_type_value = contract::ListClaimsObjectType::Identity;
      break;
    case HOLDER_LIST_CLAIMS_OBJECT_TYPE_CARD:
      object_type_value = contract::ListClaimsObjectType::Card;
      break;
    case HOLDER_LIST_CLAIMS_OBJECT_TYPE_RESOURCE:
      object_type_value = contract::ListClaimsObjectType::Resource;
      break;
    case HOLDER_LIST_CLAIMS_OBJECT_TYPE_CLAIM:
      object_type_value = contract::ListClaimsObjectType::Claim;
      break;
    default:
      throw ArgumentError("object_type is not a holder_list_claims_object_type value");
    }
    const auto object_id_value = text(object_id, "object_id", 1, SIZE_MAX);
    contract::ListClaimsScope scope_value;
    switch (scope) {
    case HOLDER_LIST_CLAIMS_SCOPE_DEFAULT:
      scope_value = contract::ListClaimsScope::About;
      break;
    case HOLDER_LIST_CLAIMS_SCOPE_ABOUT:
      scope_value = contract::ListClaimsScope::About;
      break;
    case HOLDER_LIST_CLAIMS_SCOPE_INCOMING:
      scope_value = contract::ListClaimsScope::Incoming;
      break;
    case HOLDER_LIST_CLAIMS_SCOPE_RELATIONSHIPS:
      scope_value = contract::ListClaimsScope::Relationships;
      break;
    default:
      throw ArgumentError("scope is not a holder_list_claims_scope value");
    }
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_claim_page>(arena);
    *out = to_c(
        arena,
        contract::list_claims(
            *context,
            project_id_value,
            object_type_value,
            object_id_value,
            scope_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_list_git_authors(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_git_author_observation_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 200) : std::int32_t{50});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_git_author_observation_page>(arena);
    *out = to_c(
        arena,
        contract::list_git_authors(*context, project_id_value, limit_value, cursor_value)
    );
    *out_page = out;
  });
}

int holder_list_git_contributors(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_git_contributor_page** out_git_contributor_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_git_contributor_page != nullptr, "out_git_contributor_page must not be null");
    *out_git_contributor_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 200) : std::int32_t{200});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_git_contributor_page>(arena);
    *out = to_c(
        arena,
        contract::list_git_contributors(*context, project_id_value, limit_value, cursor_value)
    );
    *out_git_contributor_page = out;
  });
}

int holder_confirm_git_author(
    holder_context* context,
    const char* project_id,
    const holder_git_author_confirmation* confirmation,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(confirmation != nullptr, "confirmation must not be null");
    const auto confirmation_value = from_c(*confirmation);
    auto* out = make<holder_claim>(arena);
    *out =
        to_c(arena, contract::confirm_git_author(*context, project_id_value, confirmation_value));
    *out_claim = out;
  });
}

int holder_apply_git_author_review(
    holder_context* context,
    const char* project_id,
    const holder_git_author_review* review,
    holder_arena* arena,
    const holder_git_author_review_result** out_git_author_review_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(
        out_git_author_review_result != nullptr,
        "out_git_author_review_result must not be null"
    );
    *out_git_author_review_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    require(review != nullptr, "review must not be null");
    const auto review_value = from_c(*review);
    auto* out = make<holder_git_author_review_result>(arena);
    *out = to_c(arena, contract::apply_git_author_review(*context, project_id_value, review_value));
    *out_git_author_review_result = out;
  });
}

int holder_list_git_author_claims(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = optional_text(identity_id, "identity_id", 1, SIZE_MAX);
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_claim_page>(arena);
    *out = to_c(
        arena,
        contract::list_git_author_claims(
            *context,
            project_id_value,
            identity_id_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_list_contributor_accounts(
    holder_context* context,
    const char* project_id,
    int64_t as_of,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto as_of_value = as_of;
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_claim_page>(arena);
    *out = to_c(
        arena,
        contract::list_contributor_accounts(
            *context,
            project_id_value,
            as_of_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_resolve_git_author(
    holder_context* context,
    const char* project_id,
    const char* name,
    const char* email,
    int64_t authored_at,
    holder_arena* arena,
    const holder_git_author_resolution** out_git_author_resolution,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_git_author_resolution != nullptr, "out_git_author_resolution must not be null");
    *out_git_author_resolution = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto name_value = text(name, "name", 0, SIZE_MAX);
    const auto email_value = text(email, "email", 0, SIZE_MAX);
    const auto authored_at_value = authored_at;
    auto* out = make<holder_git_author_resolution>(arena);
    *out = to_c(
        arena,
        contract::resolve_git_author(
            *context,
            project_id_value,
            name_value,
            email_value,
            authored_at_value
        )
    );
    *out_git_author_resolution = out;
  });
}

int holder_propose_identity_match(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const holder_identity_match_proposal* proposal,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    require(proposal != nullptr, "proposal must not be null");
    const auto proposal_value = from_c(*proposal);
    auto* out = make<holder_claim>(arena);
    *out = to_c(
        arena,
        contract::propose_identity_match(
            *context,
            project_id_value,
            identity_id_value,
            proposal_value
        )
    );
    *out_claim = out;
  });
}

int holder_decide_identity_match(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    const holder_identity_match_review* review,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto claim_id_value = text(claim_id, "claim_id", 1, SIZE_MAX);
    require(review != nullptr, "review must not be null");
    const auto review_value = from_c(*review);
    auto* out = make<holder_claim>(arena);
    *out = to_c(
        arena,
        contract::decide_identity_match(*context, project_id_value, claim_id_value, review_value)
    );
    *out_claim = out;
  });
}

int holder_get_identity_group(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_arena* arena,
    const holder_identity_group** out_identity_group,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_identity_group != nullptr, "out_identity_group must not be null");
    *out_identity_group = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    auto* out = make<holder_identity_group>(arena);
    *out = to_c(arena, contract::get_identity_group(*context, project_id_value, identity_id_value));
    *out_identity_group = out;
  });
}

int holder_add_resource_attribution(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const holder_new_resource_attribution* attribution,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    require(attribution != nullptr, "attribution must not be null");
    const auto attribution_value = from_c(*attribution);
    auto* out = make<holder_claim>(arena);
    *out = to_c(
        arena,
        contract::add_resource_attribution(
            *context,
            project_id_value,
            resource_id_value,
            attribution_value
        )
    );
    *out_claim = out;
  });
}

int holder_list_resource_attributions(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_list_resource_attributions_role role,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto resource_id_value = text(resource_id, "resource_id", 4, SIZE_MAX);
    std::optional<contract::ListResourceAttributionsRole> role_value;
    switch (role) {
    case HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_NONE:
      break;
    case HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_CREATOR:
      role_value = contract::ListResourceAttributionsRole::Creator;
      break;
    case HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_SENDER:
      role_value = contract::ListResourceAttributionsRole::Sender;
      break;
    case HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_RECIPIENT:
      role_value = contract::ListResourceAttributionsRole::Recipient;
      break;
    case HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_DEPICTED_PERSON:
      role_value = contract::ListResourceAttributionsRole::DepictedPerson;
      break;
    default:
      throw ArgumentError("role is not a holder_list_resource_attributions_role value");
    }
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_claim_page>(arena);
    *out = to_c(
        arena,
        contract::list_resource_attributions(
            *context,
            project_id_value,
            resource_id_value,
            role_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_list_identity_attributions(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_list_identity_attributions_role role,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_page != nullptr, "out_page must not be null");
    *out_page = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto identity_id_value = text(identity_id, "identity_id", 1, SIZE_MAX);
    std::optional<contract::ListIdentityAttributionsRole> role_value;
    switch (role) {
    case HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_NONE:
      break;
    case HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_CREATOR:
      role_value = contract::ListIdentityAttributionsRole::Creator;
      break;
    case HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_SENDER:
      role_value = contract::ListIdentityAttributionsRole::Sender;
      break;
    case HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_RECIPIENT:
      role_value = contract::ListIdentityAttributionsRole::Recipient;
      break;
    case HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_DEPICTED_PERSON:
      role_value = contract::ListIdentityAttributionsRole::DepictedPerson;
      break;
    default:
      throw ArgumentError("role is not a holder_list_identity_attributions_role value");
    }
    const auto limit_value =
        (limit ? in_range<std::int32_t>(*limit, "limit", 1, 1000) : std::int32_t{100});
    const auto cursor_value = optional_text(cursor, "cursor", 1, SIZE_MAX);
    auto* out = make<holder_claim_page>(arena);
    *out = to_c(
        arena,
        contract::list_identity_attributions(
            *context,
            project_id_value,
            identity_id_value,
            role_value,
            limit_value,
            cursor_value
        )
    );
    *out_page = out;
  });
}

int holder_withdraw_claim(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_claim != nullptr, "out_claim must not be null");
    *out_claim = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto claim_id_value = text(claim_id, "claim_id", 1, SIZE_MAX);
    auto* out = make<holder_claim>(arena);
    *out = to_c(arena, contract::withdraw_claim(*context, project_id_value, claim_id_value));
    *out_claim = out;
  });
}

int holder_list_trash(
    holder_context* context,
    const char* project_id,
    const char* type,
    holder_arena* arena,
    const holder_trash_item_list** out_trash_item_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_trash_item_list != nullptr, "out_trash_item_list must not be null");
    *out_trash_item_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto type_value = optional_text(type, "type", 0, SIZE_MAX);
    auto* out = make<holder_trash_item_list>(arena);
    *out = to_c_list(arena, contract::list_trash(*context, project_id_value, type_value));
    *out_trash_item_list = out;
  });
}

int holder_empty_trash(
    holder_context* context,
    const char* project_id,
    holder_empty_trash_type type,
    holder_arena* arena,
    const holder_trash_empty_result** out_trash_empty_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_trash_empty_result != nullptr, "out_trash_empty_result must not be null");
    *out_trash_empty_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    contract::EmptyTrashType type_value;
    switch (type) {
    case HOLDER_EMPTY_TRASH_TYPE_DEFAULT:
      type_value = contract::EmptyTrashType::All;
      break;
    case HOLDER_EMPTY_TRASH_TYPE_CARD:
      type_value = contract::EmptyTrashType::Card;
      break;
    case HOLDER_EMPTY_TRASH_TYPE_AI_MESSAGE:
      type_value = contract::EmptyTrashType::AiMessage;
      break;
    case HOLDER_EMPTY_TRASH_TYPE_ALL:
      type_value = contract::EmptyTrashType::All;
      break;
    default:
      throw ArgumentError("type is not a holder_empty_trash_type value");
    }
    auto* out = make<holder_trash_empty_result>(arena);
    *out = to_c(arena, contract::empty_trash(*context, project_id_value, type_value));
    *out_trash_empty_result = out;
  });
}

int holder_delete_trash_item(
    holder_context* context,
    holder_delete_trash_item_type type,
    const char* id,
    holder_arena* arena,
    const holder_trash_delete_result** out_trash_delete_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_trash_delete_result != nullptr, "out_trash_delete_result must not be null");
    *out_trash_delete_result = nullptr;
    contract::DeleteTrashItemType type_value;
    switch (type) {
    case HOLDER_DELETE_TRASH_ITEM_TYPE_CARD:
      type_value = contract::DeleteTrashItemType::Card;
      break;
    case HOLDER_DELETE_TRASH_ITEM_TYPE_AI_MESSAGE:
      type_value = contract::DeleteTrashItemType::AiMessage;
      break;
    default:
      throw ArgumentError("type is not a holder_delete_trash_item_type value");
    }
    const auto id_value = text(id, "id", 0, SIZE_MAX);
    auto* out = make<holder_trash_delete_result>(arena);
    *out = to_c(arena, contract::delete_trash_item(*context, type_value, id_value));
    *out_trash_delete_result = out;
  });
}

int holder_delete_project_trash_item(
    holder_context* context,
    const char* project_id,
    holder_delete_project_trash_item_type type,
    const char* id,
    holder_arena* arena,
    const holder_trash_delete_result** out_trash_delete_result,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_trash_delete_result != nullptr, "out_trash_delete_result must not be null");
    *out_trash_delete_result = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    contract::DeleteProjectTrashItemType type_value;
    switch (type) {
    case HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_CARD:
      type_value = contract::DeleteProjectTrashItemType::Card;
      break;
    case HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_AI_MESSAGE:
      type_value = contract::DeleteProjectTrashItemType::AiMessage;
      break;
    default:
      throw ArgumentError("type is not a holder_delete_project_trash_item_type value");
    }
    const auto id_value = text(id, "id", 0, SIZE_MAX);
    auto* out = make<holder_trash_delete_result>(arena);
    *out = to_c(
        arena,
        contract::delete_project_trash_item(*context, project_id_value, type_value, id_value)
    );
    *out_trash_delete_result = out;
  });
}

int holder_search_cards(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_card_list** out_search_card_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_search_card_list != nullptr, "out_search_card_list must not be null");
    *out_search_card_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_search_card_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_cards(*context, project_id_value, q_value, limit_value, offset_value)
    );
    *out_search_card_list = out;
  });
}

int holder_search_attachment_cards(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_card_list** out_search_card_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_search_card_list != nullptr, "out_search_card_list must not be null");
    *out_search_card_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_search_card_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_attachment_cards(
            *context,
            project_id_value,
            q_value,
            limit_value,
            offset_value
        )
    );
    *out_search_card_list = out;
  });
}

int holder_search_cards_by_exact_title(
    holder_context* context,
    const char* project_id,
    const char* title,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_card_summary_list** out_card_summary_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_summary_list != nullptr, "out_card_summary_list must not be null");
    *out_card_summary_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto title_value = text(title, "title", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_card_summary_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_cards_by_exact_title(
            *context,
            project_id_value,
            title_value,
            limit_value,
            offset_value
        )
    );
    *out_card_summary_list = out;
  });
}

int holder_search_ai_messages(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_message_list** out_search_message_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_search_message_list != nullptr, "out_search_message_list must not be null");
    *out_search_message_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_search_message_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_ai_messages(*context, project_id_value, q_value, limit_value, offset_value)
    );
    *out_search_message_list = out;
  });
}

int holder_search_resources(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_resource_list** out_search_resource_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_search_resource_list != nullptr, "out_search_resource_list must not be null");
    *out_search_resource_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_search_resource_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_resources(*context, project_id_value, q_value, limit_value, offset_value)
    );
    *out_search_resource_list = out;
  });
}

int holder_search_pdf_pages(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_pdf_match_list** out_search_pdf_match_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_search_pdf_match_list != nullptr, "out_search_pdf_match_list must not be null");
    *out_search_pdf_match_list = nullptr;
    const auto project_id_value = text(project_id, "project_id", 1, SIZE_MAX);
    const auto q_value = text(q, "q", 1, SIZE_MAX);
    const auto limit_value =
        (limit
             ? in_range<std::int32_t>(*limit, "limit", 1, std::numeric_limits<std::int32_t>::max())
             : std::int32_t{20});
    const auto offset_value =
        in_range<std::int32_t>(offset, "offset", 0, std::numeric_limits<std::int32_t>::max());
    auto* out = make<holder_search_pdf_match_list>(arena);
    *out = to_c_list(
        arena,
        contract::search_pdf_pages(*context, project_id_value, q_value, limit_value, offset_value)
    );
    *out_search_pdf_match_list = out;
  });
}

int holder_get_term_statistics(
    holder_context* context,
    const holder_term_statistics_request* request,
    holder_arena* arena,
    const holder_term_statistics** out_term_statistics,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_term_statistics != nullptr, "out_term_statistics must not be null");
    *out_term_statistics = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_term_statistics>(arena);
    *out = to_c(arena, contract::get_term_statistics(*context, request_value));
    *out_term_statistics = out;
  });
}

int holder_get_card_keyphrases(
    holder_context* context,
    const holder_card_keyphrases_request* request,
    holder_arena* arena,
    const holder_card_keyphrases** out_card_keyphrases,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_keyphrases != nullptr, "out_card_keyphrases must not be null");
    *out_card_keyphrases = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_card_keyphrases>(arena);
    *out = to_c(arena, contract::get_card_keyphrases(*context, request_value));
    *out_card_keyphrases = out;
  });
}

int holder_find_similar_cards(
    holder_context* context,
    const holder_similar_cards_request* request,
    holder_arena* arena,
    const holder_similar_cards** out_similar_cards,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_similar_cards != nullptr, "out_similar_cards must not be null");
    *out_similar_cards = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_similar_cards>(arena);
    *out = to_c(arena, contract::find_similar_cards(*context, request_value));
    *out_similar_cards = out;
  });
}

int holder_suggest_card_connections(
    holder_context* context,
    const holder_card_connections_request* request,
    holder_arena* arena,
    const holder_card_connections** out_card_connections,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_card_connections != nullptr, "out_card_connections must not be null");
    *out_card_connections = nullptr;
    require(request != nullptr, "request must not be null");
    const auto request_value = from_c(*request);
    auto* out = make<holder_card_connections>(arena);
    *out = to_c(arena, contract::suggest_card_connections(*context, request_value));
    *out_card_connections = out;
  });
}

int holder_list_home_devices(
    holder_context* context,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_device_list != nullptr, "out_home_device_list must not be null");
    *out_home_device_list = nullptr;
    auto* out = make<holder_home_device_list>(arena);
    *out = to_c_list(arena, contract::list_home_devices(*context));
    *out_home_device_list = out;
  });
}

int holder_remove_home_device(
    holder_context* context,
    const char* device_id,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_device_list != nullptr, "out_home_device_list must not be null");
    *out_home_device_list = nullptr;
    const auto device_id_value = text(device_id, "device_id", 1, SIZE_MAX);
    auto* out = make<holder_home_device_list>(arena);
    *out = to_c_list(arena, contract::remove_home_device(*context, device_id_value));
    *out_home_device_list = out;
  });
}

int holder_restore_home_device(
    holder_context* context,
    const char* device_id,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_device_list != nullptr, "out_home_device_list must not be null");
    *out_home_device_list = nullptr;
    const auto device_id_value = text(device_id, "device_id", 1, SIZE_MAX);
    auto* out = make<holder_home_device_list>(arena);
    *out = to_c_list(arena, contract::restore_home_device(*context, device_id_value));
    *out_home_device_list = out;
  });
}

int holder_name_this_device(
    holder_context* context,
    const char* name,
    const char* ssh_key,
    holder_error** out_error
) {
  return run_guarded(out_error, [&] {
    require(context != nullptr, "context must not be null");
    const auto name_value = text(name, "name", 0, SIZE_MAX);
    const auto ssh_key_value = optional_text(ssh_key, "ssh_key", 0, SIZE_MAX);
    contract::name_this_device(*context, name_value, ssh_key_value);
  });
}

int holder_read_home_code(
    holder_context* context,
    const char* code,
    holder_arena* arena,
    const holder_home_to_join** out_home_to_join,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_to_join != nullptr, "out_home_to_join must not be null");
    *out_home_to_join = nullptr;
    const auto code_value = text(code, "code", 1, SIZE_MAX);
    auto* out = make<holder_home_to_join>(arena);
    *out = to_c(arena, contract::read_home_code(*context, code_value));
    *out_home_to_join = out;
  });
}

int holder_ask_to_join_home(
    holder_context* context,
    const char* code,
    const char* device_name,
    holder_error** out_error
) {
  return run_guarded(out_error, [&] {
    require(context != nullptr, "context must not be null");
    const auto code_value = text(code, "code", 1, SIZE_MAX);
    const auto device_name_value = text(device_name, "device_name", 0, SIZE_MAX);
    contract::ask_to_join_home(*context, code_value, device_name_value);
  });
}

int holder_check_joining_home(
    holder_context* context,
    bool confirmed,
    holder_arena* arena,
    const holder_home_join_progress** out_home_join_progress,
    holder_error** out_error
) {
  return guarded(arena, out_error, [&] {
    require(context != nullptr, "context must not be null");
    require(out_home_join_progress != nullptr, "out_home_join_progress must not be null");
    *out_home_join_progress = nullptr;
    const auto confirmed_value = confirmed;
    auto* out = make<holder_home_join_progress>(arena);
    *out = to_c(arena, contract::check_joining_home(*context, confirmed_value));
    *out_home_join_progress = out;
  });
}

int holder_stop_joining_home(holder_context* context, holder_error** out_error) {
  return run_guarded(out_error, [&] {
    require(context != nullptr, "context must not be null");
    contract::stop_joining_home(*context);
  });
}

} // extern "C"
