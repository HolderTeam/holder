#pragma once

#include <cstddef>
#include <string>
#include <string_view>

// Reading a title out of text, without a model. Cards and AI threads share these.
namespace holder::ai::title_text {

constexpr std::size_t max_title_bytes = 60;

std::string lower_copy(std::string value);
std::string trim_copy(const std::string& input);
// At most [max_bytes] of [text], cut at a character boundary.
std::string_view utf8_prefix(std::string_view text, std::size_t max_bytes);

// [value] without list markers, quotes, Markdown emphasis or a final stop, cut to fit.
std::string clean_title_text(std::string value);
bool valid_suggested_title(const std::string& title);

// The Markdown heading [body] opens with, or empty. A first line that repeats [current_title] is
// passed over.
std::string title_from_opening_heading(const std::string& body, const std::string& current_title);
// The first sentence of [text] with enough words to describe it, or empty if it is too long.
std::string title_from_opening_sentence(const std::string& text);

std::string first_sentence(const std::string& text);
std::string first_words_title(const std::string& text, std::size_t max_words);

} // namespace holder::ai::title_text
