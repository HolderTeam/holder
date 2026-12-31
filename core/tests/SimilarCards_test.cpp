// Similar cards: scores and refusals are checked against the Python reference by conformance;
// these cover what it can't reach, such as a large project.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "card/CardStore.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "platform/UserWork.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace contract = holder::contract;

struct Fixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string project_id = make_project("Garden");

  std::string make_project(const std::string& name) {
    context.projects_root = dir / "projects";
    contract::NewProject project;
    project.name = name;
    project.privacy_mode = contract::NewProjectPrivacyMode::Plain;
    return contract::create_project(context, project).project_id;
  }

  std::string create(const std::string& title, const std::string& content) {
    return create_in(project_id, title, content);
  }
  std::string create_in(
      const std::string& project,
      const std::string& title,
      const std::string& content
  ) {
    contract::NewCard card;
    card.title = title;
    card.content = content;
    return contract::create_card(context, project, card).card_id;
  }

  std::string reply(const std::string& title, const std::string& content) {
    holder::model::Card card;
    card.card_id = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaa" + std::to_string(replies++);
    card.project_id = project_id;
    card.title = title;
    card.card_type = "ai";
    card.created_at = card.updated_at = 1;
    holder::card::CardStore(db, &fts).create(card, content);
    return card.card_id;
  }
  int replies = 0;

  // Enough cards for the search index to be used, straight into the database.
  void fill(const std::string& body, int cards = 1100) {
    const auto numbers =
        "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < " +
        std::to_string(cards) + ") ";
    db.exec(
        "BEGIN; " + numbers +
        "INSERT INTO cards(card_id, project_id, title, rel_path, created_at, updated_at) "
        "SELECT 'filler-' || i, '" +
        project_id + "', 'Filler', 'filler-' || i || '.md', 1, 1 FROM n; " + numbers +
        "INSERT INTO cards_fts(card_id, project_id, title, body, tags) SELECT 'filler-' || i, '" +
        project_id + "', 'Filler', '" + body +
        "', '' FROM n; "
        "INSERT INTO card_text_revisions(card_id, revision, search_row) "
        "SELECT card_id, 1, rowid FROM cards_fts WHERE card_id LIKE 'filler-%'; COMMIT;"
    );
  }

  contract::SimilarCards find(
      const std::string& card,
      std::int32_t limit = 10,
      std::optional<std::string> language = "en"
  ) {
    contract::SimilarCards out;
    // Counting a large project takes more than one call.
    for (int i = 0; i < 50 && !out.complete; ++i)
      out = contract::find_similar_cards(context, {project_id, card, language, limit, 2000});
    return out;
  }
};

std::vector<std::string> titles(const contract::SimilarCards& found) {
  std::vector<std::string> out;
  for (const auto& item : found.cards)
    out.push_back(item.card.title);
  return out;
}

struct WaitingWork {
  explicit WaitingWork(std::function<bool()> waiting) {
    holder::platform::set_user_work(std::move(waiting));
  }
  ~WaitingWork() { holder::platform::set_user_work({}); }
};

// Divides text without spaces into characters, as a host's segmenter divides it into words.
class CharacterSegmenter final : public contract::TextSegmenter {
 public:
  contract::Segmentation segment(const std::string& text, const std::optional<std::string>&)
      override {
    contract::Segmentation out{"characters", {}, {}};
    std::int32_t start = 0;
    const auto size = static_cast<std::int32_t>(text.size());
    const auto ascii = [&](std::int32_t at) {
      return static_cast<unsigned char>(text[at]) < 0x80;
    };
    while (start < size) {
      if (text[start] == ' ' || text[start] == '\n') {
        ++start;
        continue;
      }
      std::int32_t end = start + 1;
      if (ascii(start))
        while (end < size && ascii(end) && text[end] != ' ' && text[end] != '\n')
          ++end;
      else
        while (end < size && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
          ++end;
      out.tokens.push_back({start, end});
      start = end;
    }
    return out;
  }
};

struct Unregister {
  ~Unregister() { contract::register_text_segmenter(nullptr); }
};

} // namespace

TEST_CASE("Similar cards share telling words, and score the same both ways", "[similar]") {
  Fixture f;
  const auto roses = f.create("Roses", "Prune the roses in March, then feed them.");
  const auto pruning = f.create("Pruning", "A rose is pruned above a bud.");
  f.create("Bread", "The dough rests in the bowl.");

  const auto found = f.find(roses);
  REQUIRE(found.complete);
  REQUIRE(titles(found) == std::vector<std::string>{"Pruning"});
  CHECK(found.cards[0].score > 0);
  CHECK(found.cards[0].score < 1);
  CHECK(
      std::ranges::is_permutation(found.cards[0].shared, std::vector<std::string>{"Roses", "Prune"})
  );
  const auto back = f.find(pruning);
  REQUIRE(back.cards.size() == 1);
  CHECK(back.cards[0].score == found.cards[0].score);
}

TEST_CASE("A copy of a card scores 1", "[similar]") {
  Fixture f;
  const auto card = f.create("Quartz", "Quartz is a hard mineral.");
  f.create("Quartz", "Quartz is a hard mineral.");
  const auto found = f.find(card);
  REQUIRE(found.cards.size() == 1);
  CHECK(found.cards[0].score > 0.999999);
  CHECK(found.cards[0].score <= 1.0);
}

TEST_CASE("AI cards aren't offered as similar cards, but can have some", "[similar]") {
  Fixture f;
  const auto card = f.create("Quokka notes", "The quokka lives on Rottnest island.");
  f.create("Island trip", "We saw a quokka on the island.");
  const auto reply = f.reply("Quokka notes", "The quokka lives on Rottnest island.");
  f.create("Quartz", "Quartz is a hard mineral.");
  // Replies alone would fill what the search index gives.
  const bool large = GENERATE(false, true);
  if (large) {
    f.fill("The quokka lives on Rottnest island.");
    f.db.exec("UPDATE cards SET card_type = 'ai' WHERE card_id LIKE 'filler-%';");
  }
  const auto found = f.find(card);
  REQUIRE(found.complete);
  CHECK((found.counted_cards > 1000) == large);
  CHECK(titles(found) == std::vector<std::string>{"Island trip"});
  CHECK(titles(f.find(reply)) == std::vector<std::string>{"Quokka notes", "Island trip"});
}

TEST_CASE("Similar cards are found in a large project", "[similar]") {
  Fixture f;
  const auto card = f.create("Quokka notes", "The quokka lives on Rottnest \"Rotto\" island.");
  f.create("Island trip", "We saw a quokka on the island.");
  // Another project's cards, and words in listed tags, find nothing.
  const auto other = f.make_project("Other");
  f.create_in(other, "Quokka elsewhere", "A quokka on Rottnest island.");
  const auto tagged = f.create("Tagged only", "Nothing about it.");
  contract::add_card_tag(f.context, f.project_id, tagged, "quokka");
  f.fill("Plain filler text about the weather.");

  const auto found = f.find(card);
  REQUIRE(found.complete);
  CHECK(found.counted_cards > 1000);
  REQUIRE(titles(found) == std::vector<std::string>{"Island trip"});
  CHECK(std::ranges::is_permutation(
      found.cards[0].shared,
      std::vector<std::string>{"Quokka", "island"}
  ));

  // Many alike: only as many as asked for, equal scores by card ID.
  const auto many = f.find("filler-1", 3);
  REQUIRE(many.cards.size() == 3);
  CHECK(many.cards[0].card.card_id < many.cards[1].card.card_id);
  CHECK(many.cards[1].card.card_id < many.cards[2].card.card_id);
}

TEST_CASE("Similar cards are found in a large project written without spaces", "[similar]") {
  const Unregister restore;
  contract::register_text_segmenter(std::make_shared<CharacterSegmenter>());
  Fixture f;
  const auto card = f.create("猫", "我的猫喜欢睡觉");
  f.create("朋友", "他有一只猫");
  f.fill("Plain filler text about the weather.");
  const auto found = f.find(card, 10, "zh");
  REQUIRE(found.complete);
  CHECK(titles(found) == std::vector<std::string>{"朋友"});
}

TEST_CASE("Finding similar cards gives way to people's work, and says so", "[similar]") {
  Fixture f;
  const auto card = f.create("Quartz", "Quartz veins.");
  for (int i = 0; i < 40; ++i)
    f.create("Quartz " + std::to_string(i), "More quartz.");
  REQUIRE(f.find(card, 50).cards.size() == 40);

  const WaitingWork saving([] {
    return true;
  });
  const auto stopped =
      contract::find_similar_cards(f.context, {f.project_id, card, "en", 50, 2000});
  CHECK_FALSE(stopped.complete);
  CHECK_FALSE(stopped.cards.empty());
  CHECK(stopped.cards.size() < 40);
}

TEST_CASE("Similar cards refuse missing projects, cards and bad requests", "[similar]") {
  Fixture f;
  const auto card = f.create("Quartz", "Quartz veins.");
  const auto ask = [&](contract::SimilarCardsRequest request) {
    return contract::find_similar_cards(f.context, request);
  };
  CHECK_THROWS_AS(ask({"", card, "en", 10, 2000}), contract::InvalidArgument);
  CHECK_THROWS_AS(ask({f.project_id, "", "en", 10, 2000}), contract::InvalidArgument);
  CHECK_THROWS_AS(ask({f.project_id, card, "en", 0, 2000}), contract::InvalidArgument);
  CHECK_THROWS_AS(ask({f.project_id, card, "en", 51, 2000}), contract::InvalidArgument);
  CHECK_THROWS_AS(ask({f.project_id, card, "en", 10, 2001}), contract::InvalidArgument);
  CHECK_THROWS_AS(ask({"missing", card, "en", 10, 2000}), contract::NotFound);
  CHECK_THROWS_AS(ask({f.project_id, "missing", "en", 10, 2000}), contract::NotFound);
  // Nothing to compare: no words but stopwords, or none that another card has.
  CHECK(f.find(f.create("The", "And of it.")).cards.empty());
  CHECK(f.find(card).cards.empty());
}
