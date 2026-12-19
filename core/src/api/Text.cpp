#include "api/Contract.h"

#include "text/Tokenize.h"

#include <limits>

namespace holder::contract {

Tokenization tokenize(const TokenizeRequest& request) {
  // index is the only scheme, and it doesn't depend on language.
  const auto& input = request.text;
  if (input.size() > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
    throw InvalidArgument("Text is too long to tokenize.");
  Tokenization result{TokenizationScheme::Index, std::nullopt, {}};
  for (auto& token : holder::text::index_tokens(input)) {
    result.tokens.push_back(
        {static_cast<std::int32_t>(token.start),
         static_cast<std::int32_t>(token.end),
         input.substr(token.start, token.end - token.start),
         std::move(token.normalized)}
    );
  }
  return result;
}

} // namespace holder::contract
