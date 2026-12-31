#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace holder::privacy {

/// The fewest characters a password for a new file may have, once normalised. Opening has no
/// minimum.
constexpr std::size_t kMinPasswordCharacters = 12;

/// The one form of a password that keys are made from, so that nobody has to remember how they
/// typed it: without white space or invisible characters, with A to Z in lower case, and with
/// accents and compatibility forms composed (NFKC). Everything else counts, such as digits and
/// punctuation. Text that isn't valid UTF-8, or of which nothing is left, is std::invalid_argument.
/// Only Core does this: apps pass on what was typed. tests/data/password_vectors.json has examples.
std::string normalize_password(std::string_view typed);

/// How many characters (code points) a normalised password has.
std::size_t password_characters(std::string_view normalized);

/// The words [generate_password] chooses from.
std::span<const std::string_view> password_words();

/// A new password: six words with single spaces between, each chosen evenly and independently
/// with libsodium. That is about 77 bits.
std::string generate_password();

} // namespace holder::privacy
