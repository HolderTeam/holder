#include "text/Stopwords.h"

#include "text/Stem.h"

#include <algorithm>

namespace holder::text {

bool is_stopword(std::string_view language, std::string_view folded) {
  const auto code = primary_subtag(language);
  const auto lists = stopword_lists();
  const auto list = std::ranges::lower_bound(lists, code, {}, &StopwordList::language);
  return list != lists.end() && list->language == code &&
         std::ranges::binary_search(list->words, folded);
}

} // namespace holder::text
