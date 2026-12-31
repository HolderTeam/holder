#include "api/KeyphraseText.h"
#include "api/ProjectTerms.h"

#include "capi/Context.h"
#include "card/CardTypes.h"
#include "card/TagExtractor.h"
#include "card/TagRepo.h"
#include "index/TermCounts.h"
#include "platform/Tx.h"
#include "platform/UserWork.h"
#include "project/ProjectRepo.h"
#include "text/Unicode.h"
#include "text/VocabularyMatch.h"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace holder::contract {

namespace {

constexpr std::int32_t kConnectionsVersion = 3;
// The most words a title may have to be matched: longer ones read as sentences, not names.
constexpr std::size_t kMaxTitleWords = 8;
// Entries tokenised at once; people's work is checked between batches.
constexpr std::size_t kBatch = 256;
// A mention in the title counts as much as this many in the body.
constexpr double kTitleWeight = 3.0;
// A tag counts as similar cards' when at least kMinCarriers of the kSimilarCards most similar found
// carry it, with this share of their scores: more in a small project, where fewer such tags are
// right. Chosen by trial: see issue #852.
constexpr std::int32_t kSimilarCards = 10;
constexpr std::size_t kMinCarriers = 2;
constexpr double kMinShare = 0.3;
constexpr double kMinShareSmall = 0.4;
constexpr std::int64_t kSmallProject = 1000;

struct Statement {
  sqlite3_stmt* stmt = nullptr;
  Statement(sqlite3* db, const char* sql) {
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
      throw std::runtime_error(sqlite3_errmsg(db)); // LCOV_EXCL_LINE
  }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;
  ~Statement() { sqlite3_finalize(stmt); }
  void bind(int index, const std::string& value) const {
    sqlite3_bind_text(stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
  }
  bool step() const { return sqlite3_step(stmt) == SQLITE_ROW; }
  std::string text(int column) const {
    const auto* value = sqlite3_column_text(stmt, column);
    return value ? reinterpret_cast<const char*>(value) : "";
  }
};

struct ProjectCard {
  std::string card_id;
  std::string title;
  bool listed = true; // Whether the main views show it.
};

// The project's live cards, most recently changed first, so they are matched first; card IDs
// are made in time order, so within one second the newest goes first.
std::vector<ProjectCard> live_cards(sqlite3* db, const std::string& project_id) {
  Statement read(
      db,
      "SELECT card_id, title, card_type FROM cards WHERE project_id = ? AND deleted_at IS NULL "
      "ORDER BY updated_at DESC, card_id DESC;"
  );
  read.bind(1, project_id);
  std::vector<ProjectCard> out;
  while (read.step()) {
    const auto type = read.text(2);
    out.push_back(
        {read.text(0),
         read.text(1),
         holder::card::has_trait(
             type.empty() ? std::nullopt : std::optional(type),
             holder::card::CardTrait::Listed
         )}
    );
  }
  return out;
}

// The cards in its own project that [card_id] links to.
std::unordered_set<std::string> linked_cards(
    sqlite3* db,
    const std::string& project_id,
    const std::string& card_id
) {
  Statement read(
      db,
      "SELECT to_card_id FROM card_links WHERE project_id = ? AND from_card_id = ? AND "
      "to_type = 'card' AND coalesce(target_project_id, project_id) = project_id;"
  );
  read.bind(1, project_id);
  read.bind(2, card_id);
  std::unordered_set<std::string> out;
  while (read.step())
    out.insert(read.text(0));
  return out;
}

// What an entry is: a tag, or a card's title.
struct Source {
  bool tag = false;
  std::size_t index = 0; // In the tags or the cards.
};

// A tag's words: its last part, split at - and _.
std::string tag_words(const std::string& tag) {
  std::string words = tag.substr(tag.rfind('/') == std::string::npos ? 0 : tag.rfind('/') + 1);
  std::replace(words.begin(), words.end(), '-', ' ');
  std::replace(words.begin(), words.end(), '_', ' ');
  return words;
}

// A tag that similar cards carry.
struct Carried {
  double share = 0; // Of the similar cards' scores.
  std::vector<CardSummary> cards;
};

// The tags enough of [similar] carry to suggest, whichever of them the card has.
std::map<std::string, Carried> carried_by(
    const holder::card::TagRepo& tags,
    const std::string& project_id,
    const SimilarCards& similar
) {
  double total = 0;
  std::map<std::string, Carried> out;
  for (const auto& item : similar.cards) {
    total += item.score;
    for (const auto& tag : tags.list_tags_for_card(project_id, item.card.card_id)) {
      auto& carried = out[tag];
      carried.share += item.score;
      carried.cards.push_back(item.card);
    }
  }
  const double least = similar.counted_cards < kSmallProject ? kMinShareSmall : kMinShare;
  std::erase_if(out, [&](auto& entry) {
    entry.second.share /= total;
    return entry.second.cards.size() < kMinCarriers || entry.second.share < least;
  });
  return out;
}

std::string one_line(std::string text) {
  std::replace(text.begin(), text.end(), '\n', ' ');
  std::replace(text.begin(), text.end(), '\r', ' ');
  return text;
}

} // namespace

CardConnections suggest_card_connections(
    holder_context& context,
    const CardConnectionsRequest& request
) {
  if (request.project_id.empty()) throw InvalidArgument("project_id must not be empty.");
  if (request.card_id.empty()) throw InvalidArgument("card_id must not be empty.");
  if (request.limit < 1 || request.limit > 50) throw InvalidArgument("limit must be from 1 to 50.");
  check_term_budget(request.budget_ms);
  if (!holder::project::ProjectRepo(context.db).get(request.project_id))
    throw NotFound("Project not found.");
  auto card = holder::index::indexed_card_text(context.db, request.project_id, request.card_id);
  if (!card) throw NotFound("Card not found.");

  // Read as card keyphrases read it: the title, then the body as Markdown.
  card->title = one_line(std::move(card->title));
  const std::size_t title_end = card->title.size();
  const std::size_t body_start = title_end + 2;
  const auto language = counted_language(request.language);
  const auto read =
      keyphrase_text(holder::text::titled_markdown_text(card->title, card->body), language);
  // Words within the card's own tags suggest nothing.
  std::vector<holder::text::TextSpan> left_out;
  if (holder::card::has_trait(card->card_type, holder::card::CardTrait::Taggable)) {
    for (const auto& occurrence : holder::core::extract_tag_occurrences(card->body))
      left_out.push_back({body_start + occurrence.byte_start, body_start + occurrence.byte_end});
  }

  // Counts the project's changed cards first, so what follows needn't.
  const auto similar = find_similar_cards(
      context,
      {request.project_id, request.card_id, request.language, kSimilarCards, request.budget_ms}
  );

  // The vocabulary: tags the card doesn't carry, and other cards' titles it doesn't link to.
  std::vector<std::string> tags;
  std::vector<ProjectCard> cards;
  std::unordered_map<std::string, int> same_title; // Live cards by caseless title.
  std::map<std::string, Carried> carried_by_similar;
  {
    holder::platform::Tx tx(context.db, holder::platform::Tx::Mode::Read);
    const holder::card::TagRepo tag_repo(context.db);
    const auto carried = tag_repo.list_tags_for_card(request.project_id, request.card_id);
    for (auto& [tag, count] : tag_repo.list_project_tags(request.project_id))
      if (std::find(carried.begin(), carried.end(), tag) == carried.end())
        tags.push_back(std::move(tag));
    carried_by_similar = carried_by(tag_repo, request.project_id, similar);
    for (const auto& tag : carried)
      carried_by_similar.erase(tag);
    const auto linked = linked_cards(context.db.handle(), request.project_id, request.card_id);
    for (auto& other : live_cards(context.db.handle(), request.project_id)) {
      if (other.card_id == request.card_id) continue;
      other.title = one_line(std::move(other.title));
      ++same_title[holder::text::caseless_key(other.title)];
      if (other.listed && !linked.contains(other.card_id)) cards.push_back(std::move(other));
    }
    tx.commit();
  }
  std::vector<std::pair<Source, std::string>> texts;
  texts.reserve(tags.size() + cards.size());
  for (std::size_t i = 0; i < tags.size(); ++i)
    texts.push_back({{true, i}, tag_words(tags[i])});
  for (std::size_t i = 0; i < cards.size(); ++i)
    texts.push_back({{false, i}, cards[i].title});

  // Matched in batches, each tokenised in one call; between them, people's work goes first.
  std::vector<holder::text::VocabularyMatch> found_matches;
  std::vector<holder::text::VocabularyEntry> entries; // Of the matches, by match.entry.
  std::vector<Source> sources; // The same.
  bool checked_all = true;
  for (std::size_t from = 0; from < texts.size(); from += kBatch) {
    if (from > 0 && holder::platform::user_work_waiting()) {
      checked_all = false;
      break;
    }
    const auto to = std::min(texts.size(), from + kBatch);
    std::string joined;
    std::vector<std::size_t> starts;
    for (auto i = from; i < to; ++i) {
      starts.push_back(joined.size());
      joined += texts[i].second;
      joined += '\n';
    }
    const auto tokenized = tokenize({joined, language, TokenizeRequestScheme::Stems});
    std::vector<holder::text::VocabularyEntry> batch(to - from);
    std::vector<bool> words(to - from, false); // Has a word that isn't a stopword.
    std::vector<bool> too_long(to - from, false);
    for (const auto& token : tokenized.tokens) {
      if (token.kind != TokenKind::Word && token.kind != TokenKind::Number) continue;
      const auto at = static_cast<std::size_t>(
          std::upper_bound(starts.begin(), starts.end(), static_cast<std::size_t>(token.start)) -
          starts.begin() - 1
      );
      auto& entry = batch[at];
      entry.stems.push_back(token.normalized);
      entry.folded.push_back(holder::text::caseless_key(token.text));
      if (token.kind == TokenKind::Word && !token.stopword) words[at] = true;
    }
    for (std::size_t i = 0; i < batch.size(); ++i) {
      const auto& source = texts[from + i].first;
      if (!source.tag && batch[i].stems.size() > kMaxTitleWords) too_long[i] = true;
      // One word names a card only as written: a stem alone makes a poor link.
      batch[i].exact_only = !source.tag && batch[i].stems.size() == 1;
      if (!words[i] || too_long[i]) batch[i].stems.clear();
    }
    for (auto& match :
         holder::text::match_vocabulary(read.tokens, read.sentences, left_out, batch)) {
      sources.push_back(texts[from + match.entry].first);
      entries.push_back(std::move(batch[match.entry]));
      match.entry = entries.size() - 1;
      found_matches.push_back(std::move(match));
    }
  }
  // Across every batch, so where an entry was matched never changes what is suggested.
  holder::text::keep_longest(found_matches);
  std::vector<std::pair<Source, holder::text::VocabularyMatch>> matches;
  for (auto& match : found_matches)
    matches.emplace_back(sources[match.entry], std::move(match));

  // Rarity across the project of each matched word that isn't a stopword.
  std::set<std::string> distinct;
  for (const auto& [source, match] : matches)
    for (const auto& stem : entries[match.entry].stems)
      distinct.insert(stem);
  const std::vector<std::string> terms(distinct.begin(), distinct.end());
  const auto found = lookup_project_terms(
      context,
      request.project_id,
      language,
      terms,
      0,
      holder::index::CountedText{request.card_id, card->revision}
  );
  std::unordered_map<std::string, double> rarity;
  for (std::size_t i = 0; i < terms.size(); ++i)
    rarity.emplace(
        terms[i],
        holder::text::term_rarity(found.totals.counted_cards, found.totals.terms[i].cards)
    );

  // How strongly the card mentions each: rarer words, more mentions, earlier, score higher.
  const double length = std::max<double>(
      1.0,
      static_cast<double>(read.tokens.empty() ? 1 : read.tokens.back().source.end)
  );
  struct Ranked {
    Source source;
    bool exact = false;
    double score = 0;
    std::size_t first = 0;
    std::vector<Span> title;
    std::vector<Span> body;
    bool title_exact = false; // An occurrence in the title is as written.
  };
  std::vector<Ranked> ranked;
  for (const auto& [source, match] : matches) {
    const auto& stems = entries[match.entry].stems;
    double mean = 0;
    for (const auto& stem : stems)
      mean += rarity.at(stem);
    mean /= static_cast<double>(stems.size());
    double mentions = 0;
    Ranked out{source, match.exact, 0, match.occurrences.front().source.start, {}, {}};
    for (const auto& occurrence : match.occurrences) {
      const auto start = occurrence.source.start;
      const auto end = occurrence.source.end;
      if (start < title_end) {
        mentions += kTitleWeight;
        out.title_exact = out.title_exact || occurrence.exact;
        out.title.push_back({static_cast<std::int32_t>(start), static_cast<std::int32_t>(end)});
      } else {
        mentions += occurrence.weight;
        out.body.push_back(
            {static_cast<std::int32_t>(start - body_start),
             static_cast<std::int32_t>(end - body_start)}
        );
      }
    }
    const double early = 1 + 0.5 * (1 - static_cast<double>(out.first) / length);
    const double strength = mean * std::log2(1 + mentions) * early;
    out.score = strength / (1 + strength);
    ranked.push_back(std::move(out));
  }
  const auto name = [&](const Source& source) -> const std::string& {
    return source.tag ? tags[source.index] : cards[source.index].title;
  };
  std::sort(ranked.begin(), ranked.end(), [&](const Ranked& a, const Ranked& b) {
    return std::tuple(!a.exact, -a.score, a.first, name(a.source)) <
           std::tuple(!b.exact, -b.score, b.first, name(b.source));
  });

  CardConnections result;
  result.language = language;
  result.version = kConnectionsVersion;
  result.live_cards = found.totals.live_cards;
  result.counted_cards = found.totals.counted_cards;
  result.complete = checked_all && found.totals.complete && similar.complete;
  const auto limit = static_cast<std::size_t>(request.limit);
  // Tags the card mentions and similar cards carry come first, then those its title names exactly,
  // which many tags of similar cards must not push out; then the rest similar cards carry, and the
  // others it mentions, as ranked.
  struct TagChoice {
    int group = 0;
    double share = 0;
    SuggestedTag tag;
  };
  std::vector<TagChoice> chosen;
  for (auto& item : ranked) {
    if (item.source.tag) {
      TagChoice choice{
          item.title_exact ? 1 : 3,
          0,
          {tags[item.source.index],
           SuggestedTagFoundBy::Vocabulary,
           item.exact,
           item.score,
           std::move(item.title),
           std::move(item.body),
           {}}
      };
      if (const auto by = carried_by_similar.find(choice.tag.tag); by != carried_by_similar.end()) {
        choice.group = 0;
        choice.share = by->second.share;
        choice.tag.similar_cards = std::move(by->second.cards);
        carried_by_similar.erase(by);
      }
      chosen.push_back(std::move(choice));
    } else {
      if (result.links.size() == limit) continue;
      auto& target = cards[item.source.index];
      result.links.push_back(
          {{target.card_id, target.title, std::nullopt},
           same_title[holder::text::caseless_key(target.title)] > 1,
           SuggestedLinkFoundBy::Vocabulary,
           item.exact,
           item.score,
           std::move(item.title),
           std::move(item.body)}
      );
    }
  }
  for (auto& [tag, by] : carried_by_similar)
    chosen.push_back(
        {2, by.share, {tag, SuggestedTagFoundBy::Similar, false, 0, {}, {}, std::move(by.cards)}}
    );
  std::stable_sort(chosen.begin(), chosen.end(), [](const TagChoice& a, const TagChoice& b) {
    return std::tuple(a.group, -a.share) < std::tuple(b.group, -b.share);
  });
  if (chosen.size() > limit) chosen.resize(limit);
  for (auto& choice : chosen)
    result.tags.push_back(std::move(choice.tag));
  return result;
}

} // namespace holder::contract
