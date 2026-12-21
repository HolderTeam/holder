#pragma once

#include "api/Contract.h"
#include "index/TermCounts.h"

#include <optional>
#include <string>
#include <vector>

namespace holder::contract {

/// Term counts across a project's live cards, as get_term_statistics reads them.
struct ProjectTerms {
  std::optional<std::string> language; ///< The primary subtag counts are kept by, or none.
  Tokenization scheme; ///< What tokenize uses for that language, without any text.
  holder::index::TermTotals totals;
};

/// [terms]' counts in [project_id], counting changed cards first within a couple of seconds.
ProjectTerms lookup_project_terms(
    holder_context& context,
    const std::string& project_id,
    const std::optional<std::string>& language,
    const std::vector<std::string>& terms
);

} // namespace holder::contract
