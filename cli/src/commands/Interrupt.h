#pragma once

#include <csignal>

namespace holder::cli {

// Notices Ctrl+C while it's in scope, so that what is waited for can be cancelled first.
class Interrupt {
 public:
  Interrupt() {
    requested_ = 0;
    previous_ = std::signal(SIGINT, [](int) {
      requested_ = 1;
    });
  }
  ~Interrupt() {
    if (previous_ != SIG_ERR) std::signal(SIGINT, previous_);
  }
  Interrupt(const Interrupt&) = delete;
  Interrupt& operator=(const Interrupt&) = delete;

  static bool requested() { return requested_ != 0; }

 private:
  using Handler = void (*)(int);
  static inline volatile std::sig_atomic_t requested_ = 0;
  Handler previous_;
};

} // namespace holder::cli
