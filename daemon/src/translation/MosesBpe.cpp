#include "translation/MosesBpe.h"

#include <unicode/uchar.h>
#include <unicode/unistr.h>

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace holder::translation {
namespace {

struct Escape {
  char character;
  std::string_view entity;
};
constexpr Escape escapes[] = {
    {'&', "&amp;"},
    {'|', "&#124;"},
    {'<', "&lt;"},
    {'>', "&gt;"},
    {'\'', "&apos;"},
    {'"', "&quot;"},
    {'[', "&#91;"},
    {']', "&#93;"}
};

std::string unescape(std::string_view word) {
  std::string result;
  while (!word.empty()) {
    if (word.front() == '&') {
      const auto found = std::ranges::find_if(escapes, [&](const auto& item) {
        return word.starts_with(item.entity);
      });
      if (found != std::end(escapes)) {
        result += found->character;
        word.remove_prefix(found->entity.size());
        continue;
      }
    }
    result += word.front();
    word.remove_prefix(1);
  }
  return result;
}

icu::UnicodeString normalize(std::string_view input, std::string_view language) {
  const auto text = icu::UnicodeString::fromUTF8(
      icu::StringPiece(input.data(), static_cast<int32_t>(input.size()))
  );
  icu::UnicodeString result;
  for (int32_t i = 0; i < text.length(); ++i) {
    auto ch = text.charAt(i);
    switch (ch) {
    case u'«':
    case u'»':
    case u'„':
    case u'“':
    case u'”':
      ch = '"';
      break;
    case u'‘':
    case u'’':
    case u'‚':
    case u'´':
    case u'`':
      ch = '\'';
      break;
    case u'–':
      ch = '-';
      break;
    case u'…':
      result.append(u"...");
      continue;
    case u'—':
      result.append(u" - ");
      continue;
    case u'\r':
      continue;
    case u'\u00a0':
      if (i > 0 && i + 1 < text.length() && u_isdigit(text.charAt(i - 1)) &&
          u_isdigit(text.charAt(i + 1)))
        ch = language == "es" || language == "cs" ? ',' : '.';
      break;
    default:
      break;
    }
    if (ch == '\'' && result.endsWith(u"'")) {
      result.truncate(result.length() - 1);
      ch = '"';
    }
    // Spanish places sentence punctuation outside closing quotes.
    if (ch == '"' && language == "es") {
      auto pos = result.length();
      if (result.endsWith(u","))
        --pos;
      else if (i + 1 < text.length() && text.charAt(i + 1) != '<')
        while (pos > 0 && result.charAt(pos - 1) == '.')
          --pos;
      result.insert(pos, ch);
    } else {
      result.append(ch);
    }
  }
  return result;
}

bool in_list(std::string_view words, std::string_view word) {
  while (!words.empty()) {
    const auto end = words.find(' ');
    if (words.substr(0, end) == word) return true;
    if (end == std::string_view::npos) break;
    words.remove_prefix(end + 1);
  }
  return false;
}

} // namespace

MosesBpe::MosesBpe(std::istream& merges, std::string language)
    : language_(std::move(language)) {
  std::string line;
  if (!std::getline(merges, line) || (line != "#version: 0.2" && line != "#version: 0.2\r"))
    throw std::runtime_error("Unsupported BPE model format");
  while (std::getline(merges, line)) {
    if (line.ends_with('\r')) line.pop_back();
    const auto separator = line.find(' ');
    if (separator == std::string::npos || separator == 0 || separator + 1 == line.size() ||
        line.find(' ', separator + 1) != std::string::npos)
      throw std::runtime_error("Invalid BPE merge");
    max_piece_bytes_ = std::max(max_piece_bytes_, line.size() - 1);
    ranks_.try_emplace(line, ranks_.size());
  }
  if (!merges.eof() || ranks_.empty()) throw std::runtime_error("Incomplete BPE model");
}

void MosesBpe::segment(const std::string& word, std::vector<std::string>& output, std::size_t limit)
    const {
  // No merge can yield a larger piece than the longest rule. Reject impossible
  // inputs before allocating a symbol per code point (e.g. a page-long URL).
  if (word.empty()) return;
  if ((word.size() - 1) / max_piece_bytes_ >= limit - output.size())
    throw std::length_error("BPE token limit");
  std::vector<std::string> symbols;
  for (const char byte : word) {
    if ((static_cast<unsigned char>(byte) & 0xc0) != 0x80) symbols.emplace_back();
    symbols.back() += byte;
  }
  // Version 0.2 attaches the end marker to the last Unicode scalar.
  symbols.back() += "</w>";
  while (symbols.size() > 1) {
    auto best = ranks_.end();
    for (std::size_t i = 1; i < symbols.size(); ++i) {
      const auto rule = ranks_.find(symbols[i - 1] + " " + symbols[i]);
      if (rule != ranks_.end() && (best == ranks_.end() || rule->second < best->second))
        best = rule;
    }
    if (best == ranks_.end()) break;
    // Apply all non-overlapping occurrences of this pair from left to right.
    std::size_t written = 0;
    for (std::size_t i = 0; i < symbols.size(); ++i) {
      const auto first = i;
      if (i + 1 < symbols.size() && symbols[i] + " " + symbols[i + 1] == best->first) {
        symbols[first] += symbols[i + 1];
        ++i;
      }
      if (written != first) symbols[written] = std::move(symbols[first]);
      ++written;
    }
    symbols.resize(written);
  }
  if (symbols.size() > limit - output.size()) throw std::length_error("BPE token limit");
  symbols.back().resize(symbols.back().size() - 4);
  for (auto& symbol : symbols) {
    if (&symbol != &symbols.back()) symbol += "@@";
    output.push_back(std::move(symbol));
  }
}

bool MosesBpe::abbreviation(std::string_view word) const {
  if (word.size() < 2 || !word.ends_with('.')) return false;
  word.remove_suffix(1);
  if (language_ != "cs" && word.size() == 1 && word.front() >= 'A' && word.front() <= 'Z')
    return true;
  if (word.find('.') != std::string_view::npos) {
    const auto prefix = icu::UnicodeString::fromUTF8(
        icu::StringPiece(word.data(), static_cast<int32_t>(word.size()))
    );
    for (int32_t i = 0; i < prefix.length(); ++i)
      if (u_isalpha(prefix.char32At(i))) return true;
  }
  if (language_ == "es")
    return in_list(
        "Sr Sra Srta Dr Dra Dn Ud Uds Vd Vds Prof Excmo Gral Tel etc pág págs km kg núm vol ej mm doc",
        word
    );
  if (language_ == "fi") return in_list("esim mm prof v huom ent suom toim Mr Mrs Ms", word);
  if (language_ == "cs")
    return in_list("Ing Mgr Bc MUDr JUDr RNDr Dr např č prof doc atd kr Kr m vol nr", word);
  if (language_ == "ro") return in_list("dl etc", word);
  if (language_ == "lt") return in_list("Dr dr prof m pvz kt tūkst kr str nr doc Prof", word);
  if (language_ == "hu") return in_list("Dr dr prof pl kb St Prof", word);
  return in_list("Dr Mr Mrs Ms Prof Sr Jr St Gen Rev Capt", word);
}

std::vector<std::string> MosesBpe::encode(std::string_view sentence, std::size_t limit) const {
  const auto text = normalize(sentence, language_);
  std::vector<std::string> pieces;
  for (int32_t i = 0; i < text.length();) {
    const int32_t first = i;
    const auto ch = text.char32At(i);
    i += U16_LENGTH(ch);
    if (u_isUWhiteSpace(ch) || ch < 32) continue;
    const auto part_of_word = [&](int32_t pos) {
      const auto c = text.char32At(pos);
      if (c == ',')
        return pos > 0 && pos + 1 < text.length() && u_isdigit(text.charAt(pos - 1)) &&
               u_isdigit(text.charAt(pos + 1));
      if (c == '.') return pos + 1 == text.length() || text.charAt(pos + 1) != '.';
      return c == '-' || u_isalnum(c) || u_hasBinaryProperty(c, UCHAR_ALPHABETIC);
    };
    if (ch == '.' && !part_of_word(first)) {
      while (i < text.length() && text.charAt(i) == '.')
        ++i;
    } else if (part_of_word(first)) {
      while (i < text.length() && part_of_word(i))
        i += U16_LENGTH(text.char32At(i));
    }
    std::string token;
    text.tempSubStringBetween(first, i).toUTF8String(token);
    if (token.size() == 1) {
      const auto special = std::ranges::find(escapes, token.front(), &Escape::character);
      if (special != std::end(escapes)) token = special->entity;
    }
    if (token.size() > 1 && token.ends_with('.') && !token.ends_with("..") &&
        !abbreviation(token)) {
      auto next = i;
      while (next < text.length() && u_isUWhiteSpace(text.char32At(next)))
        ++next;
      if (next == text.length() || !u_islower(text.char32At(next))) {
        token.pop_back();
        segment(token, pieces, limit);
        token = ".";
      }
    }
    segment(token, pieces, limit);
  }
  return pieces;
}

std::string MosesBpe::decode(std::span<const std::string> pieces) {
  std::string result;
  std::string word;
  bool join_next = false;
  bool single_quote = false;
  bool double_quote = false;
  for (const auto& piece : pieces) {
    word += piece;
    if (word.ends_with("@@") && &piece != &pieces.back()) {
      word.resize(word.size() - 2);
      continue;
    }
    auto token = unescape(word);
    word.clear();
    if (token.empty()) continue;
    bool join_left = join_next || token.find_first_not_of(",.?!:;%}])\\") == std::string::npos ||
                     (token.size() > 1 && token.front() == '\'' &&
                      u_isalpha(static_cast<unsigned char>(token[1])));
    join_next = token == "(" || token == "[" || token == "{" ||
                u_charType(icu::UnicodeString::fromUTF8(token).char32At(0)) == U_CURRENCY_SYMBOL;
    if (token == "\"" || token == "'") {
      auto& open = token == "\"" ? double_quote : single_quote;
      if (token == "'" && !open && result.ends_with('s')) {
        join_left = true;
      } else {
        join_left |= open;
        open = !open;
        join_next = open;
      }
    }
    if (!result.empty() && !join_left) result += ' ';
    result += token;
  }
  return result;
}

} // namespace holder::translation
