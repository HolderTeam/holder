#pragma once

// The opaque cursors of the contract's card pages.

#include "api/Contract.h"

#include "card/CardRepo.h"

#include <nlohmann/json.hpp>

#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace holder::contract {

// Cursors are the hex of a JSON object naming the query they continue, so a cursor cannot be
// used with a different project, filter or order. The daemon's card page uses the same format,
// and so does a recovery snapshot's.
inline std::string encode_cursor(const nlohmann::json& value) {
  constexpr char hex[] = "0123456789abcdef";
  std::string result;
  for (const char character : value.dump()) {
    const auto byte = static_cast<unsigned char>(character);
    result += hex[byte >> 4];
    result += hex[byte & 15];
  }
  return result;
} // LCOV_EXCL_LINE - GCC unwind continuation only; body remains measured.

namespace cursor_detail {

inline std::string to_hex(std::string_view bytes) {
  constexpr char hex[] = "0123456789abcdef";
  std::string out;
  for (const char character : bytes) {
    const auto byte = static_cast<unsigned char>(character);
    out += hex[byte >> 4];
    out += hex[byte & 15];
  }
  return out;
}

inline std::string from_hex(std::string_view text) {
  if (text.size() % 2) throw InvalidArgument("invalid cursor");
  const auto digit = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    throw InvalidArgument("invalid cursor");
  };
  std::string out;
  for (std::size_t i = 0; i < text.size(); i += 2)
    out += static_cast<char>((digit(text[i]) << 4) | digit(text[i + 1]));
  return out;
}

inline long long integer(const nlohmann::json& value) {
  if (!value.is_number_integer() ||
      (value.is_number_unsigned() &&
       value.get<unsigned long long>() >
           static_cast<unsigned long long>(std::numeric_limits<long long>::max())))
    throw InvalidArgument("invalid cursor");
  return value.get<long long>();
}

} // namespace cursor_detail

/// The JSON a page cursor carries: the query, the card ID, and only what [order] seeks by. A
/// title key travels as hex, so every byte costs the same whatever it is, and a title-order
/// cursor stays within the contract's 8192 characters for any title.
inline nlohmann::json cursor_fields(
    const nlohmann::json& scope,
    holder::card::CardPageOrder order,
    const holder::card::CardPageCursor& cursor
) {
  nlohmann::json out = {{"version", 1}, {"query", scope}, {"card_id", cursor.card_id}};
  switch (order) {
  case holder::card::CardPageOrder::UpdatedDesc:
    out["updated_at"] = *cursor.updated_at;
    break;
  case holder::card::CardPageOrder::SortKeyAsc:
    out["sort_key"] = *cursor.sort_key;
    break;
  case holder::card::CardPageOrder::CreatedDesc:
    out["created_at"] = *cursor.created_at;
    break;
  case holder::card::CardPageOrder::TitleAsc:
    out["title_key"] = cursor_detail::to_hex(*cursor.title_key);
    break;
  case holder::card::CardPageOrder::CardIdAsc:
    break;
  }
  return out;
}

inline holder::card::CardPageCursor decode_cursor(
    const std::string& cursor,
    const nlohmann::json& scope,
    holder::card::CardPageOrder order
) {
  try {
    const auto decoded = nlohmann::json::parse(cursor_detail::from_hex(cursor));
    if (decoded.at("version") != 1 || decoded.at("query") != scope)
      throw InvalidArgument("the cursor belongs to a different query");
    const auto id = decoded.at("card_id").get<std::string>();
    if (id.empty()) throw InvalidArgument("invalid cursor");
    holder::card::CardPageCursor result{id, std::nullopt};
    switch (order) {
    case holder::card::CardPageOrder::UpdatedDesc:
      result.updated_at = cursor_detail::integer(decoded.at("updated_at"));
      break;
    case holder::card::CardPageOrder::SortKeyAsc: {
      const auto& key = decoded.at("sort_key");
      if (!key.is_number()) throw InvalidArgument("invalid cursor");
      result.sort_key = key.get<double>();
      break;
    }
    case holder::card::CardPageOrder::CreatedDesc:
      result.created_at = cursor_detail::integer(decoded.at("created_at"));
      break;
    case holder::card::CardPageOrder::TitleAsc: {
      const auto& key = decoded.at("title_key");
      if (!key.is_string()) throw InvalidArgument("invalid cursor");
      result.title_key = cursor_detail::from_hex(key.get<std::string>());
      break;
    }
    case holder::card::CardPageOrder::CardIdAsc:
      break;
    }
    return result;
  } catch (const nlohmann::json::exception&) {
    throw InvalidArgument("invalid cursor");
  }
}

} // namespace holder::contract
