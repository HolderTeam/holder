#pragma once

#include "api/Contract.h"
#include "resource/ResourceRepo.h"

#include <string_view>

namespace holder::git {
class GitOps;
class GitRepo;
} // namespace holder::git
namespace holder::model {
struct Project;
}

namespace holder::resource {

std::string extraction_id(const ResourceRepo::AssetSource& source, std::string_view operation);

bool needs_extraction(
    const ResourceRepo& repo,
    const ResourceRepo::AssetSource& source,
    std::string_view operation
);

inline constexpr auto extraction_suppression_type = "extraction_suppression";

std::vector<holder::model::ResourceBundle> extraction_deletion_records(
    const holder::model::Resource& extraction,
    long long now
);

std::optional<std::string> suppressed_extraction_id(const holder::model::Resource& marker);

std::optional<holder::contract::Extraction> decode_extraction(
    const holder::model::Resource& resource
);

bool valid_extraction_reference(const holder::contract::DocumentRevision& source);

// Read the saved text at a project revision with no dependency on the asset bytes.
holder::contract::Extraction read_extraction_revision(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
);

// Save the first automatic result, if the source is still the same asset in this project.
bool save_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction
);

enum class ExtractionSaveMode { Create, Replace, Alternative };

std::optional<std::string> extraction_revision(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& source,
    std::string_view operation,
    const std::string& id
);

std::optional<holder::contract::Extraction> save_reviewed_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    holder::contract::Extraction extraction,
    ExtractionSaveMode mode,
    const std::optional<std::string>& base_revision,
    const std::string& alternative_id
);

std::vector<holder::contract::Extraction> read_extractions(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& asset_id
);

} // namespace holder::resource
