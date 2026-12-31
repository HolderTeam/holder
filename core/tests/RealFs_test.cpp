#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "platform/AtomicFileWrite.h"
#include "platform/Fs.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <memory>
#include <string>
#include <thread>

#ifdef _WIN32
#include <aclapi.h>
#include <sddl.h>
#include <windows.h>
#include <winefs.h>

#include <vector>
#elif defined(__APPLE__)
#include <cerrno>
#include <membership.h>
#include <sys/acl.h>
#include <unistd.h>
#endif

namespace {

std::filesystem::path make_temp_dir() {
  const auto base = std::filesystem::temp_directory_path();
  const auto suffix = std::to_string(
      static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count())
  );
  auto dir = base / ("holder_realfs_test_" + suffix);
  std::filesystem::create_directories(dir);
  return dir;
}

} // namespace

TEST_CASE("RealFs round-trip write/read/stat/rename/remove", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto dir = make_temp_dir();
  const auto nested = dir / "a" / "b";
  const auto file_path = nested / "note.txt";
  const auto renamed_path = nested / "renamed.txt";
  const std::string body = "hello\nworld";

  fs.create_directories(nested);
  fs.write_file(file_path, body);

  REQUIRE(fs.exists(file_path));
  REQUIRE(fs.read_file(file_path) == body);
  REQUIRE(fs.last_write_time_seconds(file_path) > 0);

  fs.rename(file_path, renamed_path);
  REQUIRE_FALSE(fs.exists(file_path));
  REQUIRE(fs.exists(renamed_path));

  fs.remove(renamed_path);
  REQUIRE_FALSE(fs.exists(renamed_path));
}

TEST_CASE("RealFs read_file throws for missing path", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto missing = make_temp_dir() / "missing.txt";
  REQUIRE_THROWS_WITH(
      fs.read_file(missing),
      Catch::Matchers::ContainsSubstring("Failed to open for read")
  );
}

TEST_CASE("RealFs write_file throws when parent dir is missing", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto path = make_temp_dir() / "nope" / "missing" / "file.txt";
  REQUIRE_THROWS_WITH(
      fs.write_file(path, "x"),
      Catch::Matchers::ContainsSubstring("Failed to open for write")
  );
}

TEST_CASE("RealFs replaces a file's contents without leaving a staging file", "[fs][realfs]") {
  namespace fs = std::filesystem;
  const holder::core::RealFs files;
  const auto dir = make_temp_dir();
  const auto path = dir / "note.txt";
  files.write_file(path, "a longer original file");
#ifndef _WIN32
  const auto mode = fs::perms::owner_read | fs::perms::owner_write;
  fs::permissions(path, mode);
#endif

  const std::string replacement("a\0b", 3);
  files.write_file(path, replacement);
  CHECK(files.read_file(path) == replacement);
  CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 1);
#ifndef _WIN32
  CHECK(fs::status(path).permissions() == mode);
#endif
}

#ifdef _WIN32
TEST_CASE("RealFs preserves the Windows mandatory integrity label and policy", "[fs][realfs]") {
  const holder::core::RealFs files;
  const auto path = make_temp_dir() / "labelled.txt";
  files.write_file(path, "original bytes");

  PSECURITY_DESCRIPTOR label_descriptor = nullptr;
  REQUIRE(ConvertStringSecurityDescriptorToSecurityDescriptorW(
      L"S:(ML;;NRNW;;;LW)",
      SDDL_REVISION_1,
      &label_descriptor,
      nullptr
  ));
  const std::unique_ptr<void, decltype(&LocalFree)> label(label_descriptor, LocalFree);
  BOOL present = FALSE;
  BOOL defaulted = FALSE;
  PACL acl = nullptr;
  REQUIRE(GetSecurityDescriptorSacl(label.get(), &present, &acl, &defaulted));
  REQUIRE(present);
  REQUIRE(acl != nullptr);
  REQUIRE(
      SetNamedSecurityInfoW(
          const_cast<wchar_t*>(path.c_str()),
          SE_FILE_OBJECT,
          LABEL_SECURITY_INFORMATION,
          nullptr,
          nullptr,
          nullptr,
          acl
      ) == ERROR_SUCCESS
  );

  files.write_file(path, "replacement bytes");
  CHECK(files.read_file(path) == "replacement bytes");

  PSECURITY_DESCRIPTOR replaced_descriptor = nullptr;
  REQUIRE(
      GetNamedSecurityInfoW(
          const_cast<wchar_t*>(path.c_str()),
          SE_FILE_OBJECT,
          LABEL_SECURITY_INFORMATION,
          nullptr,
          nullptr,
          nullptr,
          nullptr,
          &replaced_descriptor
      ) == ERROR_SUCCESS
  );
  const std::unique_ptr<void, decltype(&LocalFree)> replaced(replaced_descriptor, LocalFree);
  PACL replaced_acl = nullptr;
  REQUIRE(GetSecurityDescriptorSacl(replaced.get(), &present, &replaced_acl, &defaulted));
  REQUIRE(present);
  REQUIRE(replaced_acl != nullptr);
  REQUIRE(replaced_acl->AceCount == 1);
  void* ace = nullptr;
  REQUIRE(GetAce(replaced_acl, 0, &ace));
  const auto* integrity = static_cast<const SYSTEM_MANDATORY_LABEL_ACE*>(ace);
  REQUIRE(integrity->Header.AceType == SYSTEM_MANDATORY_LABEL_ACE_TYPE);
  CHECK(
      integrity->Mask == (SYSTEM_MANDATORY_LABEL_NO_READ_UP | SYSTEM_MANDATORY_LABEL_NO_WRITE_UP)
  );
  auto* sid = const_cast<DWORD*>(&integrity->SidStart);
  REQUIRE(IsValidSid(sid));
  REQUIRE(*GetSidSubAuthorityCount(sid) == 1);
  CHECK(*GetSidSubAuthority(sid, 0) == SECURITY_MANDATORY_LOW_RID);
}

TEST_CASE("RealFs preserves Windows file ownership and EFS recipients", "[fs][realfs]") {
  namespace fs = std::filesystem;
  const holder::core::RealFs files;
  const auto dir = make_temp_dir();
  const auto path = dir / "encrypted.txt";
  files.write_file(path, "original bytes");

  const auto owner_sid = [&] {
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    REQUIRE(
        GetNamedSecurityInfoW(
            const_cast<wchar_t*>(path.c_str()),
            SE_FILE_OBJECT,
            OWNER_SECURITY_INFORMATION,
            &owner,
            nullptr,
            nullptr,
            nullptr,
            &descriptor
        ) == ERROR_SUCCESS
    );
    const std::unique_ptr<void, decltype(&LocalFree)> security(descriptor, LocalFree);
    auto* bytes = static_cast<const BYTE*>(owner);
    return std::vector<BYTE>(bytes, bytes + GetLengthSid(owner));
  };

  const auto owner_before = owner_sid();
  files.write_file(path, "replacement bytes");
  CHECK(owner_sid() == owner_before);

  if (!EncryptFileW(path.c_str())) {
    WARN("EFS could not encrypt the test file, Windows error " << GetLastError());
    return;
  }

  const auto recipients = [&] {
    PENCRYPTION_CERTIFICATE_HASH_LIST list = nullptr;
    REQUIRE(QueryUsersOnEncryptedFile(path.c_str(), &list) == ERROR_SUCCESS);
    const std::
        unique_ptr<ENCRYPTION_CERTIFICATE_HASH_LIST, decltype(&FreeEncryptionCertificateHashList)>
            hashes(list, FreeEncryptionCertificateHashList);
    std::vector<std::vector<BYTE>> result;
    for (DWORD index = 0; index < list->nCert_Hash; ++index) {
      const auto* hash = list->pUsers[index]->pHash;
      result.emplace_back(hash->pbData, hash->pbData + hash->cbData);
    }
    std::ranges::sort(result);
    return result;
  };

  const auto recipients_before = recipients();
  REQUIRE_FALSE(recipients_before.empty());
  files.write_file(path, "new encrypted bytes");
  CHECK(files.read_file(path) == "new encrypted bytes");
  CHECK(owner_sid() == owner_before);
  CHECK(recipients() == recipients_before);
  CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 1);
}
#elif defined(__APPLE__)
TEST_CASE("macOS replacement staging blocks inherited access at creation", "[fs][realfs]") {
  namespace fs = std::filesystem;
  const holder::core::RealFs files;
  const auto dir = make_temp_dir();
  const auto original = dir / "existing.txt";
  const auto new_file = dir / "new.txt";
  const auto staged = dir / ".holder-write-test";
  files.write_file(original, "original bytes");
  fs::permissions(original, fs::perms::owner_read | fs::perms::owner_write);

  acl_t acl = acl_init(1);
  REQUIRE(acl != nullptr);
  acl_entry_t entry = nullptr;
  const int created = acl_create_entry(&acl, &entry);
  const std::unique_ptr<void, decltype(&acl_free)> directory_acl(acl, acl_free);
  REQUIRE(created == 0);
  uuid_t group{};
  REQUIRE(mbr_gid_to_uuid(getgid(), group) == 0);
  REQUIRE(acl_set_tag_type(entry, ACL_EXTENDED_ALLOW) == 0);
  REQUIRE(acl_set_qualifier(entry, group) == 0);
  acl_permset_t permissions = nullptr;
  REQUIRE(acl_get_permset(entry, &permissions) == 0);
  REQUIRE(acl_add_perm(permissions, ACL_READ_DATA) == 0);
  acl_flagset_t flags = nullptr;
  REQUIRE(acl_get_flagset_np(entry, &flags) == 0);
  REQUIRE(acl_add_flag_np(flags, ACL_ENTRY_FILE_INHERIT) == 0);
  REQUIRE(acl_set_file(dir.c_str(), ACL_TYPE_EXTENDED, acl) == 0);

  const auto has_acl_entry = [](const fs::path& path) {
    const std::unique_ptr<void, decltype(&acl_free)> file_acl(
        acl_get_file(path.c_str(), ACL_TYPE_EXTENDED),
        acl_free
    );
    if (!file_acl) {
      REQUIRE(errno == ENOENT);
      return false;
    }
    acl_entry_t first = nullptr;
    return acl_get_entry(static_cast<acl_t>(file_acl.get()), ACL_FIRST_ENTRY, &first) == 0;
  };
  REQUIRE_FALSE(has_acl_entry(original));
  files.write_file(new_file, "new bytes");
  REQUIRE(has_acl_entry(new_file));

  const int fd = holder::core::detail::open_private_replacement(staged);
  REQUIRE(close(fd) == 0);
  CHECK_FALSE(has_acl_entry(staged));
  CHECK(fs::status(staged).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
  REQUIRE(fs::remove(staged));

  files.write_file(original, "replacement bytes");
  CHECK(files.read_file(original) == "replacement bytes");
  CHECK_FALSE(has_acl_entry(original));
}
#endif

TEST_CASE("RealFs rename throws for missing source", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto dir = make_temp_dir();
  const auto from = dir / "from.txt";
  const auto to = dir / "to.txt";
  REQUIRE_THROWS_WITH(fs.rename(from, to), Catch::Matchers::ContainsSubstring("Failed to rename"));
}

TEST_CASE("RealFs remove throws for non-empty directory", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto dir = make_temp_dir();
  const auto non_empty_dir = dir / "non-empty";
  fs.create_directories(non_empty_dir);
  fs.write_file(non_empty_dir / "child.txt", "x");
  REQUIRE_THROWS_WITH(
      fs.remove(non_empty_dir),
      Catch::Matchers::ContainsSubstring("Failed to remove")
  );
}

TEST_CASE("RealFs last_write_time_seconds throws for missing path", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto missing = make_temp_dir() / "missing.txt";
  REQUIRE_THROWS_WITH(
      fs.last_write_time_seconds(missing),
      Catch::Matchers::ContainsSubstring("Failed to stat")
  );
}

TEST_CASE("RealFs create_directories throws when path traverses regular file", "[fs][realfs]") {
  holder::core::RealFs fs;
  const auto dir = make_temp_dir();
  const auto blocker = dir / "blocker";
  const auto child = blocker / "child";
  fs.write_file(blocker, "x");
  REQUIRE_THROWS_WITH(
      fs.create_directories(child),
      Catch::Matchers::ContainsSubstring("Failed to create dirs")
  );
}

TEST_CASE("Fs base pointer delete uses virtual destructor", "[fs][realfs]") {
  holder::core::Fs* fs = new holder::core::RealFs();
  delete fs;
}

TEST_CASE("Replacing a file keeps the old one unless the new one takes its place", "[fs]") {
  const auto dir = make_temp_dir();
  const holder::core::RealFs files;
  const auto path = dir / "settings.json";
  const auto next = dir / "settings.json.tmp";
  files.write_file(next, "new");

  SECTION("which it does") {
    files.write_file(path, "old");
    CHECK_FALSE(holder::core::replace_file(next, path));
    CHECK(files.read_file(path) == "new");
  }
  SECTION("also where there was none") {
    CHECK_FALSE(holder::core::replace_file(next, path));
    CHECK(files.read_file(path) == "new");
  }
  SECTION("but not over a folder") {
    std::filesystem::create_directory(path);
    CHECK(holder::core::replace_file(next, path));
    CHECK(std::filesystem::is_directory(path));
  }
#ifdef _WIN32
  SECTION("when another program has it open") {
    files.write_file(path, "old");
    // As most programs open a file, without letting others delete it.
    const HANDLE reader = ::CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    REQUIRE(reader != INVALID_HANDLE_VALUE);
    if (GENERATE(true, false)) {
      std::thread lets_go([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        ::CloseHandle(reader);
      });
      CHECK_FALSE(holder::core::replace_file(next, path));
      lets_go.join();
      CHECK(files.read_file(path) == "new");
    } else {
      CHECK(holder::core::replace_file(next, path));
      ::CloseHandle(reader);
      CHECK(files.read_file(path) == "old");
    }
  }
#endif
  CHECK_FALSE(std::filesystem::exists(next));
}

#ifdef _WIN32
TEST_CASE("Replacing a file keeps the old one while another program has the new one open", "[fs]") {
  const auto dir = make_temp_dir();
  const holder::core::RealFs files;
  const auto path = dir / "settings.json";
  const auto next = dir / "settings.json.tmp";
  files.write_file(path, "old");
  files.write_file(next, "new");
  const HANDLE reader = ::CreateFileW(
      next.c_str(),
      GENERIC_READ,
      FILE_SHARE_READ | FILE_SHARE_WRITE,
      nullptr,
      OPEN_EXISTING,
      FILE_ATTRIBUTE_NORMAL,
      nullptr
  );
  REQUIRE(reader != INVALID_HANDLE_VALUE);
  SECTION("and never lets go") {
    CHECK(holder::core::replace_file(next, path));
    ::CloseHandle(reader);
    REQUIRE(std::filesystem::exists(path));
    CHECK(files.read_file(path) == "old");
  }
  SECTION("until it lets go") {
    std::thread lets_go([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      ::CloseHandle(reader);
    });
    CHECK_FALSE(holder::core::replace_file(next, path));
    lets_go.join();
    REQUIRE(std::filesystem::exists(path));
    CHECK(files.read_file(path) == "new");
  }
}
#endif
