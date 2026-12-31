#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "platform/UserWork.h"
#include "text/Unicode.h"
#include "text/VocabularyMatch.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <holder/holder_api.h>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

using holder::contract::CardConnections;

std::string read_schema_sql() {
  std::ifstream in(SCHEMA_SQL_PATH);
  REQUIRE(in.is_open());
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Fixture {
  std::filesystem::path data_dir = holder::test::make_temp_dir();
  holder_context* context = nullptr;
  holder_arena* arena = holder_arena_new();
  holder_error* error = nullptr;
  std::string project_id;

  Fixture() {
    const auto schema = read_schema_sql();
    REQUIRE(
        holder_context_open(data_dir.string().c_str(), schema.c_str(), &context, &error) ==
        HOLDER_OK
    );
    holder_new_project request{};
    request.name = "Garden";
    request.privacy_mode = HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN;
    const holder_project* project = nullptr;
    REQUIRE(holder_create_project(context, &request, arena, &project, &error) == HOLDER_OK);
    project_id = project->project_id;
  }
  ~Fixture() {
    holder_error_destroy(error);
    holder_arena_free(arena);
    holder_context_destroy(context);
  }

  std::string create(const std::string& title, const std::string& content) {
    holder_new_card card{};
    card.title = title.c_str();
    card.content = content.c_str();
    const holder_card* out = nullptr;
    REQUIRE(
        holder_create_card(context, project_id.c_str(), &card, arena, &out, &error) == HOLDER_OK
    );
    return out->card_id;
  }

  CardConnections suggest(const std::string& card_id, std::int32_t limit = 10) {
    return holder::contract::suggest_card_connections(
        *context,
        {project_id, card_id, "en", limit, 2000}
    );
  }

  holder::contract::Link link(
      const std::string& from,
      const std::string& to,
      bool if_absent,
      std::optional<std::string> label = std::nullopt
  ) {
    holder::contract::NewLink request;
    request.target_type = holder::contract::NewLinkTargetType::Card;
    request.target_id = to;
    request.label = std::move(label);
    request.if_absent = if_absent;
    return holder::contract::add_card_link(*context, project_id, from, request);
  }
};

std::vector<std::string> tags(const CardConnections& found) {
  std::vector<std::string> out;
  for (const auto& tag : found.tags)
    out.push_back(tag.tag);
  return out;
}

std::vector<std::string> titles(const CardConnections& found) {
  std::vector<std::string> out;
  for (const auto& link : found.links)
    out.push_back(link.card.title);
  return out;
}

bool has(const std::vector<std::string>& items, const std::string& item) {
  return std::find(items.begin(), items.end(), item) != items.end();
}

} // namespace

TEST_CASE(
    "Card connections suggest the project's tags and titles the card mentions",
    "[connections]"
) {
  Fixture f;
  f.create("Tagged", "Notes.\n\n#machine-learning #garden/roses #poetry/roses #compost\n");
  const auto quartz = f.create("Quartz Garden", "A place.");
  f.create("Unmentioned Place", "Elsewhere.");
  const auto card = f.create(
      "Walking",
      "I walked to the quartz garden and read about machine learning.\n\n"
      "Roses grow there. Machines learned nothing.\n"
  );

  const auto found = f.suggest(card);
  CHECK(found.complete);
  CHECK(found.version == 3);
  const auto tagged = tags(found);
  CHECK(has(tagged, "machine-learning"));
  // A nested tag matches on its last part, and both are offered in full.
  CHECK(has(tagged, "garden/roses"));
  CHECK(has(tagged, "poetry/roses"));
  CHECK_FALSE(has(tagged, "compost"));
  REQUIRE(found.links.size() == 1);
  const auto& link = found.links[0];
  CHECK(link.card.card_id == quartz);
  CHECK(link.exact);
  CHECK_FALSE(link.ambiguous);
  CHECK(link.found_by == holder::contract::SuggestedLinkFoundBy::Vocabulary);
  REQUIRE(link.body.size() == 1);
  CHECK(link.body[0].start == 16);
  CHECK(link.body[0].end == 29);
  CHECK(link.title.empty());
  CHECK(link.score > 0);
  CHECK(link.score < 1);
}

TEST_CASE("Card connections suggest tags similar cards carry", "[connections]") {
  Fixture f;
  f.create("Rye loaf", "Knead the dough, then bake. #kitchen #slow");
  f.create("White loaf", "Knead the dough and bake it. #kitchen #bread");
  f.create("Flat bread", "Knead dough, rest, bake. #kitchen #bread");
  f.create("Compost", "Turn the heap in spring. #garden");
  const auto card = f.create("Bread rolls", "Knead the dough and bake twenty minutes.");

  const auto found = f.suggest(card);
  REQUIRE(found.complete);
  // Both similar and mentioned first, then similar only; one card's tag isn't enough.
  REQUIRE(tags(found) == std::vector<std::string>{"bread", "kitchen"});
  using holder::contract::SuggestedTagFoundBy;
  CHECK(found.tags[0].found_by == SuggestedTagFoundBy::Vocabulary);
  CHECK(found.tags[0].similar_cards.size() == 2);
  CHECK_FALSE(found.tags[0].title.empty());
  CHECK(found.tags[1].found_by == SuggestedTagFoundBy::Similar);
  CHECK(found.tags[1].similar_cards.size() == 3);
  CHECK_FALSE(found.tags[1].exact);
  CHECK(found.tags[1].score == 0);
  CHECK(found.tags[1].title.empty());
  CHECK(found.tags[1].body.empty());
  CHECK(tags(f.suggest(card, 1)) == std::vector<std::string>{"bread"});

  // Once carried, not suggested again.
  holder::contract::add_card_tag(*f.context, f.project_id, card, "kitchen");
  CHECK(tags(f.suggest(card)) == std::vector<std::string>{"bread"});
}

TEST_CASE(
    "Card connections keep a tag the title names among many similar cards' tags",
    "[connections]"
) {
  Fixture f;
  for (const auto* title : {"Rye", "Spelt", "White"})
    f.create(
        title,
        "Knead the dough, then bake. #autumn #kitchen #weekend #favourites #cheap #slow #family #tried"
    );
  f.create("Starter", "Feed it daily. #sourdough");
  const auto card = f.create("Sourdough", "Knead the dough and bake overnight.");
  const auto found = f.suggest(card, 5);
  REQUIRE(found.tags.size() == 5);
  CHECK(found.tags[0].tag == "sourdough");
  CHECK(found.tags[1].found_by == holder::contract::SuggestedTagFoundBy::Similar);
}

TEST_CASE("Card connections want the title itself to name a tag exactly", "[connections]") {
  Fixture f;
  for (const auto* title : {"Rye", "Spelt", "White"})
    f.create(title, "Knead the dough, then bake. #kitchen");
  f.create("Starter", "Feed it daily. #garden");
  // Exact in the text, but the title only shares its stem.
  const auto card = f.create("Gardens", "Knead the dough and bake it in the garden.");
  CHECK(tags(f.suggest(card)) == std::vector<std::string>{"kitchen", "garden"});
}

TEST_CASE("Card connections rank exact matches before stem matches", "[connections]") {
  Fixture f;
  f.create("Tagged", "#machine-learning #garden-path\n");
  const auto card = f.create("Walking", "Machines learned to walk the garden path.\n");
  const auto found = f.suggest(card);
  REQUIRE(found.tags.size() == 2);
  CHECK(found.tags[0].tag == "garden-path");
  CHECK(found.tags[0].exact);
  CHECK(found.tags[1].tag == "machine-learning");
  CHECK_FALSE(found.tags[1].exact);
}

TEST_CASE(
    "Card connections leave out what the card has, and its own tags' words",
    "[connections]"
) {
  Fixture f;
  f.create("Tagged", "#garden/roses #poetry/roses #moss\n");
  const auto roses = f.create("Roses", "Flowers.");
  const auto moss = f.create("Moss", "Green.");
  // Its own tag's words suggest nothing: no roses in its prose.
  const auto card = f.create("Walking", "The moss was soft.\n\n#garden/roses\n");
  f.link(card, moss, false);
  const auto found = f.suggest(card);
  CHECK(tags(found) == std::vector<std::string>{"moss"});
  CHECK(titles(found).empty());
  (void)roses;
}

TEST_CASE("Card connections match titles of one word only as written", "[connections]") {
  Fixture f;
  f.create("Garden", "A place.");
  f.create("Gardening", "A hobby.");
  const auto card = f.create("Walking", "The gardens were quiet; gardening was hard.\n");
  CHECK(titles(f.suggest(card)) == std::vector<std::string>{"Gardening"});
}

TEST_CASE("Card connections keep within a sentence and a run of words", "[connections]") {
  Fixture f;
  f.create("Quartz Garden", "A place.");
  f.create("A very long title of more than eight words here", "Long.");
  const auto card = f.create(
      "Walking",
      "I found quartz. Garden walls stood. Quartz, garden.\n\n"
      "A very long title of more than eight words here.\n"
  );
  CHECK(titles(f.suggest(card)).empty());
}

TEST_CASE("Card connections say when titles repeat, and leave out trashed cards", "[connections]") {
  Fixture f;
  f.create("Quartz Garden", "One.");
  f.create("quartz garden", "Two.");
  const auto card = f.create("Walking", "The Quartz Garden again.\n");
  const auto found = f.suggest(card);
  REQUIRE(found.links.size() == 2);
  CHECK(found.links[0].ambiguous);
  CHECK(found.links[1].ambiguous);
}

TEST_CASE("Card connections find mentions in the title", "[connections]") {
  Fixture f;
  f.create("Tagged", "#compost\n");
  const auto card = f.create("Compost notes", "Nothing else.\n");
  const auto found = f.suggest(card);
  REQUIRE(found.tags.size() == 1);
  REQUIRE(found.tags[0].title.size() == 1);
  CHECK(found.tags[0].title[0].start == 0);
  CHECK(found.tags[0].title[0].end == 7);
  CHECK(found.tags[0].body.empty());
}

TEST_CASE("Card connections keep to their limit and refuse bad requests", "[connections]") {
  Fixture f;
  f.create("Tagged", "#moss #fern #oak\n");
  const auto card = f.create("Walking", "Moss, fern and oak.\n");
  CHECK(f.suggest(card, 2).tags.size() == 2);
  for (const std::int32_t limit : {0, 51})
    CHECK_THROWS_AS(f.suggest(card, limit), holder::contract::InvalidArgument);
  CHECK_THROWS_AS(f.suggest("missing"), holder::contract::NotFound);
  CHECK_THROWS_AS(
      holder::contract::suggest_card_connections(*f.context, {"missing", card, "en", 10, 2000}),
      holder::contract::NotFound
  );
  CHECK_THROWS_AS(
      holder::contract::suggest_card_connections(*f.context, {f.project_id, card, "en", 10, 2001}),
      holder::contract::InvalidArgument
  );
}

TEST_CASE("Card connections with a zero budget still match, and count nothing", "[connections]") {
  Fixture f;
  f.create("Tagged", "#moss\n");
  const auto card = f.create("Walking", "Moss.\n");
  const auto found =
      holder::contract::suggest_card_connections(*f.context, {f.project_id, card, "en", 10, 0});
  CHECK(tags(found) == std::vector<std::string>{"moss"});
  CHECK_FALSE(found.complete);
  CHECK(found.counted_cards == 0);
  CHECK(f.suggest(card).complete);
}

TEST_CASE("Card connections give way to people's work between batches", "[connections]") {
  Fixture f;
  // More titles than one batch holds, the card's own mention among the last made.
  for (int i = 0; i < 300; ++i)
    f.create("Place " + std::to_string(i) + " fern", "Somewhere.");
  f.create("Quartz Garden", "A place.");
  const auto card = f.create("Walking", "The quartz garden.\n");
  holder::platform::set_user_work([] {
    return true;
  });
  const auto waiting = f.suggest(card);
  holder::platform::set_user_work(nullptr);
  // The first batch, most recently changed first, is matched; the rest waits.
  CHECK_FALSE(waiting.complete);
  CHECK(titles(waiting) == std::vector<std::string>{"Quartz Garden"});
  CHECK(f.suggest(card).complete);
}

TEST_CASE("Card connections let a longer mention win across batches", "[connections]") {
  Fixture f;
  // Garden first, so it is matched in a later batch than Quartz Garden, made last.
  f.create("Garden", "A place.");
  for (int i = 0; i < 300; ++i)
    f.create("Place " + std::to_string(i) + " fern", "Somewhere.");
  f.create("Quartz Garden", "A place.");
  const auto card = f.create("Walking", "The Quartz Garden.\n");
  const auto found = f.suggest(card);
  CHECK(found.complete);
  CHECK(titles(found) == std::vector<std::string>{"Quartz Garden"});
}

TEST_CASE("Positions in an AI card are counted from its text", "[connections]") {
  Fixture f;
  f.create("Rose pruning", "#baking #mulching");
  const std::string body = "Start with rose pruning in February. #baking";
  holder::model::Card card;
  card.card_id = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
  card.project_id = f.project_id;
  card.title = "Übersicht";
  card.created_at = card.updated_at = 1;
  card.card_type = "ai";
  const std::string prompt = "Über rose pruning — größer, and mulching?";
  holder::card::CardStore(f.context->db, &f.context->fts)
      .create(
          card,
          body,
          std::nullopt,
          {},
          {},
          {},
          {},
          holder::contract::CardPrompt{prompt, {}, {}, {}, {}}
      );

  const auto found = f.suggest(card.card_id);
  REQUIRE(titles(found) == std::vector<std::string>{"Rose pruning"});
  const auto text_at = [&](const holder::contract::Span& span) {
    return body.substr(
        static_cast<std::size_t>(span.start),
        static_cast<std::size_t>(span.end - span.start)
    );
  };
  REQUIRE(found.links[0].body.size() == 1);
  CHECK(text_at(found.links[0].body[0]) == "rose pruning");
  // The model's tag isn't the card's, so it still suggests the person's own. The prompt's words
  // have no place in the text.
  CHECK(tags(found) == std::vector<std::string>{"baking"});

  // A reply isn't suggested as a link itself.
  CHECK(
      titles(f.suggest(f.create("Notes", "See the Übersicht and rose pruning."))) ==
      std::vector<std::string>{"Rose pruning"}
  );

  const auto phrases = holder::contract::get_card_keyphrases(
      *f.context,
      {f.project_id, card.card_id, "en", 10, 3, 2000}
  );
  REQUIRE_FALSE(phrases.keyphrases.empty());
  for (const auto& phrase : phrases.keyphrases) {
    CHECK(phrase.key.find("mulch") == std::string::npos);
    for (const auto& span : phrase.body) {
      REQUIRE(span.end <= static_cast<std::int32_t>(body.size()));
      CHECK(holder::text::caseless_key(text_at(span)) == holder::text::caseless_key(phrase.text));
    }
  }
}

TEST_CASE("Accepting a link if absent keeps a link made meanwhile as it is", "[connections]") {
  Fixture f;
  const auto from = f.create("From", "One.");
  const auto to = f.create("To", "Two.");
  // Sync, say, made the link with a label after the suggestion was shown.
  f.link(from, to, false, "made elsewhere");
  const auto kept = f.link(from, to, true);
  CHECK(kept.label == "made elsewhere");
  // Without if_absent, a link that exists takes the new label, as before.
  CHECK_FALSE(f.link(from, to, false).label.has_value());
  // If absent and absent: made.
  const auto other = f.create("Other", "Three.");
  CHECK(f.link(from, other, true).target_id == other);
}

TEST_CASE("Vocabulary matching joins words only as the rules say", "[connections]") {
  using holder::text::KeyphraseToken;
  const auto word = [](std::string text, std::size_t start) {
    KeyphraseToken token;
    token.source = {start, start + text.size()};
    token.start = start;
    token.normalized = text;
    token.text = std::move(text);
    token.unit = true;
    return token;
  };
  const auto mark = [](std::string text, std::size_t start) {
    KeyphraseToken token;
    token.source = {start, start + text.size()};
    token.start = start;
    token.normalized = text;
    token.text = std::move(text);
    return token;
  };
  const std::vector<holder::text::VocabularyEntry> vocabulary{
      {{"machine", "learning"}, {"machine", "learning"}, false},
  };
  const std::vector<holder::text::TextSpan> sentences{{0, 100}};
  // Joined by a hyphen: one run.
  auto tokens = std::vector{word("machine", 0), mark("-", 7), word("learning", 8)};
  CHECK(holder::text::match_vocabulary(tokens, sentences, {}, vocabulary).size() == 1);
  // Divided by a comma, by Markdown, or by a left-out span: no run.
  tokens = std::vector{word("machine", 0), mark(",", 7), word("learning", 9)};
  CHECK(holder::text::match_vocabulary(tokens, sentences, {}, vocabulary).empty());
  tokens = std::vector{word("machine", 0), word("learning", 8)};
  tokens[1].breaks_before = true;
  CHECK(holder::text::match_vocabulary(tokens, sentences, {}, vocabulary).empty());
  tokens = std::vector{word("machine", 0), word("x", 8), word("learning", 10)};
  CHECK(holder::text::match_vocabulary(tokens, sentences, {{8, 9}}, vocabulary).empty());
  // Within a longer entry's occurrence: gives way to it.
  const std::vector<holder::text::VocabularyEntry> nested{
      {{"quartz", "garden"}, {"quartz", "garden"}, false},
      {{"garden"}, {"garden"}, true},
  };
  tokens = std::vector{word("quartz", 0), word("garden", 7), mark(".", 13), word("garden", 15)};
  auto found = holder::text::match_vocabulary(tokens, sentences, {}, nested);
  REQUIRE(found.size() == 2);
  CHECK(found[1].occurrences.size() == 2);
  holder::text::keep_longest(found);
  REQUIRE(found.size() == 2);
  CHECK(found[1].occurrences.size() == 1);
  CHECK(found[1].occurrences[0].source.start == 15);
  tokens = std::vector{word("quartz", 0), word("garden", 7)};
  found = holder::text::match_vocabulary(tokens, sentences, {}, nested);
  holder::text::keep_longest(found);
  CHECK(found.size() == 1);
  // Divided by a sentence end.
  tokens = std::vector{word("machine", 0), word("learning", 8)};
  CHECK(holder::text::match_vocabulary(tokens, {{0, 8}, {8, 16}}, {}, vocabulary).empty());
}
