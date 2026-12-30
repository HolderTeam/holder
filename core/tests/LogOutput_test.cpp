#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#ifdef _WIN32

#include "core_test_helpers.h"
#include "platform/LogOutput.h"

#include <fcntl.h>
#include <io.h>
#include <spdlog/sinks/wincolor_sink.h>
#include <spdlog/spdlog.h>
#include <sys/stat.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

namespace fs = std::filesystem;

std::string contents(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

int open_text(const fs::path& path) {
  int file = -1;
  REQUIRE(
      _wsopen_s(
          &file,
          path.c_str(),
          _O_CREAT | _O_EXCL | _O_WRONLY | _O_TEXT,
          _SH_DENYNO,
          _S_IREAD | _S_IWRITE
      ) == 0
  );
  return file;
}

std::shared_ptr<spdlog::logger> spdlogs_own_logger() {
  return std::make_shared<spdlog::logger>(
      "",
      std::make_shared<spdlog::sinks::wincolor_stdout_sink_mt>()
  );
}

struct Written {
  std::string first; // Where stdout went when logging began.
  std::string later; // Where it went afterwards.
  std::string other; // A file that was given the first one's handle.
};

// Replaces stdout, as a program that captures output does. In between, opens files until one gets
// the handle that stdout had.
Written log_while_stdout_changes(const std::function<void()>& set_up) {
  const auto dir = holder::test::make_temp_dir();
  const int first = open_text(dir / "first");
  const int later = open_text(dir / "later");
  std::fflush(stdout);
  const int saved = _dup(1);
  REQUIRE(saved >= 0);

  _dup2(first, 1);
  const auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(1));
  spdlog::set_default_logger(spdlogs_own_logger());
  set_up();
  spdlog::info("one");
  std::fflush(stdout);

  _close(1);
  std::vector<HANDLE> files;
  fs::path other;
  while (other.empty() && files.size() < 500) {
    const auto path = dir / ("other-" + std::to_string(files.size()));
    files.push_back(CreateFileW(
        path.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    ));
    if (files.back() == handle) other = path;
  }
  _dup2(later, 1);
  spdlog::info("two");
  std::fflush(stdout);

  // Back to normal before anything is checked, so that a failure can be read. The logger from
  // before the test is no use now: its handle went with the first change.
  _dup2(saved, 1);
  spdlog::set_default_logger(spdlogs_own_logger());
  for (const int file : {saved, first, later})
    _close(file);
  for (const auto file : files)
    CloseHandle(file);

  REQUIRE_FALSE(other.empty());
  return {contents(dir / "first"), contents(dir / "later"), contents(other)};
}

} // namespace

TEST_CASE("Log lines follow stdout, and never go into another file", "[platform][log-output]") {
  // spdlog by itself. If this check fails, spdlog is fixed and LogOutput.cpp can go.
  const auto without = log_while_stdout_changes([] {
  });
  CHECK(without.other.find("two") != std::string::npos);

  const auto with = log_while_stdout_changes(holder::platform::follow_stdout_when_logging);
  CHECK(with.other.empty());
  CHECK(with.first.find("one\r\n") != std::string::npos);
  CHECK(with.later.find("two\r\n") != std::string::npos);
}

#endif
