#include "llm/OwnedProcess.h"

#include <boost/asio/io_context.hpp>
#include <boost/process/v2/environment.hpp>
#include <boost/process/v2/process.hpp>
#include <boost/process/v2/start_dir.hpp>
#include <boost/process/v2/stdio.hpp>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdio>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#include <windows.h>

#include <boost/process/v2/windows/creation_flags.hpp>
#else
#include <csignal>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif

namespace holder::llm {
namespace {

namespace bp = boost::process::v2;

struct CloseFile {
  void operator()(std::FILE* file) const { (void)std::fclose(file); }
};
using File = std::unique_ptr<std::FILE, CloseFile>;

File open_output(const std::filesystem::path& path) {
#ifdef _WIN32
  File file(_wfopen(path.c_str(), L"ab"));
#else
  File file(std::fopen(path.c_str(), "ab"));
#endif
  if (!file) throw std::runtime_error("Could not open the file for a program's output");
  return file;
}

std::vector<bp::environment::key_value_pair> environment_with(const ProcessSetup& setup) {
  std::vector<bp::environment::key_value_pair> all;
  for (const auto& known : bp::environment::current()) {
    const auto pair = bp::environment::key_value_pair(known);
    const bool replaced = std::ranges::any_of(setup.environment, [&](const auto& added) {
      return bp::environment::key(added.first) == pair.key();
    });
    if (!replaced) all.push_back(pair);
  }
  for (const auto& [key, value] : setup.environment)
    all.emplace_back(bp::environment::key(key), bp::environment::value(value));
  return all;
}

#ifdef _WIN32
using Environment = bp::process_environment;
#else
// Boost's own can't be linked in Ubuntu 24.04's version, 1.83.
class Environment {
 public:
  explicit Environment(const std::vector<bp::environment::key_value_pair>& pairs) {
    for (const auto& pair : pairs)
      lines_.push_back(pair.native());
    for (const auto& line : lines_)
      pointers_.push_back(line.c_str());
    pointers_.push_back(nullptr);
  }
  Environment(const Environment&) = delete;
  Environment& operator=(const Environment&) = delete;

  template <typename Launcher>
  boost::system::error_code
  on_setup(Launcher& launcher, const bp::filesystem::path&, const char* const*&) const {
    launcher.env = pointers_.data();
    return {};
  }

 private:
  std::vector<std::string> lines_;
  std::vector<const char*> pointers_;
};
#endif

// How to start it in its own family, and with the setup if there is any.
template <typename... Family>
bp::process launch(
    boost::asio::io_context& context,
    const bp::filesystem::path& program,
    const std::vector<std::string>& arguments,
    const ProcessSetup& setup,
    Family&&... family
) {
  if (setup.output.empty()) return bp::process(context, program, arguments, family...);
  const auto output = open_output(setup.output);
  return bp::process(
      context,
      program,
      arguments,
      bp::process_stdio{nullptr, output.get(), output.get()},
      bp::process_start_dir(bp::filesystem::path(setup.folder.native())),
      Environment(environment_with(setup)),
      family...
  );
}

#ifdef _WIN32

// Windows ends everything in the job when its last handle closes, also if Holder crashes.
class Family {
 public:
  Family()
      : job_(CreateJobObjectW(nullptr, nullptr)) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job_) {
      SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof limits);
    }
  }
  ~Family() {
    if (job_) CloseHandle(job_);
  }
  Family(const Family&) = delete;
  Family& operator=(const Family&) = delete;

  bp::process start(
      boost::asio::io_context& context,
      const bp::filesystem::path& program,
      const std::vector<std::string>& arguments,
      const ProcessSetup& setup
  ) {
    // Holder has no console, so Ollama would open a window for one.
    auto process = launch(
        context,
        program,
        arguments,
        setup,
        bp::windows::process_creation_flags<CREATE_NO_WINDOW>{}
    );
    if (!job_ || !AssignProcessToJobObject(job_, process.native_handle())) {
      spdlog::warn("What {} starts may outlive Holder: {}", program.string(), GetLastError());
    }
    return process;
  }

  // A program without a window can't be asked.
  void ask(bp::process&) {
    if (job_) TerminateJobObject(job_, 1);
  }
  // Waits until they have ended, so that nothing is written after the program's end is reported.
  void end_the_rest(bp::process&) {
    if (!job_ || !TerminateJobObject(job_, 1)) return;
    for (int i = 0; i < 300; ++i) {
      JOBOBJECT_BASIC_ACCOUNTING_INFORMATION left{};
      if (!QueryInformationJobObject(
              job_,
              JobObjectBasicAccountingInformation,
              &left,
              sizeof left,
              nullptr
          ) ||
          left.ActiveProcesses == 0)
        return;
      Sleep(10);
    }
  }
  void make(bp::process& process) {
    boost::system::error_code ignored;
    process.terminate(ignored);
  }

 private:
  HANDLE job_;
};

#else

// Runs in the new process, before the program does.
struct AsAFamily {
  pid_t holder;

  template <typename Launcher>
  boost::system::error_code
  on_exec_setup(Launcher&, const bp::filesystem::path&, const char* const*&) const {
    (void)setpgid(0, 0); // so that they can all be ended together
#ifdef __linux__
    // Also if Holder crashes. macOS has nothing like it, so there the program goes on then.
    (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() != holder) _exit(1); // it already has
#endif
    return {};
  }
};

class Family {
 public:
  bp::process start(
      boost::asio::io_context& context,
      const bp::filesystem::path& program,
      const std::vector<std::string>& arguments,
      const ProcessSetup& setup
  ) {
    return launch(context, program, arguments, setup, AsAFamily{getpid()});
  }

  void ask(bp::process& process) { (void)::kill(process.id(), SIGTERM); }
  // What the program left behind is still in its group.
  void end_the_rest(bp::process& process) { (void)::kill(-process.id(), SIGKILL); }
  void make(bp::process& process) {
    (void)::kill(-process.id(), SIGKILL);
    boost::system::error_code ignored;
    process.terminate(ignored);
  }
};

#endif

} // namespace

OwnedProcess::OwnedProcess(
    const std::filesystem::path& program,
    std::vector<std::string> arguments,
    std::chrono::milliseconds patience,
    ProcessSetup setup
) {
  std::promise<void> started;
  auto outcome = started.get_future();
  owner_ = std::thread([this,
                        program,
                        arguments = std::move(arguments),
                        patience,
                        setup = std::move(setup),
                        &started] {
    boost::asio::io_context context;
    Family family;
    std::optional<bp::process> process;
    try {
      process.emplace(
          family.start(context, bp::filesystem::path(program.native()), arguments, setup)
      );
    } catch (...) {
      started.set_exception(std::current_exception());
      return;
    }
    started.set_value();

    boost::system::error_code ignored;
    std::unique_lock lock(mu_);
    const auto asked = [this] {
      return end_;
    };
    if (setup.ended) {
      while (!changed_.wait_for(lock, std::chrono::milliseconds(50), asked)) {
        if (!process->running(ignored)) break;
        std::error_code unknown;
        if (setup.most_output > 0 &&
            std::filesystem::file_size(setup.output, unknown) > setup.most_output && !unknown) {
          family.make(*process);
          break;
        }
      }
    } else {
      changed_.wait(lock, asked);
    }
    lock.unlock();

    if (process->running(ignored)) family.ask(*process);
    const auto until = std::chrono::steady_clock::now() + patience;
    while (process->running(ignored)) {
      if (std::chrono::steady_clock::now() >= until) {
        spdlog::warn("{} didn't end when asked, so it was made to.", program.string());
        family.make(*process);
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    family.end_the_rest(*process);
    if (setup.ended) setup.ended(process->exit_code());
  });
  try {
    outcome.get();
  } catch (...) {
    owner_.join();
    throw;
  }
}

void OwnedProcess::end() {
  {
    std::lock_guard lock(mu_);
    end_ = true;
  }
  changed_.notify_all();
}

OwnedProcess::~OwnedProcess() {
  end();
  owner_.join();
}

} // namespace holder::llm
