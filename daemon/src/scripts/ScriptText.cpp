#include "scripts/ScriptText.h"

#include <algorithm>
#include <cctype>

namespace holder::scripts {
namespace {

struct Fence {
  std::size_t indent = 0;
  char mark = 0;
  std::size_t length = 0;
  std::string_view rest;
};

// As in Markdown: at most three spaces, then at least three of the same mark.
std::optional<Fence> fence(std::string_view line) {
  Fence found;
  found.indent = std::min(line.find_first_not_of(' '), line.size());
  if (found.indent > 3 || found.indent == line.size()) return std::nullopt;
  line.remove_prefix(found.indent);
  found.mark = line.front();
  if (found.mark != '`' && found.mark != '~') return std::nullopt;
  found.length = std::min(line.find_first_not_of(found.mark), line.size());
  if (found.length < 3) return std::nullopt;
  found.rest = line.substr(found.length);
  return found;
}

bool is_python(std::string_view rest) {
  const auto blank = [](char c) {
    return c == ' ' || c == '\t';
  };
  rest.remove_prefix(static_cast<std::size_t>(std::ranges::find_if_not(rest, blank) - rest.begin())
  );
  std::string word(rest.begin(), std::ranges::find_if(rest, blank));
  std::ranges::transform(word, word.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return word == "python" || word == "py" || word == "python3";
}

} // namespace

std::optional<std::string> script_code(std::string_view card) {
  std::optional<Fence> open;
  bool python = false;
  std::string code;
  while (!card.empty()) {
    const auto end = card.find('\n');
    auto line = card.substr(0, end);
    card.remove_prefix(end == std::string_view::npos ? card.size() : end + 1);
    if (line.ends_with('\r')) line.remove_suffix(1);

    const auto mark = fence(line);
    if (!open) {
      // Code in the line itself has its marks again further on.
      if (!mark || (mark->mark == '`' && mark->rest.find('`') != std::string_view::npos)) continue;
      open = mark;
      python = is_python(mark->rest);
    } else if (mark && mark->mark == open->mark && mark->length >= open->length &&
               mark->rest.find_first_not_of(" \t") == std::string_view::npos) {
      if (python) return code;
      open.reset();
    } else if (python) {
      const auto spaces = std::min(line.find_first_not_of(' '), line.size());
      line.remove_prefix(std::min(spaces, open->indent));
      code.append(line).push_back('\n');
    }
  }
  // A block that is never closed goes on to the end.
  if (python) return code;
  return std::nullopt;
}

std::string script_description(std::string_view card) {
  std::string paragraph;
  while (!card.empty()) {
    const auto end = card.find('\n');
    auto line = card.substr(0, end);
    card.remove_prefix(end == std::string_view::npos ? card.size() : end + 1);
    if (fence(line)) break;
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string_view::npos || line[first] == '#') {
      if (!paragraph.empty()) break;
      continue;
    }
    line = line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
    if (!paragraph.empty()) paragraph.push_back(' ');
    paragraph.append(line);
  }
  return paragraph;
}

} // namespace holder::scripts
