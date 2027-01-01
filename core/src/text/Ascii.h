#pragma once

// The plain letters, digits and spaces of ASCII. The functions of the same kind in <cctype> depend
// on the locale that the program around Core has set. On a Mac with UTF-8, as in Python, they take
// bytes of other characters for letters and spaces too, so that changing or trimming a text could
// cut a character in two.
namespace holder::text::ascii {

constexpr bool is_digit(int c) { return c >= '0' && c <= '9'; }
constexpr bool is_upper(int c) { return c >= 'A' && c <= 'Z'; }
constexpr bool is_letter(int c) { return is_upper(c) || (c >= 'a' && c <= 'z'); }
constexpr bool is_letter_or_digit(int c) { return is_letter(c) || is_digit(c); }
constexpr bool is_hex_digit(int c) {
  return is_digit(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}
constexpr bool is_space(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

// Anything but a letter stays as it is.
constexpr int to_lower(int c) { return is_upper(c) ? c - 'A' + 'a' : c; }
constexpr int to_upper(int c) { return is_letter(c) && !is_upper(c) ? c - 'a' + 'A' : c; }

} // namespace holder::text::ascii
