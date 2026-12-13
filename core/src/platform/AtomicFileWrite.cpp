#include "platform/Fs.h"

#include "identity/Uuid.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <aclapi.h>
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <sys/acl.h>
#elif defined(__linux__)
#include <sys/xattr.h>

#include <vector>
#endif
#endif

namespace holder::core {
namespace {

namespace fs = std::filesystem;

[[noreturn]] void write_error(
    const fs::path& destination,
    const char* action,
    const std::error_code& error
) {
  throw fs::filesystem_error(action, destination, error);
}

struct TemporaryFile {
  const fs::path path;
  bool owned = false;

  ~TemporaryFile() {
    if (owned) {
      std::error_code ignored;
      fs::remove(path, ignored);
    }
  }
};

#ifdef _WIN32

struct HandleCloser {
  void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

struct DescriptorDeleter {
  void operator()(void* descriptor) const { LocalFree(descriptor); }
};

std::error_code win_error(DWORD error) { return {static_cast<int>(error), std::system_category()}; }

struct ExistingFile {
  std::unique_ptr<void, DescriptorDeleter> security;
  DWORD attributes = FILE_ATTRIBUTE_NORMAL;
};

ExistingFile read_existing_file(const fs::path& path) {
  const auto opened = CreateFileW(
      path.c_str(),
      FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | READ_CONTROL,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
      nullptr,
      OPEN_EXISTING,
      FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
      nullptr
  );
  if (opened == INVALID_HANDLE_VALUE) {
    const auto error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
    write_error(path, "Failed to open for write", win_error(error));
  }
  const Handle file(opened);
  BY_HANDLE_FILE_INFORMATION info{};
  if (!GetFileInformationByHandle(file.get(), &info))
    write_error(path, "Failed to inspect existing file", win_error(GetLastError()));
  if ((info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
      GetFileType(file.get()) != FILE_TYPE_DISK)
    throw std::runtime_error("Refusing to replace a non-regular file: " + path.string());

  ExistingFile existing;
  if (info.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED)
    existing.attributes = FILE_ATTRIBUTE_ENCRYPTED;
  DWORD volume_flags = 0;
  if (!GetVolumeInformationByHandleW(
          file.get(),
          nullptr,
          0,
          nullptr,
          nullptr,
          &volume_flags,
          nullptr,
          0
      ))
    write_error(path, "Failed to inspect destination volume", win_error(GetLastError()));
  if (volume_flags & FILE_PERSISTENT_ACLS) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    const auto error = GetSecurityInfo(
        file.get(),
        SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION,
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        &descriptor
    );
    if (error != ERROR_SUCCESS)
      write_error(path, "Failed to read existing file permissions", win_error(error));
    existing.security.reset(descriptor);
  }
  return existing;
}

void write_and_replace(TemporaryFile& temporary, const fs::path& path, std::string_view bytes) {
  const auto existing = read_existing_file(path);
  SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), existing.security.get(), FALSE};
  const auto opened = CreateFileW(
      temporary.path.c_str(),
      GENERIC_WRITE,
      0,
      existing.security ? &security : nullptr,
      CREATE_NEW,
      existing.attributes,
      nullptr
  );
  if (opened == INVALID_HANDLE_VALUE)
    write_error(path, "Failed to open for write", win_error(GetLastError()));
  temporary.owned = true;
  Handle file(opened);

  while (!bytes.empty()) {
    const auto count = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), 1024 * 1024));
    DWORD written = 0;
    if (!WriteFile(file.get(), bytes.data(), count, &written, nullptr))
      write_error(path, "Failed to write replacement file", win_error(GetLastError()));
    if (written == 0)
      write_error(
          path,
          "Failed to write replacement file",
          std::make_error_code(std::errc::io_error)
      );
    bytes.remove_prefix(written);
  }
  if (!FlushFileBuffers(file.get()))
    write_error(path, "Failed to flush replacement file", win_error(GetLastError()));
  if (!CloseHandle(file.release()))
    write_error(path, "Failed to close replacement file", win_error(GetLastError()));
  if (!MoveFileExW(temporary.path.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    write_error(path, "Failed to replace file", win_error(GetLastError()));
}

#else

class FileDescriptor {
 public:
  explicit FileDescriptor(int fd)
      : fd_(fd) {}
  ~FileDescriptor() {
    if (fd_ >= 0) close(fd_);
  }
  FileDescriptor(const FileDescriptor&) = delete;
  FileDescriptor& operator=(const FileDescriptor&) = delete;
  FileDescriptor(FileDescriptor&& other) noexcept
      : fd_(other.release()) {}
  int get() const { return fd_; }
  int release() { return std::exchange(fd_, -1); }

 private:
  int fd_;
};

std::error_code posix_error(int error) { return {error, std::generic_category()}; }

FileDescriptor open_existing_file(const fs::path& path) {
  struct stat entry {};
  if (lstat(path.c_str(), &entry) < 0) {
    const auto error = errno;
    if (error == ENOENT) return FileDescriptor(-1);
    write_error(path, "Failed to open for write", posix_error(error));
  }
  if (!S_ISREG(entry.st_mode))
    throw std::runtime_error("Refusing to replace a non-regular file: " + path.string());
  // Confirm that the caller could write the existing inode before replacing it.
  FileDescriptor existing(open(path.c_str(), O_WRONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  if (existing.get() < 0) write_error(path, "Failed to open for write", posix_error(errno));
  if (fstat(existing.get(), &entry) < 0)
    write_error(path, "Failed to inspect existing file", posix_error(errno));
  if (!S_ISREG(entry.st_mode))
    throw std::runtime_error("Refusing to replace a non-regular file: " + path.string());
  return existing;
}

void preserve_permissions(int original, int replacement, const fs::path& path) {
  struct stat before {};
  struct stat after {};
  if (fstat(original, &before) < 0 || fstat(replacement, &after) < 0)
    write_error(path, "Failed to inspect file permissions", posix_error(errno));
  if ((before.st_uid != after.st_uid || before.st_gid != after.st_gid) &&
      fchown(replacement, before.st_uid, before.st_gid) < 0)
    write_error(path, "Failed to preserve file ownership", posix_error(errno));

    // A sibling may inherit a different ACL from the parent. Match the
    // original ACL before enabling the original mode bits.
#if defined(__APPLE__)
  std::unique_ptr<void, decltype(&acl_free)> acl(
      acl_get_fd_np(original, ACL_TYPE_EXTENDED),
      acl_free
  );
  if (acl) {
    if (acl_set_fd_np(replacement, ACL_TYPE_EXTENDED, static_cast<acl_t>(acl.get())) < 0)
      write_error(path, "Failed to preserve file access list", posix_error(errno));
  } else if (errno == ENOENT) {
    if (acl_delete_fd_np(replacement, ACL_TYPE_EXTENDED) < 0 && errno != ENOENT && errno != ENOTSUP)
      write_error(path, "Failed to clear inherited file access list", posix_error(errno));
  } else if (errno != ENOTSUP) {
    write_error(path, "Failed to read existing file access list", posix_error(errno));
  }
#elif defined(__linux__)
  constexpr auto access_acl = "system.posix_acl_access";
  const auto size = fgetxattr(original, access_acl, nullptr, 0);
  if (size >= 0) {
    std::vector<char> acl(static_cast<std::size_t>(size));
    const auto length = fgetxattr(original, access_acl, acl.data(), acl.size());
    if (length < 0)
      write_error(path, "Failed to read existing file access list", posix_error(errno));
    if (length > size)
      write_error(
          path,
          "Existing file access list changed",
          std::make_error_code(std::errc::io_error)
      );
    if (fsetxattr(replacement, access_acl, acl.data(), static_cast<std::size_t>(length), 0) < 0)
      write_error(path, "Failed to preserve file access list", posix_error(errno));
  } else if (errno == ENODATA) {
    if (fremovexattr(replacement, access_acl) < 0 && errno != ENODATA && errno != ENOTSUP)
      write_error(path, "Failed to clear inherited file access list", posix_error(errno));
  } else if (errno != ENOTSUP) {
    write_error(path, "Failed to read existing file access list", posix_error(errno));
  }
#endif
  if (fchmod(replacement, before.st_mode & 0777) < 0)
    write_error(path, "Failed to preserve file permissions", posix_error(errno));
}

void write_and_replace(TemporaryFile& temporary, const fs::path& path, std::string_view bytes) {
  const auto existing = open_existing_file(path);
  FileDescriptor opened(open(
      temporary.path.c_str(),
      O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
      existing.get() >= 0 ? 0600 : 0666
  ));
  if (opened.get() < 0) write_error(path, "Failed to open for write", posix_error(errno));
  temporary.owned = true;

  while (!bytes.empty()) {
    const auto count = std::min<std::size_t>(bytes.size(), 1024 * 1024);
    const auto written = write(opened.get(), bytes.data(), count);
    if (written < 0 && errno == EINTR) continue;
    if (written <= 0)
      write_error(path, "Failed to write replacement file", posix_error(written < 0 ? errno : EIO));
    bytes.remove_prefix(static_cast<std::size_t>(written));
  }
  if (existing.get() >= 0) preserve_permissions(existing.get(), opened.get(), path);
  // Check writeback errors before replacing the only working-tree copy.
  int flushed;
  do {
    flushed = fsync(opened.get());
  } while (flushed < 0 && errno == EINTR);
  if (flushed < 0) write_error(path, "Failed to flush replacement file", posix_error(errno));
  if (close(opened.release()) < 0)
    write_error(path, "Failed to close replacement file", posix_error(errno));
  std::error_code error;
  fs::rename(temporary.path, path, error);
  if (error) write_error(path, "Failed to replace file", error);
}

#endif

} // namespace

void RealFs::write_file(const fs::path& path, const std::string& content) const {
  TemporaryFile temporary{path.parent_path() / (".holder-write-" + holder::identity::uuid_v4())};
  write_and_replace(temporary, path, content);
  temporary.owned = false;
}

} // namespace holder::core
