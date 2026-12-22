#include "api/KeyphraseText.h"
#include "api/ProjectTerms.h"

#include "capi/Context.h"
#include "index/TermCounts.h"
#include "project/ProjectRepo.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace holder::contract {

CardKeyphrases get_card_keyphrases(holder_context& context, const CardKeyphrasesRequest& request) {
  if (request.project_id.empty()) throw InvalidArgument("project_id must not be empty.");
  if (request.card_id.empty()) throw InvalidArgument("card_id must not be empty.");
  check_keyphrase_request(request.limit, request.max_words);
  check_term_budget(request.budget_ms);
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("Project not found.");
  auto card = holder::index::indexed_card_text(context.db, request.project_id, request.card_id);
  if (!card) throw NotFound("Card not found.");

  // The title as plain text weighed as a top heading, on one line, before the body as Markdown.
  std::replace(card->title.begin(), card->title.end(), '\n', ' ');
  std::replace(card->title.begin(), card->title.end(), '\r', ' ');
  const std::size_t title_start = 0;
  const std::size_t title_end = card->title.size();
  const std::size_t body_start = title_end + 2;
  // Tokenised as the project's cards are counted, so each term's rarity is its own.
  const auto language = counted_language(request.language);
  auto read = keyphrase_text(holder::text::titled_markdown_text(card->title, card->body), language);

  // Rarity across the project, by the counts term statistics keep.
  std::set<std::string> distinct;
  for (const auto& token : read.tokens)
    if (token.unit) distinct.insert(token.normalized);
  const std::vector<std::string> terms(distinct.begin(), distinct.end());
  const auto found = lookup_project_terms(
      context,
      request.project_id,
      language,
      terms,
      request.budget_ms,
      holder::index::CountedText{request.card_id, card->revision}
  );
  std::unordered_map<std::string, double> rarity;
  for (std::size_t i = 0; i < terms.size(); ++i)
    rarity.emplace(
        terms[i],
        holder::text::term_rarity(found.totals.counted_cards, found.totals.terms[i].cards)
    );

  CardKeyphrases result;
  result.language = language;
  result.stemmer = std::move(read.tokenized.stemmer);
  result.stopwords = std::move(read.tokenized.stopwords);
  result.segmenter = read.tokenized.segmenter.value_or("");
  result.version = holder::text::kKeyphraseVersion;
  result.text_version = read.tokenized.version;
  result.unicode_version = std::move(read.tokenized.unicode_version);
  result.live_cards = found.totals.live_cards;
  result.counted_cards = found.totals.counted_cards;
  result.complete = found.totals.complete;
  const auto span = [](std::size_t start, std::size_t end, std::size_t base) {
    return Span{static_cast<std::int32_t>(start - base), static_cast<std::int32_t>(end - base)};
  };
  for (auto& phrase : holder::text::rank_keyphrases(
           read.tokens,
           read.sentences,
           static_cast<std::size_t>(request.limit),
           static_cast<std::size_t>(request.max_words),
           &rarity
       )) {
    CardKeyphrase out{std::move(phrase.text), std::move(phrase.key), phrase.score, {}, {}};
    for (const auto& occurrence : phrase.occurrences) {
      // A heading ends its block, so no phrase runs from the title into the body.
      if (occurrence.start < title_end)
        out.title.push_back(span(occurrence.start, occurrence.end, title_start));
      else
        out.body.push_back(span(occurrence.start, occurrence.end, body_start));
    }
    result.keyphrases.push_back(std::move(out));
  }
  return result;
}

} // namespace holder::contract
