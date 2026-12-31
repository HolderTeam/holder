#include "platform/ServerInfo.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <fstream>
#include <random>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace holder::core {

namespace {

// A fixed ".tmp" name would let two concurrent writers race on the same temp file
// before either atomic rename happens, corrupting it. Make each writer's temp file
// unique.
std::string unique_temp_suffix() {
  static std::atomic<unsigned long long> counter{0};
#ifdef _WIN32
  const auto pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
  const auto pid = static_cast<unsigned long>(::getpid());
#endif
  return "." + std::to_string(pid) + "." + std::to_string(counter.fetch_add(1));
}

void write_owner_only_file(const std::filesystem::path& path, const std::string& body) {
#ifdef _WIN32
  std::ofstream out(path, std::ios::trunc);
  if (!out.is_open()) {
    throw std::runtime_error("Failed to open server info temp file: " + path.string());
  }
  out << body;
  out.close();
#else
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
  if (fd == -1) {
    throw std::runtime_error("Failed to open server info temp file: " + path.string());
  }

  const char* cursor = body.data();
  std::size_t remaining = body.size();
  while (remaining > 0) {
    const ssize_t written = ::write(fd, cursor, remaining);
    if (written <= 0) {
      ::close(fd); // LCOV_EXCL_LINE: requires syscall fault injection.
      std::filesystem::remove(path); // LCOV_EXCL_LINE
      // LCOV_EXCL_START
      throw std::runtime_error("Failed to write server info temp file: " + path.string());
      // LCOV_EXCL_STOP
    }
    cursor += written;
    remaining -= static_cast<std::size_t>(written);
  }

  if (::close(fd) != 0) {
    std::filesystem::remove(path); // LCOV_EXCL_LINE: requires syscall fault injection.
    // LCOV_EXCL_START
    throw std::runtime_error("Failed to close server info temp file: " + path.string());
    // LCOV_EXCL_STOP
  }
  ::chmod(path.c_str(), S_IRUSR | S_IWUSR);
#endif
}

std::error_code replace_file(const std::filesystem::path& from, const std::filesystem::path& to) {
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  if (!ec) return ec;
  std::filesystem::remove(to, ec);
  std::filesystem::rename(from, to, ec);
  return ec;
}

} // namespace

int current_pid() {
#ifdef _WIN32
  return static_cast<int>(::GetCurrentProcessId());
#else
  return static_cast<int>(::getpid());
#endif
}

std::string generate_auth_token(std::size_t bytes) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes * 2);

  std::random_device rd;
  std::uniform_int_distribution<unsigned int> dist(0, 255);

  for (std::size_t i = 0; i < bytes; ++i) {
    const unsigned int v = dist(rd);
    out.push_back(kHex[(v >> 4U) & 0xFU]);
    out.push_back(kHex[v & 0xFU]);
  }

  return out;
}

void write_server_info(const std::filesystem::path& path, const ServerInfo& info) {
  nlohmann::json j;
  j["pid"] = info.pid;
  j["bind"] = info.bind;
  j["port"] = info.port;
  j["started_at"] = info.started_at;
  j["api_version"] = info.api_version;
  j["server_version"] = info.server_version;
  j["auth_token"] = info.auth_token;
  if (info.mcp_read_only) j["mcp_read_only"] = true;
  if (info.idle_exit_seconds > 0) j["idle_exit_seconds"] = info.idle_exit_seconds;

  const auto tmp_path = path.string() + ".tmp" + unique_temp_suffix();
  write_owner_only_file(tmp_path, j.dump(2) + "\n");

  auto ec = replace_file(tmp_path, path);
#ifdef _WIN32
  // Windows won't replace a file while another program reads it, as holderctl does while it waits
  // for the daemon to start.
  const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  std::error_code ignored;
  while ((ec.value() == ERROR_SHARING_VIOLATION || ec.value() == ERROR_ACCESS_DENIED) &&
         !std::filesystem::is_directory(path, ignored) &&
         std::chrono::steady_clock::now() < give_up) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    ec = replace_file(tmp_path, path);
  }
#endif
  if (ec) {
    std::error_code left;
    std::filesystem::remove(tmp_path, left); // It has the token in it.
    throw std::runtime_error(
        "Failed to write server info: " + path.string() + " (" + ec.message() + ")"
    );
  }
}

} // namespace holder::core
