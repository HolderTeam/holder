#pragma once

#include "scripts/PythonInstall.h"
#include "scripts/ScriptRunner.h"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace holder::scripts {

// Everything about scripts on this computer.
class Scripts {
 public:
  Scripts(const std::filesystem::path& data_dir, std::unique_ptr<PythonInstall> python);
  ~Scripts();
  Scripts(const Scripts&) = delete;
  Scripts& operator=(const Scripts&) = delete;

  // Where a script finds Holder, once it listens.
  void listening_at(std::string url);

  // Whether a key belongs to a run that is going on. With one, a script can do what a person can,
  // except what has to do with scripts: it can't allow or start another, or a new version of
  // itself.
  bool is_run_key(const std::function<bool(const std::string&)>& matches) const;

  void stop();

  const std::unique_ptr<PythonInstall> python;

 private:
  mutable std::mutex mutex_;
  std::string url_;
  std::map<std::string, std::string> keys_; // by run

 public:
  ScriptRunner runner; // last, as it uses the others until it ends
};

} // namespace holder::scripts
