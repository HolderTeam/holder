#pragma once

#include "core/SerialExecutor.h"
#include "scripts/PythonErrors.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace holder::scripts {

// A Python that runs from any folder, as an archive.
struct PythonBuild {
  const char* version;
  const char* url; // null when there is none for this computer
  long long size;
  std::string_view sha256;
};

struct PythonState {
  std::string version;
  long long download_bytes = 0;
  std::string status;
  long long received_bytes = 0;
  std::optional<std::string> error;
};

// The Python that Holder installs for scripts. It is complete or not there: everything is prepared
// beside it, checked, and only then put in its place.
class PythonInstall {
 public:
  using Download = std::function<
      void(const std::filesystem::path&, std::atomic<long long>&, const std::atomic<bool>&)>;
  // Whether the program ended well.
  using Run = std::function<
      bool(const std::filesystem::path&, const std::vector<std::string>&, const std::atomic<bool>&)>;

  explicit PythonInstall(std::filesystem::path root);
  // Tests give their own.
  PythonInstall(std::filesystem::path root, const PythonBuild& build, Download download, Run run);
  ~PythonInstall();

  PythonState state() const;
  PythonState install();
  PythonState cancel();
  PythonState remove();
  void stop();

  // The program that runs scripts, or nothing when it isn't installed.
  std::filesystem::path program() const;

 private:
  PythonState current() const;
  bool is_complete(const std::filesystem::path& folder) const;
  std::string receipt() const;
  void prepare();
  void run();

  const std::filesystem::path root_;
  const PythonBuild build_;
  const Download download_;
  const Run run_;
  mutable std::mutex mutex_;
  std::string status_ = "available";
  std::optional<std::string> error_;
  std::atomic<long long> received_{0};
  std::atomic<bool> cancelled_{false};
  bool stopping_ = false;
  holder::core::SerialExecutor worker_{"script-python"};
};

} // namespace holder::scripts
