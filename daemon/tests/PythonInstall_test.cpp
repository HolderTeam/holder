#include "api/Contract.h"
#include "capi/Context.h"
#include "http_test_helpers.h"
#include "scripts/Scripts.h"

#include <archive.h>
#include <archive_entry.h>
#include <sodium.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <utility>

namespace fs = std::filesystem;
namespace http = boost::beast::http;
using holder::scripts::PythonInstall;
using holder::scripts::PythonState;

namespace {

#ifdef _WIN32
constexpr auto kProgram = "python/python.exe";
#else
constexpr auto kProgram = "python/bin/python3.14";
#endif

// An archive laid out like the real one.
void write_archive(const fs::path& path, const std::string& extra = "") {
  const auto writer = archive_write_new();
  archive_write_add_filter_gzip(writer);
  archive_write_set_format_pax_restricted(writer);
  REQUIRE(archive_write_open_filename(writer, path.string().c_str()) == ARCHIVE_OK);
  const auto add = [&](const std::string& name, const std::string& content, const char* link) {
    const auto entry = archive_entry_new();
    archive_entry_set_pathname(entry, name.c_str());
    archive_entry_set_perm(entry, 0755);
    archive_entry_set_filetype(entry, link ? AE_IFLNK : AE_IFREG);
    if (link) archive_entry_set_symlink(entry, link);
    archive_entry_set_size(entry, link ? 0 : static_cast<la_int64_t>(content.size()));
    REQUIRE(archive_write_header(writer, entry) == ARCHIVE_OK);
    if (!link) archive_write_data(writer, content.data(), content.size());
    archive_entry_free(entry);
  };
  add(kProgram, "the program", nullptr);
#ifndef _WIN32
  add("python/bin/python3", "", "python3.14");
#endif
  add("python/lib/module.py", "a module", nullptr);
  if (!extra.empty()) add(extra, "elsewhere", nullptr);
  REQUIRE(archive_write_close(writer) == ARCHIVE_OK);
  archive_write_free(writer);
}

std::string checksum(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  const std::string data(std::istreambuf_iterator<char>(input), {});
  std::array<unsigned char, crypto_hash_sha256_BYTES> digest;
  crypto_hash_sha256(
      digest.data(),
      reinterpret_cast<const unsigned char*>(data.data()),
      data.size()
  );
  std::array<char, crypto_hash_sha256_BYTES * 2 + 1> hex;
  sodium_bin2hex(hex.data(), hex.size(), digest.data(), digest.size());
  return hex.data();
}

struct Fixture {
  explicit Fixture(const std::string& extra = "") {
    write_archive(dir / "python.tar.gz", extra);
    sha256 = checksum(dir / "python.tar.gz");
  }

  std::unique_ptr<PythonInstall> open() {
    return std::make_unique<PythonInstall>(
        root,
        holder::scripts::PythonBuild{"3.14.11", "https://example.com/python", 1000, sha256},
        [this](
            const fs::path& to,
            std::atomic<long long>& received,
            const std::atomic<bool>& stop
        ) {
          ++downloads;
          received = 400;
          while (wait && !stop)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
          if (stop || offline) throw std::runtime_error("no download");
          fs::copy_file(dir / "python.tar.gz", to);
        },
        [this](const fs::path& program, const std::vector<std::string>& arguments, const std::atomic<bool>&) {
          // Only what was just unpacked is run.
          CHECK(fs::exists(program));
          const bool packages = std::ranges::find(arguments, "pip") != arguments.end();
          return packages ? packages_arrive.load() : works.load();
        }
    );
  }

  static PythonState finished(const PythonInstall& python) {
    for (int i = 0; i < 1000 && python.state().status == "installing"; ++i)
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return python.state();
  }

  const fs::path dir = holder::test::make_temp_dir();
  const fs::path root = dir / "script-python";
  std::string sha256;
  std::atomic<int> downloads = 0;
  std::atomic<bool> wait = false, offline = false, packages_arrive = true, works = true;
};

} // namespace

TEST_CASE("The Python for scripts is unpacked, checked and remembered", "[scripts]") {
  Fixture f;
  auto python = f.open();
  CHECK(python->state().status == "available");
  CHECK(python->state().download_bytes == 1000);
  CHECK(python->program().empty());

  CHECK(python->install().status == "installing");
  CHECK(f.finished(*python).status == "installed");
  CHECK(python->state().received_bytes == 1000);
  CHECK_FALSE(python->state().error);
  CHECK(fs::exists(python->program()));
  CHECK(fs::exists(f.root / "python/lib/module.py"));
  CHECK_FALSE(fs::exists(f.root / "installing"));
  CHECK(python->install().status == "installed");

  python = f.open();
  CHECK(python->state().status == "installed");
  CHECK(f.downloads == 1);

  CHECK(python->remove().status == "available");
  CHECK(python->program().empty());
  CHECK(fs::is_empty(f.root));
  CHECK(python->remove().status == "available");
}

TEST_CASE(
    "A Python for scripts that goes wrong leaves nothing and can be tried again",
    "[scripts]"
) {
  Fixture f;
  std::string says;
  SECTION("without internet") {
    f.offline = true;
    says = "Python could not be downloaded. Check the internet connection and try again.";
  }
  SECTION("with a damaged download") {
    std::ofstream(f.dir / "python.tar.gz", std::ios::app) << "damage";
    says = "The download was damaged. Try again.";
  }
  SECTION("without Holder's library") {
    f.packages_arrive = false;
    says = "Holder's library for Python could not be downloaded. Try again.";
#ifdef _WIN32
    // Where the temporary folder itself is that deep.
    if (f.root.native().size() > 124)
      says = "Python could not be installed. Holder's data folder may have too long a path.";
#endif
  }
  SECTION("when it doesn't run here") {
    f.works = false;
    says = "Python was installed, but doesn't work on this computer.";
  }
  const auto python = f.open();
  python->install();
  const auto state = f.finished(*python);
  CHECK(state.status == "failed");
  CHECK(state.error == says);
  CHECK(python->program().empty());
  CHECK(fs::is_empty(f.root));

  f.offline = false;
  f.packages_arrive = true;
  f.works = true;
  write_archive(f.dir / "python.tar.gz");
  f.sha256 = checksum(f.dir / "python.tar.gz");
  const auto again = f.open();
  again->install();
  CHECK(f.finished(*again).status == "installed");
}

TEST_CASE("What a killed Holder left of the Python for scripts is cleared away", "[scripts]") {
  Fixture f;
  for (const auto* leftover : {"installing", "removed"}) {
    fs::create_directories(f.root / leftover / "python");
    std::ofstream(f.root / leftover / "python.tar.gz") << "half";
  }
  const auto python = f.open();
  CHECK(python->state().status == "available");
  CHECK(fs::is_empty(f.root));
}

TEST_CASE("Nothing in the Python for scripts is unpacked outside its folder", "[scripts]") {
  Fixture f("../elsewhere.txt");
  const auto python = f.open();
  python->install();
  CHECK(f.finished(*python).status == "failed");
  CHECK_FALSE(fs::exists(f.root / "elsewhere.txt"));
  CHECK(fs::is_empty(f.root));
}

TEST_CASE("Installing the Python for scripts can be stopped", "[scripts]") {
  Fixture f;
  f.wait = true;
  auto python = f.open();
  python->install();
  CHECK_THROWS_AS(python->remove(), holder::scripts::PythonBusy);
  python->cancel();
  CHECK(f.finished(*python).status == "available");
  CHECK_FALSE(python->state().error);
  CHECK(fs::is_empty(f.root));

  // Closing Holder stops it too.
  python->install();
  python->stop();
  CHECK(python->state().status != "installing");
  CHECK_THROWS_AS(python->install(), holder::scripts::PythonUnavailable);
}

TEST_CASE("An incomplete or older Python for scripts doesn't count", "[scripts]") {
  Fixture f;
  auto python = f.open();
  python->install();
  REQUIRE(f.finished(*python).status == "installed");
  std::ofstream(f.root / "python/.holder-installed") << "another version";
  python = f.open();
  CHECK(python->state().status == "available");
  python->install();
  CHECK(f.finished(*python).status == "installed");
}

TEST_CASE("A computer without a Python for scripts says so", "[scripts]") {
  PythonInstall python(holder::test::make_temp_dir(), {"3.14.11", nullptr, 0, ""}, {}, {});
  CHECK(python.state().status == "unsupported");
  CHECK(python.cancel().status == "unsupported");
  CHECK(python.remove().status == "unsupported");
  CHECK_THROWS_AS(python.install(), holder::scripts::PythonUnavailable);
}

TEST_CASE("The Python for scripts is installed, read and removed over HTTP", "[scripts][http]") {
  Fixture f;
  f.wait = true;
  holder::scripts::Scripts scripts(f.dir, f.open());
  const auto& python = scripts.python;
  holder::platform::Db db = holder::test::open_db_with_schema(f.dir / "holder.db");
  holder::core::SignalHandler signals;
  holder::api::HttpServer server(
      "127.0.0.1",
      0,
      db,
      "token",
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      holder::api::ConcurrencyProfile{},
      std::nullopt,
      nullptr,
      nullptr,
      nullptr,
      &scripts
  );
  const auto bound = server.start();
  const holder::test::HttpServerThreadGuard thread(server, signals);
  REQUIRE(holder::test::wait_for_http_health_ready(bound.bind, bound.port, "token"));
  const auto call = [&](http::verb method, const std::string& path, http::status expected) {
    return holder::test::http_json_request(
        bound.bind,
        bound.port,
        "token",
        method,
        "/scripts/python" + path,
        nlohmann::json::object(),
        expected
    );
  };
  CHECK(call(http::verb::get, "", http::status::ok)["data"]["status"] == "available");
  CHECK(
      call(http::verb::post, "/install", http::status::accepted)["data"]["status"] == "installing"
  );
  call(http::verb::delete_, "", http::status::conflict);
  call(http::verb::post, "/cancel", http::status::ok);
  CHECK(f.finished(*python).status == "available");

  f.wait = false;
  call(http::verb::post, "/install", http::status::accepted);
  CHECK(f.finished(*python).status == "installed");
  const auto installed = call(http::verb::get, "", http::status::ok)["data"];
  CHECK(installed["version"] == "3.14.11");
  CHECK(installed["error"].is_null());
  CHECK(call(http::verb::delete_, "", http::status::ok)["data"]["status"] == "available");
}

#ifndef _WIN32
// Boost's handler for ended programs makes other calls on this thread fail with EINTR.
struct WithoutChildSignals {
  sigset_t before{};
  WithoutChildSignals() {
    sigset_t child;
    sigemptyset(&child);
    sigaddset(&child, SIGCHLD);
    pthread_sigmask(SIG_BLOCK, &child, &before);
  }
  ~WithoutChildSignals() { pthread_sigmask(SIG_SETMASK, &before, nullptr); }
};

TEST_CASE("A script is allowed, run, stopped and read over HTTP", "[scripts][http]") {
  Fixture f;
  holder::scripts::Scripts scripts(f.dir, f.open());
  scripts.python->install();
  REQUIRE(f.finished(*scripts.python).status == "installed");
  // The shell stands in for Python. Called as: python -I -u -X utf8 start.py script.py
  const auto program = scripts.python->program();
  fs::remove(program);
  std::ofstream(program) << "#!/bin/sh\nexec /bin/sh \"$6\"\n";
  fs::permissions(program, fs::perms::owner_all);

  holder::platform::Db db = holder::test::open_db_with_schema(f.dir / "holder.db");
  holder::core::SignalHandler signals;
  holder::api::HttpServer server(
      "127.0.0.1",
      0,
      db,
      "token",
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      holder::api::ConcurrencyProfile{},
      std::nullopt,
      nullptr,
      nullptr,
      nullptr,
      &scripts
  );
  const auto bound = server.start();
  scripts.listening_at("http://holder");
  const holder::test::HttpServerThreadGuard thread(server, signals);
  REQUIRE(holder::test::wait_for_http_health_ready(bound.bind, bound.port, "token"));
  std::string token = "token";
  const auto call = [&](http::verb method,
                        const std::string& path,
                        const nlohmann::json& body = nlohmann::json::object(),
                        http::status expected = http::status::ok) {
    const WithoutChildSignals quiet;
    return holder::test::http_json_request(
        bound.bind,
        bound.port,
        token,
        method,
        path,
        body,
        expected
    );
  };
  holder::index::FtsIndexer fts(db);
  holder_context core(db, fts);
  core.projects_root = f.dir / "projects";
  holder::contract::NewProject named;
  named.name = "Garden";
  named.privacy_mode = holder::contract::NewProjectPrivacyMode::Plain;
  const auto project_id = holder::contract::create_project(core, named).project_id;
  const auto add = [&](const std::string& title, const std::string& code, bool script) {
    holder::contract::NewCard card;
    card.title = title;
    card.content = "# " + title + "\n\nWaters the\nplants.\n\n```python\n" + code + "```\n";
    if (script) card.card_type = holder::contract::NewCardCardType::Script;
    return holder::contract::create_card(core, project_id, card).card_id;
  };
  const std::string code = "echo $HOLDER_RUN_URL $HOLDER_RUN_PROJECT $HOLDER_RUN_KEY\nsleep 60\n";
  const auto card_id = add("Water", code, true);
  const auto example = add("Example", code, false);
  const auto all = "/scripts/projects/" + project_id;
  const auto one = all + "/" + card_id;

  auto listed = call(http::verb::get, all)["data"]["scripts"];
  REQUIRE(listed.size() == 1);
  CHECK(listed[0]["title"] == "Water");
  const auto card = call(http::verb::get, "/projects/" + project_id + "/cards/" + card_id)["data"];
  CHECK(listed[0]["revision"] == card["revision"]);
  CHECK(call(http::verb::get, one)["data"]["script"]["revision"] == card["revision"]);
  CHECK(listed[0]["description"] == "Waters the plants.");
  CHECK(listed[0]["permission"] == "none");
  CHECK(listed[0]["last_run"].is_null());
  call(http::verb::get, all + "/" + example, {}, http::status::not_found);
  call(http::verb::get, "/scripts/projects/none", {}, http::status::not_found);

  call(http::verb::post, one + "/runs", {}, http::status::forbidden);
  call(http::verb::put, one + "/permission", {{"code", "other"}}, http::status::conflict);
  const auto allowed = call(http::verb::put, one + "/permission", {{"code", code}})["data"];
  CHECK(allowed["script"]["permission"] == "allowed");
  CHECK(allowed["allowed_code"] == code);

  const auto run = call(http::verb::post, one + "/runs", {}, http::status::accepted)["data"];
  CHECK(run["status"] == "running");
  call(http::verb::post, one + "/runs", {}, http::status::conflict);
  const auto path = "/scripts/runs/" + run["run_id"].get<std::string>();
  std::string output;
  for (int i = 0; i < 500 && !output.ends_with("\n"); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    output = call(http::verb::get, path)["data"]["output"];
  }
  const auto expected = "http://holder " + project_id + " ";
  REQUIRE(output.starts_with(expected));

  // With its own key, a script reaches cards, but nothing about scripts.
  token = output.substr(expected.size());
  token.pop_back();
  call(http::verb::get, "/projects/" + project_id + "/cards/" + card_id);
  for (const auto& closed : {all, one, path, std::string("/scripts/python"), one + "?x=1"})
    call(http::verb::get, closed, {}, http::status::forbidden);
  call(http::verb::put, one + "/permission", {{"code", code}}, http::status::forbidden);
  call(http::verb::post, one + "/runs", {}, http::status::forbidden);
  const auto run_key = std::exchange(token, "token");

  call(http::verb::post, path + "/stop");
  for (int i = 0; i < 500 && call(http::verb::get, path)["data"]["run"]["status"] == "running"; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(call(http::verb::get, path)["data"]["run"]["status"] == "stopped");
  CHECK(call(http::verb::get, one)["data"]["runs"].size() == 1);

  // The key ended with the run.
  token = run_key;
  call(
      http::verb::get,
      "/projects/" + project_id + "/cards/" + card_id,
      {},
      http::status::unauthorized
  );
  token = "token";

  const auto forbidden = call(http::verb::delete_, one + "/permission")["data"];
  CHECK(forbidden["script"]["permission"] == "none");
  CHECK(forbidden["script"]["last_run"]["status"] == "stopped");
  call(http::verb::get, "/scripts/runs/none", {}, http::status::not_found);
}
#endif

// Downloads the real one, so only when asked for.
TEST_CASE("The real Python for scripts installs and runs", "[scripts][live]") {
  if (!std::getenv("HOLDER_TEST_PYTHON_DOWNLOAD")) SKIP("HOLDER_TEST_PYTHON_DOWNLOAD isn't set");
  const auto dir = holder::test::make_temp_dir();
  PythonInstall python(dir / "script-python");
  python.install();
  for (int i = 0; i < 3000 && python.state().status == "installing"; ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  INFO(python.state().error.value_or(""));
  REQUIRE(python.state().status == "installed");
  CHECK(python.remove().status == "available");
  CHECK(fs::is_empty(dir / "script-python"));
}
