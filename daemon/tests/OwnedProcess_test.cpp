#include "http_test_helpers.h"
#include "llm/OwnedProcess.h"

#include <catch2/catch_test_macros.hpp>

// Windows has no such scripts.
#ifndef _WIN32

#include <csignal>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

using holder::llm::OwnedProcess;
using namespace std::chrono_literals;

namespace {

bool runs(pid_t pid) {
  if (::kill(pid, 0) != 0) return false;
#ifdef __linux__
  // In a container, nobody may collect what has ended.
  std::ifstream stat("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  std::getline(stat, line);
  const auto name_end = line.rfind(')');
  return name_end != std::string::npos && line.compare(name_end + 2, 1, "Z") != 0;
#else
  return true;
#endif
}

bool ends(pid_t pid) {
  for (int i = 0; i < 500 && runs(pid); ++i)
    std::this_thread::sleep_for(10ms);
  return !runs(pid);
}

// Like Ollama: it starts another process, and says which.
struct Program {
  std::filesystem::path folder;

  Program() {
    auto pattern = (std::filesystem::temp_directory_path() / "holder-owned-XXXXXX").string();
    REQUIRE(mkdtemp(pattern.data()) != nullptr);
    folder = pattern;
  }
  ~Program() { std::filesystem::remove_all(folder); }

  std::vector<std::string> arguments(const std::string& when_asked) const {
    const auto script = "trap '" + when_asked +
                        "' TERM; sleep 60 & child=$!; echo \"$$ $child\" > '" +
                        (folder / "new").string() + "'; mv '" + (folder / "new").string() + "' '" +
                        (folder / "pids").string() + "'; while kill -0 $child; do wait; done";
    return {"-c", script};
  }

  std::pair<pid_t, pid_t> pids() const {
    for (int i = 0; i < 500 && !std::filesystem::exists(folder / "pids"); ++i)
      std::this_thread::sleep_for(10ms);
    std::ifstream in(folder / "pids");
    std::pair<pid_t, pid_t> found{0, 0};
    in >> found.first >> found.second;
    REQUIRE(found.first > 0);
    REQUIRE(found.second > 0);
    return found;
  }
};

constexpr auto kEndsItsOwn = "kill $child; exit 0";

} // namespace

TEST_CASE("A program that Holder started can end its own processes", "[llm]") {
  const Program program;
  auto owned = std::make_unique<OwnedProcess>("/bin/sh", program.arguments(kEndsItsOwn), 30s);
  const auto [it, child] = program.pids();
  const auto before = std::chrono::steady_clock::now();
  owned.reset();
  CHECK(std::chrono::steady_clock::now() - before < 20s);
  CHECK(ends(it));
  CHECK(ends(child));
}

TEST_CASE("A program that won't end is made to, with what it started", "[llm]") {
  const Program program;
  auto owned = std::make_unique<OwnedProcess>("/bin/sh", program.arguments(":"), 100ms);
  const auto [it, child] = program.pids();
  owned.reset();
  CHECK(ends(it));
  CHECK(ends(child));
}

TEST_CASE("What a program leaves behind is ended too", "[llm]") {
  const Program program;
  auto owned = std::make_unique<OwnedProcess>("/bin/sh", program.arguments("exit 0"), 30s);
  const auto [it, child] = program.pids();
  SECTION("when it's asked to end") {}
  SECTION("when it had crashed") {
    REQUIRE(::kill(it, SIGKILL) == 0);
    CHECK(runs(child));
  }
  owned.reset();
  CHECK(ends(it));
  CHECK(ends(child));
}

TEST_CASE("A program outlives the thread that had it started", "[llm]") {
  const Program program;
  std::unique_ptr<OwnedProcess> owned;
  std::thread([&] {
    owned = std::make_unique<OwnedProcess>("/bin/sh", program.arguments(kEndsItsOwn));
  }).join();
  const auto [it, child] = program.pids();
  std::this_thread::sleep_for(200ms);
  CHECK(runs(it));
  CHECK(runs(child));
}

TEST_CASE("What a program prints is kept, and how it ended is told", "[llm]") {
  const auto folder = holder::test::make_temp_dir();
  std::promise<int> ended;
  auto code = ended.get_future();
  holder::llm::ProcessSetup setup;
  setup.output = folder / "output.txt";
  setup.folder = folder;
  setup.environment = {{"HOLDER_TEST_WORD", "hello"}};
  setup.ended = [&](int exit_code) {
    ended.set_value(exit_code);
  };
  const auto said = [&] {
    std::ifstream file(setup.output);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };
  SECTION("by itself") {
    const OwnedProcess
        owned("/bin/sh", {"-c", "echo $HOLDER_TEST_WORD; echo oops >&2; pwd; exit 3"}, 3s, setup);
    REQUIRE(code.wait_for(10s) == std::future_status::ready);
    CHECK(code.get() == 3);
    CHECK(said() == "hello\noops\n" + std::filesystem::canonical(folder).string() + "\n");
  }
  SECTION("when it's asked to end") {
    OwnedProcess owned("/bin/sh", {"-c", "echo started; sleep 60"}, 3s, setup);
    for (int i = 0; i < 500 && said().empty(); ++i)
      std::this_thread::sleep_for(10ms);
    owned.end();
    REQUIRE(code.wait_for(10s) == std::future_status::ready);
    CHECK(code.get() != 0);
    CHECK(said() == "started\n");
  }
}

TEST_CASE("A program that isn't there can't be started", "[llm]") {
  CHECK_THROWS(OwnedProcess("/nonexistent/program", {}));
}

#ifdef __linux__
TEST_CASE("What Holder started ends when Holder is killed", "[llm]") {
  const Program program;
  const auto arguments = program.arguments(kEndsItsOwn);
  const auto holder = fork();
  REQUIRE(holder >= 0);
  if (holder == 0) {
    const OwnedProcess owned("/bin/sh", arguments);
    for (;;)
      pause();
  }
  const auto [it, child] = program.pids();
  CHECK(runs(it));
  REQUIRE(::kill(holder, SIGKILL) == 0);
  REQUIRE(waitpid(holder, nullptr, 0) == holder);
  CHECK(ends(it));
  CHECK(ends(child));
}
#endif

#endif
