#pragma once

#include "api/Contract.h"
#include "index/TermCounts.h"

#include <cstdint>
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

/// [terms]' counts in [project_id], counting changed cards first for up to [budget_ms]; with 0,
/// counting nothing and writing nothing.
ProjectTerms lookup_project_terms(
    holder_context& context,
    const std::string& project_id,
    const std::optional<std::string>& language,
    const std::vector<std::string>& terms,
    std::int32_t budget_ms,
    const std::optional<holder::index::CountedText>& with = std::nullopt
);

/// The language a project's terms are counted with: [requested]'s primary subtag, so equivalent
/// tags share counts, or none.
std::optional<std::string> counted_language(const std::optional<std::string>& requested);

/// Refuses a budget outside 0 to 2,000 milliseconds.
void check_term_budget(std::int32_t budget_ms);

} // namespace holder::contract
