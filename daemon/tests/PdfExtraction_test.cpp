#include "http_test_helpers.h"

#include "capi/Context.h"
#include "extraction/PdfExtractionWorker.h"
#include "extraction/PdfText.h"
#include "git/GitOps.h"
#include "holder/holder_api.h"
#include "identity/Uuid.h"
#include "llm/LocalModelRunner.h"
#include "llm/RunnerClient.h"
#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/Rebuilder.h"
#include "resource/AssetImportService.h"
#include "resource/DocumentTitle.h"
#include "resource/ExtractionStore.h"
#include "resource/LocalDirectoryProvider.h"
#include "resource/LocationBindingStore.h"
#include "resource/LocationStore.h"
#include "resource/ResourceManifest.h"
#include "resource/ResourcePaths.h"
#include "resource/ResourceStore.h"
#include "sync/PullConflictResolution.h"

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <future>
#include <initializer_list>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <thread>
#include <utility>

namespace {

std::filesystem::path make_pdf(
    const std::filesystem::path& dir,
    std::string title = {},
    // Match the GTK prototype fixture, including an image-only page.
    const std::vector<std::string>& contents =
        {"BT /F 16 Tf 10 155 Td (R\\351sum\\351) Tj ET",
         "BT /F 16 Tf 10 40 Td (Phrase on page two) Tj ET",
         "q 2 0 0 2 10 10 cm BI /W 1 /H 1 /CS /RGB /BPC 8 /F /AHx ID 000000> EI Q",
         "BT /F 16 Tf 10 40 Td (Page four) Tj ET"}
) {
  std::string kids;
  for (std::size_t page = 0; page < contents.size(); ++page) {
    if (page > 0) kids += ' ';
    kids += std::to_string(4 + 2 * page) + " 0 R";
  }
  std::vector<std::string> objects = {
      "<< /Type /Catalog /Pages 2 0 R >>",
      "<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(contents.size()) + " >>",
      "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"
  };
  for (const auto& content : contents) {
    objects.push_back(
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 260 200] /Resources << /Font << /F 3 0 R >> >> "
        "/Contents " +
        std::to_string(objects.size() + 2) + " 0 R >>"
    );
    objects.push_back(
        "<< /Length " + std::to_string(content.size()) + " >>\nstream\n" + content + "\nendstream"
    );
  }
  if (!title.empty()) objects.push_back("<< /Title (" + title + ") >>");
  std::ostringstream pdf;
  pdf << "%PDF-1.4\n";
  std::vector<std::streamoff> offsets;
  for (const auto& object : objects) {
    offsets.push_back(pdf.tellp());
    pdf << offsets.size() << " 0 obj\n" << object << "\nendobj\n";
  }
  const auto xref = pdf.tellp();
  pdf << "xref\n0 " << offsets.size() + 1 << "\n0000000000 65535 f \n";
  for (const auto offset : offsets)
    pdf << std::setw(10) << std::setfill('0') << offset << " 00000 n \n";
  pdf << "trailer\n<< /Size " << offsets.size() + 1 << " /Root 1 0 R";
  if (!title.empty()) pdf << " /Info " << objects.size() << " 0 R";
  pdf << " >>\nstartxref\n" << xref << "\n%%EOF\n";
  const auto path = dir / std::filesystem::path(u8"caf\u00e9.pdf");
  std::ofstream(path, std::ios::binary) << pdf.str();
  return path;
}

TEST_CASE(
    "PDF title planning prefers document evidence over generation",
    "[extraction][pdf-title]"
) {
  const auto dir = holder::test::make_temp_dir();
  const auto source = make_pdf(dir, "Library Opening Hours");
  const std::atomic<bool> stop{false};
  const auto extracted = holder::extraction::extract_pdf_text(
      source,
      stop,
      std::nullopt,
      holder::extraction::PdfTextMode::EmbeddedOnly
  );
  CHECK(extracted.metadata_title == "Library Opening Hours");
  CHECK(extracted.layout_title == "R\xc3\xa9sum\xc3\xa9");
  int generated = 0;
  const auto generate = [&]() -> std::optional<std::string> {
    ++generated;
    return "A guide to the library";
  };
  const auto metadata = holder::resource::resolve_document_title(
      {extracted.metadata_title, "Alternative Name.pdf", extracted.layout_title, {}},
      stop,
      generate
  );
  REQUIRE(metadata);
  CHECK(metadata->method == "pdf_metadata");
  const auto filename = holder::resource::resolve_document_title(
      {"Microsoft Word - Document1", "Library_Hours.pdf", extracted.layout_title, {}},
      stop,
      generate
  );
  REQUIRE(filename);
  CHECK(filename->text == "Library Hours");
  CHECK(filename->method == "filename");
  const auto layout = holder::resource::resolve_document_title(
      {"Untitled", "scan_001.pdf", extracted.layout_title, {}},
      stop,
      generate
  );
  REQUIRE(layout);
  CHECK(layout->method == "page_layout");
  for (const auto* weak_filename :
       {"DOC-20240301-WA0003.pdf",
        "document (1).pdf",
        "CamScanner 03-01-2024 10.15.pdf",
        "Screenshot_2024-03-01_10-15-00.pdf",
        "Screenshot_2024….pdf",
        "2023 Q3 report final v2.pdf"}) {
    CAPTURE(weak_filename);
    const auto weak = holder::resource::resolve_document_title(
        {{}, weak_filename, extracted.layout_title, {}},
        stop,
        generate
    );
    REQUIRE(weak);
    CHECK(weak->method == "page_layout");
  }
  const auto legacy = holder::resource::resolve_document_title(
      {{}, "37dccde3-6f10-4d61-b688-743aa2e9f7a1-Library_Hours.pdf", extracted.layout_title, {}},
      stop,
      generate
  );
  REQUIRE(legacy);
  CHECK(legacy->method == "filename");
  CHECK(legacy->text == "Library Hours");
  CHECK(generated == 0);
  const auto model = holder::resource::resolve_document_title(
      {"Document1", "scan_001.pdf", {}, {}},
      stop,
      generate
  );
  REQUIRE(model);
  CHECK(model->method == "model");
  CHECK(generated == 1);
}

void check_pages(const std::vector<holder::contract::ExtractionPage>& pages) {
  REQUIRE(pages.size() == 4);
  CHECK(pages[0].text == "R\xc3\xa9sum\xc3\xa9");
  CHECK(pages[1].page_number == 2);
  CHECK(pages[1].text == "Phrase on page two");
  CHECK(pages[2].text.empty());
  CHECK(pages[3].page_number == 4);
  CHECK(pages[3].text == "Page four");
}

} // namespace

TEST_CASE("PDF extraction preserves the page order and Unicode", "[extraction]") {
  const auto dir = holder::test::make_temp_dir();
  const auto source = make_pdf(dir);
  const std::atomic<bool> no_stop{false};
  check_pages(holder::extraction::extract_pdf_text(source, no_stop).pages);
  CHECK_FALSE(holder::extraction::pdf_provenance().processor_version.empty());
  const std::atomic<bool> stop{true};
  CHECK(holder::extraction::extract_pdf_text(source, stop).pages.empty());
  const auto invalid = dir / "invalid.pdf";
  std::ofstream(invalid) << "This is not a PDF.";
  CHECK_THROWS(holder::extraction::extract_pdf_text(invalid, no_stop));
}

TEST_CASE("A stalled title runner has a deadline and can be cancelled", "[extraction][pdf-title]") {
  using namespace std::chrono_literals;
  using boost::asio::ip::tcp;
  boost::asio::io_context io;
  // The kernel will accept connections, but no application sends an HTTP response.
  tcp::acceptor acceptor(io, {boost::asio::ip::address_v4::loopback(), 0});
  holder::llm::LocalModelRunner
      runner("127.0.0.1", std::to_string(acceptor.local_endpoint().port()), "", false);
  holder::llm::RunnerStatus status;
  status.available = true;
  status.models.push_back({"title", {}, 1, {}});
  runner.set_status_override_for_tests(status);
  std::atomic<bool> stop{false};
  const auto start = std::chrono::steady_clock::now();
  CHECK_FALSE(runner.generate_local_suggestion("title", stop, std::nullopt, 100ms));
  CHECK(std::chrono::steady_clock::now() - start < 2s);
  auto cancel = std::async(std::launch::async, [&] {
    std::this_thread::sleep_for(25ms);
    stop.store(true);
  });
  const auto cancelled = std::chrono::steady_clock::now();
  CHECK_FALSE(runner.generate_local_suggestion("title", stop, std::nullopt, 5s));
  CHECK(std::chrono::steady_clock::now() - cancelled < 3s);
  cancel.get();
}

TEST_CASE("PDF extraction reuses OCR samples for the matching recognizer", "[extraction]") {
  using namespace holder::extraction;
  if (!ocr_language_available("eng")) SKIP("requires English Tesseract data");
  const auto source = std::filesystem::path(__FILE__).parent_path() /
                      "fixtures/ocr/fiche-par-idee.pdf";
  const std::atomic<bool> stop{false};
  const int page_numbers[]{2};
  auto sample = sample_pdf_ocr(source, stop, page_numbers, "eng");
  REQUIRE(sample.ocr);
  REQUIRE(sample.pages.size() == 1);
  const auto original = sample.pages.front().text;
  sample.pages.front().text = "Recognized during sampling";

  const auto embedded = extract_pdf_text(source, stop, std::nullopt, PdfTextMode::EmbeddedOnly);
  REQUIRE(embedded.pages.size() == 2);
  REQUIRE_FALSE(embedded.pages[0].text.empty());
  sample.pages.push_back({1, "Preserve embedded text"});

  auto expected = original;
  SECTION("Matching sample") { expected = sample.pages.front().text; }
  SECTION("Different model") { sample.ocr->language = "fra"; }
  SECTION("Different processor version") { sample.ocr->processor_version = "0"; }
  SECTION("Empty sample") { sample.pages[0].text.clear(); }

  const auto result =
      extract_pdf_text(source, stop, "eng", PdfTextMode::RecognizeBlankPages, &sample);
  REQUIRE(result.pages.size() == 2);
  CHECK(result.pages[0].text == embedded.pages[0].text);
  CHECK(result.pages[1].page_number == 2);
  REQUIRE(result.ocr);
  CHECK(result.ocr->language == "eng");
  REQUIRE(result.ocr->pages.size() == 1);
  CHECK(result.ocr->pages.front().page_number == 2);
  CHECK(result.deferred_ocr_pages.empty());
  CHECK(result.pages[1].text == expected);
}

TEST_CASE("Core reads OCR provenance through its public C API", "[extraction]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "project-1", (dir / "project").string());
  holder::resource::ResourceRepo repo(db);
  repo.put_bundle(
      {{"extraction-1",
        "project-1",
        "extraction",
        "Scan",
        {{"extraction.pages", {"First page", "Scanned page"}},
         {"extraction.ocr.processor_version", {"5"}},
         {"extraction.ocr.language", {"eng"}},
         {"extraction.ocr.page_numbers", {"2"}}},
        1,
        1},
       {}}
  );
  holder::index::FtsIndexer fts(db);
  holder_context context(db, fts);
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  const holder_ocr_provenance* ocr = nullptr;
  REQUIRE(
      holder_get_extraction_ocr(
          &context,
          "project-1",
          "extraction-1",
          arena.get(),
          &ocr,
          nullptr
      ) == HOLDER_OK
  );
  REQUIRE(ocr);
  CHECK(std::string(ocr->processor_version) == "5");
  CHECK(std::string(ocr->language) == "eng");
  REQUIRE(ocr->pages.count == 1);
  CHECK(ocr->pages.items[0].page_number == 2);
  CHECK(
      holder_get_extraction_ocr(&context, "other", "extraction-1", arena.get(), &ocr, nullptr) ==
      HOLDER_ERROR_NOT_FOUND
  );
}

TEST_CASE("A Git pull wakes PDF extraction in a running daemon", "[extraction][resources]") {
  using namespace std::chrono_literals;
  namespace http = boost::beast::http;
  bool android_first = false;
  SECTION("No synced extraction yet") {}
  SECTION("Android already saved the extraction") { android_first = true; }
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard cache("XDG_CACHE_HOME", (dir / "cache").string());
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string());
  const auto remote = dir / "remote";
  const auto checkout = dir / "project";
  auto source_db = holder::test::open_db_with_schema(dir / "source.db");
  holder::test::create_project(source_db, "project-1", remote.string());
  auto project = holder::project::ProjectRepo(source_db).get("project-1").value();
  holder::git::RealGitOps source_git;
  holder::index::FtsIndexer source_fts(source_db);
  holder::card::CardStore source_cards(source_db, &source_fts);
  holder::model::Card card;
  card.card_id = holder::identity::uuid_v4();
  card.project_id = project.project_id;
  card.title = "PDF fixture";
  source_cards.create(card, "");
  const holder::model::Location
      location{"location-1234", project.project_id, "PDF fixtures", "local_directory", {}, 1, 1};
  holder::resource::LocationStore(source_db, nullptr, &source_git).put(location);

  holder::git::GitRepo receiver;
  receiver.open_or_init(checkout);
  receiver.set_remote("origin", remote.string());
  receiver.pull_remote_ff_only("origin");
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  project.root_path = checkout.string();
  project.git_remote_url = remote.string();
  holder::project::ProjectRepo(db).create(project);
  holder::index::FtsIndexer fts(db);
  holder::store::Rebuilder(db, &fts).rebuild_project(project);
  auto secrets = holder::privacy::make_default_secret_store(dir / "server");
  const auto objects = dir / "objects";
  holder::resource::LocationBindingStore(*secrets).bind(
      project.project_id,
      location.location_id,
      {1, "local_directory", {{"root_path", objects.string()}}},
      location.name,
      1
  );
  holder::card::CardStore cards(db, &fts);
  holder::git::RealGitOps git;
  holder::api::HttpServer server("127.0.0.1", 0, db, "pdf-event-test", &cards, &fts, &git);
  const auto bound = server.start();
  holder::core::SignalHandler signals;
  holder::test::HttpServerThreadGuard guard(server, signals);
  // A checkpoint requires the receiving daemon's observer to have taken its initial snapshot.
  holder::test::http_json_request(
      bound.bind,
      bound.port,
      "pdf-event-test",
      http::verb::get,
      "/events/cursor",
      nullptr,
      http::status::ok
  );

  holder::resource::LocalDirectoryProvider provider(objects);
  const auto imported =
      holder::resource::AssetImportService(
          source_db,
          dir / "staging",
          holder::identity::uuid_v4,
          nullptr,
          &source_git
      )
          .import_file(
              {project.project_id,
               card.card_id,
               location.location_id,
               make_pdf(dir, android_first ? "Catalogue of the public library" : ""),
               2},
              provider
          );
  std::optional<holder::contract::PinnedExtraction> android_revision;
  if (android_first) {
    holder_context source_context(source_db, source_fts);
    const auto owner = holder::resource::ResourceRepo(source_db).get_bundle(imported.resource_id);
    REQUIRE(owner);
    const auto& asset = owner->assets.front();
    const holder::contract::AutomaticExtraction request{
        {imported.resource_id, imported.asset_id, asset.plaintext_sha256},
        {"pdf_embedded_text", "Android", "1", "reading_order"},
        {{1, "The pages saved by Android must be preserved."}},
        std::nullopt,
        std::nullopt,
        std::nullopt,
        "Cover text"
    };
    REQUIRE(holder::contract::save_automatic_extraction(source_context, project.project_id, request)
                .saved);
    const auto initial =
        holder::resource::read_extractions(source_db, project.project_id, imported.asset_id);
    REQUIRE(initial.size() == 1);
    REQUIRE(initial.front().title);
    CHECK(initial.front().title->method == "filename");
    android_revision = holder::contract::pin_extraction(
        source_context,
        project.project_id,
        initial.front().extraction_id
    );
  }
  REQUIRE_FALSE(holder::resource::ResourceRepo(db).get(imported.resource_id));
  const auto pull = holder::test::http_json_request(
      bound.bind,
      bound.port,
      "pdf-event-test",
      http::verb::post,
      "/projects/project-1/git/pull",
      nullptr,
      http::status::ok
  );
  INFO(pull.dump());
  REQUIRE(pull.at("data").at("pull").at("status") == "succeeded");

  const auto deadline = std::chrono::steady_clock::now() + 5s;
  auto saved = holder::resource::read_extractions(db, project.project_id, imported.asset_id);
  const auto ready = [&] {
    return !saved.empty() && (!android_first || (saved.front().title &&
                                                 saved.front().title->method == "pdf_metadata"));
  };
  while (!ready() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(20ms);
    saved = holder::resource::read_extractions(db, project.project_id, imported.asset_id);
  }
  REQUIRE(saved.size() == 1);
  if (android_revision) {
    REQUIRE(ready());
    CHECK(saved.front().title->text == "Catalogue of the public library");
    holder_context context(db, fts);
    const auto upgraded =
        holder::contract::pin_extraction(context, project.project_id, saved.front().extraction_id);
    CHECK(upgraded.source.revision_oid == android_revision->source.revision_oid);
    REQUIRE(upgraded.pages.size() == 1);
    CHECK(upgraded.pages.front().text == android_revision->pages.front().text);
  } else {
    check_pages(saved.front().pages);
  }
}

TEST_CASE(
    "Daemon discovers an existing PDF and Core can read its result from a second checkout",
    "[extraction][resources]"
) {
  const auto dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keystore("HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string());
  holder::test::EnvGuard cache("XDG_CACHE_HOME", (dir / "cache").string());
  const auto root = dir / "project";
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(db, "project-1", root.string());
  holder::project::ProjectRepo projects(db);
  auto project = projects.get("project-1").value();
  holder::git::RealGitOps git;
  SECTION("plain project") {}
#if HOLDER_ENABLE_ENCRYPTED_GIT
  SECTION("encrypted project") {
    projects.update_privacy_mode(project.project_id, "encrypted_git", 1);
    holder::privacy::ensure_encrypted_project_ready(
        git,
        projects,
        project.project_id,
        root.string(),
        std::nullopt,
        1,
        holder::identity::uuid_v4
    );
    project = projects.get(project.project_id).value();
    git.stage_path(".holder/privacy.json");
    git.commit("Set up encrypted fixture");
  }
#endif
  holder::index::FtsIndexer fts(db);
  holder::card::CardStore cards(db, &fts);
  holder::model::Card card;
  card.card_id = holder::identity::uuid_v4();
  card.project_id = project.project_id;
  card.title = "PDF fixture";
  cards.create(card, "");
  const auto objects = dir / "objects";
  auto secrets = holder::privacy::make_encrypted_file_secret_store_for_tests(dir / "secrets");
  const holder::model::Location
      location{"location-1234", project.project_id, "PDF fixtures", "local_directory", {}, 1, 1};
  holder::resource::LocationStore(db, nullptr, &git).put(location);
  holder::resource::LocationBindingStore(*secrets).bind(
      project.project_id,
      location.location_id,
      {1, "local_directory", {{"root_path", objects.string()}}},
      "PDF fixtures",
      1
  );
  holder::resource::LocalDirectoryProvider provider(objects);
  const auto source = make_pdf(dir);
  const auto asset = holder::resource::AssetImportService(
                         db,
                         dir / "staging",
                         holder::identity::uuid_v4,
                         nullptr,
                         &git
  )
                         .import_file(
                             {project.project_id, card.card_id, location.location_id, source, 2},
                             provider
                         );
  REQUIRE(holder::resource::read_extractions(db, project.project_id, asset.asset_id).empty());

  std::vector<holder::contract::Extraction> saved;
  {
    holder::extraction::PdfExtractionWorker worker(db.path(), *secrets);
    using Clock = std::chrono::steady_clock;
    const auto scheduled = Clock::now();
    spdlog::info("Scheduling PDF discovery for {}", asset.asset_id);
    worker.discover();
    const auto deadline = scheduled + std::chrono::seconds(30);
    for (;;) {
      saved = holder::resource::read_extractions(db, project.project_id, asset.asset_id);
      if (!saved.empty() || Clock::now() >= deadline) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - scheduled
    );
    spdlog::info(
        "PDF discovery observed {} saved extractions after {} ms",
        saved.size(),
        elapsed.count()
    );
    REQUIRE(saved.size() == 1);
  }
  CHECK(saved.front().source.resource_id == asset.resource_id);
  CHECK(saved.front().source.plaintext_sha256.size() == 64);
  CHECK(saved.front().provenance.processor == "poppler-cpp");
  check_pages(saved.front().pages);
  CHECK_FALSE(holder::resource::save_extraction(db, git, saved.front()));
  const auto extraction_path = holder::resource::resource_rel_path(saved.front().extraction_id);
  if (project.privacy_mode == "encrypted_git") {
    std::ifstream manifest(root / extraction_path, std::ios::binary);
    std::string header;
    std::getline(manifest, header);
    CHECK(header == "HolderPriv1");
  }

  // A staged correction can differ from both the reviewed blob and the working file.
  holder::git::GitRepo index_repo;
  index_repo.open_existing(root);
  const auto base = index_repo.head_oid();
  REQUIRE(base);
  const auto original_blob = index_repo.read_blob_at(*base, extraction_path);
  REQUIRE(original_blob);
  holder_context source_context(db, fts, &git);
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> translation_arena(
      holder_arena_new(),
      holder_arena_free
  );
  holder_translation_page translated_pages[] =
      {{1, "Résumé traduit"}, {2, "Deuxième page"}, {3, ""}, {4, "Quatrième page"}};
  holder_new_translation translation{
      {saved.front().extraction_id.c_str(), base->c_str()},
      "fr",
      {translated_pages, 4},
      {"test translator", "1", nullptr, "Preserve page boundaries", nullptr}
  };
  const holder_translation* stored_translation = nullptr;
  const auto create_translation = [&] {
    return holder_create_translation(
        &source_context,
        project.project_id.c_str(),
        &translation,
        translation_arena.get(),
        &stored_translation,
        nullptr
    );
  };
  translated_pages[1].source_page_number = 1;
  CHECK(create_translation() == HOLDER_ERROR_INVALID_ARGUMENT);
  translated_pages[1].source_page_number = 2;
  REQUIRE(create_translation() == HOLDER_OK);
  REQUIRE(stored_translation);
  const std::string translation_id = stored_translation->resource_id;
  REQUIRE(create_translation() == HOLDER_OK);
  REQUIRE(stored_translation);
  const std::string later_translation_id = stored_translation->resource_id;
  REQUIRE(later_translation_id != translation_id);
  const holder_resource* renamed = nullptr;
  const holder_resource_update rename{nullptr, "French translation", nullptr, nullptr};
  REQUIRE(
      holder_update_resource(
          &source_context,
          project.project_id.c_str(),
          translation_id.c_str(),
          &rename,
          translation_arena.get(),
          &renamed,
          nullptr
      ) == HOLDER_OK
  );
  REQUIRE(renamed);
  CHECK(std::string(renamed->label) == "French translation");
  const auto translation_path = holder::resource::resource_rel_path(translation_id);
  const auto translation_blob = index_repo.read_blob_at(*index_repo.head_oid(), translation_path);
  REQUIRE(translation_blob);
  if (project.project_key_id) {
    CHECK(translation_blob->starts_with("HolderPriv1\n"));
    CHECK(translation_blob->find("Deuxième page") == std::string::npos);
  }
  auto staged = holder::resource::ResourceRepo(db).get_bundle(saved.front().extraction_id).value();
  staged.resource.metadata.at("extraction.pages")[1] = "Staged correction";
  auto staged_blob = holder::resource::render_resource_manifest(staged);
  if (project.project_key_id) {
    staged_blob = holder::privacy::encrypt_project_blob(
        project.project_id,
        *project.project_key_id,
        staged_blob
    );
  }
  index_repo.write_file(extraction_path, staged_blob);
  index_repo.stage_path(extraction_path);
  index_repo.write_file(extraction_path, *original_blob);
  REQUIRE_FALSE(index_repo.path_is_clean(extraction_path));
  auto rerun = saved.front();
  rerun.pages[1].text = "Replacement text";
  CHECK_FALSE(holder::resource::save_reviewed_extraction(
      db,
      git,
      rerun,
      holder::resource::ExtractionSaveMode::Replace,
      base,
      {}
  ));
  CHECK_FALSE(index_repo.path_is_clean(extraction_path));
  index_repo.stage_path(extraction_path);
  REQUIRE(index_repo.path_is_clean(extraction_path));

  const auto received = dir / "received";
  holder::git::GitRepo receiver;
  receiver.open_or_init(received);
  // Exercise Windows Git checkout conversion on every platform.
  {
    std::ofstream config(received / ".git" / "config", std::ios::app);
    REQUIRE(config << "\n[core]\n\tautocrlf = true\n");
  }
  receiver.open_existing(received);
  receiver.set_remote("origin", root.string());
  receiver.pull_remote_ff_only("origin");
  REQUIRE(std::filesystem::is_regular_file(received / extraction_path));
  const auto checked_out_blob = holder::core::RealFs{}.read_file(received / extraction_path);
  REQUIRE(checked_out_blob.find("\r\n") != std::string::npos);
  REQUIRE(original_blob->find("\r\n") == std::string::npos);
  auto second_db = holder::test::open_db_with_schema(dir / "second.db");
  project.root_path = received.string();
  holder::project::ProjectRepo(second_db).create(project);
  holder::store::Rebuilder(second_db, nullptr).rebuild_project(project);
  const auto synced =
      holder::resource::read_extractions(second_db, project.project_id, asset.asset_id);
  REQUIRE(synced.size() == 1);
  CHECK(synced.front().extraction_id == saved.front().extraction_id);
  check_pages(synced.front().pages);
  CHECK(holder::resource::read_extractions(second_db, "other-project", asset.asset_id).empty());

  holder::index::FtsIndexer second_fts(second_db);
  holder_context context(second_db, second_fts);
  const auto received_translation = holder::resource::ResourceRepo(second_db).get(translation_id);
  REQUIRE(received_translation);
  CHECK(received_translation->label == "French translation");
  const auto check_translation = [&](holder_context& checkout,
                                     const std::string& project_id,
                                     std::initializer_list<std::string> expected_ids) {
    const holder_translation_reference_list* list = nullptr;
    REQUIRE(
        holder_list_extraction_translations(
            &checkout,
            project_id.c_str(),
            saved.front().extraction_id.c_str(),
            "fr",
            translation_arena.get(),
            &list,
            nullptr
        ) == HOLDER_OK
    );
    REQUIRE(list);
    REQUIRE(list->count == expected_ids.size());
    std::size_t index = 0;
    for (const auto& expected_id : expected_ids) {
      CHECK(std::string(list->items[index].resource_id) == expected_id);
      ++index;
    }
    const holder_translation* result = nullptr;
    REQUIRE(
        holder_get_translation(
            &checkout,
            project_id.c_str(),
            translation_id.c_str(),
            translation_arena.get(),
            &result,
            nullptr
        ) == HOLDER_OK
    );
    REQUIRE(result);
    CHECK(std::string(result->source.resource_id) == saved.front().extraction_id);
    CHECK(std::string(result->source.revision_oid) == *base);
    CHECK(std::string(result->target_language) == "fr");
    CHECK(std::string(result->provenance.processor) == "test translator");
    CHECK(std::string(result->provenance.processor_version) == "1");
    CHECK(result->provenance.model == nullptr);
    CHECK(std::string(result->provenance.instructions) == "Preserve page boundaries");
    REQUIRE(result->pages.count == 4);
    for (std::size_t index = 0; index < result->pages.count; ++index) {
      CHECK(
          result->pages.items[index].source_page_number ==
          translated_pages[index].source_page_number
      );
      CHECK(std::string(result->pages.items[index].text) == translated_pages[index].text);
    }
  };
  const auto check_original_snapshot = [&] {
    const auto snapshot = holder::contract::get_resource_history_snapshot(
        context,
        project.project_id,
        saved.front().extraction_id,
        *base
    );
    REQUIRE(snapshot.snapshot);
    CHECK(snapshot.snapshot->metadata.at("extraction.pages")[1] == "Phrase on page two");
    CHECK(
        snapshot.snapshot->metadata.at("extraction.source.plaintext_sha256").front() ==
        saved.front().source.plaintext_sha256
    );
  };
  check_translation(context, project.project_id, {later_translation_id, translation_id});
  const std::unique_ptr<holder_arena, decltype(&holder_arena_free)> arena(
      holder_arena_new(),
      holder_arena_free
  );
  const holder_extraction_list* result = nullptr;
  REQUIRE(
      holder_list_asset_extractions(
          &context,
          project.project_id.c_str(),
          asset.asset_id.c_str(),
          arena.get(),
          &result,
          nullptr
      ) == HOLDER_OK
  );
  REQUIRE(result->count == 1);
  const auto& pages = result->items[0].pages;
  REQUIRE(pages.count == 4);
  CHECK(pages.items[1].page_number == 2);
  CHECK(std::string(pages.items[1].text) == "Phrase on page two");

  const holder::resource::ResourceRepo::AssetSource extracted_source{
      project.project_id,
      asset.resource_id,
      asset.asset_id,
      saved.front().source.plaintext_sha256
  };
  const auto& operation = saved.front().provenance.operation;
  holder::resource::ResourceRepo second_resources(second_db);
  auto legacy = second_resources.get_bundle(saved.front().extraction_id).value();
  second_resources.remove(legacy.resource.resource_id);
  legacy.resource.resource_id = holder::identity::uuid_v4();
  legacy.resource.metadata.at("extraction.processor_version") = {"older Poppler"};
  second_resources.put_bundle(legacy);
  CHECK_FALSE(holder::resource::needs_extraction(second_resources, extracted_source, operation));

  holder::store::Rebuilder(second_db, nullptr).rebuild_project(project);
  holder::git::RealGitOps second_git;
  const auto alternative_id = holder::identity::uuid_v4();
  REQUIRE(holder::resource::save_reviewed_extraction(
      second_db,
      second_git,
      saved.front(),
      holder::resource::ExtractionSaveMode::Alternative,
      std::nullopt,
      alternative_id
  ));
  receiver.write_file(extraction_path, staged_blob);
  CHECK_FALSE(holder::resource::save_reviewed_extraction(
      second_db,
      second_git,
      rerun,
      holder::resource::ExtractionSaveMode::Replace,
      receiver.head_oid(),
      {}
  ));
  receiver.write_file(extraction_path, checked_out_blob);
  REQUIRE(holder::resource::save_reviewed_extraction(
      second_db,
      second_git,
      rerun,
      holder::resource::ExtractionSaveMode::Replace,
      receiver.head_oid(),
      {}
  ));
  check_original_snapshot();

  const auto local_project = projects.get(project.project_id).value();
  holder::resource::ResourceStore(db, nullptr, &git).remove(saved.front().extraction_id);
  REQUIRE(holder::resource::read_extractions(db, project.project_id, asset.asset_id).empty());
  git.set_remote("origin", received.string());
  try {
    git.pull_remote_ff_only("origin");
    FAIL("The deletion and the other device's revision should diverge");
  } catch (const holder::git::NonFastForwardPullError& conflict) {
    holder::sync::resolve_pull_conflicts(db, &fts, local_project, git, conflict, 4);
  }
  holder::sync::reconcile_index_after_pull(db, &fts, local_project);
  REQUIRE(std::filesystem::is_regular_file(root / extraction_path));
  const auto merged = holder::resource::read_extractions(db, project.project_id, asset.asset_id);
  REQUIRE(merged.size() == 1);
  CHECK(merged.front().extraction_id == alternative_id);
  CHECK_FALSE(holder::resource::ResourceRepo(db).get(saved.front().extraction_id));

  receiver.pull_remote_ff_only("origin");
  holder::store::Rebuilder(second_db, nullptr).rebuild_project(project);
  const auto merged_second =
      holder::resource::read_extractions(second_db, project.project_id, asset.asset_id);
  REQUIRE(merged_second.size() == 1);
  CHECK(merged_second.front().extraction_id == alternative_id);
  CHECK_FALSE(holder::resource::needs_extraction(second_resources, extracted_source, operation));
  check_translation(context, project.project_id, {later_translation_id, translation_id});
  check_original_snapshot();

  // A receiving checkout with just the current translation can display it before receiving history.
  const auto snapshot_root = dir / "snapshot";
  holder::git::GitRepo snapshot_repo;
  snapshot_repo.open_or_init(snapshot_root);
  snapshot_repo.write_file(translation_path, *translation_blob);
  snapshot_repo.stage_path(translation_path);
  snapshot_repo.commit("Translation snapshot");
  auto snapshot_db = holder::test::open_db_with_schema(dir / "snapshot.db");
  project.root_path = snapshot_root.string();
  holder::project::ProjectRepo(snapshot_db).create(project);
  holder::store::Rebuilder(snapshot_db, nullptr).rebuild_project(project);
  holder::index::FtsIndexer snapshot_fts(snapshot_db);
  holder_context snapshot_context(snapshot_db, snapshot_fts);
  REQUIRE_FALSE(snapshot_repo.head_contains_commit(*base));
  CHECK_THROWS_AS(
      holder::contract::get_resource_history_snapshot(
          snapshot_context,
          project.project_id,
          saved.front().extraction_id,
          *base
      ),
      holder::contract::NotFound
  );
  check_translation(snapshot_context, project.project_id, {translation_id});

  const auto saved_bundle = holder::resource::ResourceRepo(snapshot_db).get_bundle(translation_id);
  REQUIRE(saved_bundle);
  const std::pair<const char*, const char*> invalid_fields[] = {
      {"translation.source.revision_oid", "broken"},
      {"translation.source.resource_id", "bad/id"},
      {"translation.target_language", ""},
      {"translation.source_language", ""}
  };
  for (const auto& [field, value] : invalid_fields) {
    CAPTURE(field);
    auto corrupt = *saved_bundle;
    corrupt.resource.metadata[field] = {value};
    auto encoded = holder::resource::render_resource_manifest(corrupt);
    if (project.project_key_id) {
      encoded = holder::privacy::encrypt_project_blob(
          project.project_id,
          *project.project_key_id,
          encoded
      );
    }
    snapshot_repo.write_file(translation_path, encoded);
    snapshot_repo.stage_path(translation_path);
    snapshot_repo.commit("Corrupt translation fixture");
    holder::store::Rebuilder(snapshot_db, nullptr).rebuild_project(project);
    const holder_translation* result = nullptr;
    CHECK(
        holder_get_translation(
            &snapshot_context,
            project.project_id.c_str(),
            translation_id.c_str(),
            translation_arena.get(),
            &result,
            nullptr
        ) == HOLDER_ERROR_DATA_CORRUPTED
    );
    CHECK(result == nullptr);
  }
}

namespace {

// Keeps the daemon's log lines while a test runs, for tests that wait on the worker.
class CapturedLog {
 public:
  CapturedLog()
      : previous_(spdlog::default_logger()) {
    auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>(
        [this](const spdlog::details::log_msg& message) {
          const std::lock_guard lock(mutex_);
          lines_.emplace_back(message.payload.data(), message.payload.size());
        }
    );
    auto logger = std::make_shared<spdlog::logger>("captured", sink);
    logger->set_level(spdlog::level::info);
    spdlog::set_default_logger(logger);
  }
  ~CapturedLog() { spdlog::set_default_logger(previous_); }
  CapturedLog(const CapturedLog&) = delete;
  CapturedLog& operator=(const CapturedLog&) = delete;

  // The lines containing text, waiting up to timeout for at least count of them.
  std::vector<std::string> wait_for(
      std::string_view text,
      std::size_t count = 1,
      std::chrono::seconds timeout = std::chrono::seconds(30)
  ) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
      std::vector<std::string> found;
      {
        const std::lock_guard lock(mutex_);
        for (const auto& line : lines_)
          if (line.find(text) != std::string::npos) found.push_back(line);
      }
      if (found.size() >= count || std::chrono::steady_clock::now() >= deadline) return found;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }

 private:
  std::shared_ptr<spdlog::logger> previous_;
  std::mutex mutex_;
  std::vector<std::string> lines_;
};

struct RetryFixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keystore{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keystore").string()};
  holder::test::EnvGuard cache{"XDG_CACHE_HOME", (dir / "cache").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::git::RealGitOps git;
  std::unique_ptr<holder::privacy::SecretStore> secrets =
      holder::privacy::make_encrypted_file_secret_store_for_tests(dir / "secrets");
  std::string card_id = holder::identity::uuid_v4();

  RetryFixture() {
    holder::test::create_project(db, "project-1", (dir / "project").string());
    holder::index::FtsIndexer fts(db);
    holder::model::Card card;
    card.card_id = card_id;
    card.project_id = "project-1";
    card.title = "PDF fixture";
    holder::card::CardStore(db, &fts).create(card, "");
  }

  void add_location(const std::string& location_id) {
    const holder::model::Location
        location{location_id, "project-1", "PDF fixtures", "local_directory", {}, 1, 1};
    holder::resource::LocationStore(db, nullptr, &git).put(location);
    bind(location_id);
  }

  void bind(const std::string& location_id) {
    holder::resource::LocationBindingStore(*secrets).bind(
        "project-1",
        location_id,
        {1, "local_directory", {{"root_path", (dir / location_id).string()}}},
        "PDF fixtures",
        1
    );
  }

  void unbind(const std::string& location_id) {
    holder::resource::LocationBindingStore(*secrets).unbind("project-1", location_id);
  }

  holder::resource::AssetImportResult import(const std::string& location_id, std::string title) {
    const auto source = dir / (title + ".pdf");
    std::filesystem::rename(make_pdf(dir, title), source);
    return import_file(location_id, source);
  }

  holder::resource::AssetImportResult import_file(
      const std::string& location_id,
      const std::filesystem::path& source
  ) {
    holder::resource::LocalDirectoryProvider provider(dir / location_id);
    return holder::resource::AssetImportService(
               db,
               dir / "staging",
               holder::identity::uuid_v4,
               nullptr,
               &git
    )
        .import_file({"project-1", card_id, location_id, source, 2}, provider);
  }

  std::vector<holder::contract::Extraction> wait_for_extraction(const std::string& asset_id) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    auto saved = holder::resource::read_extractions(db, "project-1", asset_id);
    while (saved.empty() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      saved = holder::resource::read_extractions(db, "project-1", asset_id);
    }
    return saved;
  }
};

class PdfTitleRunner final : public holder::llm::RunnerClient {
 public:
  std::promise<std::optional<std::string>> requested_model;

  void start_background_probe() override {}
  holder::llm::RunnerStatus status() const override { return {}; }
  holder::llm::RunnerStatus retry() override { return {}; }
  holder::llm::RunnerPullJob start_pull(const std::string&) override { return {}; }
  std::optional<holder::llm::RunnerPullJob> get_pull(const std::string&) const override {
    return {};
  }
  std::vector<holder::llm::RunnerPullJob> list_pulls() const override { return {}; }

  std::optional<std::string> generate_local_suggestion(
      const std::string&,
      const std::atomic<bool>&,
      std::optional<std::string_view> preferred_model,
      std::chrono::milliseconds,
      std::string_view
  ) override {
    requested_model.set_value(
        preferred_model ? std::optional<std::string>(*preferred_model) : std::nullopt
    );
    return "Library Opening Hours";
  }

  bool
  stream_generate(const std::string&, const std::string&, const std::string&, const std::function<void(const std::string&)>&, std::string*, holder::llm::ChatTurn*)
      override {
    return false;
  }
};

} // namespace

TEST_CASE("PDF titles honor a legacy bare fast model name", "[extraction][pdf-title]") {
  using namespace std::chrono_literals;
  RetryFixture fixture;
  fixture.add_location("location-1234");
  // These placeholders leave the PDF without a usable metadata, filename or layout title.
  const auto source = fixture.dir / "Document.pdf";
  std::filesystem::rename(
      make_pdf(fixture.dir, "Document", {"BT /F 16 Tf 10 155 Td (Document) Tj ET"}),
      source
  );
  fixture.import_file("location-1234", source);

  // Insert a legacy row directly. The normal setter already stores a qualified model name.
  fixture.db.exec("INSERT INTO ai_local_model_config(key, fast_model, updated_at) "
                  "VALUES('global', 'llama3.2:3b', 7);");
  const auto runner = std::make_shared<PdfTitleRunner>();
  auto requested = runner->requested_model.get_future();
  holder::extraction::PdfExtractionWorker worker(fixture.db.path(), *fixture.secrets, runner);
  worker.discover();
  REQUIRE(requested.wait_for(20s) == std::future_status::ready);
  CHECK(requested.get() == "llama3.2:3b");
}

TEST_CASE("Daemon retries a failed PDF extraction within seconds", "[extraction][resources]") {
  RetryFixture fixture;
  fixture.add_location("location-1234");
  const auto asset = fixture.import("location-1234", "Retried");
  // Without a binding, the first attempt can't read the PDF.
  fixture.unbind("location-1234");

  CapturedLog log;
  holder::extraction::PdfExtractionWorker worker(fixture.db.path(), *fixture.secrets);
  worker.discover();
  const auto reason = log.wait_for("Could not read asset " + asset.asset_id);
  REQUIRE(reason.size() == 1);
  CHECK(reason.front().ends_with("storage location configuration required"));
  REQUIRE(log.wait_for(asset.asset_id + " will be retried in 5 s").size() == 1);
  CHECK(holder::resource::read_extractions(fixture.db, "project-1", asset.asset_id).empty());

  fixture.bind("location-1234");
  CHECK(fixture.wait_for_extraction(asset.asset_id).size() == 1);
}

TEST_CASE("Daemon backs off a failing PDF whose sibling was extracted", "[extraction][resources]") {
  RetryFixture fixture;
  fixture.add_location("location-1234");
  fixture.add_location("location-5678");
  const auto healthy = fixture.import("location-1234", "Healthy");
  const auto failing = fixture.import("location-5678", "Failing");
  // Put both PDFs in one resource, so each pass over the resource sees the healthy one.
  fixture.db.exec(
      "UPDATE assets SET resource_id = '" + healthy.resource_id + "' WHERE asset_id = '" +
      failing.asset_id + "'"
  );
  fixture.unbind("location-5678");

  CapturedLog log;
  holder::extraction::PdfExtractionWorker worker(fixture.db.path(), *fixture.secrets);
  worker.discover();
  REQUIRE(fixture.wait_for_extraction(healthy.asset_id).size() == 1);
  const auto retries = log.wait_for(failing.asset_id + " will be retried in", 2);
  REQUIRE(retries.size() == 2);
  CHECK(retries[0].ends_with("retried in 5 s"));
  CHECK(retries[1].ends_with("retried in 20 s"));
  CHECK(log.wait_for(healthy.asset_id + " will be retried", 1, std::chrono::seconds(0)).empty());
}
