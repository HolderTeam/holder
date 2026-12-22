#include "text/Keyphrases.h"

#include "text/HtmlEntities.h"

#include <md4c.h>
#include <utf8proc.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace holder::text {

namespace {

struct Term {
  bool stop = false;
  std::int64_t occurrences = 0;
  std::vector<std::size_t> sentences;
  std::int64_t upper = 0; // Capitalised, away from its sentence's first word.
  std::int64_t acronyms = 0;
  std::vector<std::string> left;
  std::vector<std::string> right;
  double score = 0;
};

struct Candidate {
  std::vector<std::string> terms;
  double weight = 0;
  std::vector<std::pair<std::string, std::int64_t>> spellings; // In the order first seen.
  std::vector<TextSpan> occurrences;
};

std::vector<utf8proc_int32_t> code_points(std::string_view text) {
  std::vector<utf8proc_int32_t> out;
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(text.data());
  std::size_t offset = 0;
  while (offset < text.size()) {
    utf8proc_int32_t code = 0;
    const auto length = utf8proc_iterate(
        bytes + offset,
        static_cast<utf8proc_ssize_t>(text.size() - offset),
        &code
    );
    if (length <= 0) {
      ++offset;
      continue;
    }
    out.push_back(code);
    offset += static_cast<std::size_t>(length);
  }
  return out;
}

bool is_letter(utf8proc_int32_t code) {
  const auto category = utf8proc_category(code);
  return category >= UTF8PROC_CATEGORY_LU && category <= UTF8PROC_CATEGORY_LO;
}

bool capitalised(std::string_view text) {
  const auto codes = code_points(text);
  if (codes.empty()) return false;
  const auto category = utf8proc_category(codes.front());
  return category == UTF8PROC_CATEGORY_LU || category == UTF8PROC_CATEGORY_LT;
}

bool acronym(std::string_view text) {
  int letters = 0;
  for (const auto code : code_points(text)) {
    if (!is_letter(code)) continue;
    if (utf8proc_category(code) == UTF8PROC_CATEGORY_LL) return false;
    ++letters;
  }
  return letters >= 2;
}

double median(std::vector<std::size_t> values) {
  std::sort(values.begin(), values.end());
  const auto middle = values.size() / 2;
  if (values.size() % 2) return static_cast<double>(values[middle]);
  return static_cast<double>(values[middle - 1] + values[middle]) / 2;
}

std::set<std::string> trigrams(const std::string& key) {
  // Byte offsets of each code point, and the end.
  std::vector<std::size_t> starts;
  const auto* bytes = reinterpret_cast<const utf8proc_uint8_t*>(key.data());
  std::size_t offset = 0;
  while (offset < key.size()) {
    starts.push_back(offset);
    utf8proc_int32_t code = 0;
    const auto length =
        utf8proc_iterate(bytes + offset, static_cast<utf8proc_ssize_t>(key.size() - offset), &code);
    offset += length > 0 ? static_cast<std::size_t>(length) : 1;
  }
  starts.push_back(key.size());
  const auto count = starts.size() - 1;
  if (count < 3) return {key};
  std::set<std::string> out;
  for (std::size_t i = 0; i + 3 <= count; ++i)
    out.insert(key.substr(starts[i], starts[i + 3] - starts[i]));
  return out;
}

bool similar(const std::set<std::string>& a, const std::set<std::string>& b) {
  std::size_t common = 0;
  for (const auto& gram : a)
    common += b.count(gram);
  return static_cast<double>(2 * common) / static_cast<double>(a.size() + b.size()) >=
         kKeyphraseSimilarity;
}

bool contains(const std::vector<std::string>& words, const std::vector<std::string>& part) {
  if (part.size() > words.size()) return false;
  for (std::size_t i = 0; i + part.size() <= words.size(); ++i)
    if (std::equal(part.begin(), part.end(), words.begin() + static_cast<std::ptrdiff_t>(i)))
      return true;
  return false;
}

std::string joined(const std::vector<std::string>& words) {
  std::string out;
  for (const auto& word : words) {
    if (!out.empty()) out += ' ';
    out += word;
  }
  return out;
}

// Each token's sentence: the first that ends after the token starts.
std::vector<std::size_t> sentence_indices(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences
) {
  std::vector<std::size_t> out;
  out.reserve(tokens.size());
  std::size_t at = 0;
  for (const auto& token : tokens) {
    while (at + 1 < sentences.size() && sentences[at].end <= token.start)
      ++at;
    out.push_back(at);
  }
  return out;
}

// Runs of adjacent words and numbers within one sentence, unbroken by Markdown.
std::vector<std::vector<std::size_t>> runs(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<std::size_t>& sentence_of
) {
  std::vector<std::vector<std::size_t>> out;
  bool open = false;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    if (!tokens[i].unit) {
      open = false;
      continue;
    }
    if (open) {
      const auto last = out.back().back();
      if (last + 1 != i || sentence_of[last] != sentence_of[i] || tokens[i].breaks_before)
        open = false;
    }
    if (!open) {
      out.emplace_back();
      open = true;
    }
    out.back().push_back(i);
  }
  return out;
}

} // namespace

std::vector<FoundKeyphrase> rank_keyphrases(
    const std::vector<KeyphraseToken>& tokens,
    const std::vector<TextSpan>& sentences,
    std::size_t limit,
    std::size_t max_words,
    const std::unordered_map<std::string, double>* rarity
) {
  const auto sentence_of = sentence_indices(tokens, sentences);
  const auto found = runs(tokens, sentence_of);
  const auto sentence_count = static_cast<double>(std::max<std::size_t>(1, sentences.size()));

  // Each term, in the order first seen.
  std::vector<Term> terms;
  std::unordered_map<std::string, std::size_t> term_index;
  std::unordered_set<std::size_t> first_in_sentence;
  {
    std::unordered_set<std::size_t> seen;
    for (std::size_t i = 0; i < tokens.size(); ++i)
      if (tokens[i].unit && seen.insert(sentence_of[i]).second) first_in_sentence.insert(i);
  }
  for (const auto& run : found) {
    for (std::size_t k = 0; k < run.size(); ++k) {
      const auto& token = tokens[run[k]];
      const auto [at, added] = term_index.emplace(token.normalized, terms.size());
      if (added) terms.emplace_back();
      auto& term = terms[at->second];
      term.stop = term.stop || token.stopword;
      ++term.occurrences;
      term.sentences.push_back(sentence_of[run[k]]);
      if (!first_in_sentence.contains(run[k]) && capitalised(token.text)) ++term.upper;
      if (acronym(token.text)) ++term.acronyms;
      if (k > 0) term.left.push_back(tokens[run[k - 1]].normalized);
      if (k + 1 < run.size()) term.right.push_back(tokens[run[k + 1]].normalized);
    }
  }
  std::vector<Term*> content;
  for (auto& term : terms)
    if (!term.stop) content.push_back(&term);
  if (content.empty()) return {};
  double sum = 0;
  std::int64_t most = 0;
  for (const auto* term : content) {
    sum += static_cast<double>(term->occurrences);
    most = std::max(most, term->occurrences);
  }
  const double mean = sum / static_cast<double>(content.size());
  double squares = 0;
  for (const auto* term : content)
    squares += std::pow(static_cast<double>(term->occurrences) - mean, 2.0);
  const double spread = std::sqrt(squares / static_cast<double>(content.size()));
  const auto variety = [](const std::vector<std::string>& neighbours) {
    if (neighbours.empty()) return 0.0;
    const std::set<std::string> distinct(neighbours.begin(), neighbours.end());
    return static_cast<double>(distinct.size()) / static_cast<double>(neighbours.size());
  };
  std::vector<const std::string*> names(terms.size());
  for (const auto& [name, index] : term_index)
    names[index] = &name;
  for (std::size_t t = 0; t < terms.size(); ++t) {
    auto* term = &terms[t];
    if (term->stop) continue;
    const auto occurrences = static_cast<double>(term->occurrences);
    const double casing = static_cast<double>(std::max(term->upper, term->acronyms)) /
                          (1 + std::log(occurrences));
    // Sentences counted from 1.
    const double position = std::log(std::log(4 + median(term->sentences)));
    const double frequency = occurrences / (mean + spread);
    const double relatedness = 1 + (variety(term->left) + variety(term->right)) * occurrences /
                                       static_cast<double>(most);
    const std::set<std::size_t> holding(term->sentences.begin(), term->sentences.end());
    const double different = static_cast<double>(holding.size()) / sentence_count;
    term->score = relatedness * position /
                  (casing + frequency / relatedness + different / relatedness);
    if (rarity) {
      if (const auto known = rarity->find(*names[t]); known != rarity->end())
        term->score /= known->second;
    }
  }
  const auto term_of = [&](const std::string& word) -> const Term& {
    return terms[term_index.at(word)];
  };

  // Candidates, in the order first seen.
  std::vector<Candidate> candidates;
  std::unordered_map<std::string, std::size_t> candidate_index;
  for (const auto& run : found) {
    for (std::size_t start = 0; start < run.size(); ++start) {
      for (std::size_t end = start + 1; end <= std::min(run.size(), start + max_words); ++end) {
        std::vector<std::string> words;
        bool numbers = true;
        double weight = 0;
        std::string spelling;
        for (std::size_t i = start; i < end; ++i) {
          const auto& token = tokens[run[i]];
          words.push_back(token.normalized);
          numbers = numbers && token.number;
          weight = std::max(weight, token.weight);
          if (!spelling.empty()) spelling += ' ';
          spelling += token.text;
        }
        if (term_of(words.front()).stop || term_of(words.back()).stop || numbers) continue;
        auto key = joined(words);
        const auto [at, added] = candidate_index.emplace(key, candidates.size());
        if (added) candidates.push_back({std::move(words), 0, {}, {}});
        auto& candidate = candidates[at->second];
        candidate.weight += weight;
        const auto known = std::find_if(
            candidate.spellings.begin(),
            candidate.spellings.end(),
            [&](const auto& entry) {
              return entry.first == spelling;
            }
        );
        if (known == candidate.spellings.end())
          candidate.spellings.emplace_back(std::move(spelling), 1);
        else
          ++known->second;
        candidate.occurrences.push_back(
            {tokens[run[start]].source.start, tokens[run[end - 1]].source.end}
        );
      }
    }
  }

  // A phrase that only ever occurs within a longer one, as "statistics" within "term
  // statistics", is that phrase: once it repeats, so that one occurrence is no evidence.
  std::unordered_set<std::string> within;
  for (const auto& candidate : candidates) {
    const auto count = candidate.occurrences.size();
    if (count < 2) continue;
    const auto& words = candidate.terms;
    for (std::size_t start = 0; start < words.size(); ++start) {
      for (std::size_t end = start + 1; end <= words.size(); ++end) {
        if (start == 0 && end == words.size()) continue;
        const auto part = joined(
            {words.begin() + static_cast<std::ptrdiff_t>(start),
             words.begin() + static_cast<std::ptrdiff_t>(end)}
        );
        const auto found_part = candidate_index.find(part);
        if (found_part != candidate_index.end() &&
            candidates[found_part->second].occurrences.size() == count)
          within.insert(part);
      }
    }
  }

  std::vector<std::tuple<double, std::size_t, std::string, std::size_t>> scored;
  for (std::size_t c = 0; c < candidates.size(); ++c) {
    const auto& candidate = candidates[c];
    auto key = joined(candidate.terms);
    if (within.contains(key)) continue;
    double product = 1;
    double total = 0;
    int counted = 0;
    for (const auto& word : candidate.terms) {
      const auto& term = term_of(word);
      if (term.stop) continue;
      product *= term.score;
      total += term.score;
      ++counted;
    }
    const double mean_score = std::pow(product, 1.0 / counted);
    scored.emplace_back(
        mean_score / (candidate.weight * (1 + total / counted)),
        candidate.occurrences.front().start,
        std::move(key),
        c
    );
  }
  std::sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) {
    return std::tie(std::get<0>(a), std::get<1>(a), std::get<2>(a)) <
           std::tie(std::get<0>(b), std::get<1>(b), std::get<2>(b));
  });

  std::vector<std::pair<const std::vector<std::string>*, std::set<std::string>>> kept;
  std::vector<FoundKeyphrase> out;
  for (const auto& [value, first, key, c] : scored) {
    if (out.size() == limit) break;
    const auto& candidate = candidates[c];
    auto grams = trigrams(key);
    // Near-duplicates of a better phrase add nothing, nor do longer ones around it that occur
    // only once: a repeated phrase is evidence of its own.
    const bool once = candidate.occurrences.size() == 1;
    const bool redundant = std::any_of(kept.begin(), kept.end(), [&](const auto& better) {
      return similar(grams, better.second) || (once && contains(candidate.terms, *better.first));
    });
    if (redundant) continue;
    kept.emplace_back(&candidate.terms, std::move(grams));
    std::int64_t best = 0;
    for (const auto& entry : candidate.spellings)
      best = std::max(best, entry.second);
    const auto spelling = std::find_if(
        candidate.spellings.begin(),
        candidate.spellings.end(),
        [&](const auto& entry) {
          return entry.second == best;
        }
    );
    out.push_back({spelling->first, key, 1 / (1 + value), candidate.occurrences});
  }
  return out;
}

double term_rarity(std::int64_t counted, std::int64_t cards) {
  return 1 + std::log(static_cast<double>(counted + 1) / static_cast<double>(cards + 1));
}

namespace {

struct MarkdownState {
  const char* begin = nullptr;
  std::size_t size = 0;
  MarkdownText out;
  std::vector<double> weights; // Of the open headings, emphasis and links.
  int left_out = 0; // Open code blocks and HTML blocks.

  // Where each open link's text began, so an autolink's can be taken back.
  struct Link {
    std::string href;
    std::size_t text = 0;
    std::size_t breaks = 0;
  };
  std::vector<Link> links;

  double weight() const {
    double best = 1.0;
    for (const auto value : weights)
      best = std::max(best, value);
    return best;
  }

  void add(std::string_view text) {
    for (const auto c : text) {
      out.text.push_back(c);
      out.source.push_back(std::string_view::npos);
      out.source_end.push_back(std::string_view::npos);
      out.weight.push_back(0);
    }
  }

  void divide(std::string_view separator) {
    out.breaks.push_back(out.text.size());
    add(separator);
  }

  void keep(const MD_CHAR* text, MD_SIZE length) {
    const auto offset = static_cast<std::size_t>(text - begin);
    const auto current = weight();
    for (MD_SIZE i = 0; i < length; ++i) {
      out.text.push_back(text[i]);
      out.source.push_back(offset + i);
      out.source_end.push_back(offset + i + 1);
      out.weight.push_back(current);
    }
  }

  // [decoded] for the character reference at [text]: each byte points at the whole reference.
  void keep_decoded(const MD_CHAR* text, MD_SIZE length, std::string_view decoded) {
    const auto offset = static_cast<std::size_t>(text - begin);
    const auto current = weight();
    for (const auto c : decoded) {
      out.text.push_back(c);
      out.source.push_back(offset);
      out.source_end.push_back(offset + length);
      out.weight.push_back(current);
    }
  }
};

double heading_weight(unsigned level) {
  switch (level) {
  case 1:
    return 3.0;
  case 2:
    return 2.5;
  case 3:
    return 2.0;
  default:
    return 1.5;
  }
}

int enter_block(MD_BLOCKTYPE type, void* detail, void* data) {
  auto* state = static_cast<MarkdownState*>(data);
  state->divide("\n\n");
  if (type == MD_BLOCK_H)
    state->weights.push_back(heading_weight(static_cast<MD_BLOCK_H_DETAIL*>(detail)->level));
  if (type == MD_BLOCK_CODE || type == MD_BLOCK_HTML) ++state->left_out;
  return 0;
}

int leave_block(MD_BLOCKTYPE type, void*, void* data) {
  auto* state = static_cast<MarkdownState*>(data);
  if (type == MD_BLOCK_H) state->weights.pop_back();
  if (type == MD_BLOCK_CODE || type == MD_BLOCK_HTML) --state->left_out;
  state->divide("\n\n");
  return 0;
}

double span_weight(MD_SPANTYPE type) {
  switch (type) {
  case MD_SPAN_STRONG:
  case MD_SPAN_A:
  case MD_SPAN_WIKILINK:
    return 1.5;
  case MD_SPAN_EM:
    return 1.25;
  default:
    return 1.0;
  }
}

int enter_span(MD_SPANTYPE type, void* detail, void* data) {
  auto* state = static_cast<MarkdownState*>(data);
  if (type == MD_SPAN_A) {
    const auto& href = static_cast<MD_SPAN_A_DETAIL*>(detail)->href;
    state->links.push_back(
        {std::string(href.text, href.size), state->out.text.size(), state->out.breaks.size()}
    );
  }
  state->weights.push_back(span_weight(type));
  return 0;
}

// Whether [text] starts with a URI scheme, such as https: or irc:, as CommonMark reads one.
bool starts_with_scheme(std::string_view text) {
  const auto colon = text.find(':');
  if (colon == std::string_view::npos || colon < 2 || colon > 32) return false;
  const auto letter = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  };
  if (!letter(text[0])) return false;
  for (std::size_t i = 1; i < colon; ++i) {
    const char c = text[i];
    if (!letter(c) && !(c >= '0' && c <= '9') && c != '+' && c != '.' && c != '-') return false;
  }
  return true;
}

// Whether a link shows only its address, with the address md4c gives each kind of autolink: a
// URI as written, www. with http:// before it, and an email address with mailto: before it.
// md4c before 0.5 can't say whether a link is an autolink, so an explicit link labelled with its
// own address is left out too; a relative link, such as [notes@home.md](notes@home.md), is not.
bool shows_only_address(std::string_view shown, std::string_view href) {
  const auto prefixed = [&](std::string_view prefix) {
    return href.size() == prefix.size() + shown.size() && href.starts_with(prefix) &&
           href.substr(prefix.size()) == shown;
  };
  if (starts_with_scheme(shown)) return href == shown;
  // An email address may start with www. too, as www.quartz@example.com does.
  if (shown.starts_with("www.") && prefixed("http://")) return true;
  return shown.find('@') != std::string_view::npos && prefixed("mailto:");
}

int leave_span(MD_SPANTYPE type, void*, void* data) {
  auto* state = static_cast<MarkdownState*>(data);
  state->weights.pop_back();
  if (type == MD_SPAN_A && !state->links.empty()) {
    const auto link = std::move(state->links.back());
    state->links.pop_back();
    auto& out = state->out;
    if (shows_only_address(std::string_view(out.text).substr(link.text), link.href)) {
      // An address says little about the text: left out, and no phrase runs across it.
      out.text.resize(link.text);
      out.source.resize(link.text);
      out.source_end.resize(link.text);
      out.weight.resize(link.text);
      out.breaks.resize(link.breaks);
      state->divide(" ");
    }
  }
  return 0;
}

int on_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* data) {
  auto* state = static_cast<MarkdownState*>(data);
  const bool in_source = text >= state->begin && text + size <= state->begin + state->size;
  switch (type) {
  case MD_TEXT_NORMAL:
    if (state->left_out > 0) {
      state->divide(" ");
    } else if (in_source) {
      state->keep(text, size);
    } else {
      state->add(" ");
    }
    break;
  case MD_TEXT_BR:
  case MD_TEXT_SOFTBR:
    state->add("\n");
    break;
  case MD_TEXT_CODE:
  case MD_TEXT_HTML:
  case MD_TEXT_LATEXMATH:
    state->divide(" ");
    break;
  case MD_TEXT_ENTITY:
    // Read as what it stands for, so caf&eacute; is one word, &nbsp; a space and &amp; a mark.
    if (state->left_out > 0) {
      state->divide(" ");
    } else if (const auto decoded = decode_character_reference({text, size});
               decoded && in_source) {
      state->keep_decoded(text, size, *decoded);
    } else if (in_source) {
      state->keep(text, size);
    } else {
      state->add(" ");
    }
    break;
  default: // A NUL character: a space.
    state->add(" ");
    break;
  }
  return 0;
}

} // namespace

MarkdownText markdown_text(const std::string& markdown) {
  MarkdownState state;
  state.begin = markdown.data();
  state.size = markdown.size();
  MD_PARSER parser = {};
  parser.abi_version = 0;
  parser.flags = MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH | MD_FLAG_TASKLISTS |
                 MD_FLAG_PERMISSIVEAUTOLINKS;
  parser.enter_block = enter_block;
  parser.leave_block = leave_block;
  parser.enter_span = enter_span;
  parser.leave_span = leave_span;
  parser.text = on_text;
  md_parse(markdown.data(), static_cast<MD_SIZE>(markdown.size()), &parser, &state);
  return std::move(state.out);
}

MarkdownText titled_markdown_text(const std::string& title, const std::string& body) {
  MarkdownText out;
  const double weight = heading_weight(1);
  for (std::size_t i = 0; i < title.size(); ++i) {
    out.text.push_back(title[i]);
    out.source.push_back(i);
    out.source_end.push_back(i + 1);
    out.weight.push_back(weight);
  }
  out.breaks.push_back(out.text.size());
  for (const auto c : std::string_view("\n\n")) {
    out.text.push_back(c);
    out.source.push_back(std::string_view::npos);
    out.source_end.push_back(std::string_view::npos);
    out.weight.push_back(0);
  }
  const auto base = title.size() + 2;
  auto read = markdown_text(body);
  const auto shift = [&](std::size_t offset) {
    return offset == std::string_view::npos ? offset : offset + base;
  };
  for (std::size_t i = 0; i < read.text.size(); ++i) {
    out.text.push_back(read.text[i]);
    out.source.push_back(shift(read.source[i]));
    out.source_end.push_back(shift(read.source_end[i]));
    out.weight.push_back(read.weight[i]);
  }
  for (const auto offset : read.breaks)
    out.breaks.push_back(offset + base);
  return out;
}

} // namespace holder::text
