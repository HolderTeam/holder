#pragma once

#include <span>
#include <string_view>

namespace holder::text {

/// One language's stopwords, folded as caseless_key folds words and sorted by byte.
struct StopwordList {
  std::string_view language; ///< An ISO 639 code that selects the list.
  std::span<const std::string_view> words;
};

/// Every list, once for each code that selects it, sorted by code. Generated from the contract's
/// stopword data (StopwordData.cpp).
std::span<const StopwordList> stopword_lists();

/// Whether [folded], a word as caseless_key folds it, is a stopword of [language]'s primary
/// subtag ("en-GB" is English); false when that language has no list.
bool is_stopword(std::string_view language, std::string_view folded);

} // namespace holder::text
