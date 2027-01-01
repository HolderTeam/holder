#include "llm/OwnedProcess.h"

#include <boost/asio/io_context.hpp>
#include <boost/process/v2/process.hpp>
#include <spdlog/spdlog.h>

#include <future>
#include <optional>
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
      const std::vector<std::string>& arguments
  ) {
    // Holder has no console, so Ollama would open a window for one.
    bp::process process(
        context,
        program,
        arguments,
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
  void end_the_rest(bp::process&) {} // Closing the job does.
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
    (void)prctl(PR_SET_PDEATHSIG, SIGTERM); // also if Holder crashes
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
      const std::vector<std::string>& arguments
  ) {
    return bp::process(context, program, arguments, AsAFamily{getpid()});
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
    std::chrono::milliseconds patience
) {
  std::promise<void> started;
  auto outcome = started.get_future();
  owner_ = std::thread([this, program, arguments = std::move(arguments), patience, &started] {
    boost::asio::io_context context;
    Family family;
    std::optional<bp::process> process;
    try {
      process.emplace(family.start(context, bp::filesystem::path(program.native()), arguments));
    } catch (...) {
      started.set_exception(std::current_exception());
      return;
    }
    started.set_value();

    std::unique_lock lock(mu_);
    changed_.wait(lock, [this] {
      return end_;
    });
    lock.unlock();

    boost::system::error_code ignored;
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
  });
  try {
    outcome.get();
  } catch (...) {
    owner_.join();
    throw;
  }
}

OwnedProcess::~OwnedProcess() {
  {
    std::lock_guard lock(mu_);
    end_ = true;
  }
  changed_.notify_all();
  owner_.join();
}

} // namespace holder::llm
