#include "text/Segment.h"

#include "text/Emoji.h"

#include <utf8proc.h>

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace holder::text {
namespace {

struct Character {
  utf8proc_int32_t code = 0;
  std::size_t start = 0;
  std::size_t end = 0;
  utf8proc_category_t category = UTF8PROC_CATEGORY_CN;
};

std::vector<Character> characters(std::string_view text) {
  std::vector<Character> out;
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    // Callers pass valid UTF-8; anything else stops the walk rather than guessing.
    if (length <= 0) break;
    const auto next = offset + static_cast<std::size_t>(length);
    out.push_back({code, offset, next, utf8proc_category(code)});
    offset = next;
  }
  return out;
}

bool letter(utf8proc_category_t category) {
  return category >= UTF8PROC_CATEGORY_LU && category <= UTF8PROC_CATEGORY_LO;
}

bool digit(utf8proc_category_t category) {
  return category >= UTF8PROC_CATEGORY_ND && category <= UTF8PROC_CATEGORY_NO;
}

bool mark(utf8proc_category_t category) {
  return category >= UTF8PROC_CATEGORY_MN && category <= UTF8PROC_CATEGORY_ME;
}

bool prepends(utf8proc_int32_t code) {
  return utf8proc_get_property(code)->boundclass == UTF8PROC_BOUNDCLASS_PREPEND;
}

// A digit or letter number that words hold, or a sign written before one and counted with it,
// such as U+0600 ARABIC NUMBER SIGN (UAX #29's Numeric, with the Prepend characters that aren't
// letters). Other numbers, such as ², ½ and ①, stand alone, as in ICU: "x²" is "x" and "²".
bool numeric(const Character& c) {
  return c.category == UTF8PROC_CATEGORY_ND || c.category == UTF8PROC_CATEGORY_NL ||
         (c.category == UTF8PROC_CATEGORY_CF && prepends(c.code));
}

// An invisible formatting character a word looks past, as in "co\u00ADoperate" with a soft
// hyphen (UAX #29's Format). A zero-width space divides words instead.
bool format(const Character& c) {
  return c.category == UTF8PROC_CATEGORY_CF && c.code != 0x200B && !prepends(c.code);
}

bool starts_word(const Character& c) {
  return letter(c.category) || numeric(c) || c.category == UTF8PROC_CATEGORY_PC;
}

// Joins two letters, as in "can't", or two digits, as in "3.14" (UAX #29's MidLetter and
// MidNumLet).
bool joins_letters(utf8proc_int32_t code) {
  return code == '\'' || code == '.' || code == 0x2019 || code == 0x00B7 || code == 0x2027;
}

// Joins two digits only, as in "1,000" (MidNum).
bool joins_digits(utf8proc_int32_t code) {
  return code == ',' || code == ';' || joins_letters(code);
}

bool paragraph_end(utf8proc_int32_t code) {
  return code == '\n' || code == '\r' || code == 0x0085 || code == 0x2028 || code == 0x2029;
}

bool space(const Character& c) {
  return c.category == UTF8PROC_CATEGORY_ZS || c.code == '\t' || c.code == '\v' || c.code == '\f' ||
         paragraph_end(c.code);
}

// Ends a sentence without a following space, as Chinese and Japanese are written.
bool ideographic_stop(utf8proc_int32_t code) {
  return code == 0x3002 || code == 0xFF01 || code == 0xFF1F || code == 0xFF61;
}

bool sentence_stop(utf8proc_int32_t code) {
  return code == '.' || code == '!' || code == '?' || code == 0x203C || code == 0x2047 ||
         code == 0x2048 || code == 0x2049 || ideographic_stop(code);
}

// Closing brackets and quotation marks that stay with the sentence before them.
bool closes(const Character& c) {
  return c.category == UTF8PROC_CATEGORY_PE || c.category == UTF8PROC_CATEGORY_PF ||
         c.code == '"' || c.code == '\'';
}

std::vector<TextSpan> tokens(const std::vector<Character>& text) {
  std::vector<TextSpan> out;
  std::size_t i = 0;
  while (i < text.size()) {
    if (space(text[i])) {
      ++i;
      continue;
    }
    if (!starts_word(text[i])) {
      // Anything else is a grapheme cluster of its own, as ICU divides them: each punctuation
      // mark, and an emoji with its variation selector, skin tone or joined sequence.
      utf8proc_int32_t state = 0;
      auto next = i + 1;
      while (next < text.size() && !space(text[next]) &&
             !utf8proc_grapheme_break_stateful(text[next - 1].code, text[next].code, &state))
        ++next;
      out.push_back({text[i].start, text[next - 1].end});
      i = next;
      continue;
    }
    const auto start = text[i].start;
    // The word's last character, and its last base character: a combining mark or formatting
    // character extends the word but belongs to the character before it, so joins look past it,
    // as in "cafe\u0301's".
    std::size_t last = i;
    std::size_t base = i++;
    while (i < text.size()) {
      const auto& c = text[i];
      if (starts_word(c)) {
        last = base = i++;
        continue;
      }
      if (mark(c.category) || format(c)) {
        last = i++;
        continue;
      }
      if (i + 1 >= text.size()) break;
      const auto& before = text[base];
      const auto& after = text[i + 1];
      const bool between_letters = letter(before.category) && letter(after.category) &&
                                   joins_letters(c.code);
      const bool between_digits = numeric(before) && numeric(after) && joins_digits(c.code);
      if (!between_letters && !between_digits) break;
      last = base = i + 1;
      i += 2;
    }
    out.push_back({start, text[last].end});
  }
  return out;
}

std::vector<TextSpan> sentences(const std::vector<Character>& text) {
  std::vector<TextSpan> out;
  bool open = false;
  TextSpan current;
  const auto close = [&] {
    if (open && current.end > current.start) out.push_back(current);
    open = false;
  };
  std::size_t i = 0;
  while (i < text.size()) {
    const auto& c = text[i];
    if (space(c)) {
      if (paragraph_end(c.code)) close();
      ++i;
      continue;
    }
    if (!open) current = {c.start, c.end};
    open = true;
    current.end = c.end;
    if (!sentence_stop(c.code)) {
      ++i;
      continue;
    }
    // The stop, any further stops, then closing quotes or brackets, as in `"Really?!" she said`.
    // Any Chinese or Japanese stop in the run ends the sentence without a space, as in "!？".
    // A run of full stops alone may be an abbreviation; any other stop in it ends the sentence.
    bool ideographic = ideographic_stop(c.code);
    bool full_stops_only = c.code == '.';
    std::size_t next = i + 1;
    while (next < text.size() && (sentence_stop(text[next].code) || closes(text[next]))) {
      ideographic = ideographic || ideographic_stop(text[next].code);
      if (sentence_stop(text[next].code) && text[next].code != '.') full_stops_only = false;
      current.end = text[next].end;
      ++next;
    }
    bool ends = next == text.size() || ideographic;
    if (!ends && space(text[next])) {
      // A full stop before a lower-case word is an abbreviation, as in "e.g. this" (UAX #29 SB8).
      auto word = next;
      while (word < text.size() && space(text[word]) && !paragraph_end(text[word].code))
        ++word;
      ends = !full_stops_only || word == text.size() || text[word].category != UTF8PROC_CATEGORY_LL;
    }
    if (ends) close();
    i = next;
  }
  close();
  return out;
}

bool keycap_base(utf8proc_int32_t code) {
  return (code >= '0' && code <= '9') || code == '#' || code == '*';
}

} // namespace

std::vector<TextSpan> split_keycaps(std::string_view text, const std::vector<TextSpan>& tokens) {
  std::vector<TextSpan> out;
  out.reserve(tokens.size());
  for (const auto& token : tokens) {
    const auto piece = text.substr(token.start, token.end - token.start);
    // U+20E3 COMBINING ENCLOSING KEYCAP, which every keycap ends with.
    if (piece.find("\xE2\x83\xA3") == std::string_view::npos) {
      out.push_back(token);
      continue;
    }
    const auto all = characters(piece);
    const auto at = [&](std::size_t first, std::size_t last) {
      return TextSpan{token.start + all[first].start, token.start + all[last].end};
    };
    // Characters [first, last) of the token. Punctuation at a cut joined the keycap's digit to its
    // neighbour, as "." in "12.3️⃣"; with the keycap gone, each mark is a token of its own, and so
    // is a formatting character such as a soft hyphen, which would otherwise hide one.
    const auto rest = [&](std::size_t first, std::size_t last, bool cut_before, bool cut_after) {
      const auto punctuation = [&](std::size_t i) {
        return (all[i].category >= UTF8PROC_CATEGORY_PD && all[i].category <= UTF8PROC_CATEGORY_PO
               ) ||
               format(all[i]);
      };
      for (; cut_before && first < last && punctuation(first); ++first)
        out.push_back(at(first, first));
      auto end = last;
      while (cut_after && end > first && punctuation(end - 1))
        --end;
      if (first < end) out.push_back(at(first, end - 1));
      for (; end < last; ++end)
        out.push_back(at(end, end));
    };
    std::size_t from = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
      if (!keycap_base(all[i].code)) continue;
      auto cap = i + 1;
      if (cap < all.size() && all[cap].code == 0xFE0F) ++cap;
      if (cap >= all.size() || all[cap].code != 0x20E3) continue;
      rest(from, i, from > 0, true);
      out.push_back(at(i, cap));
      from = cap + 1;
      i = cap;
    }
    rest(from, all.size(), from > 0, false);
  }
  return out;
}

std::string_view trim_whitespace(std::string_view text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t first = text.size();
  std::size_t end = 0;
  for (std::size_t offset = 0; offset < text.size();) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) return text;
    const auto next = offset + static_cast<std::size_t>(length);
    if (!space({code, offset, next, utf8proc_category(code)})) {
      first = std::min(first, offset);
      end = next;
    }
    offset = next;
  }
  return end == 0 ? std::string_view{} : text.substr(first, end - first);
}

TextSegments fallback_segments(std::string_view text) {
  const auto all = characters(text);
  return {tokens(all), sentences(all)};
}

bool valid_text(std::string_view text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0 || code == 0) return false;
    offset += static_cast<std::size_t>(length);
  }
  return true;
}

std::size_t letter_count(std::string_view text) {
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t count = 0;
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) {
      ++offset;
      continue;
    }
    if (letter(utf8proc_category(code))) ++count;
    offset += static_cast<std::size_t>(length);
  }
  return count;
}

bool emoji_presentation(std::uint32_t code) {
  const auto ranges = emoji_presentation_ranges();
  const auto found = std::upper_bound(
      ranges.begin(),
      ranges.end(),
      code,
      [](std::uint32_t value, const CodeRange& range) {
        return value < range.first;
      }
  );
  return found != ranges.begin() && code <= std::prev(found)->last;
}

TokenKind token_kind(std::string_view token) {
  bool has_letter = false;
  bool has_digit = false;
  bool has_punctuation = false;
  bool pictograph = false;
  bool presentation = false;
  bool shown_as_emoji = false; // By default, without a variation selector.
  bool text_selector = false;
  bool keycap = false;
  int regional = 0;
  for (const auto& c : characters(token)) {
    has_letter = has_letter || letter(c.category);
    has_digit = has_digit || digit(c.category);
    has_punctuation = has_punctuation ||
                      (c.category >= UTF8PROC_CATEGORY_PC && c.category <= UTF8PROC_CATEGORY_PO);
    switch (utf8proc_get_property(c.code)->boundclass) {
    case UTF8PROC_BOUNDCLASS_EXTENDED_PICTOGRAPHIC:
    case UTF8PROC_BOUNDCLASS_E_ZWG:
      pictograph = true;
      break;
    case UTF8PROC_BOUNDCLASS_REGIONAL_INDICATOR:
      ++regional;
      break;
    default:
      break;
    }
    // A variation selector asking for emoji display, a zero-width joiner, or a skin tone.
    presentation = presentation || c.code == 0xFE0F || c.code == 0x200D ||
                   (c.code >= 0x1F3FB && c.code <= 0x1F3FF);
    keycap = keycap || c.code == 0x20E3;
    shown_as_emoji = shown_as_emoji || emoji_presentation(static_cast<std::uint32_t>(c.code));
    text_selector = text_selector || c.code == 0xFE0E;
  }
  if (keycap || regional >= 2 ||
      (pictograph && (presentation || (shown_as_emoji && !text_selector))))
    return TokenKind::Emoji;
  if (has_letter) return TokenKind::Word;
  if (has_digit) return TokenKind::Number;
  if (has_punctuation) return TokenKind::Punctuation;
  return TokenKind::Symbol;
}

} // namespace holder::text
