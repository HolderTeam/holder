#include "text/Stem.h"

#include <libstemmer.h>

#include <cctype>
#include <memory>
#include <new>

namespace holder::text {
namespace {

struct Free {
  void operator()(sb_stemmer* stemmer) const { sb_stemmer_delete(stemmer); }
};

// A language tag's primary subtag, which Snowball knows as an ISO 639 code; empty when it isn't
// two or three letters, so a tag can't name a Snowball algorithm such as "porter" directly.
std::string primary_subtag(std::string_view language) {
  const auto subtag = language.substr(0, language.find_first_of("-_"));
  if (subtag.size() < 2 || subtag.size() > 3) return {};
  std::string out;
  for (const char c : subtag) {
    if (!std::isalpha(static_cast<unsigned char>(c))) return {};
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

} // namespace

std::optional<std::vector<std::string>> snowball_stems(
    std::string_view language,
    const std::vector<std::string>& words
) {
  const auto code = primary_subtag(language);
  if (code.empty()) return std::nullopt;
  // A stemmer is not thread-safe, so each call has its own.
  const std::unique_ptr<sb_stemmer, Free> stemmer(sb_stemmer_new(code.c_str(), "UTF_8"));
  if (!stemmer) return std::nullopt;
  std::vector<std::string> out;
  out.reserve(words.size());
  for (const auto& word : words) {
    const auto* stem = sb_stemmer_stem(
        stemmer.get(),
        reinterpret_cast<const sb_symbol*>(word.data()),
        static_cast<int>(word.size())
    );
    if (!stem) throw std::bad_alloc();
    out.emplace_back(
        reinterpret_cast<const char*>(stem),
        static_cast<std::size_t>(sb_stemmer_length(stemmer.get()))
    );
  }
  return out;
}

} // namespace holder::text
