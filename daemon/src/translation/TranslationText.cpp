#include "translation/TranslationText.h"

#include <utf8proc.h>

#include <algorithm>

namespace holder::translation {
namespace {

constexpr std::string_view soft_hyphen = "\xc2\xad";

struct Line {
  std::string_view text;
  std::string_view ending;
};

Line take_line(std::string_view& page) {
  const auto content = page.substr(0, page.find_first_of("\r\n"));
  page.remove_prefix(content.size());
  const auto ending = page.substr(0, page.starts_with("\r\n") ? 2 : 1);
  page.remove_prefix(ending.size());
  return {content, ending};
}

bool prose_line(std::string_view line) {
  // Count Unicode characters, not bytes. A single short stanza, heading or
  // address line should not become prose just because it contains accents.
  constexpr int min_width = 45;
  return line.size() >= min_width && std::ranges::count(line, ' ') >= 4 &&
         std::ranges::count_if(line, [](unsigned char byte) {
           return (byte & 0xc0) != 0x80;
         }) >= min_width;
}

bool structured(std::string_view line) {
  // Indentation, columns and list markers are stronger signals than width.
  if (line.empty() || line.starts_with(' ') || line.find_first_of("\t\f\v|") != line.npos ||
      line.find("  ") != line.npos)
    return true;
  const auto first = line.substr(0, line.find(' '));
  if (first == "-" || first == "*" || first == "\xe2\x80\xa2") return true;
  return (first.ends_with('.') || first.ends_with(')')) &&
         (first.size() == 2 || (first.front() >= '0' && first.front() <= '9'));
}

utf8proc_int32_t first_character(std::string_view text) {
  utf8proc_int32_t codepoint = -1;
  utf8proc_iterate(
      reinterpret_cast<const utf8proc_uint8_t*>(text.data()),
      static_cast<utf8proc_ssize_t>(text.size()),
      &codepoint
  );
  return codepoint;
}

bool likely_wrap(std::string_view left, std::string_view right, std::string_view language) {
  if (!prose_line(left) || structured(left) || structured(right)) return false;
  const auto next = first_character(right);
  // A German noun can start a continuation with a capital. Require evidence
  // of running prose on both sides to avoid absorbing a standalone heading.
  if (!utf8proc_islower(next) && !(language == "de" && utf8proc_isupper(next) &&
                                   left.find(". ") != left.npos && prose_line(right)))
    return false;
  if (left.ends_with(',') || left.ends_with(soft_hyphen)) return true;
  auto last = left.size() - 1;
  while (last > 0 && (static_cast<unsigned char>(left[last]) & 0xc0) == 0x80)
    --last;
  const auto end = first_character(left.substr(last));
  return utf8proc_islower(end) || utf8proc_isupper(end);
}

} // namespace

std::optional<std::string> reflow_prose(std::string_view page, std::string_view language) {
  auto remaining = page;
  auto line = take_line(remaining);
  std::optional<std::string> prepared;
  std::size_t copied = 0;
  while (!remaining.empty()) {
    const auto offset = page.size() - remaining.size();
    const auto next = take_line(remaining);
    if (likely_wrap(line.text, next.text, language)) {
      if (!prepared) prepared.emplace().reserve(page.size());
      // Only a discretionary soft hyphen explicitly marks a word split.
      // Leave ordinary hyphens alone, including those in compound words.
      const bool split_word = line.text.ends_with(soft_hyphen);
      const auto end = offset - line.ending.size() - (split_word ? soft_hyphen.size() : 0);
      prepared->append(page.substr(copied, end - copied));
      if (!split_word) prepared->push_back(' ');
      copied = offset;
    }
    line = next;
  }
  if (prepared) prepared->append(page.substr(copied));
  return prepared;
}

} // namespace holder::translation
