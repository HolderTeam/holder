#include "api/support/PathDiscovery.h"
#include "platform/InstalledDataPath.h"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include <system_error>

TEST_CASE(
    "PathDiscovery content_type_for_extension covers image/text and fallback mappings",
    "[path_discovery]"
) {
  using holder::api::support::content_type_for_extension;

  REQUIRE(content_type_for_extension(".svg") == "image/svg+xml");
  REQUIRE(content_type_for_extension(".png") == "image/png");
  REQUIRE(content_type_for_extension(".ico") == "image/x-icon");
  REQUIRE(content_type_for_extension(".txt") == "text/plain; charset=utf-8");
  REQUIRE(content_type_for_extension(".bin") == "application/octet-stream");
}

TEST_CASE("Installed data discovery tolerates unavailable install paths", "[path_discovery]") {
  namespace fs = std::filesystem;
  using holder::core::installed_data_path_in;

  const auto make_prefix = [](const char* name) {
    const auto root = fs::temp_directory_path() / "holder_installed_data_path" / name;
    fs::create_directories(root);
    return root;
  };
  const fs::path model = "translation-models/fr-en";

  SECTION("an existing model is returned under the configured prefix") {
    const auto root = make_prefix("installed");
    fs::create_directories(root / model);
    CHECK(installed_data_path_in(root, model) == root / model);
  }

  SECTION("a missing model supplies no candidate") {
    CHECK_FALSE(installed_data_path_in(make_prefix("missing"), model));
  }

  SECTION("an empty prefix never falls back to the working directory") {
    CHECK_FALSE(installed_data_path_in("", "."));
    // Only holderd gets HOLDER_INSTALL_DATADIR. The test binary uses the empty default.
    CHECK_FALSE(holder::core::installed_data_path("."));
  }

  SECTION("an oversized install prefix supplies no candidate") {
    // Exceed the native path limit without needing an offline drive or special permissions.
    const auto unavailable = make_prefix("unavailable") / std::string(32768, 'x');
    std::error_code error;
    REQUIRE_FALSE(fs::exists(unavailable / model, error));
#ifndef _WIN32
    // On Windows this lookup can report an ordinary missing path. On POSIX,
    // ensure the fixture also exercises the non-throwing error path.
    REQUIRE(error);
#endif
    CHECK_FALSE(installed_data_path_in(unavailable, model));
  }
}
