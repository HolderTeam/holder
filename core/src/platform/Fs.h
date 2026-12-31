#pragma once

#include <filesystem>
#include <string>
#include <system_error>

namespace holder::core {

// Refuses [relative], a path inside [root], when anything on the way to it below [root] is a
// symlink, or when it isn't a plain relative path. A project's files come from every device that
// syncs it, so a link there could send a write or delete outside the project. [root] itself may be
// reached through links (a home folder can be).
void require_no_link_below(
    const std::filesystem::path& root,
    const std::filesystem::path& relative
);

// Puts [from], a new version written beside [to], in its place. If that fails, [to] is as it was,
// and [from] is deleted. Windows doesn't replace a file that another program has open, such as a
// virus scanner, so there it tries again for up to two seconds.
std::error_code replace_file(const std::filesystem::path& from, const std::filesystem::path& to);

class Fs {
 public:
  virtual ~Fs() = default; // LCOV_EXCL_LINE: compiler-generated destructor alias noise in headers

  virtual bool exists(const std::filesystem::path& path) const = 0;
  virtual void create_directories(const std::filesystem::path& path) const = 0;
  virtual void rename(const std::filesystem::path& from, const std::filesystem::path& to) const = 0;
  virtual void remove(const std::filesystem::path& path) const = 0;
  virtual long long last_write_time_seconds(const std::filesystem::path& path) const = 0;
  virtual std::string read_file(const std::filesystem::path& path) const = 0;
  virtual void write_file(const std::filesystem::path& path, const std::string& content) const = 0;
};

// RealFs writes a file under this name first, and an interruption can leave it behind.
inline constexpr const char* kStagingPrefix = ".holder-write-";

class RealFs final : public Fs {
 public:
  bool exists(const std::filesystem::path& path) const override;
  void create_directories(const std::filesystem::path& path) const override;
  void rename(const std::filesystem::path& from, const std::filesystem::path& to) const override;
  void remove(const std::filesystem::path& path) const override;
  long long last_write_time_seconds(const std::filesystem::path& path) const override;
  std::string read_file(const std::filesystem::path& path) const override;
  void write_file(const std::filesystem::path& path, const std::string& content) const override;
};

} // namespace holder::core
