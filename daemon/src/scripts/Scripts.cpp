#include "scripts/Scripts.h"

#include "app/Bootstrap.h"
#include "platform/ServerInfo.h"

#include <chrono>
#include <utility>

namespace holder::scripts {

Scripts::Scripts(const std::filesystem::path& data_dir, std::unique_ptr<PythonInstall> installed)
    : python(std::move(installed)),
      runner(
          data_dir / "scripts",
          ScriptRunner::Host{
              .python =
                  [this] {
                    return python->program();
                  },
              .new_id =
                  [] {
                    return holder::app::generate_uuid_v4();
                  },
              .now =
                  [] {
                    return std::chrono::duration_cast<std::chrono::seconds>(
                               std::chrono::system_clock::now().time_since_epoch()
                    )
                        .count();
                  },
              .environment =
                  [this](const ScriptRun& run) {
                    const std::lock_guard lock(mutex_);
                    const auto& key = keys_[run.run_id] = holder::core::generate_auth_token(32);
                    return ScriptRunner::Environment{
                        {"HOLDER_RUN_URL", url_},
                        {"HOLDER_RUN_KEY", key},
                        {"HOLDER_RUN_PROJECT", run.project_id},
                    };
                  },
          }
      ) {}

Scripts::~Scripts() { stop(); }

void Scripts::listening_at(std::string url) {
  const std::lock_guard lock(mutex_);
  url_ = std::move(url);
}

bool Scripts::is_run_key(const std::function<bool(const std::string&)>& matches) const {
  std::string run_id;
  {
    const std::lock_guard lock(mutex_);
    for (const auto& [id, key] : keys_) {
      if (matches(key)) run_id = id;
    }
  }
  if (run_id.empty()) return false;
  const auto run = runner.find(run_id
  ); // outside the lock, as the runner asks for keys under its own
  return run && run->status == "running";
}

void Scripts::stop() {
  runner.stop_all();
  python->stop();
}

} // namespace holder::scripts
