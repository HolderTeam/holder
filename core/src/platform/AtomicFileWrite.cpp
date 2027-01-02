#include "platform/AtomicFileWrite.h"
#include "platform/Fs.h"

#include "identity/Uuid.h"
#include "platform/PathText.h"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#ifdef _WIN32
#include <aclapi.h>
#include <sddl.h>
#include <windows.h>
#include <winefs.h>

#include <cstddef>
#include <cstring>
#include <new>
#include <vector>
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
  PSID owner = nullptr;
  PACL dacl = nullptr;
  PACL integrity_label = nullptr;
  bool present = false;
  bool encrypted = false;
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
    throw std::runtime_error("Refusing to replace a non-regular file: " + path_to_utf8(path));

  ExistingFile existing;
  existing.present = true;
  existing.encrypted = (info.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED) != 0;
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
        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION | LABEL_SECURITY_INFORMATION,
        &existing.owner,
        nullptr,
        &existing.dacl,
        nullptr,
        &descriptor
    );
    if (error != ERROR_SUCCESS)
      write_error(path, "Failed to read existing file permissions", win_error(error));
    existing.security.reset(descriptor);
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    if (!GetSecurityDescriptorSacl(descriptor, &present, &existing.integrity_label, &defaulted))
      write_error(path, "Failed to read existing file integrity label", win_error(GetLastError()));
  }
  return existing;
}

void preserve_permissions(HANDLE staged, const ExistingFile& existing, const fs::path& path) {
  if (!existing.security) return;

  PSID owner = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  const auto read_error = GetSecurityInfo(
      staged,
      SE_FILE_OBJECT,
      OWNER_SECURITY_INFORMATION | LABEL_SECURITY_INFORMATION,
      &owner,
      nullptr,
      nullptr,
      nullptr,
      &descriptor
  );
  if (read_error != ERROR_SUCCESS)
    write_error(path, "Failed to read replacement file security", win_error(read_error));
  const std::unique_ptr<void, DescriptorDeleter> current(descriptor);
  BOOL present = FALSE;
  BOOL defaulted = FALSE;
  PACL current_label = nullptr;
  if (!GetSecurityDescriptorSacl(descriptor, &present, &current_label, &defaulted))
    write_error(path, "Failed to read replacement file integrity label", win_error(GetLastError()));

  PACL label = existing.integrity_label;
  ACL empty_label{};
  if ((!label || label->AceCount == 0) && current_label && current_label->AceCount != 0) {
    // The staging file inherited a label while the original used the implicit default.
    if (!InitializeAcl(&empty_label, sizeof(empty_label), ACL_REVISION))
      write_error(path, "Failed to prepare empty integrity label", win_error(GetLastError()));
    label = &empty_label;
  }

  SECURITY_DESCRIPTOR_CONTROL control{};
  DWORD revision = 0;
  if (!GetSecurityDescriptorControl(existing.security.get(), &control, &revision))
    write_error(path, "Failed to inspect existing file permissions", win_error(GetLastError()));
  SECURITY_INFORMATION information = DACL_SECURITY_INFORMATION;
  information |= (control & SE_DACL_PROTECTED) ? PROTECTED_DACL_SECURITY_INFORMATION
                                               : UNPROTECTED_DACL_SECURITY_INFORMATION;
  const bool change_owner = !EqualSid(owner, existing.owner);
  if (change_owner) information |= OWNER_SECURITY_INFORMATION;
  if (label && (label->AceCount != 0 || label == &empty_label))
    information |= LABEL_SECURITY_INFORMATION;
  const auto set_error = SetSecurityInfo(
      staged,
      SE_FILE_OBJECT,
      information,
      change_owner ? existing.owner : nullptr,
      nullptr,
      existing.dacl,
      label
  );
  if (set_error != ERROR_SUCCESS)
    write_error(path, "Failed to preserve existing file security", win_error(set_error));
}

void rename_file(HANDLE staged, const fs::path& path, bool replace_existing) {
  const auto name = fs::absolute(path).make_preferred().native();
  const auto name_bytes = static_cast<DWORD>(name.size() * sizeof(wchar_t));
  const auto buffer_size = static_cast<DWORD>(sizeof(FILE_RENAME_INFO) + name_bytes);
  std::vector<std::byte> buffer(buffer_size);
  auto* rename = new (buffer.data()) FILE_RENAME_INFO{};
  rename->ReplaceIfExists = replace_existing ? TRUE : FALSE;
  rename->FileNameLength = name_bytes;
  std::memcpy(rename->FileName, name.data(), name_bytes);
  if (!SetFileInformationByHandle(staged, FileRenameInfo, rename, buffer_size))
    write_error(path, "Failed to replace file", win_error(GetLastError()));
}

void write_and_replace(const fs::path& temporary, const fs::path& path, std::string_view bytes) {
  const auto existing = read_existing_file(path);
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  // Restrict access to staged bytes until the original permissions are installed.
  if (existing.security && !ConvertStringSecurityDescriptorToSecurityDescriptorW(
                               L"D:P(A;;FA;;;OW)",
                               SDDL_REVISION_1,
                               &descriptor,
                               nullptr
                           ))
    write_error(path, "Failed to prepare replacement file permissions", win_error(GetLastError()));
  const std::unique_ptr<void, DescriptorDeleter> staging_security(descriptor);
  SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
  auto* attributes = descriptor ? &security : nullptr;

  if (existing.encrypted) {
    // Copy the actual encryption metadata, including recipient and recovery keys,
    // before writing any bytes encrypted with those keys.
    const auto error = DuplicateEncryptionInfoFile(
        path.c_str(),
        temporary.c_str(),
        CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL,
        attributes
    );
    if (error != ERROR_SUCCESS)
      write_error(path, "Failed to preserve existing file encryption", win_error(error));
  }

  DWORD access = GENERIC_WRITE | DELETE | FILE_READ_ATTRIBUTES;
  if (existing.security) access |= READ_CONTROL | WRITE_DAC | WRITE_OWNER;
  const auto opened = CreateFileW(
      temporary.c_str(),
      access,
      0,
      attributes,
      existing.encrypted ? OPEN_EXISTING : CREATE_NEW,
      FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
      nullptr
  );
  if (opened == INVALID_HANDLE_VALUE) {
    const auto error = GetLastError();
    if (existing.encrypted && !DeleteFileW(temporary.c_str()))
      write_error(
          temporary,
          "Failed to clean up empty replacement file",
          win_error(GetLastError())
      );
    write_error(path, "Failed to open for write", win_error(error));
  }
  const Handle file(opened);

  try {
    if (existing.present) {
      FILE_BASIC_INFO info{};
      if (!GetFileInformationByHandleEx(file.get(), FileBasicInfo, &info, sizeof(info)))
        write_error(path, "Failed to inspect replacement file", win_error(GetLastError()));
      if (((info.FileAttributes & FILE_ATTRIBUTE_ENCRYPTED) != 0) != existing.encrypted)
        write_error(
            path,
            "Failed to preserve existing file encryption",
            win_error(ERROR_ACCESS_DENIED)
        );
    }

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
    preserve_permissions(file.get(), existing, path);
    rename_file(file.get(), path, existing.present);
  } catch (const std::exception& error) {
    // The original handle retains DELETE even when this file could not be
    // reopened for deletion under its final ACL.
    FILE_DISPOSITION_INFO disposition{TRUE};
    if (!SetFileInformationByHandle(
            file.get(),
            FileDispositionInfo,
            &disposition,
            sizeof(disposition)
        ))
      write_error(temporary, error.what(), win_error(GetLastError()));
    throw;
  }
}

#else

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
    throw std::runtime_error("Refusing to replace a non-regular file: " + path_to_utf8(path));
  // Confirm that the caller could write the existing inode before replacing it.
  FileDescriptor existing(open(path.c_str(), O_WRONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
  if (existing.get() < 0) write_error(path, "Failed to open for write", posix_error(errno));
  if (fstat(existing.get(), &entry) < 0)
    write_error(path, "Failed to inspect existing file", posix_error(errno));
  if (!S_ISREG(entry.st_mode))
    throw std::runtime_error("Refusing to replace a non-regular file: " + path_to_utf8(path));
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
    if (acl_set_fd_np(replacement, static_cast<acl_t>(acl.get()), ACL_TYPE_EXTENDED) < 0)
      write_error(path, "Failed to preserve file access list", posix_error(errno));
  } else if (errno == ENOENT) {
    const std::unique_ptr<void, decltype(&acl_free)> empty_acl(acl_init(0), acl_free);
    if (!empty_acl)
      write_error(path, "Failed to allocate empty file access list", posix_error(errno));
    if (acl_set_fd_np(replacement, static_cast<acl_t>(empty_acl.get()), ACL_TYPE_EXTENDED) < 0 &&
        errno != ENOTSUP)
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
  const auto open_staging_file = [&] {
#ifdef __APPLE__
    if (existing.get() >= 0) return detail::open_private_replacement(temporary.path);
#endif
    return open(
        temporary.path.c_str(),
        O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
        existing.get() >= 0 ? 0600 : 0666
    );
  };
  FileDescriptor opened(open_staging_file());
  if (opened.get() < 0) write_error(path, "Failed to open for write", posix_error(errno));
  temporary.owned = true;

#ifdef __APPLE__
  if (existing.get() >= 0) {
    // A remote filesystem may apply its own inheritance rules at creation.
    const std::unique_ptr<void, decltype(&acl_free)> acl(
        acl_get_fd_np(opened.get(), ACL_TYPE_EXTENDED),
        acl_free
    );
    if (acl) {
      acl_entry_t entry = nullptr;
      if (acl_get_entry(static_cast<acl_t>(acl.get()), ACL_FIRST_ENTRY, &entry) == 0)
        write_error(path, "Staging file inherited an ACL", posix_error(EACCES));
      if (errno != EINVAL)
        write_error(path, "Failed to inspect staging file ACL", posix_error(errno));
    } else if (errno != ENOENT && errno != ENOTSUP) {
      write_error(path, "Failed to inspect staging file ACL", posix_error(errno));
    }
  }
#endif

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

#ifdef __APPLE__
int detail::open_private_replacement(const fs::path& path) {
  const std::unique_ptr<std::remove_pointer_t<acl_t>, decltype(&acl_free)> acl(
      acl_init(0),
      acl_free
  );
  if (!acl) write_error(path, "Failed to allocate staging file ACL", posix_error(errno));
  acl_flagset_t flags = nullptr;
  // Set the ACL at creation so a reader cannot open the file under an inherited grant.
  if (acl_get_flagset_np(acl.get(), &flags) < 0 || acl_add_flag_np(flags, ACL_FLAG_NO_INHERIT) < 0)
    write_error(path, "Failed to disable staging file ACL inheritance", posix_error(errno));

  const std::unique_ptr<std::remove_pointer_t<filesec_t>, decltype(&filesec_free)> security(
      filesec_init(),
      filesec_free
  );
  if (!security) write_error(path, "Failed to allocate staging file security", posix_error(errno));
  const mode_t mode = 0600;
  const auto initial_acl = acl.get();
  if (filesec_set_property(security.get(), FILESEC_MODE, &mode) < 0 ||
      filesec_set_property(security.get(), FILESEC_ACL, &initial_acl) < 0)
    write_error(path, "Failed to prepare staging file security", posix_error(errno));

  const int fd = openx_np(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, security.get());
  if (fd < 0) write_error(path, "Failed to open for write", posix_error(errno));
  return fd;
}
#endif

void RealFs::write_file(const fs::path& path, const std::string& content) const {
  auto staging_path = path.parent_path() / (kStagingPrefix + holder::identity::uuid_v4());
#ifdef _WIN32
  write_and_replace(staging_path, path, content);
#else
  TemporaryFile temporary{std::move(staging_path)};
  write_and_replace(temporary, path, content);
  temporary.owned = false;
#endif
}

} // namespace holder::core
