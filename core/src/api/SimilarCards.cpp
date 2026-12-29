#include "index/SimilarCards.h"
#include "api/ProjectTerms.h"

#include "capi/Context.h"
#include "index/TermCounts.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace holder::contract {
namespace {

constexpr std::int32_t kSimilarityVersion = 1;
// Up to this many cards, comparing every one takes a phone no longer than searching first.
constexpr std::int64_t kCompareEveryCard = 1000;
// How many of the card's rarest words to search for.
constexpr std::size_t kSearchWords = 20;

// One of the card's terms: how it is written, first as it first occurs.
struct Term {
  std::vector<std::string> written;
  bool stopword = true; // Wherever it occurs.
  bool joined = false; // Touches the word before or after it, as Chinese and Thai words do.
};

void read_words(
    const std::string& text,
    const std::optional<std::string>& language,
    std::map<std::string, std::int64_t>& counts,
    std::unordered_map<std::string, Term>& terms
) {
  if (text.empty()) return;
  Tokenization read;
  try {
    read = tokenize({text, language, TokenizeRequestScheme::Stems});
  } catch (const InvalidArgument&) {
    return; // Text tokenize refuses holds no terms.
  }
  const Token* before = nullptr;
  Term* term_before = nullptr;
  for (const auto& token : read.tokens) {
    if (token.kind != TokenKind::Word && token.kind != TokenKind::Number) continue;
    ++counts[token.normalized];
    auto& term = terms[token.normalized];
    if (std::find(term.written.begin(), term.written.end(), token.text) == term.written.end())
      term.written.push_back(token.text);
    term.stopword = term.stopword && token.stopword;
    if (before && before->end == token.start && before->kind == TokenKind::Word &&
        token.kind == TokenKind::Word)
      term.joined = term_before->joined = true;
    before = &token;
    term_before = &term;
  }
}

} // namespace

SimilarCards find_similar_cards(holder_context& context, const SimilarCardsRequest& request) {
  if (request.project_id.empty()) throw InvalidArgument("project_id must not be empty.");
  if (request.card_id.empty()) throw InvalidArgument("card_id must not be empty.");
  if (request.limit < 1 || request.limit > 50) throw InvalidArgument("limit must be from 1 to 50.");
  check_term_budget(request.budget_ms);
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("Project not found.");
  const auto card =
      holder::index::indexed_card_text(context.db, request.project_id, request.card_id);
  if (!card) throw NotFound("Card not found.");

  // Its words, as the project's cards are counted.
  const auto language = counted_language(request.language);
  holder::index::SimilarityQuery query{request.project_id, request.card_id, {}, {}, {}};
  std::unordered_map<std::string, Term> written;
  read_words(card->title, language, query.terms, written);
  read_words(card->prompt, language, query.terms, written);
  read_words(card->body, language, query.terms, written);

  std::vector<std::string> terms;
  for (const auto& [term, occurrences] : query.terms) {
    if (written.at(term).stopword)
      query.plain.insert(term);
    else
      terms.push_back(term);
  }
  const auto found = lookup_project_terms(
      context,
      request.project_id,
      language,
      terms,
      request.budget_ms,
      holder::index::CountedText{request.card_id, card->revision}
  );

  SimilarCards result;
  result.language = language;
  result.version = kSimilarityVersion;
  result.live_cards = found.totals.live_cards;
  result.counted_cards = found.totals.counted_cards;
  result.complete = found.totals.complete;
  if (terms.empty() || found.totals.counted_cards == 0) return result;

  // The rarest first; one that only this card holds finds nothing.
  std::vector<std::pair<std::int64_t, std::string>> rarest;
  std::size_t joined = 0;
  for (std::size_t i = 0; i < terms.size(); ++i) {
    if (written.at(terms[i]).joined) ++joined;
    if (found.totals.terms[i].cards > (found.totals.complete ? 1 : 0))
      rarest.emplace_back(found.totals.terms[i].cards, terms[i]);
  }
  if (rarest.empty()) return result;
  // The search index keeps text written without spaces whole, so it can't find words in it.
  if (found.totals.counted_cards > kCompareEveryCard && joined * 2 <= terms.size()) {
    std::sort(rarest.begin(), rarest.end());
    if (rarest.size() > kSearchWords) rarest.resize(kSearchWords);
    for (const auto& [cards, term] : rarest)
      for (const auto& word : written.at(term).written)
        query.words.push_back(word);
  }
  const holder::index::TermSetKey key{
      found.scheme.segmenter.value_or(""),
      language.value_or(""),
      found.scheme.version,
      found.scheme.unicode_version
  };
  auto similar =
      holder::index::find_similar(context.db, key, query, static_cast<std::size_t>(request.limit));
  // Counts may have changed since they were looked up.
  result.complete = result.complete && similar.finished &&
                    similar.counted_cards == result.counted_cards;
  for (auto& match : similar.cards) {
    SimilarCard out{
        {std::move(match.card_id), std::move(match.title), std::nullopt},
        match.score,
        {}
    };
    for (const auto& term : match.shared)
      out.shared.push_back(written.at(term).written.front());
    result.cards.push_back(std::move(out));
  }
  return result;
}

} // namespace holder::contract
