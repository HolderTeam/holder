#include "git/GitSocketStream.h"

#ifdef __linux__

#include <git2.h>
#include <git2/sys/stream.h>
#if __has_include(<git2/sys/errors.h>)
#include <git2/sys/errors.h>
#endif // Older libgit2 releases have git_error_set_str in the public error header.

#include <netdb.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>

namespace holder::git {
namespace {

using Clock = std::chrono::steady_clock;

std::atomic<std::chrono::milliseconds::rep> socket_limit{0};

// libgit2's SSH code takes the socket from a stream as if it were one of its own, git_socket_stream
// in src/libgit2/streams/socket.h. That is the same in every version this is used with, 1.7.0 to
// 1.9.2.
struct LibgitSocketStream {
  git_stream parent{};
  const char* host = nullptr;
  const char* port = nullptr;
  int socket = -1;
};

// Shuts a socket down once the thread that made this has done nothing for the limit. libssh2 waits
// for the server itself, so that is the only way to end its wait. A thread that is waiting uses no
// processor time at all, and one that is receiving, sending or packing does.
class StallWatch {
 public:
  StallWatch(int socket, std::chrono::milliseconds limit) {
    clockid_t clock{};
    if (pthread_getcpuclockid(pthread_self(), &clock) != 0)
      throw std::runtime_error("cannot tell how long Git waits for a server"); // LCOV_EXCL_LINE
    thread_ = std::thread([this, socket, limit, clock] {
      watch(socket, limit, clock);
    });
  }
  ~StallWatch() {
    {
      const std::lock_guard lock(mutex_);
      done_ = true;
    }
    changed_.notify_one();
    thread_.join();
  }
  StallWatch(const StallWatch&) = delete;
  StallWatch& operator=(const StallWatch&) = delete;

  bool ended() const { return ended_.load(); }

 private:
  static long long processor_time(clockid_t clock) {
    timespec time{};
    return clock_gettime(clock, &time) == 0 ? time.tv_sec * 1'000'000'000LL + time.tv_nsec : -1;
  }

  void watch(int socket, std::chrono::milliseconds limit, clockid_t clock) {
    auto used = processor_time(clock);
    auto since = Clock::now();
    std::unique_lock lock(mutex_);
    while (!changed_.wait_for(lock, limit / 10, [this] {
      return done_;
    })) {
      const auto now = processor_time(clock);
      if (now != used) {
        used = now;
        since = Clock::now();
      } else if (Clock::now() - since >= limit) {
        ended_ = true;
        ::shutdown(socket, SHUT_RDWR);
        return;
      }
    }
  }

  std::mutex mutex_;
  std::condition_variable changed_;
  bool done_ = false;
  std::atomic<bool> ended_{false};
  std::thread thread_;
};

struct SocketStream : LibgitSocketStream {
  std::string host_name;
  std::string service;
  std::unique_ptr<StallWatch> watch;
};

SocketStream& ours(git_stream* stream) {
  return static_cast<SocketStream&>(*reinterpret_cast<LibgitSocketStream*>(stream));
}

int fail(const std::string& message) {
  git_error_set_str(GIT_ERROR_NET, message.c_str());
  return -1;
}

bool ended_by_limit(const SocketStream& stream) { return stream.watch && stream.watch->ended(); }

int fail_at_limit() {
  fail("the server stopped answering: timed out");
  return GIT_TIMEOUT;
}

int close_stream(git_stream* stream) {
  auto& self = ours(stream);
  // libssh2 only sees that the connection has gone, and Git closes it after reporting that.
  if (ended_by_limit(self)) fail_at_limit();
  self.watch.reset();
  const int socket = std::exchange(self.socket, -1);
  return socket < 0 || ::close(socket) == 0 ? 0 : fail("could not close the connection");
}

int connect_stream(git_stream* stream) {
  auto& self = ours(stream);
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* found = nullptr;
  if (const int error = ::getaddrinfo(self.host_name.c_str(), self.service.c_str(), &hints, &found);
      error != 0)
    return fail("failed to resolve address for " + self.host_name + ": " + ::gai_strerror(error));
  const std::unique_ptr<addrinfo, decltype(&::freeaddrinfo)> addresses(found, ::freeaddrinfo);

  int reason = 0;
  for (const auto* address = found; address != nullptr; address = address->ai_next) {
    const int socket =
        ::socket(address->ai_family, address->ai_socktype | SOCK_CLOEXEC, address->ai_protocol);
    if (socket >= 0 && ::connect(socket, address->ai_addr, address->ai_addrlen) == 0) {
      self.socket = socket;
      break;
    }
    reason = errno;
    if (socket >= 0) ::close(socket);
  }
  if (self.socket < 0)
    return fail("failed to connect to " + self.host_name + ": " + std::strerror(reason));

  const auto limit = socket_limit.load();
  if (limit <= 0) return 0;
  try {
    self.watch = std::make_unique<StallWatch>(self.socket, std::chrono::milliseconds(limit));
  } catch (const std::exception& error) { // LCOV_EXCL_LINE
    close_stream(stream); // LCOV_EXCL_LINE
    return fail(error.what()); // LCOV_EXCL_LINE
  }
  return 0;
}

ssize_t finish_transfer(const SocketStream& stream, ssize_t count) {
  // Before the count, as a connection that has been shut down reads as one that ended well.
  if (ended_by_limit(stream)) return fail_at_limit();
  if (count >= 0) return count;
  return fail(std::string("the connection failed: ") + std::strerror(errno));
}

ssize_t read_stream(git_stream* stream, void* data, size_t size) {
  ssize_t count = 0;
  do {
    count = ::recv(ours(stream).socket, data, size, 0);
  } while (count < 0 && errno == EINTR);
  return finish_transfer(ours(stream), count);
}

ssize_t write_stream(git_stream* stream, const char* data, size_t size, int) {
  ssize_t count = 0;
  do {
    count = ::send(ours(stream).socket, data, size, MSG_NOSIGNAL);
  } while (count < 0 && errno == EINTR);
  return finish_transfer(ours(stream), count);
}

void free_stream(git_stream* stream) {
  close_stream(stream);
  delete &ours(stream);
}

int make_stream(git_stream** out, const char* host, const char* port) {
  try {
    auto stream = std::make_unique<SocketStream>();
    stream->host_name = host;
    stream->service = port;
    stream->host = stream->host_name.c_str();
    stream->port = stream->service.c_str();
    auto& parent = stream->parent;
    parent.version = GIT_STREAM_VERSION;
    parent.connect = connect_stream;
    parent.read = read_stream;
    parent.write = write_stream;
    parent.close = close_stream;
    parent.free = free_stream;
    *out = &stream.release()->parent;
    return 0;
  } catch (const std::exception& error) { // LCOV_EXCL_LINE
    return fail(error.what()); // LCOV_EXCL_LINE
  }
}

} // namespace

bool git_sockets_need_limit() {
  int major = 0, minor = 0, revision = 0;
  git_libgit2_version(&major, &minor, &revision);
  const std::tuple version(major, minor, revision);
  return version >= std::tuple(1, 7, 0) && version < std::tuple(1, 9, 3);
}

void limit_git_sockets(std::chrono::milliseconds limit) {
  socket_limit.store(limit.count());
  static const int registered = [] {
    git_stream_registration registration{};
    registration.version = GIT_STREAM_VERSION;
    registration.init = make_stream;
    return git_stream_register(GIT_STREAM_STANDARD, &registration);
  }();
  if (registered != 0)
    throw std::runtime_error("cannot limit how long Git waits for a server"); // LCOV_EXCL_LINE
}

} // namespace holder::git

#else

namespace holder::git {

bool git_sockets_need_limit() { return false; }
void limit_git_sockets(std::chrono::milliseconds) {}

} // namespace holder::git

#endif
