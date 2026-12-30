#include "platform/LogOutput.h"

#ifdef _WIN32

#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/wincolor_sink.h>
#include <spdlog/spdlog.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>

namespace holder::platform {

namespace {

void ignore_invalid_parameter(
    const wchar_t*,
    const wchar_t*,
    const wchar_t*,
    unsigned int,
    std::uintptr_t
) {}

// Writing to a stdout that was closed would otherwise end the program.
class AllowClosedStdout {
 public:
  AllowClosedStdout()
      : previous_(_set_thread_local_invalid_parameter_handler(ignore_invalid_parameter)) {}
  ~AllowClosedStdout() { _set_thread_local_invalid_parameter_handler(previous_); }
  AllowClosedStdout(const AllowClosedStdout&) = delete;
  AllowClosedStdout& operator=(const AllowClosedStdout&) = delete;

 private:
  _invalid_parameter_handler previous_;
};

class StdoutSink final : public spdlog::sinks::base_sink<std::mutex> {
 public:
  // The C runtime ends lines the Windows way by itself.
  StdoutSink()
      : base_sink(
            std::make_unique<spdlog::pattern_formatter>(spdlog::pattern_time_type::local, "\n")
        ) {}

 protected:
  void sink_it_(const spdlog::details::log_msg& message) override {
    spdlog::memory_buf_t text;
    formatter_->format(message, text);
    const AllowClosedStdout guard;
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
  }

  void flush_() override {
    const AllowClosedStdout guard;
    std::fflush(stdout);
  }
};

} // namespace

void follow_stdout_when_logging() {
  static std::mutex mutex;
  // Another thread may still be logging through it.
  static std::shared_ptr<spdlog::logger> replaced;
  const std::lock_guard lock(mutex);
  const auto current = spdlog::default_logger();
  if (!current || !current->name().empty() || current->sinks().size() != 1 ||
      !dynamic_cast<spdlog::sinks::wincolor_stdout_sink_mt*>(current->sinks().front().get()))
    return;
  auto logger = std::make_shared<spdlog::logger>("", std::make_shared<StdoutSink>());
  logger->set_level(current->level());
  logger->flush_on(current->flush_level());
  replaced = current;
  spdlog::set_default_logger(std::move(logger));
}

} // namespace holder::platform

#else

namespace holder::platform {

void follow_stdout_when_logging() {}

} // namespace holder::platform

#endif
