#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace holder::text {

/// The FTS5 tokenizer that Holder's search tables declare.
inline constexpr std::string_view kIndexTokenizer = "unicode61";

/// FTS5 stores at most this many bytes of a term (FTS5_MAX_TOKEN_SIZE), cutting at a byte.
inline constexpr std::size_t kIndexMaxTermBytes = 32768;

struct IndexToken {
  std::size_t start = 0; ///< Byte offset of the token's first byte.
  std::size_t end = 0; ///< Byte offset just past the token's last byte.
  std::string normalized; ///< Cut at the last whole character within kIndexMaxTermBytes.
};

/// [text]'s tokens as Holder's search index produces them, using SQLite's own FTS5 tokenizer.
std::vector<IndexToken> index_tokens(std::string_view text);

} // namespace holder::text
