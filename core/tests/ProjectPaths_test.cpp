#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "core_test_helpers.h"
#include "model/Project.h"
#include "project/ProjectPaths.h"

#include <filesystem>
#include <string>
#include <vector>

TEST_CASE("slugify converts names to URL-safe slugs", "[project_paths]") {
  using holder::core::slugify;

  REQUIRE(slugify("Hello World") == "hello-world");
  REQUIRE(slugify("  Hello   World  ") == "hello-world");
  REQUIRE(slugify("C++ Is Great!") == "c-is-great");
  REQUIRE(slugify("__My_Project__") == "__my_project__");
  REQUIRE(slugify("--Already--Slug--") == "already-slug");
  REQUIRE(slugify("???") == "project");
}

TEST_CASE("Long names have short folders of their own", "[project_paths]") {
  const std::string same(70, 'x');
  const auto slug = holder::core::slugify(same + " one");
  CHECK(slug == std::string(64, 'x'));
  CHECK(holder::core::slugify(same + " two") == slug);
  CHECK(holder::core::slugify(std::string(63, 'x') + " one") == std::string(63, 'x'));

  const auto root = holder::test::make_temp_dir();
  holder::model::Project first;
  first.root_path = holder::core::unique_project_root(root, slug, {});
  CHECK(holder::core::unique_project_root(root, slug, {first}) == first.root_path + "-2");
}

TEST_CASE("slugify skips non-ascii bytes", "[project_paths]") {
  using holder::core::slugify;

  REQUIRE(slugify("Cafe \xC3\xA9lan") == "cafe-lan");
  REQUIRE(slugify("\xF0\x9F\xA6\x8A") == "project");
}

TEST_CASE("unique_project_root avoids collisions", "[project_paths]") {
  namespace fs = std::filesystem;
  const auto base = fs::temp_directory_path() / "holder_core_unique_root_test";
  fs::create_directories(base);

  std::vector<holder::model::Project> existing;
  holder::model::Project p1;
  p1.root_path = (base / "demo").string();
  existing.push_back(p1);
  holder::model::Project p2;
  p2.root_path = (base / "demo-2").string();
  existing.push_back(p2);

  const auto unique = holder::core::unique_project_root(base, "demo", existing);
  REQUIRE(unique == (base / "demo-3").string());
}

TEST_CASE("unique_project_root skips existing filesystem paths", "[project_paths]") {
  namespace fs = std::filesystem;
  const auto base = fs::temp_directory_path() / "holder_core_unique_root_fs_test";
  fs::create_directories(base);

  const auto occupied = base / "demo";
  fs::create_directories(occupied);

  std::vector<holder::model::Project> existing;
  const auto unique = holder::core::unique_project_root(base, "demo", existing);
  REQUIRE(unique == (base / "demo-2").string());
}

TEST_CASE(
    "unique_project_root handles collisions with existing dirs and DB entries",
    "[project_paths]"
) {
  namespace fs = std::filesystem;
  const auto base = fs::temp_directory_path() / "holder_core_unique_root_collision_test";
  fs::create_directories(base);

  fs::create_directories(base / "demo");
  fs::create_directories(base / "demo-2");

  std::vector<holder::model::Project> existing;
  holder::model::Project p1;
  p1.root_path = (base / "demo-3").string();
  existing.push_back(p1);

  const auto unique = holder::core::unique_project_root(base, "demo", existing);
  REQUIRE(unique == (base / "demo-4").string());
}

TEST_CASE("unique_project_root throws after exhausting candidate attempts", "[project_paths]") {
  namespace fs = std::filesystem;
  const auto base = fs::temp_directory_path() / "holder_core_unique_root_exhaust_test";
  fs::create_directories(base);

  std::vector<holder::model::Project> existing;
  existing.reserve(1000);
  for (int attempt = 1; attempt <= 1000; ++attempt) {
    holder::model::Project p;
    std::string suffix;
    if (attempt > 1) {
      suffix = "-" + std::to_string(attempt);
    }
    p.root_path = (base / ("demo" + suffix)).string();
    existing.push_back(p);
  }

  bool threw = false;
  try {
    (void)holder::core::unique_project_root(base, "demo", existing);
  } catch (const std::runtime_error& e) {
    threw = true;
    REQUIRE(std::string(e.what()) == "Unable to generate unique project root path.");
  }
  REQUIRE(threw);
}
