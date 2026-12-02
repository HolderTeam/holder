#pragma once

#include "api/Contract.h"
#include "resource/ResourceRepo.h"

namespace holder::git {
class GitOps;
}

namespace holder::resource {

std::string extraction_id(
    const ResourceRepo::AssetSource& source,
    const holder::contract::ExtractionProvenance& provenance
);

// Save the first compatible result, if the source is still the same asset in this project.
bool save_extraction(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const holder::contract::Extraction& extraction
);

std::vector<holder::contract::Extraction> read_extractions(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& asset_id
);

} // namespace holder::resource
