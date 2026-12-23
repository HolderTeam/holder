#include "text/VocabularyMatch.h"

#include "text/Unicode.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace holder::text {

namespace {

bool joins_words(std::string_view text) {
  return text == "-" || text == "_" || text == "/" || text == "'" || text == "\u2019";
}

bool inside(const TextSpan& span, const std::vector<TextSpan>& spans) {
  return std::any_of(spans.begin(), spans.end(), [&](const TextSpan& other) {
    return span.start < other.end && other.start < span.end;
  });
}

} // namespace

std::vector<VocabularyMatch> match_vocabulary(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences,
    const std::vector<TextSpan>& left_out,
    const std::vector<VocabularyEntry>& vocabulary
) {
  // The words and numbers that can match, each with whether it continues the run before it.
  struct Unit {
    std::size_t token = 0;
    bool joined = false;
  };
  std::vector<Unit> units;
  std::size_t sentence = 0;
  std::optional<std::size_t> run_sentence;
  bool divided = true; // Since the last unit.
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const auto& token = tokens[i];
    if (inside(token.source, left_out)) {
      divided = true;
      continue;
    }
    if (!token.unit) {
      if (!joins_words(token.text)) divided = true;
      continue;
    }
    while (sentence + 1 < sentences.size() && sentences[sentence].end <= token.start)
      ++sentence;
    const bool joined = !divided && !token.breaks_before && run_sentence == sentence;
    units.push_back({i, joined});
    run_sentence = sentence;
    divided = false;
  }

  // Entries by their first stem.
  std::unordered_map<std::string_view, std::vector<std::size_t>> by_first;
  for (std::size_t e = 0; e < vocabulary.size(); ++e)
    if (!vocabulary[e].stems.empty()) by_first[vocabulary[e].stems.front()].push_back(e);

  std::vector<std::optional<VocabularyMatch>> found(vocabulary.size());
  std::unordered_map<std::size_t, std::string> folded; // Of tokens, as needed.
  const auto folded_at = [&](std::size_t token) -> const std::string& {
    auto at = folded.find(token);
    if (at == folded.end()) at = folded.emplace(token, caseless_key(tokens[token].text)).first;
    return at->second;
  };
  for (std::size_t u = 0; u < units.size(); ++u) {
    const auto candidates = by_first.find(tokens[units[u].token].normalized);
    if (candidates == by_first.end()) continue;
    for (const auto e : candidates->second) {
      const auto& entry = vocabulary[e];
      const auto length = entry.stems.size();
      if (u + length > units.size()) continue;
      bool matches = true;
      for (std::size_t k = 1; k < length && matches; ++k)
        matches = units[u + k].joined && tokens[units[u + k].token].normalized == entry.stems[k];
      if (!matches) continue;
      bool exact = true;
      for (std::size_t k = 0; k < length && exact; ++k)
        exact = folded_at(units[u + k].token) == entry.folded[k];
      if (entry.exact_only && !exact) continue;
      const auto& first = tokens[units[u].token];
      const auto& last = tokens[units[u + length - 1].token];
      VocabularyOccurrence occurrence{{first.source.start, last.source.end}, first.weight, exact};
      for (std::size_t k = 1; k < length; ++k)
        occurrence.weight = std::max(occurrence.weight, tokens[units[u + k].token].weight);
      auto& match = found[e];
      if (!match) match = VocabularyMatch{e, false, {}};
      match->occurrences.push_back(occurrence);
    }
  }

  std::vector<VocabularyMatch> out;
  for (auto& match : found)
    if (match) out.push_back(std::move(*match));
  for (auto& match : out)
    for (const auto& occurrence : match.occurrences)
      match.exact = match.exact || occurrence.exact;
  return out;
}

void keep_longest(std::vector<VocabularyMatch>& matches) {
  // Every occurrence's span by start, with the furthest end of those starting earlier and of
  // those starting there, to find in one search those within a longer one.
  std::vector<TextSpan> spans;
  for (const auto& match : matches)
    for (const auto& occurrence : match.occurrences)
      spans.push_back(occurrence.source);
  std::sort(spans.begin(), spans.end(), [](const TextSpan& a, const TextSpan& b) {
    return a.start < b.start || (a.start == b.start && a.end < b.end);
  });
  std::vector<std::size_t> furthest_before(spans.size(), 0); // Of spans starting earlier.
  for (std::size_t i = 0, reach = 0; i < spans.size(); ++i) {
    if (i > 0 && spans[i].start != spans[i - 1].start) {
      for (auto j = i; j-- > 0 && spans[j].start == spans[i - 1].start;)
        reach = std::max(reach, spans[j].end);
    }
    furthest_before[i] = reach;
  }
  const auto covered = [&](const TextSpan& span) {
    // The last span starting where this one does ends furthest of those that start there.
    const auto at = std::upper_bound(
        spans.begin(),
        spans.end(),
        span.start,
        [](std::size_t start, const TextSpan& other) {
          return start < other.start;
        }
    );
    const auto last = static_cast<std::size_t>(at - spans.begin()) - 1;
    return spans[last].end > span.end || furthest_before[last] >= span.end;
  };
  for (auto& match : matches) {
    std::erase_if(match.occurrences, [&](const VocabularyOccurrence& occurrence) {
      return covered(occurrence.source);
    });
    match.exact = false;
    for (const auto& occurrence : match.occurrences)
      match.exact = match.exact || occurrence.exact;
  }
  std::erase_if(matches, [](const VocabularyMatch& match) {
    return match.occurrences.empty();
  });
}
} // namespace holder::text
