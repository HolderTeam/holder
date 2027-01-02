#include "scripts/ScriptRunner.h"

#include "core/ActivityTracker.h"
#include "llm/OwnedProcess.h"

#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <thread>

namespace holder::scripts {
namespace {

namespace fs = std::filesystem;
using nlohmann::json;

constexpr std::size_t kRunsKept = 50; // of each script
// Lets the script's `Holder()` find the Holder that started it, with the run's own key instead of
// the person's. The key isn't left where the programs a script starts would get it too.
// The script is the main module itself, so that pickle finds its classes, and a helper process that
// Python starts for it loads the script instead of this file.
constexpr std::string_view kStart = R"(def start():
    import os, sys, traceback

    url, key = os.environ.pop("HOLDER_RUN_URL", None), os.environ.pop("HOLDER_RUN_KEY", None)
    if url and key:
        from holder import Holder

        connect = Holder.__init__

        def connect_as_run(self, *, url=url, token=key, **options):
            connect(self, url=url, token=token, **options)

        Holder.__init__ = connect_as_run

    sys.argv = ["script.py"]
    with open("script.py", encoding="utf-8") as file:
        code = file.read()
    main = sys.modules["__main__"].__dict__
    del main["start"]
    main.update(__file__=os.path.abspath("script.py"), PROJECT=os.environ.get("HOLDER_RUN_PROJECT"))
    try:
        exec(compile(code, "script.py", "exec"), main)
    except Exception as error:
        # Without the lines of this file, which aren't the script's.
        traceback.print_exception(error.with_traceback(error.__traceback__.tb_next))
        sys.exit(1)


start()
)";
constexpr std::streamoff kOutputShown = 64 * 1024;
constexpr std::uintmax_t kMostOutput = 10 * 1024 * 1024;

// These become file names.
const std::string& safe(const std::string& id) {
  const bool plain = !id.empty() && std::ranges::all_of(id, [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
           c == '_';
  });
  if (!plain) throw std::invalid_argument("Not an ID: " + id);
  return id;
}

std::string read(const fs::path& path, std::streamoff at_most = -1) {
  std::ifstream file(path, std::ios::binary);
  if (at_most >= 0) {
    file.seekg(0, std::ios::end);
    file.seekg(std::max<std::streamoff>(0, file.tellg() - at_most));
  }
  return {std::istreambuf_iterator<char>(file), {}};
}

// Programs can print anything, and a part of it can begin inside a character.
std::string readable(const std::string& text) {
  const auto repaired = json(text).dump(-1, ' ', false, json::error_handler_t::replace);
  return json::parse(repaired).get<std::string>();
}

// Whole or not at all: half a permission must never count.
void write(const fs::path& path, const std::string& text) {
  auto fresh = path;
  fresh += ".new";
  {
    std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();
    if (!file) throw std::runtime_error("Could not write " + path.filename().string());
  }
  fs::rename(fresh, path);
}

void make_private_folder(const fs::path& path) {
  fs::create_directories(path);
  fs::permissions(path, fs::perms::owner_all);
}

void save(const fs::path& folder, const ScriptRun& run) {
  json saved{
      {"run_id", run.run_id},
      {"project_id", run.project_id},
      {"card_id", run.card_id},
      {"started_at", run.started_at},
      {"status", run.status},
  };
  if (run.ended_at) saved["ended_at"] = *run.ended_at;
  write(folder / "run.json", saved.dump());
}

ScriptRun load(const fs::path& folder) {
  const auto saved = json::parse(read(folder / "run.json"));
  ScriptRun run{
      saved.at("run_id"),
      saved.at("project_id"),
      saved.at("card_id"),
      saved.at("started_at"),
      std::nullopt,
      saved.at("status")
  };
  if (saved.contains("ended_at")) run.ended_at = saved.at("ended_at").get<long long>();
  if (run.run_id != folder.filename().string()) throw std::runtime_error("It is another run's");
  return run;
}

} // namespace

struct ScriptRunner::Running {
  bool stopped = false;
  // Holder's window can close meanwhile, and the script still finishes.
  std::optional<holder::core::ActivityTracker::Scope> activity = holder::core::activity().begin();
  // Its thread reports to this object, so it is only let go of outside the lock.
  std::unique_ptr<holder::llm::OwnedProcess> process;
};

ScriptRunner::ScriptRunner(fs::path root, Host host)
    : root_(std::move(root)),
      host_(std::move(host)) {
  make_private_folder(root_);
  make_private_folder(root_ / "allowed");
  make_private_folder(root_ / "runs");
  for (const auto& entry : fs::directory_iterator(root_ / "runs")) {
    try {
      auto run = load(entry.path());
      if (run.status == "running") {
        run.status = "interrupted";
        save(entry.path(), run);
      }
      runs_.emplace(run.run_id, std::move(run));
    } catch (const std::exception& error) {
      spdlog::warn("Left out a script's run that can't be read: {}", error.what());
    }
  }
}

ScriptRunner::~ScriptRunner() { stop_all(); }

fs::path ScriptRunner::permission_file(const Script& script) const {
  return root_ / "allowed" / (safe(script.project_id) + "." + safe(script.card_id) + ".json");
}

fs::path ScriptRunner::run_folder(const std::string& run_id) const {
  return root_ / "runs" / safe(run_id);
}

std::optional<Permission> ScriptRunner::permission(const Script& script) const {
  const auto text = read(permission_file(script));
  if (text.empty()) return std::nullopt;
  try {
    const auto saved = json::parse(text);
    return Permission{saved.at("code"), saved.at("allowed_at")};
  } catch (const json::exception& error) {
    spdlog::warn("A script's permission can't be read, so it has none: {}", error.what());
    return std::nullopt;
  }
}

void ScriptRunner::allow(const Script& script) {
  const std::lock_guard lock(mutex_);
  write(permission_file(script), json{{"code", script.code}, {"allowed_at", host_.now()}}.dump());
}

void ScriptRunner::forbid(const Script& script) {
  const std::lock_guard lock(mutex_);
  fs::remove(permission_file(script));
  for (const auto& [id, running] : running_) {
    const auto& run = runs_.at(id);
    if (run.project_id != script.project_id || run.card_id != script.card_id) continue;
    running->stopped = true;
    if (running->process) running->process->end();
  }
}

ScriptRun ScriptRunner::run(const Script& script) {
  std::vector<std::unique_ptr<Running>> over; // let go of after the lock
  const std::lock_guard lock(mutex_);
  if (stopping_) throw ScriptUnavailable("Holder is closing.");
  const auto allowed = permission(script);
  if (!allowed || allowed->code != script.code)
    throw ScriptNotAllowed("This script isn't allowed on this computer as it is now.");
  const auto python = host_.python();
  if (python.empty()) throw ScriptUnavailable("Python isn't installed.");

  for (auto it = running_.begin(); it != running_.end();) {
    const auto& known = runs_.at(it->first);
    if (known.status != "running") {
      over.push_back(std::move(it->second));
      it = running_.erase(it);
      continue;
    }
    if (known.project_id == script.project_id && known.card_id == script.card_id)
      throw ScriptBusy("This script is already running.");
    ++it;
  }

  ScriptRun run{
      safe(host_.new_id()),
      script.project_id,
      script.card_id,
      host_.now(),
      std::nullopt,
      "running"
  };
  const auto folder = run_folder(run.run_id);
  make_private_folder(folder);
  // What was allowed, and not what the card says by the time Python reads it.
  write(folder / "script.py", script.code);
  write(folder / "start.py", std::string(kStart));
  write(folder / "output.txt", "");
  save(folder, run);
  runs_[run.run_id] = run;
  auto& running = running_[run.run_id] = std::make_unique<Running>();

  holder::llm::ProcessSetup setup;
  setup.output = folder / "output.txt";
  setup.most_output = kMostOutput;
  setup.folder = folder;
  setup.environment = host_.environment(run);
  setup.environment.emplace_back("PYTHONIOENCODING", "utf-8");
  setup.ended = [this, id = run.run_id](int exit_code) {
    ended(id, exit_code);
  };
  const auto text = [](const fs::path& path) {
    const auto utf8 = path.u8string();
    return std::string(utf8.begin(), utf8.end());
  };
  try {
    // No other Python's packages or settings. Printing at once, so that it can be followed.
    running->process = std::make_unique<holder::llm::OwnedProcess>(
        python,
        std::vector<std::string>{
            "-I",
            "-u",
            "-X",
            "utf8",
            text(folder / "start.py"),
            text(folder / "script.py")
        },
        std::chrono::seconds(3),
        std::move(setup)
    );
  } catch (const std::exception& error) {
    spdlog::warn("Could not start a script: {}", error.what());
    running_.erase(run.run_id);
    runs_.erase(run.run_id);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    throw ScriptUnavailable("Python could not be started.");
  }
  forget_old(script);
  return run;
}

void ScriptRunner::ended(const std::string& run_id, int exit_code) {
  const std::lock_guard lock(mutex_);
  auto& run = runs_.at(run_id);
  auto& running = *running_.at(run_id);
  run.ended_at = host_.now();
  run.status = stopping_         ? "interrupted"
               : running.stopped ? "stopped"
               : exit_code == 0  ? "finished"
                                 : "failed";
  try {
    const auto output = run_folder(run_id) / "output.txt";
    if (fs::file_size(output) > kMostOutput) {
      fs::resize_file(output, kMostOutput);
      std::ofstream(output, std::ios::binary | std::ios::app)
          << (exit_code == 0 ? "\n\nIt printed more than 10 MB. The rest isn't kept.\n"
                             : "\n\nHolder stops scripts that print more than 10 MB.\n");
    }
    save(run_folder(run_id), run);
  } catch (const std::exception& error) {
    spdlog::warn("Could not record how a script ended: {}", error.what());
  }
  running.activity.reset();
}

void ScriptRunner::forget_old(const Script& script) {
  std::vector<const ScriptRun*> own;
  for (const auto& [id, run] : runs_) {
    if (run.project_id == script.project_id && run.card_id == script.card_id &&
        run.status != "running")
      own.push_back(&run);
  }
  if (own.size() <= kRunsKept) return;
  std::ranges::sort(own, std::greater{}, [](const ScriptRun* run) {
    return std::pair(run->started_at, run->run_id);
  });
  for (std::size_t at = kRunsKept; at < own.size(); ++at) {
    const auto id = own[at]->run_id;
    if (running_.contains(id)) continue; // its thread hasn't been let go of yet
    std::error_code ignored;
    fs::remove_all(run_folder(id), ignored);
    runs_.erase(id);
  }
}

void ScriptRunner::stop(const std::string& run_id) {
  const std::lock_guard lock(mutex_);
  const auto found = running_.find(run_id);
  if (found == running_.end()) return;
  found->second->stopped = true;
  if (found->second->process) found->second->process->end();
}

std::optional<ScriptRun> ScriptRunner::find(const std::string& run_id) const {
  const std::lock_guard lock(mutex_);
  const auto found = runs_.find(run_id);
  if (found == runs_.end()) return std::nullopt;
  return found->second;
}

std::vector<ScriptRun> ScriptRunner::runs(const std::string& project_id, const std::string& card_id)
    const {
  std::vector<ScriptRun> own;
  {
    const std::lock_guard lock(mutex_);
    for (const auto& [id, run] : runs_) {
      if (run.project_id == project_id && run.card_id == card_id) own.push_back(run);
    }
  }
  std::ranges::sort(own, std::greater{}, [](const ScriptRun& run) {
    return std::pair(run.started_at, run.run_id);
  });
  return own;
}

std::string ScriptRunner::output(const std::string& run_id) const {
  auto text = read(run_folder(run_id) / "output.txt", kOutputShown);
  if (text.size() == static_cast<std::size_t>(kOutputShown)) {
    // It probably begins further on in the file, perhaps inside a character.
    const auto whole = std::ranges::find_if(text, [](char c) {
      return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    });
    text.erase(text.begin(), whole);
  }
  return readable(text);
}

std::string ScriptRunner::code(const std::string& run_id) const {
  return read(run_folder(run_id) / "script.py");
}

void ScriptRunner::stop_all() {
  std::map<std::string, std::unique_ptr<Running>> ending;
  {
    const std::lock_guard lock(mutex_);
    stopping_ = true;
    for (const auto& [id, running] : running_) {
      if (running->process) running->process->end();
    }
  }
  // Each reports its end, which needs the lock and its entry, so wait for them without the lock.
  for (;;) {
    {
      const std::lock_guard lock(mutex_);
      const bool all = std::ranges::all_of(running_, [this](const auto& running) {
        return runs_.at(running.first).status != "running";
      });
      if (all) {
        ending.swap(running_);
        break;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

} // namespace holder::scripts
