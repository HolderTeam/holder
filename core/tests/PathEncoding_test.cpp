// Paths with letters that the region's own encoding on Windows lacks. This program must not have
// the daemon's UTF-8 manifest: a program that loads Core, such as Python, doesn't have it either.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core_test_helpers.h"
#include "git/GitRepo.h"
#include "platform/Db.h"

#include <holder/holder_api.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

namespace fs = std::filesystem;

// Hardly any Windows has both of these in its own encoding.
const std::string kFolder = "Jörg 試";

fs::path from_utf8(const std::string& text) { return {std::u8string(text.begin(), text.end())}; }

std::string to_utf8(const fs::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}

fs::path make_folder() {
  const auto folder = holder::test::make_temp_dir() / from_utf8(kFolder);
  fs::create_directories(folder);
  return folder;
}

std::string schema_sql() {
  std::ifstream in(SCHEMA_SQL_PATH);
  REQUIRE(in.is_open());
  return {std::istreambuf_iterator<char>(in), {}};
}

struct Context {
  holder_context* context = nullptr;
  holder_arena* arena = holder_arena_new();
  holder_error* error = nullptr;

  explicit Context(const fs::path& data_dir) {
    const auto schema = schema_sql();
    const int result =
        holder_context_open(to_utf8(data_dir).c_str(), schema.c_str(), &context, &error);
    INFO(message());
    REQUIRE(result == HOLDER_OK);
  }
  ~Context() {
    holder_error_destroy(error);
    holder_arena_free(arena);
    holder_context_destroy(context);
  }
  std::string message() const { return error ? holder_error_message(error) : ""; }
};

} // namespace

#ifdef _WIN32
TEST_CASE("Core's tests use this computer's own encoding, as Python does", "[paths]") {
  wchar_t own[16] = {};
  DWORD size = sizeof(own);
  REQUIRE(
      RegGetValueW(
          HKEY_LOCAL_MACHINE,
          L"SYSTEM\\CurrentControlSet\\Control\\Nls\\CodePage",
          L"ACP",
          RRF_RT_REG_SZ,
          nullptr,
          own,
          &size
      ) == ERROR_SUCCESS
  );
  CHECK(std::to_wstring(GetACP()) == own);
}
#endif

TEST_CASE("A database opens in a folder with any letters in its name", "[paths]") {
  const auto file = make_folder() / "holder.db";
  {
    holder::platform::Db db;
    db.open(file);
    db.exec("CREATE TABLE letters (id INTEGER);");
  }
  CHECK(fs::exists(file));
  holder::platform::Db db;
  db.open(file, holder::platform::DbOpen::ExistingOnly);
  db.exec("SELECT id FROM letters;");
}

TEST_CASE("A Git repository opens in a folder with any letters in its name", "[paths]") {
  const auto root = make_folder() / "project";
  const auto file = from_utf8("試.md");
  {
    holder::git::GitRepo repo;
    repo.open_or_init(root);
    repo.write_file(file, "text\n");
    repo.stage_path(file);
    repo.commit("Add a file");
  }
  CHECK(fs::exists(root / ".git" / "HEAD"));
  CHECK(fs::exists(root / file));
  holder::git::GitRepo repo;
  repo.open_or_init(root);
  CHECK(repo.path_is_clean(file));
}

TEST_CASE("A card is saved and read in a folder with any letters in its name", "[paths]") {
  const auto data_dir = make_folder();
  std::string project_id;
  std::string card_id;
  {
    Context open(data_dir);
    holder_new_project request{};
    request.name = "Cards";
    request.privacy_mode = HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN;
    const holder_project* project = nullptr;
    const int created =
        holder_create_project(open.context, &request, open.arena, &project, &open.error);
    INFO(open.message());
    REQUIRE(created == HOLDER_OK);
    project_id = project->project_id;
    const std::string root = project->root_path;
    CHECK(from_utf8(root).parent_path() == data_dir / "projects");
    CHECK(fs::exists(from_utf8(root) / ".git" / "HEAD"));

    holder_new_card card{};
    card.title = "試";
    card.content = "Grüße";
    const holder_card* out = nullptr;
    const int saved =
        holder_create_card(open.context, project_id.c_str(), &card, open.arena, &out, &open.error);
    INFO(open.message());
    REQUIRE(saved == HOLDER_OK);
    card_id = out->card_id;
  }
  const auto read_again = [&] {
    Context open(data_dir);
    const holder_card* card = nullptr;
    const int read = holder_get_card(
        open.context,
        project_id.c_str(),
        card_id.c_str(),
        open.arena,
        &card,
        &open.error
    );
    INFO(open.message());
    REQUIRE(read == HOLDER_OK);
    CHECK(std::string(card->title) == "試");
  };
  read_again();
  // Without its database, Holder makes one from the project's files.
  for (const auto* name : {"holder.db", "holder.db-wal", "holder.db-shm"})
    fs::remove(data_dir / "server" / name);
  read_again();
}

TEST_CASE("An error about a folder with any letters in its name is UTF-8", "[paths]") {
  const auto data_dir = make_folder();
  std::ofstream(data_dir / "server") << "not a folder";
  const auto schema = schema_sql();
  holder_context* context = nullptr;
  holder_error* error = nullptr;
  REQUIRE(
      holder_context_open(to_utf8(data_dir).c_str(), schema.c_str(), &context, &error) != HOLDER_OK
  );
  REQUIRE(error != nullptr);
  const std::string message = holder_error_message(error);
  holder_error_destroy(error);
  CAPTURE(message);
  CHECK(message.find("server") != std::string::npos);
  CHECK(nlohmann::json(message).dump().size() > message.size()); // Throws if it isn't UTF-8.
}
