#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "sync/RecordMerge.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

using holder::sync::merge_records;
using holder::sync::RecordClash;
using nlohmann::json;

TEST_CASE("Records changed in different fields keep both changes", "[sync][record-merge]") {
  const json base = {{"name", "Old"}, {"meta", {{"a", {"1"}}, {"b", {"1"}}}}, {"updated_at", 1}};
  auto local = base, remote = base;
  local["name"] = "Mine";
  local["meta"]["a"] = {"2"};
  local["updated_at"] = 9;
  local["made_by_a_newer_holder"] = true;
  remote["meta"].erase("b");
  remote["meta"]["c"] = {"3"};
  remote["updated_at"] = 5;
  std::vector<RecordClash> clashes;
  const json expected = {
      {"name", "Mine"},
      {"meta", {{"a", {"2"}}, {"c", {"3"}}}},
      {"updated_at", 9},
      {"made_by_a_newer_holder", true}
  };
  CHECK(merge_records(&base, local, remote, clashes) == expected);
  CHECK(clashes.empty());
  // The same result, whichever device pulls.
  CHECK(merge_records(&base, remote, local, clashes) == expected);
  CHECK(clashes.empty());
}

TEST_CASE("A field changed two ways keeps the remote's and reports ours", "[sync][record-merge]") {
  const json base = {{"name", "Old"}, {"meta", {{"creator", {"A"}}, {"page", {"1"}}}}};
  const json local = {
      {"name", std::string(201, 'x')},
      {"meta", {{"creator", {"B"}}, {"page", {"2"}}}}
  };
  const json remote = {{"name", "Theirs"}, {"meta", {{"creator", {"C"}}}}};
  std::vector<RecordClash> clashes;
  const json expected = {{"name", "Theirs"}, {"meta", {{"creator", {"C"}}, {"page", {"2"}}}}};
  CHECK(merge_records(&base, local, remote, clashes) == expected);
  REQUIRE(clashes.size() == 3);
  CHECK(clashes[0].field == "meta.creator");
  CHECK(clashes[0].dropped == "B");
  CHECK_FALSE(clashes[0].kept_local);
  // Removed there, edited here: the edit stays.
  CHECK(clashes[1].field == "meta.page");
  CHECK(clashes[1].kept_local);
  // Too long to show anyone.
  CHECK(clashes[2].field == "name");
  CHECK_FALSE(clashes[2].dropped);
}

TEST_CASE("Records with no common version are combined", "[sync][record-merge]") {
  std::vector<RecordClash> clashes;
  CHECK(
      merge_records(nullptr, {{"a", 1}, {"b", 1}}, {{"a", 1}, {"c", 2}}, clashes) ==
      json{{"a", 1}, {"b", 1}, {"c", 2}}
  );
  CHECK(clashes.empty());
}

TEST_CASE("Files and their copies are combined one by one", "[sync][record-merge]") {
  // Lists as vectors: compilers disagree on whether a json made from {one} is a list.
  const auto asset = [](const std::string& id, const std::string& hash, std::vector<json> placements
                     ) {
    return json{
        {"asset_id", id},
        {"plaintext_sha256", hash},
        {"byte_size", hash.size()},
        {"updated_at", 1},
        {"placements", std::move(placements)}
    };
  };
  const auto placement = [](const std::string& id, const std::string& key) {
    return json{{"placement_id", id}, {"object_key", key}};
  };
  const auto record = [](std::vector<json> assets) {
    return json{{"assets", std::move(assets)}};
  };
  const auto base = record({asset("a", "1", {placement("p", "k")}), asset("gone", "1", {})});
  std::vector<RecordClash> clashes;

  SECTION("each device adds something") {
    const auto local = record(
        {asset("a", "1", {placement("p", "k"), placement("here", "k")}),
         asset("gone", "1", {}),
         asset("mine", "1", {})}
    );
    const auto remote = record(
        {asset("theirs", "1", {}), asset("a", "1", {placement("there", "k"), placement("p", "k")})}
    );
    CHECK(
        merge_records(&base, local, remote, clashes) ==
        record(
            {asset("theirs", "1", {}),
             asset(
                 "a",
                 "1",
                 {placement("there", "k"), placement("p", "k"), placement("here", "k")}
             ),
             asset("mine", "1", {})}
        )
    );
    CHECK(clashes.empty());
  }
  SECTION("one device replaces the file and the other adds a copy") {
    const auto local = record({asset("a", "22", {placement("p", "k")})});
    const auto remote = record({asset("a", "1", {placement("p", "k"), placement("there", "k")})});
    CHECK(
        merge_records(&base, local, remote, clashes) ==
        record({asset("a", "22", {placement("p", "k"), placement("there", "k")})})
    );
    CHECK(clashes.empty());
  }
  SECTION("both replace the file, which is never made of two halves") {
    auto local = record({asset("a", "22", {placement("p", "k")})});
    auto remote = record({asset("a", "333", {placement("p", "k")})});
    CHECK(merge_records(&base, local, remote, clashes) == remote);
    REQUIRE(clashes.size() == 1);
    CHECK(clashes[0].field == "assets.a");
  }
  SECTION("a list whose items can't be told apart is one value") {
    auto local = record({asset("a", "22", {}), asset("a", "22", {})});
    auto remote = record({asset("a", "333", {})});
    CHECK(merge_records(&base, local, remote, clashes) == remote);
    REQUIRE(clashes.size() == 1);
    CHECK(clashes[0].field == "assets");
  }
}

TEST_CASE("A storage location's settings are taken together", "[sync][record-merge]") {
  const json base = {{"configuration", {{"endpoint", "one"}, {"bucket", "a"}}}, {"name", "S"}};
  auto local = base, remote = base;
  local["configuration"]["bucket"] = "b";
  local["name"] = "Mine";
  std::vector<RecordClash> clashes;
  CHECK(merge_records(&base, local, remote, clashes) == local);
  CHECK(clashes.empty());

  remote["configuration"]["endpoint"] = "two";
  const auto merged = merge_records(&base, local, remote, clashes);
  CHECK(merged.at("configuration") == remote.at("configuration"));
  CHECK(merged.at("name") == "Mine");
  REQUIRE(clashes.size() == 1);
  CHECK(clashes[0].field == "configuration");
}
