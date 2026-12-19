#pragma once

#include "api/Contract.h"
#include "model/Resource.h"

#include <atomic>
#include <functional>
#include <string_view>

namespace holder::git {
class GitOps;
}
namespace holder::platform {
class Db;
}

namespace holder::resource {

struct DocumentTitleEvidence {
  std::string_view metadata;
  std::string_view filename;
  std::string_view page_layout;
  std::string_view user_title;
};

std::optional<contract::DocumentTitle> resolve_document_title(
    const DocumentTitleEvidence& evidence,
    const std::atomic<bool>& stop = std::atomic<bool>{false},
    const std::function<std::optional<std::string>()>& generate = {},
    const std::function<bool()>& model_available = {}
);

std::optional<contract::DocumentTitle> effective_document_title(
    const holder::model::ResourceBundle& owner,
    const contract::Extraction& extraction
);

bool pdf_metadata_checked(
    const holder::model::ResourceBundle& owner,
    const contract::ExtractionSource& source
);

bool save_document_title_evidence(
    holder::platform::Db& db,
    holder::git::GitOps& git,
    const std::string& project_id,
    const contract::ExtractionSource& source,
    const std::optional<contract::DocumentTitle>& title,
    bool metadata_checked
);

} // namespace holder::resource
