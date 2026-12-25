#include "ai/TitleText.h"

#include "api/Contract.h"

#include <unicode/uchar.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::ai::title_text {

std::string lower_copy(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return value;
}

std::string trim_copy(const std::string& input) {
  std::size_t start = 0;
  while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start]))) {
    ++start;
  } // LCOV_EXCL_LINE
  std::size_t end = input.size();
  while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1]))) {
    --end;
  } // LCOV_EXCL_LINE
  return input.substr(start, end - start);
}

std::string_view utf8_prefix(std::string_view text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) return text;
  auto cut = max_bytes;
  while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U)
    --cut;
  return text.substr(0, cut);
}

namespace {

std::string strip_wrapping_quotes(std::string value) {
  value = trim_copy(value);
  if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                            (value.front() == '\'' && value.back() == '\''))) {
    return trim_copy(value.substr(1, value.size() - 2));
  }
  return value;
}

std::string strip_list_marker(std::string value) {
  value = trim_copy(value);
  while (!value.empty() && (value.front() == '-' || value.front() == '*')) {
    value = trim_copy(value.substr(1));
  }
  std::size_t i = 0;
  while (i < value.size() && std::isdigit(static_cast<unsigned char>(value[i]))) {
    ++i;
  }
  if (i > 0 && i < value.size() && (value[i] == '.' || value[i] == ')')) {
    value = trim_copy(value.substr(i + 1));
  }
  return value;
}

std::string markdown_heading(std::string line) {
  const auto marker_end = line.find_first_not_of('#');
  if (marker_end == 0 || marker_end > 6 || (line[marker_end] != ' ' && line[marker_end] != '\t'))
    return {};

  line = trim_copy(line.substr(marker_end));
  const auto text_end = line.find_last_not_of('#');
  if (text_end != std::string::npos && (line[text_end] == ' ' || line[text_end] == '\t'))
    line = trim_copy(line.substr(0, text_end));
  return line;
}

// The opening of a card, from its first non-space: titles need only its start, and segmenting a
// long card whole would cost far more.
std::string opening(std::string_view text) {
  constexpr std::size_t opening_bytes = 4096;
  const auto start = text.find_first_not_of(" \t\r\n\v\f");
  if (start == std::string_view::npos) return {};
  return std::string(utf8_prefix(text.substr(start), opening_bytes));
}

// The next character of [text] from [at]: its length, and whether it is Unicode whitespace, such
// as a non-breaking space or a line separator. An invalid byte is one non-space character.
std::pair<std::size_t, bool> next_character(std::string_view text, std::size_t at) {
  auto end = static_cast<int32_t>(at);
  UChar32 code = 0;
  const auto* bytes = reinterpret_cast<const uint8_t*>(text.data());
  U8_NEXT(bytes, end, static_cast<int32_t>(text.size()), code);
  return {static_cast<std::size_t>(end) - at, code >= 0 && u_isUWhiteSpace(code)};
}

std::vector<holder::contract::Token> words_of(const std::string& text) {
  using holder::contract::TokenKind;
  std::vector<holder::contract::Token> words;
  for (auto& token : holder::contract::tokenize(
                         {text, std::nullopt, holder::contract::TokenizeRequestScheme::Segments}
       )
                         .tokens)
    if (token.kind == TokenKind::Word || token.kind == TokenKind::Number)
      words.push_back(std::move(token));
  return words;
}

} // namespace

std::string clean_title_text(std::string value) {
  value = strip_list_marker(value);
  if (!value.empty() && value.back() == ',') {
    value.pop_back();
    value = trim_copy(value);
  }
  value = strip_wrapping_quotes(value);
  if (!value.empty() && value.front() == '#') {
    value = trim_copy(value.substr(1));
  }
  value.erase(std::remove(value.begin(), value.end(), '`'), value.end());
  value.erase(std::remove(value.begin(), value.end(), '*'), value.end());
  value = trim_copy(value);
  if (!value.empty() && value.back() == '.') {
    value.pop_back();
    value = trim_copy(value);
  }
  if (value.size() > max_title_bytes) {
    // Cut at a character boundary: half a character can't be stored as JSON.
    value = trim_copy(std::string(utf8_prefix(value, max_title_bytes)));
  }
  return value;
}

bool valid_suggested_title(const std::string& title) {
  if (title.empty()) return false;
  if (title.find('\n') != std::string::npos) return false;
  if (title == "[" || title == "]" || title == "{" || title == "}") return false;
  if (title.find('[') != std::string::npos || title.find(']') != std::string::npos) return false;
  const auto lowered = lower_copy(title);
  if (lowered == "json" || lowered == "javascript" || lowered == "titles") return false;
  if (lower_copy(title).rfind("untitled", 0) == 0) return false;
  return true;
}

std::string title_from_opening_heading(const std::string& body, const std::string& current_title) {
  std::istringstream lines(body);
  std::string line;
  bool first = true;
  while (std::getline(lines, line)) {
    const auto trimmed = trim_copy(line);
    if (trimmed.empty()) continue;
    const auto heading = markdown_heading(trimmed);
    const auto& candidate = heading.empty() ? trimmed : heading;
    if (first && lower_copy(candidate) == lower_copy(current_title)) {
      first = false;
      continue;
    }

    if (line.starts_with("    ") || line.starts_with('\t')) return {};
    const auto has_word = std::ranges::any_of(candidate, [](unsigned char ch) {
      return ch >= 0x80 || std::isalnum(ch);
    });
    return !heading.empty() && has_word && heading.size() <= max_title_bytes &&
                   valid_suggested_title(heading)
               ? heading
               : std::string{};
  }
  return {};
}

std::string first_sentence(const std::string& text) {
  auto line = opening(text);
  line = trim_copy(line.substr(0, line.find('\n')));
  // segment knows "e.g." and "3.5" don't end a sentence; text it refuses keeps the whole line.
  try {
    const auto found = holder::contract::segment({line, std::nullopt});
    if (!found.sentences.empty()) {
      const auto& first = found.sentences.front();
      line = line.substr(
          static_cast<std::size_t>(first.start),
          static_cast<std::size_t>(first.end - first.start)
      );
    }
  } catch (const std::exception&) {
  }
  return clean_title_text(line);
}

std::string first_words_title(const std::string& text, std::size_t max_words) {
  const auto head = opening(text);
  // Words and numbers only: punctuation, symbols and emoji don't count towards the five.
  std::vector<holder::contract::Token> words;
  try {
    words = words_of(head);
  } catch (const std::exception&) {
    return "";
  }
  if (words.empty()) return "";
  // From the first word segment finds to the last wanted, as written, so "3.5" and "e.g." keep
  // their stops. The last runs on to the next space, so "C++" and "C#" stay whole, but no further
  // than the next word, as in Chinese, which has no spaces.
  const auto start = static_cast<std::size_t>(words.front().start);
  const auto count = std::min(words.size(), max_words);
  auto end = static_cast<std::size_t>(words[count - 1].end);
  const auto limit = count < words.size() ? static_cast<std::size_t>(words[count].start)
                                          : head.size();
  while (end < limit) {
    const auto [length, space] = next_character(head, end);
    if (space) break;
    end += length;
  }
  // Whitespace between the words, line breaks included, becomes one space.
  std::string out;
  bool space_before = false;
  for (auto at = start; at < end;) {
    const auto [length, space] = next_character(head, at);
    if (space) {
      space_before = true;
    } else {
      if (space_before && !out.empty()) out += ' ';
      space_before = false;
      out.append(head, at, length);
    }
    at += length;
  }
  return clean_title_text(out);
}

std::string title_from_opening_sentence(const std::string& text) {
  constexpr std::size_t min_words = 3;
  std::istringstream lines(opening(text));
  std::string line;
  try {
    while (std::getline(lines, line)) {
      line = trim_copy(line);
      if (line.empty()) continue;
      if (line.starts_with("```") || line.starts_with("~~~")) return {};
      for (const auto& found : holder::contract::segment({line, std::nullopt}).sentences) {
        const auto sentence = trim_copy(line.substr(
            static_cast<std::size_t>(found.start),
            static_cast<std::size_t>(found.end - found.start)
        ));
        // "Hi there!" says nothing about what follows it.
        if (words_of(sentence).size() < min_words) continue;
        if (sentence.size() > max_title_bytes) return {};
        const auto title = clean_title_text(sentence);
        return valid_suggested_title(title) ? title : std::string{};
      }
    }
  } catch (const std::exception&) {
    // Text that segment refuses has no sentence to use.
  }
  return {};
}

} // namespace holder::ai::title_text
