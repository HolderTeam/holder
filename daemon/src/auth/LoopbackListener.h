#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <stop_token>
#include <string_view>

namespace holder::auth::oauth {

struct CallbackReply {
  unsigned status;
  std::string_view message;
  bool complete;
};

// A short-lived server on 127.0.0.1, independent of the main daemon's bind address.
class LoopbackListener {
 public:
  using Handler = std::function<CallbackReply(std::string_view target)>;

  LoopbackListener();
  ~LoopbackListener();
  std::uint16_t port() const;
  void run(std::stop_token stop, std::chrono::seconds lifetime, Handler handler);

 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace holder::auth::oauth
