#pragma once

#include "api/Contract.h"
#include "resource/ResourceRepo.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::git {
class GitOps;
class GitRepo;
} // namespace holder::git
namespace holder::model {
struct Project;
}

namespace holder::resource {

inline constexpr auto image_ocr_operation = "image_ocr";

inline bool is_ocr_image(std::string_view media_type) {
  return media_type == "image/png" || media_type == "image/jpeg";
}

inline bool is_extractable(std::string_view media_type) {
  return media_type == "application/pdf" || is_ocr_image(media_type);
}

// For an attachment whose record moves to another project: the IDs of the text read from it, and of
// the note that nobody wants that text, before and after.
std::vector<std::pair<std::string, std::string>> extraction_ids_after_move(
    const std::string& asset_id,
    const std::string& from_project,
    const std::string& to_project
);
// The ID of the note that an extraction was deleted.
std::string extraction_deletion_id(const std::string& project_id, const std::string& extraction_id);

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
std::optional<holder::contract::OcrProvenance> decode_extraction_ocr(
    const holder::model::Resource& resource
);

bool valid_extraction_reference(const holder::contract::DocumentRevision& source);

holder::contract::DocumentRevision current_extraction_revision(
    holder::git::GitRepo& git,
    const std::string& extraction_id
);

// Read the saved text at a project revision with no dependency on the asset bytes.
holder::contract::Extraction read_extraction_revision(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
);

// Resolve the source identity without constructing an array of extracted pages.
holder::contract::ExtractionSource read_extraction_source_revision(
    holder::git::GitRepo& git,
    const holder::model::Project& project,
    const holder::contract::DocumentRevision& source
);

// Save the first automatic result, if the source is still the same asset in this project.
bool save_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction,
    const std::optional<holder::contract::OcrProvenance>& ocr = std::nullopt,
    const std::vector<int>& deferred_ocr_pages = {}
);

std::optional<std::string> deferred_ocr_revision(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& source,
    std::string_view operation
);

holder::contract::DeferredPdfOcr read_deferred_pdf_ocr(
    holder::platform::Db& db,
    const ResourceRepo::AssetSource& source
);

bool complete_deferred_ocr(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction,
    const std::string& base_revision,
    const std::optional<holder::contract::OcrProvenance>& ocr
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
    const std::string& alternative_id,
    const std::optional<holder::contract::OcrProvenance>& ocr = std::nullopt
);

std::vector<holder::contract::Extraction> read_extractions(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& asset_id
);

} // namespace holder::resource
