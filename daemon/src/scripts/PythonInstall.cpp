#include "scripts/PythonInstall.h"

#include "api/support/VerifiedDownload.h"
#include "core/ActivityTracker.h"

// Before libarchive, which includes windows.h: that has to come after Boost's sockets.
#include <boost/asio/io_context.hpp>
#include <boost/process/v2/process.hpp>
#include <boost/process/v2/stdio.hpp>

#include <archive.h>
#include <archive_entry.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <windows.h>

#include <boost/process/v2/windows/creation_flags.hpp>
#endif

namespace holder::scripts {
namespace {

namespace fs = std::filesystem;
namespace bp = boost::process::v2;

#include "scripts/PythonBuild.inc"

constexpr auto kReceipt = ".holder-installed";
#ifdef _WIN32
constexpr auto kProgram = "python.exe";
#else
constexpr auto kProgram = "bin/python3";
#endif

// What a person can be told. Anything else is only logged.
struct Problem : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Cancelled {};

void keep_going(const std::atomic<bool>& stop) {
  if (stop.load()) throw Cancelled{};
}

void remove_folder(const fs::path& folder) {
  std::error_code error;
  fs::remove_all(folder, error);
  if (error) spdlog::warn("Could not remove {}: {}", folder.string(), error.message());
}

bool run_program(
    const fs::path& program,
    const std::vector<std::string>& arguments,
    const std::atomic<bool>& stop
) {
  boost::asio::io_context context;
  bp::process process(
      context,
      bp::filesystem::path(program.native()),
      arguments,
      bp::process_stdio{nullptr, nullptr, nullptr}
#ifdef _WIN32
      ,
      bp::windows::process_creation_flags<CREATE_NO_WINDOW>{}
#endif
  );
  boost::system::error_code error;
  while (process.running(error)) {
    if (stop.load()) {
      process.terminate(error);
      process.wait(error);
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  return !error && process.exit_code() == 0;
}

// The archive's checksum has been checked, so its links are the ones its makers put there.
void unpack(const fs::path& source, const fs::path& target, const std::atomic<bool>& stop) {
  const std::unique_ptr<archive, decltype(&archive_read_free)> reader(
      archive_read_new(),
      archive_read_free
  );
  const std::unique_ptr<archive, decltype(&archive_write_free)> writer(
      archive_write_disk_new(),
      archive_write_free
  );
  if (!reader || !writer || archive_read_support_filter_gzip(reader.get()) != ARCHIVE_OK ||
      archive_read_support_format_tar(reader.get()) != ARCHIVE_OK)
    throw std::runtime_error("Could not start reading the archive");
  archive_write_disk_set_options(writer.get(), ARCHIVE_EXTRACT_PERM);
#ifdef _WIN32
  const auto opened = archive_read_open_filename_w(reader.get(), source.c_str(), 64 * 1024);
#else
  const auto opened = archive_read_open_filename(reader.get(), source.c_str(), 64 * 1024);
#endif
  if (opened != ARCHIVE_OK) throw std::runtime_error("Could not open the archive");

  const auto check = [](archive* from, int status) {
    if (status < ARCHIVE_WARN) {
      const auto* reason = archive_error_string(from);
      throw std::runtime_error(reason ? reason : "Could not unpack the archive");
    }
  };
  const auto inside = [&target](const char* name) {
    const fs::path path(name ? name : "");
    if (path.empty() || path.is_absolute() || std::ranges::find(path, "..") != path.end())
      throw std::runtime_error("The archive has a file that belongs elsewhere");
    return target / path;
  };
  archive_entry* entry = nullptr;
  int status = ARCHIVE_OK;
  while ((status = archive_read_next_header(reader.get(), &entry)) != ARCHIVE_EOF) {
    keep_going(stop);
    check(reader.get(), status);
    const auto path = inside(archive_entry_pathname(entry));
#ifdef _WIN32
    archive_entry_copy_pathname_w(entry, path.c_str());
    if (const auto* link = archive_entry_hardlink(entry))
      archive_entry_copy_hardlink_w(entry, inside(link).c_str());
#else
    archive_entry_copy_pathname(entry, path.c_str());
    if (const auto* link = archive_entry_hardlink(entry))
      archive_entry_copy_hardlink(entry, inside(link).c_str());
#endif
    check(writer.get(), archive_write_header(writer.get(), entry));
    const void* data = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    while ((status = archive_read_data_block(reader.get(), &data, &size, &offset)) != ARCHIVE_EOF) {
      check(reader.get(), status);
      check(
          writer.get(),
          static_cast<int>(
              std::min<la_ssize_t>(archive_write_data_block(writer.get(), data, size, offset), 0)
          )
      );
    }
    check(writer.get(), archive_write_finish_entry(writer.get()));
  }
  check(writer.get(), archive_write_close(writer.get()));
}

} // namespace

PythonInstall::PythonInstall(fs::path root)
    : PythonInstall(
          std::move(root),
          kPython,
          [](const fs::path& target, std::atomic<long long>& received, const std::atomic<bool>& stop
          ) {
            holder::api::support::download_file(kPython.url, kPython.size, target, received, stop);
          },
          run_program
      ) {}

PythonInstall::PythonInstall(fs::path root, const PythonBuild& build, Download download, Run run)
    : root_(std::move(root)),
      build_(build),
      download_(std::move(download)),
      run_(std::move(run)) {
  // Left behind if Holder was killed, or the power went, halfway.
  for (const auto* leftover : {"installing", "removed"}) {
    std::error_code error;
    if (fs::exists(root_ / leftover, error)) remove_folder(root_ / leftover);
  }
  if (!build_.url) {
    status_ = "unsupported";
  } else if (is_complete(root_ / "python")) {
    status_ = "installed";
    received_ = build_.size;
  }
}

PythonInstall::~PythonInstall() { stop(); }

std::string PythonInstall::receipt() const {
  return std::string(build_.sha256) + "\n" + std::string(kPackages);
}

bool PythonInstall::is_complete(const fs::path& folder) const {
  std::error_code error;
  if (!fs::exists(folder / kProgram, error)) return false;
  std::ifstream input(folder / kReceipt, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input), {}) == receipt();
}

PythonState PythonInstall::current() const {
  return {build_.version, build_.size, status_, received_.load(), error_};
}

PythonState PythonInstall::state() const {
  const std::lock_guard lock(mutex_);
  return current();
}

fs::path PythonInstall::program() const {
  const std::lock_guard lock(mutex_);
  return status_ == "installed" ? root_ / "python" / kProgram : fs::path();
}

PythonState PythonInstall::install() {
  const std::lock_guard lock(mutex_);
  if (status_ == "unsupported") throw PythonUnavailable("There is no Python for this computer.");
  if (stopping_) throw PythonUnavailable("Holder is closing.");
  if (status_ == "installed" || status_ == "installing") return current();
  auto activity = std::make_shared<holder::core::ActivityTracker::Scope>(
      holder::core::activity().begin()
  );
  cancelled_ = false;
  received_ = 0;
  error_.reset();
  status_ = "installing";
  worker_.submit([this, activity = std::move(activity)] {
    (void)activity;
    run();
  });
  return current();
}

PythonState PythonInstall::cancel() {
  const std::lock_guard lock(mutex_);
  if (status_ == "installing") cancelled_ = true;
  return current();
}

PythonState PythonInstall::remove() {
  const std::lock_guard lock(mutex_);
  if (status_ == "installing") throw PythonBusy("Python is being installed.");
  if (status_ == "unsupported") return current();
  // Out of the way first, so that what is left is never half a Python.
  const auto removed = root_ / "removed";
  std::error_code error;
  fs::remove_all(removed, error);
  if (fs::exists(root_ / "python", error)) {
    fs::rename(root_ / "python", removed, error);
    if (error) {
      spdlog::warn("Could not remove the Python for scripts: {}", error.message());
      throw PythonUnavailable("Python could not be removed. A script may still be using it.");
    }
    remove_folder(removed);
  }
  status_ = "available";
  received_ = 0;
  error_.reset();
  return current();
}

void PythonInstall::stop() {
  {
    const std::lock_guard lock(mutex_);
    stopping_ = true;
    cancelled_ = true;
  }
  worker_.stop(holder::core::SerialExecutor::Shutdown::DiscardPending);
  const std::lock_guard lock(mutex_);
  if (status_ == "installing") status_ = "available"; // it never got its turn
}

void PythonInstall::prepare() {
  const auto stage = root_ / "installing";
  fs::remove_all(stage);
  fs::create_directories(stage);

  const auto download = stage / "python.tar.gz";
  try {
    download_(download, received_, cancelled_);
  } catch (const std::exception& error) {
    keep_going(cancelled_);
    spdlog::warn("Could not download Python: {}", error.what());
    throw Problem("Python could not be downloaded. Check the internet connection and try again.");
  }
  if (!holder::api::support::matches_file_checksum(download, build_.sha256, cancelled_)) {
    keep_going(cancelled_);
    throw Problem("The download was damaged. Try again.");
  }
  unpack(download, stage, cancelled_);
  fs::remove(download);

  const auto python = stage / "python";
  const auto packages = stage / "packages.txt";
  const auto log = stage / "packages.log";
  std::ofstream(packages, std::ios::binary) << kPackages;
  const auto text = [](const fs::path& path) {
    const auto utf8 = path.u8string();
    return std::string(utf8.begin(), utf8.end());
  };
  // Isolated, so that no other Python, and none of its settings, has a say.
  const bool added = run_(
      python / kProgram,
      {"-I",
       "-m",
       "pip",
       "--isolated",
       "--quiet",
       "--disable-pip-version-check",
       "--no-input",
       "--log",
       text(log),
       "install",
       "--no-cache-dir",
       "--only-binary",
       ":all:",
       "--require-hashes",
       "--requirement",
       text(packages)},
      cancelled_
  );
  keep_going(cancelled_);
  if (!added) {
    std::ifstream input(log);
    for (std::string line; std::getline(input, line);) {
      if (line.find("ERROR") != std::string::npos) spdlog::warn("pip: {}", line);
    }
#ifdef _WIN32
    // Windows allows a path 260 characters, and Python's own take at least 136 of them.
    if (root_.native().size() > 124)
      throw Problem("Python could not be installed. Holder's data folder may have too long a path."
      );
#endif
    throw Problem("Holder's library for Python could not be downloaded. Try again.");
  }
  if (!run_(python / kProgram, {"-I", "-c", "import holder"}, cancelled_)) {
    keep_going(cancelled_);
    throw Problem("Python was installed, but doesn't work on this computer.");
  }

  std::ofstream written(python / kReceipt, std::ios::binary);
  written << receipt();
  written.close();
  if (!written) throw std::runtime_error("Could not write the receipt");
}

void PythonInstall::run() {
  std::string status = "failed";
  std::optional<std::string> problem;
  try {
    prepare();
    const auto folder = root_ / "python";
    fs::remove_all(folder); // one of another version, or an incomplete one
    fs::rename(root_ / "installing" / "python", folder);
    status = "installed";
  } catch (const Cancelled&) {
    status = "available";
  } catch (const Problem& error) {
    problem = error.what();
  } catch (const std::exception& error) {
    spdlog::warn("Could not install Python: {}", error.what());
    problem = "Python could not be put in place. Is there enough room on the disk?";
  }
  remove_folder(root_ / "installing");
  const std::lock_guard lock(mutex_);
  status_ = status;
  error_ = problem;
  received_ = status == "installed" ? build_.size : 0;
}

} // namespace holder::scripts
