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

namespace {

namespace fs = std::filesystem;

std::string contents(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

int open_new(const fs::path& path) {
  int file = -1;
  REQUIRE(
      _wsopen_s(
          &file,
          path.c_str(),
          _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY,
          _SH_DENYNO,
          _S_IREAD | _S_IWRITE
      ) == 0
  );
  return file;
}

struct Written {
  std::string first; // Where stdout went when logging began.
  std::string later; // Where it went afterwards.
  std::string other; // A file that was given the first one's handle.
};

// Replaces stdout as an output capture does, opens files until one gets the handle that stdout had,
// and then logs again.
Written log_while_stdout_changes(const std::function<void()>& set_up) {
  const auto dir = holder::test::make_temp_dir();
  const auto previous = spdlog::default_logger();
  std::fflush(stdout);
  const int saved = _dup(1);
  REQUIRE(saved >= 0);

  const int first = open_new(dir / "first");
  _dup2(first, 1);
  _close(first);
  const auto handle = _get_osfhandle(1);
  spdlog::set_default_logger(std::make_shared<spdlog::logger>(
      "",
      std::make_shared<spdlog::sinks::wincolor_stdout_sink_mt>()
  ));
  set_up();
  spdlog::info("one");
  std::fflush(stdout);

  const int later = open_new(dir / "later");
  _dup2(later, 1);
  std::vector<int> files;
  fs::path other;
  while (other.empty() && files.size() < 500) {
    const auto path = dir / ("other-" + std::to_string(files.size()));
    files.push_back(open_new(path));
    if (_get_osfhandle(files.back()) == handle) other = path;
  }
  spdlog::info("two");
  std::fflush(stdout);

  // Back to normal before anything is checked, so that a failure can be read.
  _dup2(saved, 1);
  _close(saved);
  _close(later);
  for (const int file : files)
    _close(file);
  spdlog::set_default_logger(previous);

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
