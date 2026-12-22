#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace holder::text {

/// One of HTML's named character references, such as eacute for &eacute;.
struct HtmlEntity {
  std::string_view name; ///< Without & and ;.
  std::string_view text; ///< The UTF-8 it stands for.
};

/// HTML's named character references, sorted by name. Generated from the contract's data
/// (HtmlEntityData.cpp).
std::span<const HtmlEntity> html_entities();

/// The UTF-8 a character reference such as &eacute;, &#233; or &#xE9; stands for, as CommonMark
/// reads it: an unknown name is none, and a number that is no character is U+FFFD.
std::optional<std::string> decode_character_reference(std::string_view reference);

} // namespace holder::text
