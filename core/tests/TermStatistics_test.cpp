#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "index/FtsIndexer.h"
#include "index/TermCounts.h"
#include "platform/UserWork.h"

#include <holder/holder_api.h>

#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

using holder::contract::TermStatistics;
using holder::contract::TermStatisticsRequest;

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
    project_id = new_project("Counted");
  }
  ~Fixture() {
    holder_error_destroy(error);
    holder_arena_free(arena);
    holder_context_destroy(context);
  }

  std::string new_project(const char* name) {
    holder_new_project request{};
    request.name = name;
    request.privacy_mode = HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN;
    const holder_project* project = nullptr;
    REQUIRE(holder_create_project(context, &request, arena, &project, &error) == HOLDER_OK);
    return project->project_id;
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

  void update(const std::string& id, const std::string& content) {
    holder_card_update update{};
    const bool overwrite = true;
    update.overwrite = &overwrite;
    update.content = content.c_str();
    const holder_card* card = nullptr;
    REQUIRE(
        holder_update_card(
            context,
            project_id.c_str(),
            id.c_str(),
            &update,
            arena,
            &card,
            &error
        ) == HOLDER_OK
    );
  }

  void trash(const std::string& id) {
    const holder_card* card = nullptr;
    REQUIRE(
        holder_trash_card(
            context,
            project_id.c_str(),
            id.c_str(),
            HOLDER_TRASH_CARD_CHILDREN_DEFAULT,
            arena,
            &card,
            &error
        ) == HOLDER_OK
    );
  }

  void restore(const std::string& id) {
    const holder_card* card = nullptr;
    REQUIRE(
        holder_restore_card(context, project_id.c_str(), id.c_str(), arena, &card, &error) ==
        HOLDER_OK
    );
  }

  void purge(const std::string& id) {
    const holder_trash_delete_result* result = nullptr;
    REQUIRE(
        holder_delete_project_trash_item(
            context,
            project_id.c_str(),
            HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_CARD,
            id.c_str(),
            arena,
            &result,
            &error
        ) == HOLDER_OK
    );
  }

  void reindex() {
    const holder_reindex_result* result = nullptr;
    REQUIRE(holder_reindex_search(context, arena, &result, &error) == HOLDER_OK);
  }

  void rebuild() {
    holder_rebuild_request request{project_id.c_str()};
    const holder_rebuild_result* result = nullptr;
    REQUIRE(holder_rebuild_project(context, &request, arena, &result, &error) == HOLDER_OK);
  }

  TermStatistics stats(
      const std::vector<std::string>& terms,
      std::optional<std::string> language = std::string("en")
  ) {
    return holder::contract::get_term_statistics(
        *context,
        {project_id, std::move(language), terms}
    );
  }

  int sets() {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(
        sqlite3_prepare_v2(
            context->db.handle(),
            "SELECT count(*) FROM term_sets;",
            -1,
            &stmt,
            nullptr
        ) == SQLITE_OK
    );
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    const int out = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return out;
  }
};

struct Recount {
  std::int64_t cards = 0;
  std::int64_t occurrences = 0;
  std::map<std::string, std::pair<std::int64_t, std::int64_t>> terms; // cards, occurrences
};

// Counts every live card from what search indexes, through tokenize, as a caller could.
Recount recount(Fixture& f, const std::optional<std::string>& language) {
  sqlite3_stmt* stmt = nullptr;
  REQUIRE(
      sqlite3_prepare_v2(
          f.context->db.handle(),
          "SELECT c.card_id, coalesce(f.title, ''), coalesce(f.body, '') FROM cards c "
          "LEFT JOIN cards_fts f ON f.card_id = c.card_id "
          "WHERE c.project_id = ? AND c.deleted_at IS NULL;",
          -1,
          &stmt,
          nullptr
      ) == SQLITE_OK
  );
  sqlite3_bind_text(stmt, 1, f.project_id.c_str(), -1, SQLITE_TRANSIENT);
  Recount out;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    ++out.cards;
    std::map<std::string, std::int64_t> card;
    for (const int column : {1, 2}) {
      const std::string text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, column));
      const auto tokens = holder::contract::tokenize(
          {text, language, holder::contract::TokenizeRequestScheme::Stems}
      );
      for (const auto& token : tokens.tokens)
        if (token.kind == holder::contract::TokenKind::Word ||
            token.kind == holder::contract::TokenKind::Number)
          ++card[token.normalized];
    }
    for (const auto& [term, n] : card) {
      auto& total = out.terms[term];
      ++total.first;
      total.second += n;
      out.occurrences += n;
    }
  }
  sqlite3_finalize(stmt);
  return out;
}

// The statistics match a full recount, for every term the recount found and one it didn't.
void check_matches_recount(Fixture& f, const std::optional<std::string>& language = "en") {
  const auto expected = recount(f, language);
  std::vector<std::string> terms{"absentterm"};
  for (const auto& [term, counts] : expected.terms)
    terms.push_back(term);
  const auto stats = f.stats(terms, language);
  REQUIRE(stats.complete);
  CHECK(stats.live_cards == expected.cards);
  CHECK(stats.counted_cards == expected.cards);
  CHECK(stats.distinct_terms == static_cast<std::int64_t>(expected.terms.size()));
  CHECK(stats.occurrences == expected.occurrences);
  REQUIRE(stats.terms.size() == terms.size());
  CHECK(stats.terms[0].cards == 0);
  CHECK(stats.terms[0].occurrences == 0);
  for (std::size_t i = 1; i < terms.size(); ++i) {
    INFO(terms[i]);
    CHECK(stats.terms[i].term == terms[i]);
    CHECK(stats.terms[i].cards == expected.terms.at(terms[i]).first);
    CHECK(stats.terms[i].occurrences == expected.terms.at(terms[i]).second);
  }
}

} // namespace

TEST_CASE("Term statistics count stems across a project's cards", "[terms]") {
  Fixture f;
  SECTION("an empty project") {
    const auto stats = f.stats({"library"});
    CHECK(stats.complete);
    CHECK(stats.live_cards == 0);
    CHECK(stats.counted_cards == 0);
    CHECK(stats.distinct_terms == 0);
    CHECK(stats.occurrences == 0);
    CHECK(stats.terms[0].cards == 0);
  }
  SECTION("stems, numbers and titles") {
    f.create("Libraries", "The library has 42 libraries.");
    f.create("Notes", "No libraries here, but 42 again.");
    f.create("Empty", "");
    f.create("…", "!!! … 🙂");
    const auto stats = f.stats({"librari", "42", "the", "Libraries", "🙂"});
    CHECK(stats.complete);
    CHECK(stats.language == "en");
    CHECK(stats.stemmer == "en");
    CHECK(stats.live_cards == 4);
    CHECK(stats.counted_cards == 4);
    CHECK(stats.terms[0].cards == 2); // librari
    CHECK(stats.terms[0].occurrences == 4);
    CHECK(stats.terms[1].cards == 2); // 42
    CHECK(stats.terms[2].cards == 1); // the: stopwords are counted too
    CHECK(stats.terms[3].cards == 0); // Terms are compared exactly, as stems gives them.
    CHECK(stats.terms[4].cards == 0); // Only words and numbers.
    check_matches_recount(f);
    check_matches_recount(f, std::nullopt);
  }
}

TEST_CASE("Term statistics share a set between equivalent language tags", "[terms]") {
  Fixture f;
  f.create("Running", "runners running");
  const auto en = f.stats({"run"}, "en");
  CHECK(f.stats({"run"}, "en-GB").terms[0].cards == en.terms[0].cards);
  CHECK(f.stats({"run"}, "EN_us").language == "en");
  CHECK(f.sets() == 1);
  const auto none = f.stats({"running", "run"}, std::nullopt);
  CHECK(none.language == std::nullopt);
  CHECK(none.stemmer == std::nullopt);
  CHECK(none.terms[0].cards == 1);
  CHECK(none.terms[1].cards == 0);
  // Not a language tag: the same as none.
  CHECK(f.stats({"running"}, "1234").language == std::nullopt);
  CHECK(f.sets() == 2);
}

TEST_CASE("Term statistics follow every card change", "[terms]") {
  Fixture f;
  const auto first = f.create("Alpha", "apple banana");
  const auto second = f.create("Beta", "banana cherry");
  check_matches_recount(f);

  SECTION("edits, several before a read") {
    f.update(first, "cherry cherry");
    f.update(first, "date");
    f.update(second, "date elderberry");
    check_matches_recount(f);
  }
  SECTION("trash, restore and permanent deletion") {
    f.trash(first);
    check_matches_recount(f);
    CHECK(f.stats({"appl"}).terms[0].cards == 0); // The last card with the term went.
    f.restore(first);
    check_matches_recount(f);
    f.trash(second);
    f.purge(second);
    check_matches_recount(f);
  }
  SECTION("a reindex and a rebuild") {
    f.update(first, "fig");
    f.reindex();
    check_matches_recount(f);
    f.update(second, "grape");
    f.rebuild();
    check_matches_recount(f);
  }
  SECTION("cards leaving without the search index knowing") {
    // As quarantine and a move to another project do.
    const auto other = f.new_project("Other");
    f.context->db.exec(
        "UPDATE cards SET project_id = '" + other + "' WHERE card_id = '" + first + "';"
    );
    check_matches_recount(f);
    f.context->db.exec(
        "PRAGMA foreign_keys = OFF; DELETE FROM cards WHERE card_id = '" + second +
        "'; PRAGMA foreign_keys = ON;"
    );
    check_matches_recount(f);
    CHECK(f.stats({"banana"}).counted_cards == 0);
  }
  SECTION("several sets at once") {
    check_matches_recount(f, std::nullopt);
    f.update(first, "kiwi");
    check_matches_recount(f, "en");
    check_matches_recount(f, std::nullopt);
  }
}

TEST_CASE("Term statistics match a recount after random changes", "[terms]") {
  Fixture f;
  std::mt19937 random(849);
  const std::vector<std::string> words{
      "library",
      "libraries",
      "running",
      "run",
      "the",
      "42",
      "zebra",
      "café",
      "naïve",
      "über"
  };
  const auto text = [&] {
    std::string out;
    const auto n = std::uniform_int_distribution<int>(0, 6)(random);
    for (int i = 0; i < n; ++i)
      out += words[std::uniform_int_distribution<std::size_t>(0, words.size() - 1)(random)] + " ";
    return out;
  };
  std::vector<std::string> live;
  std::vector<std::string> trashed;
  const auto pick = [&](std::vector<std::string>& from) {
    const auto i = std::uniform_int_distribution<std::size_t>(0, from.size() - 1)(random);
    auto id = from[i];
    from.erase(from.begin() + static_cast<std::ptrdiff_t>(i));
    return id;
  };
  for (int step = 0; step < 120; ++step) {
    const auto choice = std::uniform_int_distribution<int>(0, 9)(random);
    if (choice <= 2 || live.empty()) {
      live.push_back(f.create("Card " + text(), text()));
    } else if (choice <= 5) {
      f.update(
          live[std::uniform_int_distribution<std::size_t>(0, live.size() - 1)(random)],
          text()
      );
    } else if (choice == 6) {
      const auto id = pick(live);
      f.trash(id);
      trashed.push_back(id);
    } else if (choice == 7 && !trashed.empty()) {
      const auto id = pick(trashed);
      f.restore(id);
      live.push_back(id);
    } else if (choice == 8 && !trashed.empty()) {
      f.purge(pick(trashed));
    }
    if (step % 40 == 9) f.reindex();
    if (step % 40 == 29) f.rebuild();
    if (step % 7 == 0)
      check_matches_recount(f, step % 2 ? std::optional<std::string>("en") : std::nullopt);
  }
  check_matches_recount(f);
  // The same as counting from scratch.
  const auto kept = f.stats({"librari", "run", "zebra"});
  f.context->db.exec("DELETE FROM term_sets;");
  const auto fresh = f.stats({"librari", "run", "zebra"});
  CHECK(fresh.counted_cards == kept.counted_cards);
  CHECK(fresh.distinct_terms == kept.distinct_terms);
  CHECK(fresh.occurrences == kept.occurrences);
  for (std::size_t i = 0; i < fresh.terms.size(); ++i) {
    CHECK(fresh.terms[i].cards == kept.terms[i].cards);
    CHECK(fresh.terms[i].occurrences == kept.terms[i].occurrences);
  }
}

TEST_CASE("Short budgets count a project over several reads", "[terms]") {
  Fixture f;
  for (int i = 0; i < 40; ++i)
    f.create(
        "Card " + std::to_string(i),
        "Words to count, a few of them, in card " + std::to_string(i)
    );
  // At least one card a read: a one-millisecond budget still finishes, read by read.
  int reads = 0;
  TermStatistics stats;
  do {
    stats = holder::contract::get_term_statistics(*f.context, {f.project_id, "en", {"card"}, 1});
    ++reads;
    REQUIRE(reads <= 40);
  } while (!stats.complete);
  CHECK(stats.counted_cards == 40);
  CHECK(stats.terms[0].cards == 40);
}

TEST_CASE("A zero budget counts nothing and writes nothing", "[terms]") {
  Fixture f;
  const auto first = f.create("Quokka", "Quokka words here.");
  f.create("Other", "Other words here.");
  const auto peek = [&] {
    return holder::contract::get_term_statistics(
        *f.context,
        {f.project_id, "en", {"quokka", "word"}, 0}
    );
  };
  const auto changes = [&] {
    return sqlite3_total_changes64(f.context->db.handle());
  };

  // Never counted: no set is made.
  auto before = changes();
  auto stats = peek();
  CHECK(changes() == before);
  CHECK_FALSE(stats.complete);
  CHECK(stats.live_cards == 2);
  CHECK(stats.counted_cards == 0);
  CHECK(f.sets() == 0);

  // Counted: the same counts as a full read, still writing nothing.
  const auto full = f.stats({"quokka", "word"});
  REQUIRE(full.complete);
  before = changes();
  stats = peek();
  CHECK(changes() == before);
  CHECK(stats.complete);
  CHECK(stats.counted_cards == full.counted_cards);
  CHECK(stats.terms[0].cards == 1);
  CHECK(stats.terms[1].cards == 2);

  // Behind: the counts as they stand, incomplete, and the card waits for a read that counts.
  f.update(first, "Changed text.");
  before = changes();
  stats = peek();
  CHECK(changes() == before);
  CHECK_FALSE(stats.complete);
  CHECK(stats.terms[0].cards == 1);
  CHECK(f.stats({"quokka"}).complete);

  // Card keyphrases rank against the counts as they stand, writing nothing.
  before = changes();
  const auto keyphrases =
      holder::contract::get_card_keyphrases(*f.context, {f.project_id, first, "en", 10, 3, 0});
  CHECK(changes() == before);
  CHECK(keyphrases.complete);
}

TEST_CASE("Term statistics refuse bad requests", "[terms]") {
  Fixture f;
  CHECK_THROWS_AS(
      holder::contract::get_term_statistics(*f.context, {"missing", "en", {"a"}}),
      holder::contract::NotFound
  );
  CHECK_THROWS_AS(f.stats(std::vector<std::string>(1001, "a")), holder::contract::InvalidArgument);
  CHECK_THROWS_AS(f.stats({std::string(64 * 1024 + 1, 'a')}), holder::contract::InvalidArgument);
  CHECK(f.stats({std::string(64 * 1024, 'a')}).terms[0].cards == 0);
  for (const std::int32_t budget : {-1, 2001}) {
    CHECK_THROWS_AS(
        holder::contract::get_term_statistics(*f.context, {f.project_id, "en", {"a"}, budget}),
        holder::contract::InvalidArgument
    );
    CHECK_THROWS_AS(
        holder::contract::get_card_keyphrases(*f.context, {f.project_id, "c", "en", 10, 3, budget}),
        holder::contract::InvalidArgument
    );
  }

  // And over C, where the list is checked too.
  const char* terms[] = {"a", nullptr};
  holder_term_statistics_request request{};
  request.project_id = f.project_id.c_str();
  request.language = "en";
  request.terms = {terms, 2};
  const holder_term_statistics* stats = nullptr;
  CHECK(holder_get_term_statistics(f.context, &request, f.arena, &stats, &f.error) != HOLDER_OK);
  holder_error_destroy(f.error);
  f.error = nullptr;
  request.terms = {terms, 1};
  REQUIRE(holder_get_term_statistics(f.context, &request, f.arena, &stats, &f.error) == HOLDER_OK);
  CHECK(stats->terms.count == 1);
  CHECK(std::string(stats->terms.items[0].term) == "a");
}

namespace {

// A project of [cards] cards in a bare database, indexed as search indexes them.
struct Bare {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");

  explicit Bare(int cards) {
    db.exec("INSERT INTO projects(project_id, name, root_path, created_at, updated_at) "
            "VALUES('p', 'Project', '/tmp/p', 1, 1);");
    holder::index::FtsIndexer fts(db);
    for (int i = 0; i < cards; ++i) {
      const auto id = "card-" + std::to_string(i);
      db.exec(
          "INSERT INTO cards(card_id, project_id, title, rel_path, sort_key, created_at, "
          "updated_at) VALUES('" +
          id + "', 'p', 'T', 'cards/" + id + ".md', 0.0, 1, 1);"
      );
      fts.upsert_card(id, "p", "T", "word" + std::to_string(i % 3), {});
    }
  }
};

const holder::index::TermSetKey kKey{"test", "", 1, "16.0.0"};

std::map<std::string, std::int64_t> split(const std::string& title, const std::string& body) {
  std::map<std::string, std::int64_t> out;
  if (!title.empty()) ++out[title];
  if (!body.empty()) ++out[body];
  return out;
}

} // namespace

TEST_CASE("Term statistics count in chunks within a time budget", "[terms]") {
  Bare bare(10);
  holder::index::TermCounts counts(bare.db, 3);
  const auto past = std::chrono::steady_clock::now() - std::chrono::seconds(1);
  // Out of time: one card a read, every total in step with the cards counted.
  auto stats = counts.lookup("p", kKey, split, {"T"}, past);
  CHECK_FALSE(stats.complete);
  CHECK(stats.live_cards == 10);
  CHECK(stats.counted_cards == 1);
  CHECK(stats.terms[0].cards == 1);
  CHECK(stats.occurrences == 2);
  int reads = 1;
  while (!stats.complete) {
    stats = counts.lookup("p", kKey, split, {"T", "word0"}, past);
    ++reads;
  }
  CHECK(reads == 10);
  CHECK(stats.counted_cards == 10);
  CHECK(stats.distinct_terms == 4);
  CHECK(stats.terms[0].cards == 10);
  CHECK(stats.terms[1].cards == 4);
}

namespace {

// People's work as a test sets it, registered through the C ABI as a host registers it.
struct TestWork {
  bool waiting = false;
  bool fails = false;
  int asked = 0;
};

void register_test_work(TestWork* work) {
  const holder_user_work_callbacks callbacks{[](void* data, int* out_value, char** out_error) {
    auto* work = static_cast<TestWork*>(data);
    ++work->asked;
    if (work->fails) {
      *out_error = static_cast<char*>(std::malloc(7));
      std::memcpy(*out_error, "failed", 7);
      return 1;
    }
    *out_value = work->waiting ? 1 : 0;
    return 0;
  }};
  holder_error* error = nullptr;
  REQUIRE(holder_register_user_work(&callbacks, work, nullptr, &error) == HOLDER_OK);
}

// Leaves the test's work registered for no longer than the test.
struct UnregisterWork {
  ~UnregisterWork() { holder::platform::set_user_work(nullptr); }
};

} // namespace

TEST_CASE("Term statistics give way to people's work", "[terms]") {
  Bare bare(10);
  holder::index::TermCounts counts(bare.db, 3);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  TestWork work;
  const UnregisterWork unregister;
  register_test_work(&work);

  SECTION("Work waiting stops a read after one card, as the deadline does, and keeps it") {
    work.waiting = true;
    auto stats = counts.lookup("p", kKey, split, {"T"}, later);
    CHECK_FALSE(stats.complete);
    CHECK(stats.counted_cards == 1);
    CHECK(stats.terms[0].cards == 1);
    CHECK(work.asked > 0);
    // Once the work is done, the next read finishes from there.
    work.waiting = false;
    stats = counts.lookup("p", kKey, split, {"T"}, later);
    CHECK(stats.complete);
    CHECK(stats.counted_cards == 10);
  }
  SECTION("Work that arrives just after a save takes no write lock for nothing") {
    struct Probe {
      TestWork* work;
      int commits = 0;
    } probe{&work};
    // Finding the set commits first, then the first chunk's save: work arrives with that.
    sqlite3_commit_hook(
        bare.db.handle(),
        [](void* data) {
          auto* probe = static_cast<Probe*>(data);
          if (++probe->commits == 2) probe->work->waiting = true;
          return 0;
        },
        &probe
    );
    const auto stats = counts.lookup("p", kKey, split, {"T"}, later);
    sqlite3_commit_hook(bare.db.handle(), nullptr, nullptr);
    CHECK_FALSE(stats.complete);
    CHECK(stats.counted_cards == 3);
    // Finding the set and the chunk: no save of an empty chunk after giving way.
    CHECK(probe.commits == 2);
  }
  SECTION("Nothing waiting, or a check that fails, never stops a read") {
    work.fails = GENERATE(false, true);
    const auto stats = counts.lookup("p", kKey, split, {"T"}, later);
    CHECK(stats.complete);
    CHECK(stats.counted_cards == 10);
    CHECK(work.asked > 0);
  }
  SECTION("Without a check, nothing waits") {
    holder::platform::set_user_work(nullptr);
    CHECK_FALSE(holder::platform::user_work_waiting());
    CHECK(counts.lookup("p", kKey, split, {"T"}, later).complete);
  }
}

TEST_CASE("A chunk ends once it holds enough terms", "[terms]") {
  const auto commits_for = [](std::size_t chunk_terms) {
    Bare bare(10); // Two terms a card.
    int commits = 0;
    sqlite3_commit_hook(
        bare.db.handle(),
        [](void* data) {
          ++*static_cast<int*>(data);
          return 0;
        },
        &commits
    );
    const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    const auto stats =
        holder::index::TermCounts(bare.db, 64, chunk_terms).lookup("p", kKey, split, {"T"}, later);
    sqlite3_commit_hook(bare.db.handle(), nullptr, nullptr);
    CHECK(stats.complete);
    CHECK(stats.terms[0].cards == 10);
    return commits;
  };
  // Finding the set, the final read and one save; then a save for every two cards, or every one.
  const auto whole = commits_for(1000);
  CHECK(commits_for(3) == whole + 4);
  CHECK(commits_for(1) == whole + 9);
}

TEST_CASE("A save counts the rows it removes, and cards that leave go in chunks", "[terms]") {
  Bare bare(10);
  std::string many;
  for (int i = 0; i < 100; ++i)
    many += "w" + std::to_string(i) + " ";
  holder::index::FtsIndexer fts(bare.db);
  for (int i = 0; i < 10; ++i)
    fts.upsert_card("card-" + std::to_string(i), "p", "T", many, {});
  const auto words = [](const std::string& title, const std::string& body) {
    std::map<std::string, std::int64_t> out;
    if (!title.empty()) ++out[title];
    std::istringstream in(body);
    for (std::string word; in >> word;)
      ++out[word];
    return out;
  };
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  const auto saves = [&](std::size_t chunk_terms) {
    int commits = 0;
    sqlite3_commit_hook(
        bare.db.handle(),
        [](void* data) {
          ++*static_cast<int*>(data);
          return 0;
        },
        &commits
    );
    const auto stats =
        holder::index::TermCounts(bare.db, 64, chunk_terms).lookup("p", kKey, words, {"T"}, later);
    sqlite3_commit_hook(bare.db.handle(), nullptr, nullptr);
    CHECK(stats.complete);
    return commits;
  };
  saves(100000);
  // Short now: each card adds two rows but removes 101, so each save takes one card.
  for (int i = 0; i < 10; ++i)
    fts.upsert_card("card-" + std::to_string(i), "p", "T", "short", {});
  const auto shrunk = saves(50);
  for (int i = 0; i < 10; ++i)
    fts.upsert_card("card-" + std::to_string(i), "p", "T", many, {});
  const auto grown = saves(100000);
  CHECK(shrunk == grown + 9);
  // Gone: their rows leave in chunks too.
  bare.db.exec("UPDATE cards SET deleted_at = 2 WHERE card_id != 'card-0';");
  const auto left = saves(150);
  bare.db.exec("UPDATE cards SET deleted_at = NULL;");
  saves(100000);
  bare.db.exec("UPDATE cards SET deleted_at = 2 WHERE card_id != 'card-0';");
  const auto at_once = saves(100000);
  CHECK(left == at_once + 4); // 101 rows a card: two cards a save, over nine cards.
}

TEST_CASE(
    "A lookup for text read at a revision is complete only with that text counted",
    "[terms]"
) {
  Bare bare(3);
  holder::index::TermCounts counts(bare.db);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  auto read = holder::index::indexed_card_text(bare.db, "p", "card-1");
  REQUIRE(read);
  const holder::index::CountedText text{"card-1", read->revision};
  CHECK(counts.lookup("p", kKey, split, {"T"}, later, text).complete);
  CHECK(counts.peek("p", kKey, {"T"}, text).complete);

  // Edited after its text was read, and counted again: the counts hold other text.
  holder::index::FtsIndexer(bare.db).upsert_card("card-1", "p", "T", "changed", {});
  CHECK(counts.lookup("p", kKey, split, {"T"}, later).complete);
  CHECK_FALSE(counts.lookup("p", kKey, split, {"T"}, later, text).complete);
  CHECK_FALSE(counts.peek("p", kKey, {"T"}, text).complete);
  read = holder::index::indexed_card_text(bare.db, "p", "card-1");
  REQUIRE(read);
  CHECK(read->body == "changed");
  CHECK(counts.peek("p", kKey, {"T"}, holder::index::CountedText{"card-1", read->revision}).complete
  );

  // Trashed after its text was read: counted without it, so not complete either.
  const holder::index::CountedText kept{
      "card-2",
      holder::index::indexed_card_text(bare.db, "p", "card-2")->revision
  };
  bare.db.exec("UPDATE cards SET deleted_at = 2 WHERE card_id = 'card-2';");
  CHECK(counts.lookup("p", kKey, split, {"T"}, later).complete);
  CHECK_FALSE(counts.peek("p", kKey, {"T"}, kept).complete);
}

TEST_CASE("Totals never count cards that left before cleanup catches up", "[terms]") {
  Bare bare(4);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  const auto past = std::chrono::steady_clock::now() - std::chrono::seconds(1);
  CHECK(holder::index::TermCounts(bare.db).lookup("p", kKey, split, {"T"}, later).complete);
  bare.db.exec("UPDATE cards SET deleted_at = 2;");
  // One card leaves a read: the three still counted are not live, so nothing is given.
  auto stats = holder::index::TermCounts(bare.db, 1).lookup("p", kKey, split, {"T"}, past);
  CHECK_FALSE(stats.complete);
  CHECK(stats.live_cards == 0);
  CHECK(stats.counted_cards == 0);
  CHECK(stats.distinct_terms == 0);
  CHECK(stats.occurrences == 0);
  CHECK(stats.terms[0].cards == 0);
  CHECK(stats.terms[0].occurrences == 0);
  stats = holder::index::TermCounts(bare.db, 1).lookup("p", kKey, split, {"T"}, later);
  CHECK(stats.complete);
  CHECK(stats.counted_cards == 0);
  // Some back: totals again, of the live cards only.
  bare.db.exec("UPDATE cards SET deleted_at = NULL WHERE card_id IN ('card-0', 'card-1');");
  stats = holder::index::TermCounts(bare.db).lookup("p", kKey, split, {"T"}, later);
  CHECK(stats.complete);
  CHECK(stats.terms[0].cards == 2);
}

TEST_CASE("The time budget is checked between cards, within a chunk", "[terms]") {
  Bare bare(10);
  holder::index::TermCounts counts(bare.db, 64);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(50);
  int counted = 0;
  const auto slow = [&](const std::string& title, const std::string& body) {
    if (++counted == 2)
      while (std::chrono::steady_clock::now() < deadline) {
      }
    return split(title, body);
  };
  const auto stats = counts.lookup("p", kKey, slow, {"T"}, deadline);
  CHECK_FALSE(stats.complete);
  CHECK(counted == 2);
  CHECK(stats.counted_cards == 2);
}

TEST_CASE("A card edited after its chunk is saved makes the result incomplete", "[terms]") {
  Bare bare(4);
  holder::index::TermCounts counts(bare.db, 2);
  int counted = 0;
  const auto editing = [&](const std::string& title, const std::string& body) {
    // Counting the second chunk: card-0, in the first, changes.
    if (++counted == 3)
      holder::index::FtsIndexer(bare.db).upsert_card("card-0", "p", "T", "fresh", {});
    return split(title, body);
  };
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  auto stats = counts.lookup("p", kKey, editing, {"fresh"}, later);
  CHECK_FALSE(stats.complete);
  CHECK(stats.terms[0].cards == 0);
  stats = counts.lookup("p", kKey, editing, {"fresh"}, later);
  CHECK(stats.complete);
  CHECK(stats.terms[0].cards == 1);
}

TEST_CASE("A set dropped while counting takes no more writes", "[terms]") {
  Bare bare(4);
  const holder::index::TermSetKey french{"test", "fr", 1, "16.0.0"};
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  const auto fr = [](const std::string& title, const std::string& body) {
    auto out = split(title, body);
    out["fr"] = 1;
    return out;
  };
  bool dropped = false;
  const auto dropping = [&](const std::string& title, const std::string& body) {
    // As eviction or a rebuild would, then another language's set takes its place.
    if (!dropped) {
      dropped = true;
      bare.db.exec("DELETE FROM term_sets;");
      CHECK(holder::index::TermCounts(bare.db).lookup("p", french, fr, {"fr"}, later).complete);
    }
    return split(title, body);
  };
  auto stats = holder::index::TermCounts(bare.db, 2).lookup("p", kKey, dropping, {"T"}, later);
  CHECK_FALSE(stats.complete);
  CHECK(stats.counted_cards == 0);
  // The other set keeps its own counts.
  const auto other = holder::index::TermCounts(bare.db).lookup("p", french, fr, {"fr", "T"}, later);
  CHECK(other.complete);
  CHECK(other.counted_cards == 4);
  CHECK(other.terms[0].cards == 4);
  CHECK(other.terms[1].cards == 4);
  CHECK(other.occurrences == 12);
  stats = holder::index::TermCounts(bare.db).lookup("p", kKey, split, {"T"}, later);
  CHECK(stats.complete);
  CHECK(stats.terms[0].cards == 4);
}

TEST_CASE("A card edited while counting waits for the next read", "[terms]") {
  Bare bare(4);
  holder::index::TermCounts counts(bare.db, 10);
  bool edited = false;
  const auto editing = [&](const std::string& title, const std::string& body) {
    if (!edited) {
      edited = true;
      holder::index::FtsIndexer(bare.db).upsert_card("card-0", "p", "T", "fresh", {});
    }
    return split(title, body);
  };
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  auto stats = counts.lookup("p", kKey, editing, {"fresh", "word0"}, later);
  CHECK_FALSE(stats.complete);
  CHECK(stats.counted_cards == 3);
  CHECK(stats.terms[0].cards == 0);
  stats = counts.lookup("p", kKey, editing, {"fresh", "word0"}, later);
  CHECK(stats.complete);
  CHECK(stats.counted_cards == 4);
  CHECK(stats.terms[0].cards == 1);
  CHECK(stats.terms[1].cards == 1); // card-3 only: card-0 no longer has it.
}

namespace {

struct InterruptAfter {
  int remaining;
};

// Interrupts once, so the rollback that follows can run.
int interrupt_after(void* data) {
  auto* interrupt = static_cast<InterruptAfter*>(data);
  return interrupt->remaining-- == 0 ? 1 : 0;
}

} // namespace

TEST_CASE("An interrupted count keeps totals in step with its cards", "[terms]") {
  Bare bare(30);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  int failures = 0;
  bool finished = false;
  for (int steps = 50; !finished; steps += 50) {
    bare.db.exec("DELETE FROM term_sets;");
    InterruptAfter interrupt{steps};
    sqlite3_progress_handler(bare.db.handle(), 1, interrupt_after, &interrupt);
    try {
      holder::index::TermCounts(bare.db, 4).lookup("p", kKey, split, {"T"}, later);
      finished = true;
    } catch (const std::exception&) {
      ++failures;
    }
    sqlite3_progress_handler(bare.db.handle(), 0, nullptr, nullptr);
    if (finished) break;
    // The chunks saved before the failure, and nothing of the one it stopped.
    const auto stats =
        holder::index::TermCounts(bare.db, 100).lookup("p", kKey, split, {"T"}, later);
    CHECK(stats.complete);
    CHECK(stats.counted_cards == 30);
    CHECK(stats.terms[0].cards == 30);
    CHECK(stats.occurrences == 60);
  }
  CHECK(failures > 8); // Failures before, within and after the chunks.
}

TEST_CASE("A read with nothing to count writes nothing", "[terms]") {
  Bare bare(3);
  holder::index::TermCounts counts(bare.db);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  auto other = kKey;
  other.language = "other";
  counts.lookup("p", kKey, split, {"a"}, later);
  counts.lookup("p", other, split, {"a"}, later);
  // Moving back to the first set marks it most recent, once.
  auto before = sqlite3_total_changes64(bare.db.handle());
  counts.lookup("p", kKey, split, {"a"}, later);
  CHECK(sqlite3_total_changes64(bare.db.handle()) == before + 1);
  before = sqlite3_total_changes64(bare.db.handle());
  CHECK(counts.lookup("p", kKey, split, {"a"}, later).complete);
  CHECK(sqlite3_total_changes64(bare.db.handle()) == before);
}

TEST_CASE("Term statistics keep a few sets per project", "[terms]") {
  Bare bare(1);
  holder::index::TermCounts counts(bare.db);
  const auto later = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  for (int i = 0; i < 10; ++i) {
    auto key = kKey;
    key.language = "l" + std::to_string(i);
    counts.lookup("p", key, split, {}, later);
  }
  sqlite3_stmt* stmt = nullptr;
  REQUIRE(
      sqlite3_prepare_v2(
          bare.db.handle(),
          "SELECT group_concat(language, ',') FROM (SELECT language FROM term_sets ORDER BY language);",
          -1,
          &stmt,
          nullptr
      ) == SQLITE_OK
  );
  REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
  CHECK(
      std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))) ==
      "l2,l3,l4,l5,l6,l7,l8,l9"
  );
  sqlite3_finalize(stmt);

  // A set read again is the most recent, so the next new one evicts the one after it.
  auto again = kKey;
  again.language = "l2";
  counts.lookup("p", again, split, {}, later);
  again.language = "l10";
  counts.lookup("p", again, split, {}, later);
  REQUIRE(
      sqlite3_prepare_v2(
          bare.db.handle(),
          "SELECT group_concat(language, ',') FROM (SELECT language FROM term_sets ORDER BY language);",
          -1,
          &stmt,
          nullptr
      ) == SQLITE_OK
  );
  REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
  CHECK(
      std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))) ==
      "l10,l2,l4,l5,l6,l7,l8,l9"
  );
  sqlite3_finalize(stmt);

  // Another scheme version: the old sets can't be asked for again, so they go.
  auto key = kKey;
  key.version = 2;
  counts.lookup("p", key, split, {}, later);
  REQUIRE(
      sqlite3_prepare_v2(bare.db.handle(), "SELECT count(*) FROM term_sets;", -1, &stmt, nullptr) ==
      SQLITE_OK
  );
  REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
  CHECK(sqlite3_column_int(stmt, 0) == 1);
  sqlite3_finalize(stmt);
  // Deleting the project deletes its counts.
  bare.db.exec("DELETE FROM cards; DELETE FROM projects;");
  REQUIRE(
      sqlite3_prepare_v2(
          bare.db.handle(),
          "SELECT (SELECT count(*) FROM term_sets) + (SELECT count(*) FROM term_totals);",
          -1,
          &stmt,
          nullptr
      ) == SQLITE_OK
  );
  REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
  CHECK(sqlite3_column_int(stmt, 0) == 0);
  sqlite3_finalize(stmt);
}

namespace {

holder::contract::CardKeyphrases card_keyphrases(Fixture& f, const std::string& card) {
  return holder::contract::get_card_keyphrases(*f.context, {f.project_id, card, "en", 10, 1});
}

std::vector<std::string> card_keys(const holder::contract::CardKeyphrases& result) {
  std::vector<std::string> out;
  for (const auto& phrase : result.keyphrases)
    out.push_back(phrase.key);
  return out;
}

std::vector<std::pair<std::int32_t, std::int32_t>> offsets(
    const std::vector<holder::contract::Span>& spans
) {
  std::vector<std::pair<std::int32_t, std::int32_t>> out;
  for (const auto& span : spans)
    out.emplace_back(span.start, span.end);
  return out;
}

std::size_t position(const std::vector<std::string>& keys, const std::string& key) {
  const auto found = std::find(keys.begin(), keys.end(), key);
  REQUIRE(found != keys.end());
  return static_cast<std::size_t>(found - keys.begin());
}

} // namespace

TEST_CASE("Card keyphrases favour words rare in the project", "[terms][keyphrases]") {
  Fixture f;
  for (int i = 0; i < 6; ++i)
    f.create("Note " + std::to_string(i), "Holder keeps notes. Notes about holder.");
  const auto card = f.create("Zebra", "Holder quokka.");
  const auto alone = holder::contract::extract_keyphrases(
      {"# Zebra\n\nHolder quokka.", "en", holder::contract::KeyphraseRequestFormat::Markdown, 10, 1}
  );
  std::vector<std::string> plain;
  for (const auto& phrase : alone.keyphrases)
    plain.push_back(phrase.key);
  CHECK(position(plain, "holder") < position(plain, "quokka"));
  const auto result = card_keyphrases(f, card);
  CHECK(result.complete);
  CHECK(result.counted_cards == 7);
  const auto keys = card_keys(result);
  CHECK(position(keys, "quokka") < position(keys, "holder"));
}

TEST_CASE("Card keyphrases weigh the title and point into title and body", "[terms][keyphrases]") {
  Fixture f;
  const auto card = f.create("Search index", "The search index keeps cards. A search index.");
  const auto result =
      holder::contract::get_card_keyphrases(*f.context, {f.project_id, card, "en", 10, 3});
  REQUIRE_FALSE(result.keyphrases.empty());
  const auto& best = result.keyphrases.front();
  CHECK(best.key == "search index");
  CHECK(offsets(best.title) == std::vector<std::pair<std::int32_t, std::int32_t>>{{0, 12}});
  CHECK(
      offsets(best.body) == std::vector<std::pair<std::int32_t, std::int32_t>>{{4, 16}, {32, 44}}
  );
}

TEST_CASE("Card keyphrases read the title as plain text", "[terms][keyphrases]") {
  Fixture f;
  // Markup in a title is its text: <iostream> is no HTML, and `code` no code span.
  for (const auto& [title, key] : std::vector<std::pair<std::string, std::string>>{
           {"<iostream>", "iostream"},
           {"Use `rustup` *now*", "rustup"},
           {"# Hashes", "hash"}
       }) {
    CAPTURE(title);
    const auto card = f.create(title, "");
    const auto result =
        holder::contract::get_card_keyphrases(*f.context, {f.project_id, card, "en", 10, 3});
    bool found = false;
    for (const auto& phrase : result.keyphrases)
      if (phrase.key.find(key) != std::string::npos) {
        found = true;
        REQUIRE_FALSE(phrase.title.empty());
        const auto& span = phrase.title.front();
        CHECK(
            title.substr(
                static_cast<std::size_t>(span.start),
                static_cast<std::size_t>(span.end - span.start)
            ) == phrase.text.substr(0, static_cast<std::size_t>(span.end - span.start))
        );
      }
    CHECK(found);
  }
}

TEST_CASE("Card keyphrases refuse missing and trashed cards", "[terms][keyphrases]") {
  Fixture f;
  const auto card = f.create("Gone", "Soon trashed.");
  using holder::contract::NotFound;
  CHECK_THROWS_AS(card_keyphrases(f, "missing"), NotFound);
  CHECK_THROWS_AS(
      holder::contract::get_card_keyphrases(*f.context, {"missing", card, "en", 10, 3}),
      NotFound
  );
  f.trash(card);
  CHECK_THROWS_AS(card_keyphrases(f, card), NotFound);
  CHECK_THROWS_AS(
      holder::contract::get_card_keyphrases(*f.context, {f.project_id, "", "en", 10, 3}),
      holder::contract::InvalidArgument
  );
  CHECK_THROWS_AS(
      holder::contract::get_card_keyphrases(*f.context, {f.project_id, card, "en", 0, 3}),
      holder::contract::InvalidArgument
  );
}
