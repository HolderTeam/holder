#pragma once

#include "api/Contract.h"
#include "text/Keyphrases.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace holder::contract {

/// A text's tokens, as keyphrase extraction reads them.
struct KeyphraseText {
  Tokenization tokenized; ///< What tokenize reported; its tokens are moved into tokens.
  std::vector<holder::text::KeyphraseToken> tokens;
  std::vector<holder::text::TextSpan> sentences;
};

/// Refuses a limit or a length out of range.
void check_keyphrase_request(std::int32_t limit, std::int32_t max_words);

/// [text]'s tokens by tokenize's stems scheme, with their sources and weights: for Markdown,
/// those of its plain text.
KeyphraseText keyphrase_text(
    const std::string& text,
    bool markdown,
    const std::optional<std::string>& language
);

/// The same for Markdown already read as plain text, such as a card's titled text.
KeyphraseText keyphrase_text(
    const holder::text::MarkdownText& parsed,
    const std::optional<std::string>& language
);

} // namespace holder::contract
