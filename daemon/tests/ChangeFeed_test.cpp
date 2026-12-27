#include "api/support/ChangeFeed.h"
#include "api/support/EventService.h"
#include "http_test_helpers.h"

#include <sqlite3.h>

using namespace holder::api::support;

TEST_CASE("Change feed observes committed background writes and same-second edits", "[events]") {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto writer = holder::test::open_db_with_schema(path);
  writer.exec(
      "INSERT INTO projects(project_id,name,root_path,created_at,updated_at) VALUES('p','P','/missing-holder-event-test',1,1)"
  );
  holder::platform::Db observer;
  observer.open(path);
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  REQUIRE(feed.revisions()["p"].is_null());
  writer.exec("BEGIN");
  writer.exec(
      "INSERT INTO cards(card_id,project_id,title,rel_path,created_at,updated_at) VALUES('c','p','C','c.md',1,1)"
  );
  feed.poll();
  REQUIRE(journal.read().events.empty());
  writer.exec("COMMIT");
  feed.poll();
  auto batch = journal.read();
  REQUIRE(batch.events.size() == 1);
  REQUIRE(batch.events[0].name == "card.changed");
  REQUIRE(batch.events[0].data["entity_id"] == "c");
  REQUIRE(batch.events[0].data["git_revision"].is_null());
  const auto before = batch.cursor;
  writer.exec("UPDATE cards SET title='Edited' WHERE card_id='c'");
  feed.poll();
  REQUIRE(journal.read(before).events.size() == 1);
  auto cursor = journal.cursor();
  writer.exec("BEGIN; UPDATE cards SET title='Rolled back' WHERE card_id='c'; ROLLBACK;");
  feed.poll();
  REQUIRE(journal.read(cursor).events.empty());
  writer.exec("INSERT INTO card_tags(card_id,project_id,tag,created_at) VALUES('c','p','new',1)");
  feed.poll();
  REQUIRE(journal.read(cursor).events.size() == 1);
  cursor = journal.cursor();
  writer.exec("DELETE FROM cards WHERE card_id='c'");
  feed.poll();
  REQUIRE(journal.read(cursor).events[0].data["deleted"] == true);
}

TEST_CASE("Change feed scopes people and claims to their project across reindexing", "[events]") {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto writer = holder::test::open_db_with_schema(path);
  writer.exec("INSERT INTO projects(project_id,name,root_path,created_at,updated_at) VALUES"
              "('p','P','/missing-p',1,1),('q','Q','/missing-q',1,1);"
              "INSERT INTO identities VALUES('q','alice','{}');");
  holder::platform::Db observer;
  observer.open(path);
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  writer.exec(
      "BEGIN;"
      "INSERT INTO identities VALUES('p','alice','{}');"
      "INSERT INTO claims(project_id,claim_id,subject_type,subject_id,property,record_json) "
      "VALUES('p','name','identity','alice','known_as','private spelling');"
  );
  feed.poll();
  CHECK(journal.read().events.empty());
  writer.exec("COMMIT");
  feed.poll();
  const auto batch = journal.read();
  REQUIRE(batch.events.size() == 2);
  CHECK(batch.events[0].name == "claim.changed");
  CHECK(batch.events[0].data["entity_id"] == "name");
  CHECK(batch.events[0].data.dump().find("private spelling") == std::string::npos);
  CHECK(batch.events[1].name == "identity.changed");
  CHECK(batch.events[1].data["entity_id"] == "alice");
  for (const auto& event : batch.events)
    CHECK(event.data["project_id"] == "p");

  // A pull replaces the index rows. Only a changed record should invalidate a client.
  writer.exec("BEGIN;"
              "DELETE FROM identities WHERE project_id='p';"
              "INSERT INTO identities VALUES('p','alice','{}');"
              "UPDATE claims SET record_json='withdrawn' WHERE project_id='p';"
              "COMMIT");
  feed.poll();
  const auto changes = journal.read(batch.cursor);
  REQUIRE(changes.events.size() == 1);
  CHECK(changes.events.front().name == "claim.changed");
  CHECK_FALSE(changes.events.front().data["deleted"].get<bool>());
}

TEST_CASE("Change feed tracks Git-only commits without a database mutation", "[events]") {
  const auto dir = holder::test::make_temp_dir();
  holder::git::GitRepo git;
  git.open_or_init(dir / "project");
  git.write_file("card.md", "first");
  git.stage_path("card.md");
  git.commit("first");
  const auto first = git.head_oid();
  auto writer = holder::test::open_db_with_schema(dir / "holder.db");
  holder::model::Project project;
  project.project_id = "p";
  project.name = "P";
  project.root_path = (dir / "project").string();
  project.created_at = project.updated_at = 1;
  holder::project::ProjectRepo(writer).create(project);
  holder::platform::Db observer;
  observer.open(dir / "holder.db");
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  REQUIRE(feed.revisions()["p"] == first.value());
  git.write_file("card.md", "second");
  git.stage_path("card.md");
  git.commit("second");
  feed.poll();
  auto events = journal.read().events;
  REQUIRE(events.size() == 1);
  REQUIRE(events[0].name == "project.changed");
  REQUIRE(events[0].data["git_revision"] == git.head_oid().value());
  REQUIRE(events[0].data["deleted"] == false);
  feed.poll();
  REQUIRE(journal.read().events.size() == 1);
}

TEST_CASE("Change feed wakes PDF extraction only for committed PDF resources", "[events]") {
  const auto dir = holder::test::make_temp_dir();
  auto writer = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(writer, "p", (dir / "project").string());
  holder::platform::Db observer;
  observer.open(writer.path());
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  std::vector<std::string> resources;
  std::vector<std::string> translations;
  const auto changed = [&](std::optional<std::string> resource_id) {
    REQUIRE(resource_id);
    resources.push_back(*resource_id);
  };
  const auto translation_changed = [&](std::optional<std::string> extraction_id) {
    REQUIRE(extraction_id);
    translations.push_back(*extraction_id);
  };

  writer.exec(
      "BEGIN;"
      "INSERT INTO resources VALUES ('pdf','p','file','PDF',1,1),"
      "                             ('image','p','file','Image',1,1);"
      "INSERT INTO assets VALUES ('pdf-asset','pdf','p','a.pdf','application/pdf',1,'pdf-hash',1,1),"
      "                          ('image-asset','image','p','b.gif','image/gif',1,'image-hash',1,1);"
  );
  feed.poll(changed);
  CHECK(resources.empty());
  writer.exec("COMMIT;");
  feed.poll(changed);
  CHECK(resources == std::vector<std::string>{"pdf"});

  resources.clear();
  writer.exec("UPDATE resources SET label = 'Edited image' WHERE resource_id = 'image';");
  feed.poll(changed);
  CHECK(resources.empty());

  writer.exec(
      "INSERT INTO resources VALUES ('extracted','p','extraction','Extracted text',1,1);"
      "INSERT INTO resource_metadata VALUES ('extracted','extraction.source.resource_id',0,'pdf');"
  );
  feed.poll(changed, translation_changed);
  CHECK(resources == std::vector<std::string>{"pdf"});
  CHECK(translations == std::vector<std::string>{"extracted"});

  resources.clear();
  translations.clear();
  writer.exec("INSERT INTO resource_metadata VALUES ('pdf','pdf.title.pdf-asset',0,'pdf-hash');");
  feed.poll(changed, translation_changed);
  CHECK(translations == std::vector<std::string>{"extracted"});
  CHECK(resources == std::vector<std::string>{"pdf"});

  resources.clear();
  writer.exec("DELETE FROM resources WHERE resource_id = 'extracted';");
  feed.poll(changed);
  CHECK(resources == std::vector<std::string>{"pdf"});
}

TEST_CASE("Change feed can retry a snapshot after a required table is restored", "[events]") {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto writer = holder::test::open_db_with_schema(path);
  holder::test::create_project(writer, "p", (path.parent_path() / "project").string());
  holder::platform::Db observer;
  observer.open(path);
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  const auto cursor = journal.cursor();

  writer.exec("ALTER TABLE cards RENAME TO hidden_cards");
  REQUIRE_THROWS(feed.poll());
  CHECK(journal.read(cursor).events.empty());

  writer.exec("ALTER TABLE hidden_cards RENAME TO cards");
  writer.exec("INSERT INTO cards(card_id,project_id,title,rel_path,created_at,updated_at) "
              "VALUES('c','p','C','c.md',1,1)");
  REQUIRE_NOTHROW(feed.poll());
  const auto batch = journal.read(cursor);
  REQUIRE(batch.events.size() == 1);
  CHECK(batch.events.front().name == "card.changed");
  CHECK(batch.events.front().data.at("entity_id") == "c");
}

TEST_CASE(
    "Change feed queues late translations once per source extraction",
    "[events][pdf-title]"
) {
  const auto dir = holder::test::make_temp_dir();
  auto writer = holder::test::open_db_with_schema(dir / "holder.db");
  holder::test::create_project(writer, "p", (dir / "project").string());
  holder::test::create_project(writer, "other", (dir / "other").string());
  writer.exec(
      "INSERT INTO resources VALUES ('pdf','p','file','PDF',1,1),"
      " ('extracted','p','extraction','Extracted text',1,1);"
      "INSERT INTO resource_metadata VALUES ('extracted','extraction.source.resource_id',0,'pdf'),"
      " ('pdf','pdf.title.pdf-asset',0,'New title');"
  );
  holder::platform::Db observer;
  observer.open(writer.path());
  EventJournal journal;
  ChangeFeed feed(observer, journal);
  std::vector<std::string> queued;
  const auto changed = [&](std::optional<std::string> extraction) {
    REQUIRE(extraction);
    queued.push_back(*extraction);
  };

  writer.exec("INSERT INTO resources VALUES ('late1','p','holder.translation','A',1,1),"
              " ('late2','p','holder.translation','B',1,1),"
              " ('foreign','other','holder.translation','Foreign',1,1);"
              "INSERT INTO resource_metadata VALUES"
              " ('late1','translation.source.resource_id',0,'extracted'),"
              " ('late2','translation.source.resource_id',0,'extracted'),"
              " ('foreign','translation.source.resource_id',0,'extracted');");
  feed.poll({}, changed);
  CHECK(queued == std::vector<std::string>{"extracted"});
  queued.clear();
  writer.exec("UPDATE resources SET label = 'Foreign edit' WHERE resource_id = 'foreign';");
  feed.poll({}, changed);
  CHECK(queued.empty());

  writer.exec("UPDATE resources SET label = 'New PDF label' WHERE resource_id = 'pdf';"
              "UPDATE resources SET label = 'Updated translation' WHERE resource_id = 'late1';");
  feed.poll({}, changed);
  CHECK(queued == std::vector<std::string>{"extracted"});
  queued.clear();
  writer.exec("DELETE FROM resources WHERE resource_id = 'late2';");
  feed.poll({}, changed);
  CHECK(queued.empty());
}

TEST_CASE("Event checkpoints encode project IDs as one history URL segment", "[events]") {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto db = holder::test::open_db_with_schema(path);
  const std::string id = "a b/c%";
  holder::test::create_project(db, id, (path.parent_path() / "project").string());
  EventService service(path);
  const auto checkpoint = service.current_checkpoint(id);
  REQUIRE(checkpoint);
  CHECK(checkpoint->history_urls.at(id) == "/projects/a%20b%2Fc%25/history");
  CHECK_FALSE(checkpoint->git_revisions.at(id));
  CHECK_THROWS_AS(service.subscribe(id, "", "invalid-cursor"), std::invalid_argument);
}

TEST_CASE(
    "Change feed rejects a suppressed data-version probe without damaging its connection",
    "[events][feed-boundaries]"
) {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto db = holder::test::open_db_with_schema(path);
  EventJournal journal;
  REQUIRE(
      sqlite3_set_authorizer(
          db.handle(),
          [](void*, int action, const char* name, const char*, const char*, const char*) {
            return action == SQLITE_PRAGMA && name && std::string_view(name) == "data_version"
                       ? SQLITE_IGNORE
                       : SQLITE_OK;
          },
          nullptr
      ) == SQLITE_OK
  );
  CHECK_THROWS_AS(ChangeFeed(db, journal), std::runtime_error);
  REQUIRE(sqlite3_set_authorizer(db.handle(), nullptr, nullptr) == SQLITE_OK);
  CHECK_NOTHROW(ChangeFeed(db, journal));
}

TEST_CASE(
    "Event service replays an observer failure after recovery with subscriber-specific data",
    "[events][feed-boundaries]"
) {
  const auto path = holder::test::make_temp_dir() / "holder.db";
  auto db = holder::test::open_db_with_schema(path);
  holder::test::create_project(db, "p", (path.parent_path() / "project").string());
  // Outlives the service, whose workers may still hold the stream when the test ends.
  boost::asio::io_context io;
  EventService service(path);
  const auto before = service.current_checkpoint("p");
  REQUIRE(before);
  const std::string revision(40, 'a');
  // Hold this subscription's source until the observer has failed and recovered.
  auto serve = service.subscribe("p", revision, before->cursor);
  db.exec("ALTER TABLE cards RENAME TO hidden_cards");
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
  while (service.current_checkpoint("p") && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  REQUIRE_FALSE(service.current_checkpoint("p"));
  db.exec("ALTER TABLE hidden_cards RENAME TO cards");
  deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
  while (!service.current_checkpoint("p") && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  REQUIRE(service.current_checkpoint("p"));
  using tcp = boost::asio::ip::tcp;
  tcp::acceptor acceptor(io, tcp::endpoint(boost::asio::ip::address_v4::loopback(), 0));
  tcp::socket client(io);
  client.connect(acceptor.local_endpoint());
  auto socket = acceptor.accept();
  boost::beast::http::response<boost::beast::http::string_body> response;
  REQUIRE(serve(socket, response));
  io.run_for(std::chrono::seconds(3));
  REQUIRE(service.streams()->open_count() == 0);
  boost::beast::flat_buffer buffer;
  boost::beast::http::read(client, buffer, response);
  INFO(response.body());
  CHECK(response.body().find("event: resync_required") != std::string::npos);
  CHECK(response.body().find("observer_unavailable") != std::string::npos);
  CHECK(response.body().find(revision) != std::string::npos);
  CHECK(response.body().find("/projects/p/history") != std::string::npos);
}
