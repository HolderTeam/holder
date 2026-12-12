#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "platform/Migrations.h"
#include "resource/ResourceRepo.h"

#include "ai/AiMessageRepo.h"
#include "ai/AiThreadRepo.h"
#include "model/AiMessage.h"
#include "model/AiThread.h"

#include <array>
#include <string_view>

TEST_CASE("Contract Search finds card and AI message matches", "[contract][search]") {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  context.projects_root = dir / "projects";

  holder::contract::NewProject project_request;
  project_request.name = "Search";
  project_request.privacy_mode = holder::contract::NewProjectPrivacyMode::Plain;
  const auto project = holder::contract::create_project(context, project_request);
  holder::contract::NewCard card_request;
  card_request.title = "Search card";
  card_request.content = "A unique sapphire phrase";
  const auto card = holder::contract::create_card(context, project.project_id, card_request);

  const auto cards = holder::contract::search_cards(context, project.project_id, "sapphire", 20, 0);
  REQUIRE(cards.size() == 1);
  REQUIRE(cards[0].card_id == card.card_id);
  REQUIRE(cards[0].snippet.find("[sapphire]") != std::string::npos);
  REQUIRE(holder::contract::search_cards(context, project.project_id, "sapphire", 20, 1).empty());

  holder::model::AiThread thread;
  thread.thread_id = "search-thread";
  thread.project_id = project.project_id;
  thread.title = "Conversation";
  thread.created_at = thread.updated_at = 10;
  holder::ai::AiThreadRepo(db).create(thread);
  holder::model::AiMessage message;
  message.message_id = "search-message";
  message.thread_id = thread.thread_id;
  message.role = "user";
  message.source = "manual";
  message.content = "A unique sapphire message";
  message.created_at = 11;
  holder::ai::AiMessageRepo(db, &fts).append(message);

  const auto messages =
      holder::contract::search_ai_messages(context, project.project_id, "sapphire", 20, 0);
  REQUIRE(messages.size() == 1);
  REQUIRE(messages[0].message_id == message.message_id);
  REQUIRE_THROWS_AS(
      holder::contract::search_cards(context, project.project_id, "\"unbalanced", 20, 0),
      holder::contract::InvalidArgument
  );
  REQUIRE_THROWS_AS(
      holder::contract::search_ai_messages(context, project.project_id, "\"unbalanced", 20, 0),
      holder::contract::InvalidArgument
  );
}

TEST_CASE(
    "Resource search returns PDF matches by source attachment and page",
    "[contract][search]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  db.exec(R"sql(
INSERT INTO projects(project_id, name, root_path, created_at, updated_at)
VALUES ('library', 'Library', '/library', 1, 1), ('other', 'Other', '/other', 1, 1);
INSERT INTO resources(resource_id, project_id, type, label, created_at, updated_at)
VALUES ('books', 'library', 'book', 'Field notes', 1, 1),
       ('extraction-1', 'library', 'extraction', 'PDF extraction', 1, 1),
       ('other-books', 'other', 'book', 'Other notes', 1, 1),
       ('extraction-2', 'other', 'extraction', 'PDF extraction', 1, 1);
INSERT INTO assets(asset_id, resource_id, project_id, original_filename, media_type,
                   byte_size, plaintext_sha256, created_at, updated_at)
VALUES ('appendix', 'books', 'library', 'Appendix.pdf', 'application/pdf', 5, 'other-hash', 1, 1),
       ('first', 'books', 'library', 'Notes.pdf', 'application/pdf', 5, 'hash', 1, 1),
       ('second', 'other-books', 'other', 'Other.pdf', 'application/pdf', 5, 'hash', 1, 1);
INSERT INTO resource_metadata(resource_id, property, value_index, value)
VALUES ('books', 'topic', 0, 'Longitudes'),
       ('extraction-1', 'extraction.operation', 0, 'pdf_embedded_text'),
       ('extraction-1', 'extraction.source.resource_id', 0, 'books'),
       ('extraction-1', 'extraction.source.asset_id', 0, 'first'),
       ('extraction-1', 'extraction.source.plaintext_sha256', 0, 'hash'),
       ('extraction-1', 'extraction.pages', 0, ''),
       ('extraction-1', 'extraction.pages', 1, 'A searchable sapphire phrase'),
       ('extraction-1', 'extraction.pages', 2, 'Page three'),
       ('extraction-1', 'extraction.pages', 3, 'Header' || char(1, 10) || 'bibliothèque.'),
       ('extraction-1', 'extraction.pages', 4, 'bibliothèque.' || char(10, 2) || 'Footer'),
       ('extraction-1', 'extraction.pages', 5, 'Header' || char(1) || '0' || char(3) || 's bibliothèque.'),
       ('extraction-2', 'extraction.operation', 0, 'pdf_embedded_text'),
       ('extraction-2', 'extraction.source.resource_id', 0, 'other-books'),
       ('extraction-2', 'extraction.source.asset_id', 0, 'second'),
       ('extraction-2', 'extraction.source.plaintext_sha256', 0, 'hash'),
       ('extraction-2', 'extraction.pages', 0, 'A searchable sapphire phrase. Việt Nam. Viet Nam.');
UPDATE schema_version SET version = 10;
)sql");
  REQUIRE(holder::platform::Migrations::migrate_to_latest(db));
  holder::index::FtsIndexer fts(db);
  holder_context context(db, fts);
  const auto search = [&](const std::string& project, const std::string& query) {
    return holder::contract::search_pdf_pages(context, project, query, 20, 0);
  };
  const auto hits = search("library", "\"searchable sapphire phrase\"");
  REQUIRE(hits.size() == 1);
  CHECK(hits.front().resource_id == "books");
  CHECK(hits.front().label == "Field notes");
  CHECK(hits.front().snippet == "A searchable sapphire phrase");
  REQUIRE(hits.front().snippet_ranges.size() == 1);
  CHECK(hits.front().snippet_ranges.front().start_byte == 2);
  CHECK(hits.front().snippet_ranges.front().end_byte == 28);
  CHECK(hits.front().pdf_page.asset_id == "first");
  CHECK(hits.front().pdf_page.filename == "Notes.pdf");
  CHECK(hits.front().pdf_page.page_number == 2);
  const auto other = search("other", "sapphire");
  REQUIRE(other.size() == 1);
  CHECK(other.front().pdf_page.asset_id == "second");
  CHECK(other.front().pdf_page.page_number == 1);
  const auto vietnam = search("other", "viet");
  REQUIRE(vietnam.size() == 1);
  REQUIRE(vietnam.front().page_match_ranges.size() == 1);
  const std::string vietnam_page = "A searchable sapphire phrase. Việt Nam. Viet Nam.";
  const auto& viet = vietnam.front().page_match_ranges.front();
  CHECK(viet.start_byte == vietnam_page.find("Viet"));
  CHECK(viet.end_byte == viet.start_byte + 4);
  CHECK(search("library", "\"phrase page\"").empty());

  const std::array<std::string_view, 3> pages_with_controls{
      "Header\001\nbibliothèque.",
      "bibliothèque.\n\002Footer",
      "Header\0010\003s bibliothèque."
  };
  const auto accented = search("library", "bibliotheque");
  REQUIRE(accented.size() == pages_with_controls.size());
  const std::string_view word = "bibliothèque";
  for (const auto& hit : accented) {
    REQUIRE(hit.pdf_page.page_number >= 4);
    const auto& page = pages_with_controls.at(hit.pdf_page.page_number - 4);
    CHECK(hit.snippet == page);
    const auto expected_offset = page.find(word);
    REQUIRE(hit.snippet_ranges.size() == 1);
    CHECK(hit.snippet_ranges.front().start_byte == expected_offset);
    CHECK(hit.snippet_ranges.front().end_byte == expected_offset + word.size());
    REQUIRE(hit.page_match_ranges.size() == 1);
    CHECK(hit.page_match_ranges.front().start_byte == expected_offset);
    CHECK(hit.page_match_ranges.front().end_byte == expected_offset + word.size());
  }

  for (const auto* query : {"type:extraction AND sapphire", "sapphire AND three"}) {
    const auto extraction = holder::contract::search_resources(context, "library", query, 20, 0);
    REQUIRE(extraction.size() == 1);
    CHECK(extraction.front().resource_id == "extraction-1");
  }
  CHECK(search("library", "sapphire AND three").empty());
  const auto metadata =
      holder::contract::search_resources(context, "library", "metadata:Longitudes", 20, 0);
  REQUIRE(metadata.size() == 1);
  CHECK(search("library", "Longitudes").empty());

  db.exec(R"sql(
INSERT INTO resources(resource_id, project_id, type, label, created_at, updated_at)
VALUES ('alternative', 'library', 'extraction', 'Alternative extraction', 2, 2);
INSERT INTO resource_metadata(resource_id, property, value_index, value)
VALUES ('alternative', 'extraction.operation', 0, 'pdf_embedded_text'),
       ('alternative', 'extraction.source.resource_id', 0, 'books'),
       ('alternative', 'extraction.source.asset_id', 0, 'first'),
       ('alternative', 'extraction.source.plaintext_sha256', 0, 'hash'),
       ('alternative', 'extraction.pages', 1, 'A searchable sapphire phrase with amethyst'),
       ('alternative', 'extraction.pages', 2, 'A sapphire on the next page');
)sql");
  fts.insert_resource("alternative");
  const auto deduplicated = search("library", "\"searchable sapphire phrase\"");
  REQUIRE(deduplicated.size() == 1);
  CHECK(deduplicated.front().snippet == hits.front().snippet);
  const auto alternative_only = search("library", "amethyst");
  REQUIRE(alternative_only.size() == 1);
  CHECK(alternative_only.front().pdf_page.page_number == 2);
  CHECK(alternative_only.front().extraction_id == "alternative");
  CHECK(deduplicated.front().extraction_id == "extraction-1");
  const auto latest_first =
      holder::resource::ResourceRepo(db).list_for_extraction_source("library", "first");
  REQUIRE(latest_first.size() == 2);
  CHECK(latest_first.front().resource_id == "alternative");
  db.exec("UPDATE resources SET updated_at = 3 WHERE resource_id = 'extraction-1';");
  const auto corrected_first =
      holder::resource::ResourceRepo(db).list_for_extraction_source("library", "first");
  REQUIRE(corrected_first.size() == 2);
  CHECK(corrected_first.front().resource_id == "extraction-1");
  const auto first_page = holder::contract::search_pdf_pages(context, "library", "sapphire", 1, 0);
  const auto second_page = holder::contract::search_pdf_pages(context, "library", "sapphire", 1, 1);
  REQUIRE(first_page.size() == 1);
  REQUIRE(second_page.size() == 1);
  CHECK(first_page.front().pdf_page.page_number != second_page.front().pdf_page.page_number);
  CHECK(holder::contract::search_pdf_pages(context, "library", "sapphire", 1, 2).empty());

  db.exec("UPDATE assets SET plaintext_sha256 = 'new-revision' WHERE asset_id = 'first';");
  CHECK(search("library", "sapphire").empty());
  db.exec("UPDATE assets SET plaintext_sha256 = 'hash' WHERE asset_id = 'first';");
  holder::resource::ResourceRepo(db).remove("extraction-1");
  holder::resource::ResourceRepo(db).remove("alternative");
  CHECK(search("library", "sapphire").empty());
  CHECK(search("other", "sapphire").size() == 1);
}

TEST_CASE("Automatic attachment text finds live cards once", "[contract][search]") {
  using namespace holder::contract;
  const auto dir = holder::test::make_temp_dir();
  auto db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts(db);
  holder_context context(db, fts);
  context.projects_root = dir / "projects";
  NewProject request;
  request.name = "Attachments";
  request.privacy_mode = NewProjectPrivacyMode::Plain;
  const auto project = create_project(context, request).project_id;
  NewCard note;
  note.title = "Expenses";
  const auto card = create_card(context, project, note).card_id;
  const std::string hash(64, 'a');
  db.exec(
      "INSERT INTO resources(resource_id, project_id, type, label, created_at, updated_at) VALUES ('receipts','" +
      project + "','file','Receipts',1,1);"
  );
  db.exec(
      "INSERT INTO assets(asset_id,resource_id,project_id,original_filename,media_type,byte_size,plaintext_sha256,created_at,updated_at) VALUES ('scan','receipts','" +
      project + "','scan.png','image/png',10,'" + hash + "',1,1), ('pdf','receipts','" + project +
      "','bill.pdf','application/pdf',10,'" + hash + "',1,1);"
  );
  db.exec(
      "INSERT INTO card_links(project_id,from_card_id,to_card_id,to_type,kind,created_at) VALUES ('" +
      project + "','" + card + "','receipts','resource','attachment',1);"
  );
  AutomaticExtraction image{
      {"receipts", "scan", std::string(64, 'b')},
      {"image_ocr", "ML Kit", "16", "reading_order"},
      {{1, "Sapphire hardware"}},
      OcrProvenance{"ML Kit 16", "Latin", {{1}}},
      std::nullopt,
      std::nullopt
  };
  REQUIRE_FALSE(save_automatic_extraction(context, project, image).saved);
  image.source.plaintext_sha256 = hash;
  REQUIRE(save_automatic_extraction(context, project, image).saved);
  image.pages[0].text = "something else";
  CHECK_FALSE(save_automatic_extraction(context, project, image).saved);
  auto search = [&] {
    return search_attachment_cards(context, project, "sapphire", 20, 0);
  };
  REQUIRE(search().size() == 1);
  CHECK(search().front().card_id == card);
  CHECK(search().front().snippet == "[Sapphire] hardware");
  CHECK(search_pdf_pages(context, project, "sapphire", 20, 0).empty());
  CHECK(search_cards(context, project, "sapphire", 20, 0).empty());
  db.exec("DELETE FROM pdf_pages_fts; UPDATE schema_version SET version = 15;");
  REQUIRE(holder::platform::Migrations::migrate_to_latest(db));
  REQUIRE(search().size() == 1);
  AutomaticExtraction pdf{
      {"receipts", "pdf", hash},
      {"pdf_embedded_text", "Android", "35", "reading_order"},
      {{1, "sapphire"}, {2, ""}, {3, ""}},
      std::nullopt,
      true,
      std::nullopt
  };
  const auto before_pdf =
      list_project_history(context, project, 1, std::nullopt, std::nullopt).head_oid;
  REQUIRE(before_pdf);
  REQUIRE(save_automatic_extraction(context, project, pdf).saved);
  const auto pending = get_deferred_pdf_ocr(context, project, pdf.source);
  REQUIRE(pending.revision);
  REQUIRE(pending.pages.size() == 2);
  CHECK(pending.pages[0].page_number == 2);
  CHECK(pending.pages[1].page_number == 3);
  CHECK(search_pdf_pages(context, project, "sapphire", 20, 0).size() == 1);

  pdf.base_revision = before_pdf;
  pdf.defer_blank_pdf_pages = false;
  pdf.pages = {{1, "do not overwrite"}, {2, "sapphire scanned"}, {3, ""}};
  pdf.ocr = OcrProvenance{"ML Kit 16", "Latin", {{2}}};
  CHECK_FALSE(save_automatic_extraction(context, project, pdf).saved);
  pdf.base_revision = pending.revision;
  REQUIRE(save_automatic_extraction(context, project, pdf).saved);
  CHECK_FALSE(save_automatic_extraction(context, project, pdf).saved);
  CHECK_FALSE(get_deferred_pdf_ocr(context, project, pdf.source).revision);
  CHECK(search_pdf_pages(context, project, "overwrite", 20, 0).empty());
  CHECK(search().size() == 1);
  CHECK(search_pdf_pages(context, project, "sapphire", 20, 0).size() == 2);
  CHECK(search_attachment_cards(context, project, "sapphire", 1, 1).empty());
  db.exec("UPDATE cards SET deleted_at = 1;");
  CHECK(search().empty());
  db.exec("UPDATE cards SET deleted_at = NULL; UPDATE assets SET plaintext_sha256 = 'different';");
  CHECK(search().empty());
}
