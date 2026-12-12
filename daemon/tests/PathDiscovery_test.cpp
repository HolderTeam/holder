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

  const auto root = fs::temp_directory_path();
  const fs::path model = "translation-models/fr-en";

  SECTION("an existing model is returned under the configured prefix") {
    fs::create_directories(root / model);
    CHECK(installed_data_path_in(root, model) == root / model);
  }

  SECTION("a missing model supplies no candidate") {
    CHECK_FALSE(installed_data_path_in(root, "missing-model"));
  }

  SECTION("an empty prefix never falls back to the working directory") {
    // Only holderd gets HOLDER_INSTALL_DATADIR. The test binary uses the empty default.
    CHECK_FALSE(holder::core::installed_data_path("."));
  }

  SECTION("an error probing the install prefix supplies no candidate") {
    // Exceed the native path limit without needing an offline drive or special permissions.
    const auto unavailable = root / std::string(32768, 'x');
    std::error_code error;
    REQUIRE_FALSE(fs::exists(unavailable / model, error));
    REQUIRE(error);
    CHECK_FALSE(installed_data_path_in(unavailable, model));
  }
}
