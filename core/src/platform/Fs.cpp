#include "platform/Fs.h"

#include "platform/PathText.h"

#include <chrono>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

namespace holder::core {

std::error_code replace_file(const std::filesystem::path& from, const std::filesystem::path& to) {
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
#ifdef _WIN32
  const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  std::error_code ignored;
  while ((ec.value() == ERROR_SHARING_VIOLATION || ec.value() == ERROR_ACCESS_DENIED) &&
         !std::filesystem::is_directory(to, ignored) &&
         std::chrono::steady_clock::now() < give_up) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::filesystem::rename(from, to, ec);
  }
#endif
  if (ec) {
    std::error_code left;
    std::filesystem::remove(from, left);
  }
  return ec;
}

bool RealFs::exists(const std::filesystem::path& path) const {
  return std::filesystem::exists(path);
}

void RealFs::create_directories(const std::filesystem::path& path) const {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  if (ec) {
    throw std::runtime_error(
        "Failed to create dirs: " + path_to_utf8(path) + " (" + ec.message() + ")"
    );
  }
}

void RealFs::rename(const std::filesystem::path& from, const std::filesystem::path& to) const {
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  if (ec) {
    throw std::runtime_error(
        "Failed to rename: " + path_to_utf8(from) + " -> " + path_to_utf8(to) + " (" +
        ec.message() + ")"
    );
  }
}

void RealFs::remove(const std::filesystem::path& path) const {
  std::error_code ec;
  std::filesystem::remove(path, ec);
  if (ec) {
    throw std::runtime_error("Failed to remove: " + path_to_utf8(path) + " (" + ec.message() + ")");
  }
}

long long RealFs::last_write_time_seconds(const std::filesystem::path& path) const {
  std::error_code ec;
  const auto ftime = std::filesystem::last_write_time(path, ec);
  if (ec) {
    throw std::runtime_error("Failed to stat: " + path_to_utf8(path) + " (" + ec.message() + ")");
  }
  const auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
      ftime - decltype(ftime)::clock::now() + std::chrono::system_clock::now()
  );
  return sctp.time_since_epoch().count();
}

std::string RealFs::read_file(const std::filesystem::path& path) const {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    throw std::runtime_error("Failed to open for read: " + path_to_utf8(path));
  }
  // Copied a buffer at a time; building the string from istreambuf_iterator goes a byte at a time.
  std::ostringstream content;
  content << in.rdbuf();
  return std::move(content).str();
}

void require_no_link_below(
    const std::filesystem::path& root,
    const std::filesystem::path& relative
) {
  // has_root_directory: on Windows "\cards\x.md" isn't absolute, yet joining it to the root
  // keeps only the drive.
  if (relative.empty() || relative.is_absolute() || relative.has_root_name() ||
      relative.has_root_directory())
    throw std::runtime_error(
        "refusing a path that isn't inside the project: " + path_to_generic_utf8(relative)
    );
  auto current = root;
  for (const auto& part : relative) {
    if (part == ".." || part == ".")
      throw std::runtime_error(
          "refusing a path that isn't inside the project: " + path_to_generic_utf8(relative)
      );
    current /= part;
    std::error_code error;
    if (std::filesystem::symlink_status(current, error).type() ==
        std::filesystem::file_type::symlink)
      throw std::runtime_error(
          "refusing to go through a symlink in the project: " + path_to_generic_utf8(relative)
      );
  }
}

} // namespace holder::core
