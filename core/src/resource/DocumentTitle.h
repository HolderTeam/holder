#pragma once

#include "api/Contract.h"

#include <atomic>
#include <functional>
#include <string_view>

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

} // namespace holder::resource
