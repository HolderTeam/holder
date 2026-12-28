#include "http_test_helpers.h"

#include "api/TranslationPreviewJobs.h"
#include "api/TranslationPreviewRoutes.h"
#include "api/generated/ContractJson.h"
#include "api/support/ChangeFeed.h"
#include "api/support/HttpBodyLimits.h"
#include "capi/Context.h"
#include "extraction/PdfText.h"
#include "git/GitOps.h"
#include "platform/Fs.h"
#include "resource/DocumentTitle.h"
#include "resource/ExtractionStore.h"
#include "resource/ResourceStore.h"
#include "resource/TranslationStore.h"
#include "translation/BackgroundPdfTranslation.h"
#include "translation/LanguageDetection.h"
#include "translation/TranslationPreview.h"
#include "translation/TranslationText.h"

#include <atomic>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace {

namespace http = boost::beast::http;
using nlohmann::json;

class FixtureTranslationPacks final : public holder::api::TranslationPackService {
 public:
  holder::api::TranslationPackCatalog catalog() const override { return {}; }
  holder::api::TranslationPack install(const std::string&) override {
    throw std::logic_error("Unexpected pack install in title test");
  }
  void on_installed(std::function<void()>) override {}
  void request_stop() override {}
  void stop() override {}
};

std::vector<std::string> poem_pages(const char* filename, std::string_view second_page) {
  const auto fixtures = std::filesystem::path(__FILE__).parent_path() / "fixtures" / "translation";
  const auto text = holder::core::RealFs{}.read_file(fixtures / filename);
  const auto boundary = text.find(second_page);
  REQUIRE(boundary != std::string::npos);
  return {text.substr(0, boundary), "", text.substr(boundary)};
}

} // namespace

TEST_CASE(
    "A translation synced after a PDF title upgrade refreshes its title",
    "[translation][pdf-title]"
) {
  using namespace std::chrono_literals;
  using holder::api::support::ChangeFeed;
  using holder::api::support::EventJournal;
  using namespace holder::contract;
  using namespace holder::resource;
  using namespace holder::translation;
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");

  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  constexpr auto project = "project-1";
  constexpr auto asset_id = "asset-1";
  constexpr auto owner = "pdf-1";
  constexpr auto extraction_id = "extraction-1";
  constexpr auto translation_id = "translation-1";
  constexpr auto old_title = "Bibliothek";
  const std::string new_title =
      "Öffnungszeiten der Stadtbibliothek und Hinweise zur Benutzung der Bibliothek für Besucher";
  const std::string hash(64, 'a');
  holder::test::create_project(db, project, (dir / "project").string());
  holder::git::RealGitOps git;
  ResourceStore store(db, nullptr, &git);
  store.put(
      {{owner, project, "file", "Bibliothek.pdf", {}, 1, 1},
       {{asset_id, owner, "Bibliothek.pdf", "application/pdf", 1, hash, 1, 1, {}}}}
  );
  holder::index::FtsIndexer fts(db);
  holder_context context(db, fts, &git);
  REQUIRE(save_extraction(
      db,
      git,
      {extraction_id,
       project,
       {owner, asset_id, hash},
       {"pdf_embedded_text", "fixture", "1", "reading_order"},
       {{1, "Original PDF page"}},
       1,
       DocumentTitle{old_title, "filename"}},
      std::nullopt
  ));
  const auto pinned = list_asset_extractions(context, project, asset_id).front();
  const auto source = pin_extraction(context, project, pinned.extraction_id).source;
  REQUIRE(save_document_title_evidence(
      db,
      git,
      project,
      pinned.source,
      DocumentTitle{new_title, "pdf_metadata"},
      true
  ));

  // The observer starts after the upgrade. Only the incoming translation will wake the worker.
  holder::platform::Db observer;
  observer.open(db.path());
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  std::atomic<int> calls{0};
  holder::api::TranslationPreviewJobs jobs(
      [&](auto segments, auto from, auto to, const auto&) {
        calls.fetch_add(1);
        if (segments.size() != 1 || segments.front().text != new_title || from != "de" ||
            to != "en")
          throw std::runtime_error("Unexpected page or language in title refresh");
        return EngineResult{{"Library opening hours"}, {"fixture", "1", {}, {}, {}}};
      },
      std::make_unique<FixtureTranslationPacks>()
  );
  BackgroundPdfTranslation worker(db.path(), jobs);
  const auto notify = [&](auto extraction) {
    worker.extraction_changed(std::move(extraction));
  };
  feed.poll({}, notify);
  CHECK(calls.load() == 0);

  // Materialize a synced resource with the old title binding and an unchanged page revision.
  store.put(
      {{translation_id,
        project,
        translation_resource_type,
        "Android translation",
        {{"translation.source.resource_id", {source.resource_id}},
         {"translation.source.revision_oid", {source.revision_oid}},
         {"translation.source.asset_id", {asset_id}},
         {"translation.target_language", {"en"}},
         {"translation.processor", {"Android fixture"}},
         {"translation.processor_version", {"1"}},
         {"translation.pages", {"Translated on Android"}},
         {"translation.title", {"Library"}},
         {"translation.title_source", {old_title}}},
        2,
        2},
       {}}
  );
  CHECK_FALSE(get_translation(context, project, translation_id).title);
  feed.poll({}, notify);

  auto translated = get_translation(context, project, translation_id);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!translated.title && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(20ms);
    translated = get_translation(context, project, translation_id);
  }
  CHECK(translated.title == "Library opening hours");
  CHECK(translated.source_title == new_title);
  REQUIRE(translated.pages.size() == 1);
  CHECK(translated.pages.front().text == "Translated on Android");
  CHECK(translated.source.revision_oid == source.revision_oid);
  feed.poll({}, notify);
  CHECK(pending_translation_titles(db, project, pinned.extraction_id).empty());
  CHECK(calls.load() == 1);
}

TEST_CASE("Metal fallback retries the full translation batch on CPU", "[translation]") {
  using holder::translation::EngineResult;
  using holder::translation::SentenceTooLong;
  using holder::translation::translate_with_cpu_fallback;

  const std::vector<std::string> pages{"first page", "second page"};
  std::vector<std::pair<bool, std::string>> attempts;
  std::atomic<bool> stop{false};
  int suspensions = 0;
  const auto suspend_gpu = [&] {
    ++suspensions;
  };
  const auto engine = [&](bool using_gpu) -> EngineResult {
    EngineResult result{{}, {using_gpu ? "ctranslate2-mps" : "ctranslate2", "4.9.1", {}, {}, {}}};
    for (const auto& page : pages) {
      attempts.emplace_back(using_gpu, page);
      if (using_gpu && page == pages.back()) throw std::runtime_error("Metal command failed");
      result.text.push_back((using_gpu ? "Metal " : "CPU ") + page);
    }
    return result;
  };

  SECTION("partial GPU output is discarded and the CPU result supplies provenance") {
    const auto result = translate_with_cpu_fallback(engine, stop, suspend_gpu);
    CHECK(result.text == std::vector<std::string>{"CPU first page", "CPU second page"});
    CHECK(result.provenance.processor == "ctranslate2");
    CHECK(suspensions == 1);
    CHECK(
        attempts ==
        std::vector<std::pair<bool, std::string>>{
            {true, pages[0]},
            {true, pages[1]},
            {false, pages[0]},
            {false, pages[1]}
        }
    );
  }

  SECTION("a successful GPU result keeps GPU provenance without a retry") {
    const auto result = translate_with_cpu_fallback(
        [](bool using_gpu) -> EngineResult {
          REQUIRE(using_gpu);
          return {{"Metal first page"}, {"ctranslate2-mps", "4.9.1", {}, {}, {}}};
        },
        stop,
        suspend_gpu
    );
    CHECK(result.provenance.processor == "ctranslate2-mps");
    CHECK(suspensions == 0);
  }

  SECTION("a cancelled job does not retry on CPU") {
    CHECK_THROWS_WITH(
        translate_with_cpu_fallback(
            [&](bool using_gpu) -> EngineResult {
              REQUIRE(using_gpu);
              stop.store(true);
              throw std::runtime_error("Translation cancelled");
            },
            stop,
            suspend_gpu
        ),
        "Translation cancelled"
    );
    CHECK(suspensions == 0);
  }

  SECTION("a sentence over the input limit does not retry on CPU") {
    CHECK_THROWS_AS(
        translate_with_cpu_fallback(
            [](bool using_gpu) -> EngineResult {
              REQUIRE(using_gpu);
              throw SentenceTooLong(1, 150);
            },
            stop,
            suspend_gpu
        ),
        SentenceTooLong
    );
    CHECK(suspensions == 0);
  }
}

TEST_CASE("Translation prepares the wrapped library notice one page at a time", "[translation]") {
  const auto fixtures = std::filesystem::path(__FILE__).parent_path() / "fixtures" / "translation";
  auto raw = holder::core::RealFs{}.read_file(fixtures / "library-wrapped.de.txt");
  std::erase(raw, '\r');
  const std::string continuation = "weiter geht der Text auf einer anderen Seite.";
  const std::string last = "Dieser Satz steht unmittelbar vor dem Ende der ersten Seite";
  const holder::translation::PinnedTranslationSource source{
      {"library", "revision"},
      {{1, raw + last}, {2, "  \n"}, {3, continuation}},
      "de",
      "en",
      "Öffnungszeiten der Stadtbibliothek und Hinweise zur Benutzung der Bibliothek für Besucher"
  };
  const auto preview =
      holder::translation::prepare_translation(source, [&](auto segments, auto, auto, const auto&) {
        if (segments.size() == 1 && segments[0].text == *source.title) {
          return holder::translation::EngineResult{
              {"Library opening hours"},
              {"test", "1", {}, {}, {}}
          };
        }
        REQUIRE(segments.size() == 2);
        CHECK(segments[0].source_page_number == 1);
        CHECK(segments[0].original_text == raw + last);
        CHECK(segments[0].text.find("Stadtbibliothek\nDie Stadtbibliothek") != std::string::npos);
        CHECK(segments[0].text.find("an der Marktstra") != std::string::npos);
        CHECK(segments[0].text.find("Zeit den barrierefreien") != std::string::npos);
        CHECK(segments[0].text.find("Hilfe ben") != std::string::npos);
        CHECK(segments[0].text.ends_with(last));
        CHECK(segments[1].source_page_number == 3);
        CHECK(segments[1].text == continuation);
        return holder::translation::EngineResult{
            {"Notice", "Continuation"},
            {"test", "1", {}, {}, {}}
        };
      });
  REQUIRE(preview.pages.size() == 3);
  CHECK(preview.pages[1].text == "  \n");
  CHECK(preview.pages[2].source_page_number == 3);
  CHECK(preview.source.revision_oid == "revision");
  if (holder::translation::source_language_detection_enabled())
    CHECK(preview.title == "Library opening hours");
}

TEST_CASE("Translation joins physical wraps in the historical French PDF", "[translation]") {
  const auto book = std::filesystem::path(__FILE__).parent_path().parent_path() / "docs" /
                    "pdf-demonstrations" / "langlois-seignobos-historical-method-1899.pdf";
  const auto source = holder::extraction::extract_pdf_text(book, std::atomic<bool>{false});
  REQUIRE(source.pages.size() == 11);
  const auto& opening = source.pages.at(1).text;
  const auto prose = holder::translation::reflow_prose(opening, "fr");
  REQUIRE(prose);
  CHECK(prose->find("de classer pr") != std::string::npos);
  CHECK(prose->find("CHAPITRE IV") != std::string::npos);
}

TEST_CASE("Automatic translation restores ordered pages and records each model", "[translation]") {
  using namespace holder::translation;
  const PinnedTranslationSource source{
      {"extraction", "revision"},
      {{1, "Bonjour"}, {2, "Already English"}, {3, " \n"}, {4, "Guten Morgen"}, {5, "Bonsoir"}},
      std::nullopt,
      "en"
  };
  const PageTranslationPlan plan{{{"de", {3}}, {"fr", {0, 4}}}, {2}};
  const auto result = translate_planned_pages(
      source,
      plan,
      [](auto segments, auto language, auto target, const auto&) {
        CHECK(target == "en");
        std::vector<std::string> text;
        for (const auto& segment : segments)
          text.push_back(std::string(language) + " " + std::to_string(segment.source_page_number));
        return EngineResult{std::move(text), {"test", "1", std::string(language), {}, {}}};
      },
      std::atomic<bool>{false}
  );
  REQUIRE(result.pages.size() == source.pages.size());
  CHECK(result.source.revision_oid == source.revision.revision_oid);
  CHECK(result.pages[0].text == "fr 1");
  CHECK(result.pages[1].text == source.pages[1].text);
  CHECK(result.pages[2].text == source.pages[2].text);
  CHECK(result.pages[3].text == "de 4");
  CHECK(result.pages[4].text == "fr 5");
  CHECK(result.provenance.model == "de; fr");
  CHECK_FALSE(result.provenance.source_language);
  CHECK(result.pages[1].language_unclassified.value_or(false));
  CHECK_FALSE(result.pages[0].language_unclassified.value_or(false));
  CHECK_FALSE(result.provenance.instructions);
}

TEST_CASE(
    "An English title does not go through the French page translator",
    "[translation][pdf-title]"
) {
  using namespace holder::translation;
  if (!source_language_detection_enabled()) SKIP("requires local language fingerprints");
  const PinnedTranslationSource source{
      {"extraction", "revision"},
      {{1, "English cover"}, {2, "Une page en français"}},
      std::nullopt,
      "en",
      "How to borrow books and use the reading rooms in the public library"
  };
  const auto translation = translate_planned_pages(
      source,
      {{{"fr", {1}}}, {}},
      [](auto segments, auto from, auto, const auto&) {
        REQUIRE(segments.size() == 1);
        CHECK(segments.front().text == "Une page en français");
        CHECK(from == "fr");
        return EngineResult{{"A page in French"}, {"test", "1", {}, {}, {}}};
      },
      std::atomic<bool>{false}
  );
  CHECK(translation.title == source.title);
  CHECK(translation.source_title == source.title);
  CHECK(translation.pages[1].text == "A page in French");
}

TEST_CASE("Translation respects structural breaks and Unicode in prose", "[translation]") {
  using holder::translation::reflow_prose;
  const std::string line = "Cette collection contient plusieurs centaines de documents";
  CHECK(
      reflow_prose(line + "\r\nanciens.\r\n\r\nNouvelle section", "fr") ==
      line + " anciens.\r\n\r\nNouvelle section"
  );
  CHECK(reflow_prose(line + "\n\xc3\xa9gar\xc3\xa9s.", "fr") == line + " \xc3\xa9gar\xc3\xa9s.");
  CHECK(reflow_prose(line + " histo\xc2\xad\nriques.", "fr") == line + " historiques.");
  for (const auto* boundary :
       {"\n\n",
        "\n  ",
        "\n\t",
        "\n- ",
        "\n1. ",
        "\n* ",
        "\na) ",
        "\n\xe2\x80\xa2 ",
        ".\n",
        ":\n",
        "-\n",
        "\r\n\r\n"}) {
    CAPTURE(boundary);
    CHECK_FALSE(reflow_prose(line + boundary + "anciens.", "fr"));
  }
  CHECK_FALSE(reflow_prose("Et dans les bois\nla nuit tombe", "fr"));
  CHECK_FALSE(reflow_prose("- " + line + "\nanciens.", "fr"));
  CHECK_FALSE(reflow_prose(line + "\nNouvelle section", "fr"));
}

TEST_CASE(
    "Stopping translation previews cancels active work and discards queued jobs",
    "[translation]"
) {
  using namespace std::chrono_literals;
  std::atomic<int> calls{0};
  std::promise<void> started;
  auto active = started.get_future();
  std::promise<void> finished;
  auto inactive = finished.get_future();
  holder::api::TranslationPreviewJobs jobs([&](auto, auto, auto, const std::atomic<bool>& stop) {
    if (++calls == 1) {
      started.set_value();
      const auto deadline = std::chrono::steady_clock::now() + 5s;
      while (!stop.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
      finished.set_value();
    }
    return holder::translation::EngineResult{};
  });
  const holder::translation::PinnedTranslationSource source{
      {"extraction", "revision"},
      {{1, "Text"}},
      "de",
      "en"
  };
  const auto running = jobs.enqueue("project", source);
  REQUIRE(active.wait_for(5s) == std::future_status::ready);
  const auto queued = jobs.enqueue("project", source);
  SECTION("shutdown stops running work") {
    const auto before_stop = std::chrono::steady_clock::now();
    jobs.request_stop();
    CHECK_THROWS_AS(jobs.enqueue("project", source), holder::api::TranslationPreviewUnavailable);
    jobs.stop();
    CHECK(std::chrono::steady_clock::now() - before_stop < 4s);
  }
  SECTION("discard stops running work and releases both jobs") {
    CHECK_FALSE(jobs.discard("another-project", running.job_id));
    CHECK(jobs.discard("project", queued.job_id));
    CHECK(jobs.discard("project", running.job_id));
    CHECK(inactive.wait_for(2s) == std::future_status::ready);
    CHECK_FALSE(jobs.discard("project", running.job_id));
    CHECK_THROWS_AS(jobs.get("project", running.job_id), holder::api::TranslationPreviewNotFound);
  }
  CHECK(calls.load() == 1);
  CHECK_THROWS_AS(jobs.get("project", queued.job_id), holder::api::TranslationPreviewNotFound);
}

TEST_CASE(
    "Translation previews pin the source and restore page boundaries around engine output",
    "[translation]"
) {
  const auto finnish = poem_pages("forging_of_the_sampo.fi.txt", "Se on seppo Ilmarinen");
  const auto english = poem_pages("forging_of_the_sampo.en.txt", "Then again smith Ilmarinen");
  const auto dir = holder::test::make_temp_dir();
  const auto root = dir / "project";
  constexpr auto project_id = "sampo-project";
  constexpr auto extraction_id = "sampo-extraction";
  const std::string pdf_hash(64, 'a');
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, project_id, root.string());
  holder::git::RealGitOps git;
  holder::resource::ResourceStore store(db, nullptr, &git);
  holder::model::ResourceBundle extraction{
      {extraction_id,
       project_id,
       "extraction",
       "Forging of the Sampo",
       {{"extraction.source.resource_id", {"source-pdf"}},
        {"extraction.source.asset_id", {"source-asset"}},
        {"extraction.source.plaintext_sha256", {pdf_hash}},
        {"extraction.operation", {"pdf_embedded_text"}},
        {"extraction.processor", {"fixture"}},
        {"extraction.processor_version", {"1"}},
        {"extraction.text_layout", {"reading_order"}},
        {"extraction.pages", finnish}},
       1,
       1},
      {}
  };
  store.put(extraction);
  holder::git::GitRepo history;
  history.open_existing(root);
  const auto original_revision = history.head_oid();
  REQUIRE(original_revision);
  holder::index::FtsIndexer fts(db);
  holder_context context(db, fts, &git);

  SECTION("an in-flight translation keeps its original revision when the extraction is corrected") {
    history.write_file("unrelated.txt", "Unrelated project change");
    history.stage_path("unrelated.txt");
    history.commit("Unrelated write");
    REQUIRE(history.head_oid() != original_revision);

    const auto engine = [&](std::span<const holder::translation::TranslationSegment> segments,
                            std::string_view from,
                            std::string_view to,
                            const std::atomic<bool>&) {
      CHECK(from == "fi");
      CHECK(to == "en");
      REQUIRE(segments.size() == 2);
      CHECK(segments[0].source_page_number == 1);
      CHECK(segments[1].source_page_number == 3);
      CHECK(segments[0].text == finnish[0]);
      CHECK(segments[1].text == finnish[2]);

      const auto mutex = holder::git::repo_mutex_for(root);
      bool repository_unlocked = false;
      std::thread other_writer([&] {
        const std::unique_lock lock(*mutex, std::try_to_lock);
        repository_unlocked = lock.owns_lock();
      });
      other_writer.join();
      CHECK(repository_unlocked);

      extraction.resource.metadata["extraction.pages"][0] = "Corrected Finnish text";
      store.put(extraction);
      return holder::translation::EngineResult{
          {english[0], english[2]},
          {"fixture-engine", "1", std::nullopt, std::nullopt, std::nullopt}
      };
    };
    const auto preview = holder::translation::prepare_translation(
        holder::translation::pin_translation_source(db, project_id, extraction_id, "fi", "en"),
        engine
    );
    CHECK(preview.source.revision_oid == *original_revision);
    const auto corrected_revision = history.head_oid();
    REQUIRE(corrected_revision);
    CHECK(corrected_revision != original_revision);
    CHECK(holder::resource::ResourceRepo(db).list(project_id).size() == 1);
    const auto saved = holder::contract::create_translation(context, project_id, preview);
    const auto read = holder::contract::get_translation(context, project_id, saved.resource_id);
    CHECK(read.source.resource_id == extraction_id);
    CHECK(read.source.revision_oid == *original_revision);
    CHECK(read.target_language == "en");
    CHECK(read.provenance.source_language == "fi");
    CHECK(read.provenance.processor == "fixture-engine");
    CHECK(read.provenance.processor_version == "1");
    const auto corrected =
        holder::translation::pin_translation_source(db, project_id, extraction_id, "fi", "en");
    CHECK(corrected.revision.revision_oid == *corrected_revision);
    CHECK(corrected.pages.at(0).text == "Corrected Finnish text");
    REQUIRE(read.pages.size() == english.size());
    for (std::size_t i = 0; i < english.size(); ++i) {
      CHECK(std::cmp_equal(read.pages[i].source_page_number, i + 1));
      CHECK(read.pages[i].text == english[i]);
    }
    const auto original = holder::contract::get_resource_history_snapshot(
        context,
        project_id,
        extraction_id,
        read.source.revision_oid
    );
    REQUIRE(original.snapshot);
    CHECK(original.snapshot->metadata.at("extraction.pages") == finnish);
    CHECK(original.snapshot->metadata.at("extraction.source.plaintext_sha256").front() == pdf_hash);
  }

  SECTION("incomplete engine output cannot produce a preview or write a translation") {
    const auto incomplete = [&](auto, auto, auto, const auto&) {
      return holder::translation::EngineResult{
          {english[0]},
          {"fixture-engine", "1", std::nullopt, std::nullopt, std::nullopt}
      };
    };
    CHECK_THROWS_WITH(
        holder::translation::prepare_translation(
            holder::translation::pin_translation_source(db, project_id, extraction_id, "fi", "en"),
            incomplete
        ),
        "Translation engine returned incomplete segments"
    );
    CHECK(history.head_oid() == original_revision);
    CHECK(holder::resource::ResourceRepo(db).list(project_id).size() == 1);
  }

  SECTION("HTTP clients queue, poll, review and save the same pinned translation") {
    using namespace std::chrono_literals;
    std::promise<void> allow_translation;
    auto may_translate = allow_translation.get_future();
    holder::api::TranslationPreviewJobs jobs([&](auto segments, auto from, auto to, const auto&) {
      const holder::contract::TranslationProvenance
          provenance{"fixture-engine", "1", std::nullopt, std::nullopt, std::nullopt};
      if (to == "sv") return holder::translation::EngineResult{{english[0]}, provenance};
      if (from != "fi" || to != "en" || segments.size() != 2 || segments[0].text != finnish[0] ||
          segments[1].text != finnish[2])
        throw std::runtime_error("Unexpected engine input");
      if (may_translate.wait_for(10s) != std::future_status::ready)
        throw std::runtime_error("Test did not release the engine");
      return holder::translation::EngineResult{{english[0], english[2]}, provenance};
    });
    holder::test::create_project(db, "other-project", (dir / "other").string());
    holder::card::CardStore cards(db, &fts);
    holder::api::HttpServer server(
        "127.0.0.1",
        0,
        db,
        "translation-test-token",
        &cards,
        &fts,
        &git,
        nullptr,
        {},
        std::nullopt,
        &jobs
    );
    const auto bound = server.start();
    holder::core::SignalHandler signals;
    holder::test::HttpServerThreadGuard guard(server, signals);
    const auto send = [&](auto method, const std::string& path, const json& body, auto status) {
      return holder::test::http_json_request(
          bound.bind,
          bound.port,
          "translation-test-token",
          method,
          path,
          body,
          status
      );
    };
    const std::string project = "/projects/" + std::string(project_id);
    const auto path = project + "/translation-previews";
    const json request{
        {"extraction_id", extraction_id},
        {"source_language", "fi"},
        {"target_language", "en"}
    };
    send(
        http::verb::post,
        "/projects/other-project/translation-previews",
        request,
        http::status::not_found
    );
    auto blank_language = request;
    blank_language["target_language"] = " ";
    send(http::verb::post, path, blank_language, http::status::bad_request);
    const auto queued = send(http::verb::post, path, request, http::status::accepted).at("data");
    CHECK(queued.at("status") == "queued");
    CHECK(queued.at("result").is_null());
    const auto job_id = queued.at("job_id").get<std::string>();
    send(
        http::verb::get,
        "/projects/other-project/translation-previews/" + job_id,
        nullptr,
        http::status::not_found
    );
    const auto poll = [&](const std::string& id, const std::string& expected) {
      const auto deadline = std::chrono::steady_clock::now() + 5s;
      while (true) {
        const auto state =
            send(http::verb::get, path + "/" + id, nullptr, http::status::ok).at("data");
        const auto status = state.at("status").get<std::string>();
        if (status == expected) return state;
        INFO(state.dump());
        REQUIRE(status != "failed");
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(10ms);
      }
    };
    CHECK(poll(job_id, "running").at("result").is_null());

    const json correction{
        {"metadata", {{"extraction.pages", {"Corrected Finnish text", "", finnish[2]}}}}
    };
    send(http::verb::patch, project + "/resources/" + extraction_id, correction, http::status::ok);
    auto incomplete_request = request;
    incomplete_request["target_language"] = "sv";
    const auto incomplete =
        send(http::verb::post, path, incomplete_request, http::status::accepted).at("data");
    CHECK(poll(incomplete.at("job_id").get<std::string>(), "queued").at("result").is_null());
    allow_translation.set_value();

    const auto preview = poll(job_id, "completed").at("result");
    CHECK(preview.at("source").at("revision_oid") == *original_revision);
    CHECK(preview.at("provenance").at("source_language") == "fi");
    REQUIRE(preview.at("pages").size() == english.size());
    for (std::size_t i = 0; i < english.size(); ++i) {
      CHECK(preview.at("pages")[i].at("source_page_number") == i + 1);
      CHECK(preview.at("pages")[i].at("text") == english[i]);
    }
    const auto failed = poll(incomplete.at("job_id").get<std::string>(), "failed");
    CHECK(failed.at("result").is_null());
    CHECK(failed.at("error") == "The translation engine could not complete the preview");
    CHECK(holder::resource::ResourceRepo(db).list(project_id).size() == 1);
    const auto saved =
        send(http::verb::post, project + "/translations", preview, http::status::created)
            .at("data");
    CHECK(saved.at("source") == preview.at("source"));
    CHECK(saved.at("pages") == preview.at("pages"));
    CHECK(
        send(
            http::verb::delete_,
            "/projects/other-project/translation-previews/" + job_id,
            nullptr,
            http::status::ok
        )
            .at("data")
            .at("discarded") == false
    );
    CHECK(
        send(http::verb::delete_, path + "/" + job_id, nullptr, http::status::ok)
            .at("data")
            .at("discarded") == true
    );
    send(http::verb::get, path + "/" + job_id, nullptr, http::status::not_found);
  }

  SECTION("the encoded save limit applies to completed HTTP previews") {
    using namespace std::chrono_literals;
    constexpr auto limit = holder::api::support::translation_save_body_limit;
    const holder::contract::TranslationProvenance
        provenance{"fixture-engine", "1", std::nullopt, std::nullopt, std::nullopt};
    const std::string escaped_text = R"(A quote " and a backslash \)";
    const auto base = holder::translation::prepare_translation(
        holder::translation::pin_translation_source(db, project_id, extraction_id, "fi", "en"),
        [&](auto, auto, auto, const auto&) {
          return holder::translation::EngineResult{{"x", escaped_text}, provenance};
        }
    );
    const auto remaining = limit - contract_json::encode(base).dump().size();
    std::string boundary_text = "x";
    boundary_text.append(remaining / 2, '\n');
    boundary_text.append(remaining % 2, 'x');
    holder::api::TranslationPreviewJobs jobs([&](auto, auto, auto to, const auto&) {
      auto text = boundary_text;
      if (to == "sv") text += 'x';
      return holder::translation::EngineResult{{std::move(text), escaped_text}, provenance};
    });
    holder::card::CardStore cards(db, &fts);
    holder::api::HttpServer server(
        "127.0.0.1",
        0,
        db,
        "translation-test-token",
        &cards,
        &fts,
        &git,
        nullptr,
        {},
        std::nullopt,
        &jobs
    );
    const auto bound = server.start();
    holder::core::SignalHandler signals;
    holder::test::HttpServerThreadGuard guard(server, signals);
    const auto send = [&](auto method, const std::string& path, const json& body, auto status) {
      return holder::test::http_json_request(
                 bound.bind,
                 bound.port,
                 "translation-test-token",
                 method,
                 path,
                 body,
                 status,
                 limit + 1024
      )
          .at("data");
    };
    const auto project = "/projects/" + std::string(project_id);
    const auto path = project + "/translation-previews";
    const auto preview_for = [&](const char* target_language) {
      const json request{
          {"extraction_id", extraction_id},
          {"source_language", "fi"},
          {"target_language", target_language}
      };
      const auto queued = send(http::verb::post, path, request, http::status::accepted);
      const auto job_path = path + "/" + queued.at("job_id").get<std::string>();
      const auto deadline = std::chrono::steady_clock::now() + 15s;
      while (true) {
        auto state = send(http::verb::get, job_path, nullptr, http::status::ok);
        if (state.at("status") == "completed" || state.at("status") == "failed") return state;
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(10ms);
      }
    };

    const auto oversized = preview_for("sv");
    REQUIRE(oversized.at("status") == "failed");
    CHECK(oversized.at("result").is_null());
    CHECK(oversized.at("error") == "The translation is too large to save");
    CHECK(holder::resource::ResourceRepo(db).list(project_id).size() == 1);

    const auto completed = preview_for("en");
    REQUIRE(completed.at("status") == "completed");
    const auto& preview = completed.at("result");
    CHECK(preview.dump().size() == limit);
    const auto save_path = project + "/translations";
    const auto saved = send(http::verb::post, save_path, preview, http::status::created);
    const auto read = send(
        http::verb::get,
        save_path + "/" + saved.at("resource_id").get<std::string>(),
        nullptr,
        http::status::ok
    );
    CHECK(read.at("source") == preview.at("source"));
    CHECK(read.at("pages") == preview.at("pages"));
  }
}
