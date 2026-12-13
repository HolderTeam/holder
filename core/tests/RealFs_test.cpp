#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "platform/Fs.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <string>

#ifdef _WIN32
#include <aclapi.h>
#include <windows.h>
#include <winefs.h>

#include <memory>
#include <vector>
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
