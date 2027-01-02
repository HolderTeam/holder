#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "ai/Conversations.h"
#include "ai/ThreadTitle.h"
#include "api/Contract.h"
#include "http_test_helpers.h"
#include "llm/LocalModelRunner.h"
#include "llm/LocalRunnerClient.h"
#include "text/IcuTextSegmenter.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <functional>

namespace {

struct TitleFixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::llm::LocalModelRunner runner;
  holder::llm::LocalRunnerClient client{&runner};
  holder::llm::RunnerRegistry registry{&db, &client};
  int model_calls = 0;

  explicit TitleFixture(const std::string& title = "Thread 1798200729") {
    holder::contract::register_text_segmenter(holder::text::make_icu_text_segmenter());
    holder::test::create_project(db, "proj-1", (dir / "repo").string());
    holder::ai::start_conversation(db, &fts, "proj-1", std::nullopt, title, 1, "thread-1");
  }
  // Other tests use core's segmenter.
  ~TitleFixture() { holder::contract::register_text_segmenter(nullptr); }

  void with_model(std::function<bool(std::string&)> reply) {
    holder::llm::RunnerStatus status;
    status.available = true;
    status.models.push_back({.name = "small", .digest = "", .size = 1, .modified_at = ""});
    runner.set_status_override_for_tests(status);
    runner.set_stream_generate_override_for_tests(
        [this,
         reply = std::move(reply
         )](const std::string&,
            const std::string&,
            const std::string&,
            const std::function<void(const std::string&)>& on_chunk,
            std::string*) {
          ++model_calls;
          std::string text;
          const bool ok = reply(text);
          on_chunk(text);
          return ok;
        }
    );
  }

  std::optional<std::string> from_prompt(const std::string& prompt) {
    return holder::ai::title_thread_from_prompt(db, &fts, "thread-1", prompt, 5);
  }
  void improve(const std::string& stopgap, const std::string& prompt) {
    holder::ai::improve_thread_title(
        db,
        &fts,
        &registry,
        &client,
        "thread-1",
        stopgap,
        prompt,
        "A reply.",
        6
    );
  }
  std::string title() { return holder::ai::find_conversation(db, "thread-1")->title; }
};

} // namespace

TEST_CASE("A prompt that says what it is about names its thread without a model", "[ai][titles]") {
  const auto [prompt, expected] = GENERATE(table<std::string, std::string>({
      {"How do tadpoles breathe?", "How do tadpoles breathe?"},
      {"Hi there! How do tadpoles breathe? I saw some today.", "How do tadpoles breathe?"},
      {"Hello\n\nCompare frogs and toads.\nUse a table.", "Compare frogs and toads"},
      {"# Pond survey\n\nSummarise the notes below, keeping every date.", "Pond survey"},
      {"蝌蚪是怎么呼吸的？", "蝌蚪是怎么呼吸的？"},
  }));
  TitleFixture fixture;
  CHECK_FALSE(fixture.from_prompt(prompt).has_value());
  CHECK(fixture.title() == expected);
}

TEST_CASE("A prompt with no usable sentence leaves a stopgap to improve", "[ai][titles]") {
  const auto [prompt, expected] = GENERATE(table<std::string, std::string>({
      {"Hello", "Hello"},
      {"I have been reading a long report about ponds and I would like to know what it says.",
       "I have been reading a long report about"},
      {"```\nint main() { return 0; }\n```", "int main() { return 0;"},
  }));
  TitleFixture fixture;
  const auto stopgap = fixture.from_prompt(prompt);
  REQUIRE(stopgap.has_value());
  CHECK(*stopgap == fixture.title());
  CHECK(fixture.title() == expected);
}

TEST_CASE("A prompt without words keeps the thread's automatic name", "[ai][titles]") {
  TitleFixture fixture;
  CHECK(fixture.from_prompt("?!") == std::optional<std::string>("Thread 1798200729"));
  CHECK(fixture.title() == "Thread 1798200729");
}

TEST_CASE("A title that cannot be saved to the project does not fail the run", "[ai][titles]") {
  TitleFixture fixture;
  std::filesystem::remove_all(fixture.dir / "repo");
  std::ofstream(fixture.dir / "repo") << "not a folder";
  CHECK_NOTHROW(fixture.from_prompt("How do tadpoles breathe?"));
}

TEST_CASE("A name that only looks automatic is kept", "[ai][titles]") {
  const std::string name =
      GENERATE("Thread pools in Java", "Thread 7 of the screw", "AI Thread safety");
  TitleFixture fixture(name);
  CHECK_FALSE(fixture.from_prompt("And what about Go?").has_value());
  CHECK(fixture.title() == name);
  TitleFixture rebuilt("AI Thread 01a2ab26");
  rebuilt.from_prompt("How do tadpoles breathe?");
  CHECK(rebuilt.title() == "How do tadpoles breathe?");
}

TEST_CASE("A thread someone has named keeps its name", "[ai][titles]") {
  TitleFixture fixture("Pond notes");
  CHECK_FALSE(fixture.from_prompt("How do tadpoles breathe?").has_value());
  CHECK(fixture.title() == "Pond notes");
  CHECK_FALSE(
      holder::ai::title_thread_from_prompt(fixture.db, &fixture.fts, std::nullopt, "Hello", 5)
  );
  CHECK_FALSE(holder::ai::title_thread_from_prompt(fixture.db, &fixture.fts, "missing", "Hello", 5)
  );
}

TEST_CASE("A long prompt is cut between characters", "[ai][titles]") {
  // One byte puts every later three-byte character off the limits' boundaries.
  std::string prompt = "a";
  for (int i = 0; i < 300; ++i)
    prompt += "蝌";
  TitleFixture fixture(prompt.substr(0, 79));
  const auto stopgap = fixture.from_prompt(prompt);
  REQUIRE(stopgap.has_value());
  bool asked = false;
  fixture.with_model([](std::string&) {
    return false;
  });
  fixture.runner.set_stream_generate_override_for_tests(
      [&](const std::string&,
          const std::string& request,
          const std::string&,
          const std::function<void(const std::string&)>& on_chunk,
          std::string*) {
        CHECK_NOTHROW(nlohmann::json(request).dump());
        asked = true;
        on_chunk("Tadpoles");
        return true;
      }
  );
  fixture.improve(*stopgap, prompt);
  CHECK(asked);
  CHECK(fixture.title() == "Tadpoles");
}

TEST_CASE("A local model improves a stopgap thread title", "[ai][titles]") {
  TitleFixture fixture;
  const auto stopgap = fixture.from_prompt("Hello");
  REQUIRE(stopgap.has_value());

  SECTION("with its suggestion") {
    fixture.with_model([](std::string& text) {
      text = "\"Friendly Greeting.\"";
      return true;
    });
    fixture.improve(*stopgap, "Hello");
    CHECK(fixture.title() == "Friendly Greeting");
    CHECK(fixture.model_calls == 1);
  }
  SECTION("but not a thread renamed while it was working") {
    fixture.with_model([&](std::string& text) {
      holder::ai::rename_conversation(
          fixture.db,
          &fixture.fts,
          "thread-1",
          fixture.title(),
          "My own name",
          6
      );
      text = "Friendly Greeting";
      return true;
    });
    fixture.improve(*stopgap, "Hello");
    CHECK(fixture.title() == "My own name");
  }
  SECTION("and the stopgap stays when the model fails") {
    fixture.with_model([](std::string& text) {
      text = "Friendly";
      return false;
    });
    fixture.improve(*stopgap, "Hello");
    CHECK(fixture.title() == "Hello");
  }
  SECTION("and the stopgap stays when the model throws") {
    fixture.with_model([](std::string&) -> bool {
      throw std::runtime_error("runner lost");
    });
    fixture.improve(*stopgap, "Hello");
    CHECK(fixture.title() == "Hello");
  }
  SECTION("and the stopgap stays when there is no model") {
    fixture.runner.set_status_override_for_tests(holder::llm::RunnerStatus{});
    fixture.improve(*stopgap, "Hello");
    CHECK(fixture.title() == "Hello");
    CHECK(fixture.model_calls == 0);
  }
}
