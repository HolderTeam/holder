#include "api/ProjectTerms.h"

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
// The longest a read may count for: a few thousand cards; the rest wait for the next read.
constexpr std::int32_t kMaxBudgetMs = 2000;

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

ProjectTerms lookup_project_terms(
    holder_context& context,
    const std::string& project_id,
    const std::optional<std::string>& requested,
    const std::vector<std::string>& terms,
    std::int32_t budget_ms,
    const std::optional<holder::index::CountedText>& with
) {
  check_term_budget(budget_ms);
  ProjectTerms out;
  out.language = counted_language(requested);
  // What tokenize would use for this language, without any text.
  out.scheme = tokenize({"", out.language, TokenizeRequestScheme::Stems});
  const holder::index::TermSetKey key{
      out.scheme.segmenter.value_or(""),
      out.language.value_or(""),
      out.scheme.version,
      out.scheme.unicode_version
  };
  const auto& language = out.language;
  if (budget_ms == 0) {
    out.totals = holder::index::TermCounts(context.db).peek(project_id, key, terms, with);
    return out;
  }
  out.totals = holder::index::TermCounts(context.db)
                   .lookup(
                       project_id,
                       key,
                       [&](const std::string& title, const std::string& body) {
                         std::map<std::string, std::int64_t> counts;
                         count_words(title, language, counts);
                         count_words(body, language, counts);
                         return counts;
                       },
                       terms,
                       std::chrono::steady_clock::now() + std::chrono::milliseconds(budget_ms),
                       with
                   );
  return out;
}

std::optional<std::string> counted_language(const std::optional<std::string>& requested) {
  if (!requested) return std::nullopt;
  auto code = holder::text::primary_subtag(*requested);
  if (code.empty()) return std::nullopt;
  return code;
}

void check_term_budget(std::int32_t budget_ms) {
  if (budget_ms < 0 || budget_ms > kMaxBudgetMs)
    throw InvalidArgument("budget_ms must be from 0 to 2,000.");
}

TermStatistics get_term_statistics(holder_context& context, const TermStatisticsRequest& request) {
  if (request.project_id.empty()) throw InvalidArgument("project_id must not be empty.");
  if (request.terms.size() > kMaxTerms) throw InvalidArgument("At most 1,000 terms at a time.");
  std::size_t bytes = 0;
  for (const auto& term : request.terms)
    bytes += term.size();
  if (bytes > kMaxTermBytes) throw InvalidArgument("The terms must total at most 64 KiB.");
  check_term_budget(request.budget_ms);
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("Project not found.");

  const auto found = lookup_project_terms(
      context,
      request.project_id,
      request.language,
      request.terms,
      request.budget_ms
  );
  const auto& totals = found.totals;
  TermStatistics out;
  out.language = found.language;
  out.segmenter = found.scheme.segmenter.value_or("");
  out.stemmer = found.scheme.stemmer;
  out.version = found.scheme.version;
  out.unicode_version = found.scheme.unicode_version;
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
