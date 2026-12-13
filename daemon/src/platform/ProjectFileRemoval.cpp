#include "platform/ProjectFileRemoval.h"

#include <stdexcept>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <winternl.h>

#include <algorithm>
#include <bit>
#include <limits>
#include <vector>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace holder::platform {
namespace {

namespace fs = std::filesystem;

void require_relative_file(const fs::path& relative) {
  if (relative.empty() || relative.has_root_path())
    throw std::invalid_argument("Managed file path must be relative to the project.");
  for (const auto& part : relative) {
    const auto name = part.native();
    if (part.empty() || part == "." || part == ".." ||
        name.find(fs::path::value_type{}) != name.npos ||
        name.find(fs::path::value_type('\\')) != name.npos ||
        name.find(fs::path::value_type(':')) != name.npos)
      throw std::invalid_argument("Invalid managed file path component.");
  }
}

#ifdef _WIN32

struct HandleCloser {
  void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

// Keep other handles from changing or renaming opened directories while
// resolving children. The file itself is removed by its own verified handle.
constexpr DWORD directory_share = FILE_SHARE_READ;
constexpr DWORD file_share = FILE_SHARE_READ | FILE_SHARE_WRITE;
constexpr DWORD directory_access = FILE_READ_ATTRIBUTES | FILE_TRAVERSE | SYNCHRONIZE;

bool not_found(DWORD error) {
  return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

[[noreturn]] void windows_error(DWORD error, const char* operation) {
  throw std::system_error(static_cast<int>(error), std::system_category(), operation);
}

Handle open_root(const fs::path& root) {
  const auto handle = CreateFileW(
      root.c_str(),
      directory_access,
      directory_share,
      nullptr,
      OPEN_EXISTING,
      FILE_FLAG_BACKUP_SEMANTICS,
      nullptr
  );
  if (handle != INVALID_HANDLE_VALUE) return Handle(handle);
  const auto error = GetLastError();
  if (not_found(error)) return {};
  windows_error(error, "Open project root for managed file removal");
}

void require_type(HANDLE handle, bool directory, bool allow_root_alias = false) {
  FILE_ATTRIBUTE_TAG_INFO info{};
  if (!GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &info, sizeof(info)))
    windows_error(GetLastError(), "Check managed file type");
  if ((!allow_root_alias && (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) ||
      bool(info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory ||
      GetFileType(handle) != FILE_TYPE_DISK)
    throw std::runtime_error("Unexpected managed file type during removal.");
}

FILE_ID_INFO file_identity(HANDLE handle) {
  FILE_ID_INFO info{};
  if (!GetFileInformationByHandleEx(handle, FileIdInfo, &info, sizeof(info)))
    windows_error(GetLastError(), "Identify project directory");
  return info;
}

Handle open_child(HANDLE parent, const fs::path& part, ACCESS_MASK access, ULONG sharing) {
  // Each lookup uses a single name relative to an already-open directory.
  // FILE_OPEN_REPARSE_POINT allows inspecting that child without following it.
  constexpr ULONG open_reparse_point = 0x00200000;
  constexpr ULONG synchronous_nonalert = 0x00000020;
  static const auto library = GetModuleHandleW(L"ntdll.dll");
  static const auto open_file = library ? std::bit_cast<decltype(&NtOpenFile)>(
                                              GetProcAddress(library, "NtOpenFile")
                                          )
                                        : nullptr;
  using StatusToError = ULONG(WINAPI*)(NTSTATUS);
  static const auto status_to_error = library ? std::bit_cast<StatusToError>(
                                                    GetProcAddress(library, "RtlNtStatusToDosError")
                                                )
                                              : nullptr;
  if (!open_file || !status_to_error)
    throw std::runtime_error("Directory-relative file opening is unavailable.");

  auto name = part.native();
  if (name.size() > (std::numeric_limits<USHORT>::max)() / sizeof(wchar_t))
    throw std::invalid_argument("Managed file path component is too long.");
  const auto bytes = static_cast<USHORT>(name.size() * sizeof(wchar_t));
  UNICODE_STRING filename{bytes, bytes, name.data()};
  OBJECT_ATTRIBUTES attributes{};
  attributes.Length = sizeof(attributes);
  attributes.RootDirectory = parent;
  attributes.ObjectName = &filename;
  attributes.Attributes = OBJ_CASE_INSENSITIVE;
  IO_STATUS_BLOCK io{};
  HANDLE handle{};
  const auto status = open_file(
      &handle,
      access,
      &attributes,
      &io,
      sharing,
      open_reparse_point | synchronous_nonalert
  );
  if (status >= 0) return Handle(handle);
  const auto error = status_to_error(status);
  if (not_found(error)) return {};
  windows_error(error, "Open managed path component");
}

#else

class Directory {
 public:
  explicit Directory(int fd)
      : fd_(fd) {}
  ~Directory() {
    if (fd_ >= 0) close(fd_);
  }
  Directory(const Directory&) = delete;
  Directory& operator=(const Directory&) = delete;
  Directory(Directory&& other) noexcept
      : fd_(std::exchange(other.fd_, -1)) {}
  Directory& operator=(Directory&& other) noexcept {
    std::swap(fd_, other.fd_);
    return *this;
  }
  int get() const { return fd_; }

 private:
  int fd_;
};

[[noreturn]] void posix_error(int error, const char* operation) {
  throw std::system_error(error, std::generic_category(), operation);
}

bool regular_file(int parent, const fs::path& name) {
  struct stat status {};
  if (fstatat(parent, name.c_str(), &status, AT_SYMLINK_NOFOLLOW) < 0) {
    const auto error = errno;
    if (error == ENOENT) return false;
    posix_error(error, "Check managed file type");
  }
  if (!S_ISREG(status.st_mode))
    throw std::runtime_error("Managed path does not name a regular file.");
  return true;
}

struct stat directory_identity(int handle) {
  struct stat status {};
  if (fstat(handle, &status) < 0) posix_error(errno, "Identify opened project directory");
  return status;
}

#endif

} // namespace

struct ProjectFileRemoval::Native {
#ifdef _WIN32
  std::vector<Handle> directories;
  Handle file;
#else
  Directory root;
  Directory parent;
  fs::path name;
#endif
};

ProjectFileRemoval::ProjectFileRemoval(const fs::path& root, const fs::path& relative) {
  require_relative_file(relative);
  if (root.empty())
    throw std::invalid_argument("Project root is required for managed file removal.");
#ifdef _WIN32
  auto root_handle = open_root(root);
  if (!root_handle) return;
  require_type(root_handle.get(), true, true);
  auto pending = std::make_unique<Native>();
  pending->directories.push_back(std::move(root_handle));
  for (const auto& part : relative.parent_path()) {
    auto child =
        open_child(pending->directories.back().get(), part, directory_access, directory_share);
    if (!child) return;
    require_type(child.get(), true);
    pending->directories.push_back(std::move(child));
  }
  pending->file = open_child(
      pending->directories.back().get(),
      relative.filename(),
      DELETE | FILE_READ_ATTRIBUTES | SYNCHRONIZE,
      file_share
  );
  if (!pending->file) return;
  require_type(pending->file.get(), false);
  native_ = std::move(pending);
#else
  constexpr int directory_flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC;
  Directory opened_root(open(root.c_str(), directory_flags));
  if (opened_root.get() < 0) {
    const auto error = errno;
    if (error == ENOENT) return;
    posix_error(error, "Open project root for managed file removal");
  }
  Directory parent(-1);
  for (const auto& part : relative.parent_path()) {
    const int current = parent.get() >= 0 ? parent.get() : opened_root.get();
    Directory child(openat(current, part.c_str(), directory_flags | O_NOFOLLOW));
    if (child.get() < 0) {
      const auto error = errno;
      if (error == ENOENT) return;
      posix_error(error, "Open managed directory");
    }
    parent = std::move(child);
  }
  auto name = relative.filename();
  const int current = parent.get() >= 0 ? parent.get() : opened_root.get();
  if (regular_file(current, name))
    native_ = std::make_unique<Native>(
        Native{std::move(opened_root), std::move(parent), std::move(name)}
    );
#endif
}

ProjectFileRemoval::~ProjectFileRemoval() = default;

bool ProjectFileRemoval::found() const { return bool(native_); }

void ProjectFileRemoval::require_root(const fs::path& working_directory) const {
  if (!native_) throw std::logic_error("Managed file removal has no opened project root.");
#ifdef _WIN32
  const auto candidate = open_root(working_directory);
  if (candidate) {
    require_type(candidate.get(), true, true);
    const auto expected = file_identity(native_->directories.front().get());
    const auto actual = file_identity(candidate.get());
    if (expected.VolumeSerialNumber == actual.VolumeSerialNumber &&
        std::ranges::equal(expected.FileId.Identifier, actual.FileId.Identifier))
      return;
  }
#else
  const auto expected = directory_identity(native_->root.get());
  struct stat actual {};
  if (stat(working_directory.c_str(), &actual) == 0 && S_ISDIR(actual.st_mode) &&
      expected.st_dev == actual.st_dev && expected.st_ino == actual.st_ino)
    return;
#endif
  throw std::runtime_error("Git working directory does not match the opened project directory.");
}

bool ProjectFileRemoval::remove() {
  if (!native_) return false;
  auto prepared = std::move(native_);
#ifdef _WIN32
  FILE_DISPOSITION_INFO disposition{TRUE};
  if (!SetFileInformationByHandle(
          prepared->file.get(),
          FileDispositionInfo,
          &disposition,
          sizeof(disposition)
      ))
    windows_error(GetLastError(), "Remove opened managed file");
#else
  const int parent = prepared->parent.get() >= 0 ? prepared->parent.get() : prepared->root.get();
  if (!regular_file(parent, prepared->name)) return false;
  // The final name is resolved in the opened parent. unlinkat cannot
  // traverse a symlink at that name or remove a directory with these flags.
  if (unlinkat(parent, prepared->name.c_str(), 0) < 0) {
    const auto error = errno;
    if (error == ENOENT) return false;
    posix_error(error, "Remove managed file from opened directory");
  }
#endif
  return true;
}

} // namespace holder::platform
