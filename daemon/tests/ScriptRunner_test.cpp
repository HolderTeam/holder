#include "core/ActivityTracker.h"
#include "http_test_helpers.h"
#include "scripts/ScriptRunner.h"
#include "scripts/ScriptText.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <fstream>
#include <functional>
#include <string>
#include <thread>

using holder::scripts::script_code;
using namespace std::chrono_literals;

TEST_CASE("A script's code is its card's first block of Python", "[scripts]") {
  CHECK_FALSE(script_code(""));
  CHECK_FALSE(script_code("Just words, and `python` in one of them."));
  CHECK_FALSE(script_code("```\nprint(1)\n```\n```sh\nls\n```"));
  CHECK(
      script_code("# Papers\n\nFinds them.\n\n```python\nprint(1)\n\nprint(2)\n```\nMore.") ==
      "print(1)\n\nprint(2)\n"
  );
  CHECK(
      script_code("```sh\n```python\n```\n~~~ Py title\nx = '''\n```\n'''\n~~~") ==
      "x = '''\n```\n'''\n"
  );
  CHECK(script_code("````python\n```\n````") == "```\n");
  CHECK(script_code("  ```python\n  if 1:\n    pass\n  ```") == "if 1:\n  pass\n");
  CHECK(script_code("```python\r\nprint(1)\r\n```\r\n") == "print(1)\n");
  CHECK(script_code("```python\nprint(1)") == "print(1)\n");
  CHECK_FALSE(script_code("    ```python\n    print(1)\n    ```"));
  CHECK(script_code("```python\n```") == "");
}

// The shell stands in for Python.
#ifndef _WIN32

using holder::scripts::Script;
using holder::scripts::ScriptRunner;

namespace {

struct Fixture {
  std::filesystem::path dir = holder::test::make_temp_dir();
  std::filesystem::path python = dir / "python";
  int ids = 0;
  long long time = 1000;
  Script script{"project", "card", "echo hello from $WHO\n"};

  Fixture() {
    // Called as: python -I -u -X utf8 start.py script.py
    std::ofstream(python) << "#!/bin/sh\nexec /bin/sh \"$6\"\n";
    std::filesystem::permissions(python, std::filesystem::perms::owner_all);
  }

  std::unique_ptr<ScriptRunner> open() {
    return std::make_unique<ScriptRunner>(
        dir / "scripts",
        ScriptRunner::Host{
            [this] {
              return python;
            },
            [this] {
              return "run-" + std::to_string(++ids);
            },
            [this] {
              return ++time;
            },
            [](const auto& run) {
              return ScriptRunner::Environment{{"WHO", run.run_id}};
            },
        }
    );
  }

  std::string ends(const ScriptRunner& runner, const std::string& id) {
    for (int i = 0; i < 1000 && runner.find(id)->status == "running"; ++i)
      std::this_thread::sleep_for(10ms);
    return runner.find(id)->status;
  }

  void prints(const ScriptRunner& runner, const std::string& id) {
    for (int i = 0; i < 1000 && runner.output(id).empty(); ++i)
      std::this_thread::sleep_for(10ms);
  }
};

} // namespace

TEST_CASE("A script only runs as it was allowed", "[scripts]") {
  Fixture f;
  auto runner = f.open();
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptNotAllowed);
  CHECK(runner->runs("project", "card").empty());

  runner->allow(f.script);
  const auto run = runner->run(f.script);
  CHECK(run.status == "running");
  CHECK(f.ends(*runner, run.run_id) == "finished");
  CHECK(runner->output(run.run_id) == "hello from run-1\n");
  CHECK(runner->code(run.run_id) == f.script.code);

  // Any change, also of one space, and the same code in another card or project.
  auto changed = f.script;
  changed.code += " ";
  CHECK_THROWS_AS(runner->run(changed), holder::scripts::ScriptNotAllowed);
  CHECK_THROWS_AS(
      runner->run({"project", "other", f.script.code}),
      holder::scripts::ScriptNotAllowed
  );
  CHECK_THROWS_AS(runner->run({"other", "card", f.script.code}), holder::scripts::ScriptNotAllowed);
  CHECK(runner->permission(changed)->code == f.script.code);

  // Only the last one allowed counts, so going back asks again.
  runner->allow(changed);
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptNotAllowed);

  // It's remembered, and can be taken back.
  runner = f.open();
  CHECK(runner->permission(changed)->code == changed.code);
  runner->forbid(changed);
  CHECK_FALSE(runner->permission(changed));
  CHECK_THROWS_AS(runner->run(changed), holder::scripts::ScriptNotAllowed);
  CHECK(runner->runs("project", "card").size() == 1);
}

TEST_CASE("A damaged permission is none", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  runner->allow(f.script);
  for (const auto& entry : std::filesystem::directory_iterator(f.dir / "scripts/allowed"))
    std::ofstream(entry.path()) << "{\"code\":";
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptNotAllowed);
}

TEST_CASE("How a script's run ended is kept", "[scripts]") {
  Fixture f;
  auto runner = f.open();
  const auto start = [&](std::string code) {
    f.script.code = std::move(code);
    runner->allow(f.script);
    return runner->run(f.script).run_id;
  };
  SECTION("when it failed") {
    const auto id = start("echo oops >&2; exit 1");
    CHECK(f.ends(*runner, id) == "failed");
    CHECK(runner->output(id) == "oops\n");
  }
  SECTION("when it was stopped") {
    const auto id = start("echo started; sleep 60");
    f.prints(*runner, id);
    CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptBusy);
    runner->stop(id);
    CHECK(f.ends(*runner, id) == "stopped");
    runner->stop(id);
    // It can run again, and is ended with the runner.
    CHECK(runner->run(f.script).status == "running");
  }
  SECTION("when it is no longer allowed") {
    const auto id = start("echo started; sleep 60");
    f.prints(*runner, id);
    runner->forbid(f.script);
    CHECK(f.ends(*runner, id) == "stopped");
  }
  SECTION("when Holder closed") {
    const auto id = start("echo started; sleep 60");
    f.prints(*runner, id);
    runner.reset();
    runner = f.open();
    CHECK(runner->find(id)->status == "interrupted");
    CHECK(runner->output(id) == "started\n");
  }
  SECTION("when Holder was killed") {
    const auto id = start("exit 0");
    f.ends(*runner, id);
    runner.reset();
    std::ofstream(f.dir / "scripts/runs" / id / "run.json")
        << R"({"run_id":")" << id
        << R"(","project_id":"project","card_id":"card","started_at":5,"status":"running"})";
    std::filesystem::create_directory(f.dir / "scripts/runs/broken");
    runner = f.open();
    CHECK(runner->find(id)->status == "interrupted");
    CHECK(runner->runs("project", "card").size() == 1);
  }
}

TEST_CASE("What a script prints has a limit, and can always be shown", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  const auto start = [&](std::string code) {
    f.script.code = std::move(code);
    runner->allow(f.script);
    return runner->run(f.script).run_id;
  };
  SECTION("when it never ends") {
    const auto id = start("trap '' TERM; yes 'a line that is printed again and again'");
    CHECK(f.ends(*runner, id) == "failed");
    CHECK(
        std::filesystem::file_size(f.dir / "scripts/runs" / id / "output.txt") < 11 * 1024 * 1024
    );
    CHECK(runner->output(id).ends_with("Holder stops scripts that print more than 10 MB.\n"));
  }
  SECTION("when it isn't text, or is cut inside a character") {
    auto id = start("printf 'a\\377b'");
    f.ends(*runner, id);
    CHECK(
        runner->output(id) == "a\xEF\xBF\xBD"
                              "b"
    );
    id = start("printf x; yes '\xC3\xBC\xC3\xBC' | head -n 20000 | tr -d '\\n'; printf '\\n'");
    CHECK(f.ends(*runner, id) == "finished");
    CHECK_NOTHROW(nlohmann::json(runner->output(id)).dump());
    CHECK(runner->output(id).starts_with("\xC3\xBC"));
    CHECK(runner->output(id).ends_with("\xC3\xBC\n"));
  }
}

TEST_CASE("Holder stays while a script runs", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  const auto before = holder::core::activity().active();
  f.script.code = "echo started; sleep 60";
  runner->allow(f.script);
  const auto id = runner->run(f.script).run_id;
  CHECK(holder::core::activity().active() == before + 1);
  runner->stop(id);
  CHECK(f.ends(*runner, id) == "stopped");
  CHECK(holder::core::activity().active() == before);
}

TEST_CASE("A script is Python's main module", "[scripts]") {
  Fixture f;
  f.python = "/usr/bin/python3";
  if (!std::filesystem::exists(f.python)) SKIP("There is no Python here.");
  const auto runner = f.open();
  const auto run = [&](std::string code) {
    f.script.code = std::move(code);
    runner->allow(f.script);
    const auto id = runner->run(f.script).run_id;
    f.ends(*runner, id);
    return runner->output(id);
  };
  // Each helper process loads the script, and must not do its work again.
  CHECK(run(R"(import multiprocessing, pickle

class Point:
    pass

def double(number):
    return number * 2

if __name__ == "__main__":
    print("once", PROJECT, type(pickle.loads(pickle.dumps(Point()))).__name__)
    with multiprocessing.get_context("spawn").Pool(2) as pool:
        print(pool.map(double, [1, 2, 3]))
)") == "once None Point\n[2, 4, 6]\n");
  const auto wrong = run("def f():\n    return 1 / 0\n\nf()\n");
  CHECK(wrong.starts_with("Traceback"));
  CHECK(wrong.find("File \"script.py\", line 4") != std::string::npos);
  CHECK(wrong.find("start.py") == std::string::npos);
  const auto not_python = run("print(1\n");
  CHECK(not_python.find("SyntaxError") != std::string::npos);
  CHECK(not_python.find("start.py") == std::string::npos);
}

TEST_CASE("A script can't run without Python", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  runner->allow(f.script);
  f.python = f.dir / "missing";
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptUnavailable);
  f.python.clear();
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptUnavailable);
  CHECK(runner->runs("project", "card").empty());
  runner->stop_all();
  CHECK_THROWS_AS(runner->run(f.script), holder::scripts::ScriptUnavailable);
}

TEST_CASE("Only the latest runs of a script are kept", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  f.script.code = "true";
  runner->allow(f.script);
  for (int i = 0; i < 55; ++i)
    REQUIRE(f.ends(*runner, runner->run(f.script).run_id) == "finished");
  const auto runs = runner->runs("project", "card");
  CHECK(runs.size() <= 52);
  CHECK(runs.front().run_id == "run-55");
  CHECK_FALSE(std::filesystem::exists(f.dir / "scripts/runs/run-1"));
}

TEST_CASE("An ID can't lead out of the scripts' folder", "[scripts]") {
  Fixture f;
  const auto runner = f.open();
  CHECK_THROWS(runner->allow({"project", "../../card", "x"}));
  CHECK_THROWS(runner->output("../allowed"));
}

#endif
