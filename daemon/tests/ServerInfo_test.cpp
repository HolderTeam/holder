#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "platform/ServerInfo.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#ifdef _WIN32
#include <windows.h>

#include <thread>
#else
#include <sys/stat.h>
#endif

namespace {

std::filesystem::path make_temp_dir() {
  const auto base = std::filesystem::temp_directory_path();
  const auto suffix = std::to_string(
      static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())
  );
  auto dir = base / ("holder_serverinfo_test_" + suffix);
  std::filesystem::create_directories(dir);
  return dir;
}

std::ptrdiff_t files_in(const std::filesystem::path& dir) {
  return std::distance(
      std::filesystem::directory_iterator(dir),
      std::filesystem::directory_iterator()
  );
}

bool is_hex(const std::string& s) {
  for (char c : s) {
    if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
  }
  return true;
}

#ifndef _WIN32
mode_t mode_bits(const std::filesystem::path& path) {
  struct stat st {};
  REQUIRE(::stat(path.c_str(), &st) == 0);
  return static_cast<mode_t>(st.st_mode & 0777U);
}
#endif

} // namespace

TEST_CASE("generate_auth_token creates hex token", "[serverinfo]") {
  const auto token = holder::core::generate_auth_token();
  REQUIRE(token.size() == 32);
  REQUIRE(is_hex(token));
}

TEST_CASE("write_server_info writes JSON with expected fields", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";

  holder::core::ServerInfo info;
  info.pid = 42;
  info.bind = "127.0.0.1";
  info.port = 1234;
  info.started_at = 1700000000;
  info.api_version = "0.1";
  info.server_version = "0.1.0";
  info.auth_token = "deadbeef";

  holder::core::write_server_info(info_path, info);

  std::ifstream in(info_path);
  REQUIRE(in.is_open());
  nlohmann::json j;
  in >> j;

  REQUIRE(j["pid"] == 42);
  REQUIRE(j["bind"] == "127.0.0.1");
  REQUIRE(j["port"] == 1234);
  REQUIRE(j["started_at"] == 1700000000);
  REQUIRE(j["api_version"] == "0.1");
  REQUIRE(j["server_version"] == "0.1.0");
  REQUIRE(j["auth_token"] == "deadbeef");
#ifndef _WIN32
  REQUIRE(mode_bits(info_path) == 0600);
#endif
}

TEST_CASE("write_server_info overwrites existing file", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";

  {
    std::ofstream out(info_path);
    out << "stale";
  }

  holder::core::ServerInfo info;
  info.pid = 7;
  info.bind = "127.0.0.1";
  info.port = 4321;
  info.started_at = 1700000001;
  info.api_version = "0.1";
  info.server_version = "0.1.1";
  info.auth_token = "beefdead";

  holder::core::write_server_info(info_path, info);

  std::ifstream in(info_path);
  REQUIRE(in.is_open());
  nlohmann::json j;
  in >> j;
  REQUIRE(j["pid"] == 7);
  REQUIRE(j["port"] == 4321);
  REQUIRE(j["auth_token"] == "beefdead");
}

TEST_CASE("write_server_info throws when temp file cannot be opened", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto missing_parent = dir / "missing" / "nested";
  const auto info_path = missing_parent / "holder.json";

  holder::core::ServerInfo info;
  info.pid = 1;
  info.bind = "127.0.0.1";
  info.port = 1;
  info.started_at = 1;
  info.api_version = "0.1";
  info.server_version = "0.1.0";
  info.auth_token = "token";

  REQUIRE_THROWS(holder::core::write_server_info(info_path, info));
}

TEST_CASE(
    "write_server_info fallback removes existing directory target then renames",
    "[serverinfo]"
) {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";
  std::filesystem::create_directory(info_path);

  holder::core::ServerInfo info;
  info.pid = 2;
  info.bind = "127.0.0.1";
  info.port = 2;
  info.started_at = 2;
  info.api_version = "0.1";
  info.server_version = "0.1.0";
  info.auth_token = "token2";

  REQUIRE_NOTHROW(holder::core::write_server_info(info_path, info));
  REQUIRE(std::filesystem::is_regular_file(info_path));
}

TEST_CASE("write_server_info throws when fallback rename still fails", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";
  std::filesystem::create_directory(info_path);
  {
    std::ofstream keep(info_path / "keep.txt");
    keep << "non-empty";
  }

  holder::core::ServerInfo info;
  info.pid = 3;
  info.bind = "127.0.0.1";
  info.port = 3;
  info.started_at = 3;
  info.api_version = "0.1";
  info.server_version = "0.1.0";
  info.auth_token = "token3";

  REQUIRE_THROWS(holder::core::write_server_info(info_path, info));
  CHECK(files_in(dir) == 1); // None is left with the token in it.
}

#ifdef _WIN32
TEST_CASE("write_server_info waits for a program that reads the file", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";
  std::ofstream(info_path) << "old";
  // As most programs open a file, without letting others delete it.
  const HANDLE reader = ::CreateFileW(
      info_path.c_str(),
      GENERIC_READ,
      FILE_SHARE_READ | FILE_SHARE_WRITE,
      nullptr,
      OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL,
      nullptr
  );
  REQUIRE(reader != INVALID_HANDLE_VALUE);
  holder::core::ServerInfo info;
  info.auth_token = "token4";

  SECTION("and lets go of it") {
    std::thread lets_go([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      ::CloseHandle(reader);
    });
    CHECK_NOTHROW(holder::core::write_server_info(info_path, info));
    lets_go.join();
    std::ifstream in(info_path);
    CHECK(nlohmann::json::parse(in)["auth_token"] == "token4");
  }
  SECTION("but not for ever") {
    CHECK_THROWS(holder::core::write_server_info(info_path, info));
    ::CloseHandle(reader);
  }
  CHECK(files_in(dir) == 1);
}
#endif

TEST_CASE("write_server_info records an idle exit only when there is one", "[serverinfo]") {
  const auto dir = make_temp_dir();
  const auto info_path = dir / "holder.json";

  holder::core::ServerInfo info;
  info.pid = 42;
  info.auth_token = "deadbeef";
  holder::core::write_server_info(info_path, info);
  {
    std::ifstream in(info_path);
    nlohmann::json j;
    in >> j;
    REQUIRE_FALSE(j.contains("idle_exit_seconds"));
  }

  info.idle_exit_seconds = 60;
  holder::core::write_server_info(info_path, info);
  {
    std::ifstream in(info_path);
    nlohmann::json j;
    in >> j;
    REQUIRE(j["idle_exit_seconds"] == 60);
  }
}
