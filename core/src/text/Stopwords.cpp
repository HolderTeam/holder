#include "text/Stopwords.h"

#include "text/Stem.h"

#include <algorithm>

namespace holder::text {

bool StopwordList::contains(std::string_view folded) const {
  return std::ranges::binary_search(words, folded);
}

const StopwordList* stopword_list(std::string_view language) {
  const auto code = primary_subtag(language);
  const auto lists = stopword_lists();
  const auto list = std::ranges::lower_bound(lists, code, {}, &StopwordList::language);
  return list != lists.end() && list->language == code ? &*list : nullptr;
}

} // namespace holder::text
