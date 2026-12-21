#include "api/Contract.h"

#include "capi/Context.h"
#include "index/TermCounts.h"
#include "project/ProjectRepo.h"
#include "text/Stem.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace holder::contract {
namespace {

constexpr std::size_t kMaxTerms = 1000;
constexpr std::size_t kMaxTermBytes = 64 * 1024;
// Long enough to count a few thousand cards; the rest wait for the next read.
constexpr auto kBudget = std::chrono::seconds(2);

void count_words(
    const std::string& text,
    const std::optional<std::string>& language,
    std::map<std::string, std::int64_t>& out
) {
  if (text.empty()) return;
  Tokenization tokens;
  try {
    tokens = tokenize({text, language, TokenizeRequestScheme::Stems});
  } catch (const InvalidArgument&) {
    return; // Text tokenize refuses holds no terms.
  }
  for (auto& token : tokens.tokens)
    if (token.kind == TokenKind::Word || token.kind == TokenKind::Number)
      ++out[std::move(token.normalized)];
}

} // namespace

TermStatistics get_term_statistics(holder_context& context, const TermStatisticsRequest& request) {
  if (request.project_id.empty()) throw InvalidArgument("project_id must not be empty.");
  if (request.terms.size() > kMaxTerms) throw InvalidArgument("At most 1,000 terms at a time.");
  std::size_t bytes = 0;
  for (const auto& term : request.terms)
    bytes += term.size();
  if (bytes > kMaxTermBytes) throw InvalidArgument("The terms must total at most 64 KiB.");
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("Project not found.");

  // Counts follow the primary subtag, so equivalent tags share them; anything else is none.
  std::optional<std::string> language;
  if (request.language) {
    auto code = holder::text::primary_subtag(*request.language);
    if (!code.empty()) language = std::move(code);
  }
  // What tokenize would use for this language, without any text.
  const auto scheme = tokenize({"", language, TokenizeRequestScheme::Stems});
  const holder::index::TermSetKey key{
      scheme.segmenter.value_or(""),
      language.value_or(""),
      scheme.version,
      scheme.unicode_version
  };
  const auto totals = holder::index::TermCounts(context.db)
                          .lookup(
                              request.project_id,
                              key,
                              [&](const std::string& title, const std::string& body) {
                                std::map<std::string, std::int64_t> out;
                                count_words(title, language, out);
                                count_words(body, language, out);
                                return out;
                              },
                              request.terms,
                              std::chrono::steady_clock::now() + kBudget
                          );

  TermStatistics out;
  out.language = language;
  out.segmenter = key.segmenter;
  out.stemmer = scheme.stemmer;
  out.version = scheme.version;
  out.unicode_version = scheme.unicode_version;
  out.live_cards = totals.live_cards;
  out.counted_cards = totals.counted_cards;
  out.distinct_terms = totals.distinct_terms;
  out.occurrences = totals.occurrences;
  out.complete = totals.complete;
  for (std::size_t i = 0; i < request.terms.size(); ++i)
    out.terms.push_back({request.terms[i], totals.terms[i].cards, totals.terms[i].occurrences});
  return out;
}

} // namespace holder::contract
