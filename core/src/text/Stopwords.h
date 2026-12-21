#pragma once

#include <span>
#include <string_view>

namespace holder::text {

/// One language's stopwords, folded as caseless_key folds words and sorted by byte.
struct StopwordList {
  std::string_view language; ///< An ISO 639 code that selects the list.
  std::string_view list; ///< The list's own ISO 639-1 code: "no" for "nb".
  std::span<const std::string_view> words;

  /// Whether [folded], a word as caseless_key folds it, is on the list.
  bool contains(std::string_view folded) const;
};

/// Every list, once for each code that selects it, sorted by code. Generated from the contract's
/// stopword data (StopwordData.cpp).
std::span<const StopwordList> stopword_lists();

/// The list for [language]'s primary subtag ("en-GB" is English), or null when it has none.
const StopwordList* stopword_list(std::string_view language);

} // namespace holder::text
