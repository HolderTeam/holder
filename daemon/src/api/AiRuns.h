#pragma once

#include "api/HttpError.h"
#include "api/generated/DaemonTypes.h"

#include <stdexcept>

namespace holder::api {

inline constexpr char kCardDraftMetadata[] = R"({"card_drafts":true})";

// Only a completed run initiated by Holder can supply this binding. Model
// output and lookups never select a target or a revision.
inline std::string edit_metadata(const std::string& id, const std::string& revision) {
  return nlohmann::json{{"edit_card", id}, {"source_revision", revision}}.dump();
}

inline std::string connections_metadata(const std::string& id, const std::string& revision) {
  return nlohmann::json{{"connections_for", id}, {"source_revision", revision}}.dump();
}

inline std::string plan_metadata(const std::string& id, const std::string& revision) {
  return nlohmann::json{{"plan_for", id}, {"source_revision", revision}}.dump();
}

struct AiRunsMissingScope : std::invalid_argument {
  AiRunsMissingScope()
      : std::invalid_argument("Missing project_id or thread_id.") {}
};

struct AiRunNotFound : std::runtime_error {
  AiRunNotFound()
      : std::runtime_error("Run not found.") {}
};

// A run cannot start: no runner or cloud provider is available for it, or the daemon has
// too many streams open. The code says which.
struct AiRunUnavailable : CodedError {
  using CodedError::CodedError;
};

} // namespace holder::api
