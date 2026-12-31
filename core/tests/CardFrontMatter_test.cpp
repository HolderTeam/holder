#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "card/CardFrontMatter.h"
#include "card/TagExtractor.h"

#include <yaml-cpp/yaml.h>

#include <string>

TEST_CASE(
    "AI credit follows the exact card text across checkouts and external edits",
    "[card_front_matter][ai-credit]"
) {
  using namespace holder::core;
  ParsedCardFile file;
  file.card.card_id = "abcd1234";
  file.card.project_id = "home";
  file.card.title = "Résumé";
  file.body = "First\nSecond\n";
  file.other_fields.push_back({"future", "future: keep\n"});
  CHECK_FALSE(written_by_ai(file));
  set_ai_credit(file, AiCredit::Written);
  const auto raw = render_card_file(file);
  REQUIRE(raw.find("ai_text_blob: ") != std::string::npos);
  CHECK(written_by_ai(parse_card_file(raw)));
  std::string windows;
  for (const auto c : raw) {
    if (c == '\n') windows += '\r';
    windows += c;
  }
  CHECK(written_by_ai(parse_card_file(windows)));
  auto edited = parse_card_file(raw + "Third\n");
  CHECK_FALSE(written_by_ai(edited));
  edited.body = file.body;
  edited.card.title += " revised";
  CHECK_FALSE(written_by_ai(edited));
  set_ai_credit(edited, AiCredit::Written);
  CHECK(written_by_ai(parse_card_file(render_card_file(edited))));
  set_ai_credit(edited, AiCredit::Edited);
  CHECK_FALSE(written_by_ai(edited));
  CHECK(ai_credit(parse_card_file(render_card_file(edited))) == AiCredit::Edited);
  set_ai_credit(edited, AiCredit::None);
  CHECK_FALSE(written_by_ai(edited));
  REQUIRE(edited.other_fields.size() == 1);
  CHECK(edited.other_fields.front().name == "future");
  edited.other_fields.push_back({"ai_text_blob", "ai_text_blob: [broken]\n"});
  CHECK_FALSE(written_by_ai(edited));
}

TEST_CASE("parse_card_file reads front matter and body", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: abcd1234\n"
                          "project_id: proj-1\n"
                          "title: Hello\n"
                          "created_at: 10\n"
                          "updated_at: 20\n"
                          "parent_card_id: null\n"
                          "sort_key: 1.5\n"
                          "rel_path: cards/ab/cd/abcd1234.md\n"
                          "deleted_at: null\n"
                          "links:\n"
                          "  - to: efgh5678\n"
                          "    target_project_id: proj-2\n"
                          "    to_type: card\n"
                          "    kind: ref\n"
                          "    created_at: 15\n"
                          "    label: \"See also\"\n"
                          "  - to: wxyz9999\n"
                          "    to_type: ai_message\n"
                          "    kind: parent\n"
                          "    created_at: 16\n"
                          "---\n"
                          "Body text\n";

  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.has_front_matter);
  REQUIRE(parsed.body == "Body text\n");
  REQUIRE(parsed.card.card_id == "abcd1234");
  REQUIRE(parsed.card.project_id == "proj-1");
  REQUIRE(parsed.card.title == "Hello");
  REQUIRE(parsed.card.created_at == 10);
  REQUIRE(parsed.card.updated_at == 20);
  REQUIRE_FALSE(parsed.card.parent_card_id.has_value());
  REQUIRE(parsed.card.sort_key == 1.5);
  REQUIRE(parsed.card.rel_path == "cards/ab/cd/abcd1234.md");
  REQUIRE_FALSE(parsed.card.deleted_at.has_value());
  REQUIRE(parsed.links.size() == 2);
  REQUIRE(parsed.links[0].from_card_id == "abcd1234");
  REQUIRE(parsed.links[0].to_card_id == "efgh5678");
  REQUIRE(parsed.links[0].target_project_id == "proj-2");
  REQUIRE(parsed.links[0].to_type == "card");
  REQUIRE(parsed.links[0].kind == "ref");
  REQUIRE(parsed.links[0].label.has_value());
  REQUIRE(parsed.links[0].label.value() == "See also");
  REQUIRE(parsed.links[1].to_card_id == "wxyz9999");
  REQUIRE(parsed.links[1].to_type == "ai_message");
  REQUIRE_FALSE(parsed.links[1].target_project_id.has_value());
  REQUIRE(parsed.links[1].kind == "parent");
}

TEST_CASE("parse_card_file falls back when no front matter", "[card_front_matter]") {
  const std::string raw = "Just a body\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE_FALSE(parsed.has_front_matter);
  REQUIRE(parsed.body == raw);
}

TEST_CASE("parse_card_file accepts CRLF front matter", "[card_front_matter]") {
  const std::string raw = "---\r\n"
                          "card_id: abcd1234\r\n"
                          "project_id: proj-1\r\n"
                          "title: Windows checkout\r\n"
                          "created_at: 10\r\n"
                          "updated_at: 20\r\n"
                          "sort_key: 1.5\r\n"
                          "rel_path: cards/ab/cd/abcd1234.md\r\n"
                          "---\r\n"
                          "Body text\r\n";

  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.has_front_matter);
  REQUIRE(parsed.card.card_id == "abcd1234");
  REQUIRE(parsed.card.title == "Windows checkout");
  REQUIRE(parsed.body == "Body text\r\n");
}

TEST_CASE("render_card_front_matter includes links", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "Hello";
  card.created_at = 10;
  card.updated_at = 20;
  card.sort_key = 1.5;
  card.rel_path = "cards/ab/cd/abcd1234.md";

  holder::model::CardLink link;
  link.project_id = "proj-1";
  link.from_card_id = "abcd1234";
  link.to_card_id = "efgh5678";
  link.target_project_id = "proj-2";
  link.to_type = "card";
  link.kind = "ref";
  link.created_at = 15;
  link.label = "See also";

  const auto front_matter = holder::core::render_card_front_matter(card, {link}, {}, {});
  REQUIRE(front_matter.find("links:") != std::string::npos);
  REQUIRE(front_matter.find("to: efgh5678") != std::string::npos);
  REQUIRE(front_matter.find("target_project_id: proj-2") != std::string::npos);
  REQUIRE(front_matter.find("to_type: card") != std::string::npos);
  REQUIRE(front_matter.find("kind: ref") != std::string::npos);
  REQUIRE(front_matter.find("label: See also") != std::string::npos);
}

TEST_CASE("render_card_front_matter writes deleted_at and null link label", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "Hello";
  card.created_at = 10;
  card.updated_at = 20;
  card.sort_key = 1.5;
  card.rel_path = "cards/ab/cd/abcd1234.md";
  card.deleted_at = 99;

  holder::model::CardLink link;
  link.project_id = "proj-1";
  link.from_card_id = "abcd1234";
  link.to_card_id = "efgh5678";
  link.to_type = "card";
  link.kind = "ref";
  link.created_at = 15;

  const auto front_matter = holder::core::render_card_front_matter(card, {link}, {}, {});
  REQUIRE(front_matter.find("deleted_at: 99") != std::string::npos);
  REQUIRE(front_matter.find("target_project_id:") == std::string::npos);
  REQUIRE(
      (front_matter.find("label: ~") != std::string::npos ||
       front_matter.find("label: null") != std::string::npos)
  );
}

TEST_CASE("parse_card_file reads milestones", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: abcd1234\n"
                          "project_id: proj-1\n"
                          "title: My Car\n"
                          "created_at: 10\n"
                          "updated_at: 20\n"
                          "sort_key: 1.5\n"
                          "rel_path: cards/ab/cd/abcd1234.md\n"
                          "milestones:\n"
                          "  - milestone_id: mile-1\n"
                          "    start_at: 100\n"
                          "    end_at: null\n"
                          "    all_day: true\n"
                          "    kind: Renewal\n"
                          "    description: Car insurance renewal\n"
                          "    created_at: 30\n"
                          "    updated_at: 30\n"
                          "  - milestone_id: mile-2\n"
                          "    start_at: 200\n"
                          "    end_at: 250\n"
                          "    all_day: false\n"
                          "    kind: null\n"
                          "    description: null\n"
                          "    created_at: 40\n"
                          "    updated_at: 40\n"
                          "---\n"
                          "Body text\n";

  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.has_front_matter);
  REQUIRE(parsed.milestones.size() == 2);

  const auto& first = parsed.milestones[0];
  REQUIRE(first.milestone_id == "mile-1");
  REQUIRE(first.project_id == "proj-1");
  REQUIRE(first.card_id == "abcd1234");
  REQUIRE(holder::model::milestone_epoch_for_role(first, "start") == 0);
  REQUIRE(holder::model::milestone_unique_date_for_role(first, "end") == nullptr);
  REQUIRE(holder::model::milestone_unique_date_for_role(first, "start")->date == "1970-01-01");
  REQUIRE(first.kind.has_value());
  REQUIRE(first.kind.value() == "Renewal");
  REQUIRE(first.description.has_value());
  REQUIRE(first.description.value() == "Car insurance renewal");
  REQUIRE(first.created_at == 30);
  REQUIRE(first.updated_at == 30);

  const auto& second = parsed.milestones[1];
  REQUIRE(second.milestone_id == "mile-2");
  REQUIRE(holder::model::milestone_epoch_for_role(second, "start") == 200);
  REQUIRE(holder::model::milestone_epoch_for_role(second, "end") == 250);
  REQUIRE(holder::model::milestone_unique_date_for_role(second, "start")->datetime.has_value());
  REQUIRE_FALSE(second.kind.has_value());
  REQUIRE_FALSE(second.description.has_value());
}

TEST_CASE("parse_card_file skips a milestone entry with no milestone_id", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: abcd1234\n"
                          "project_id: proj-1\n"
                          "title: My Car\n"
                          "created_at: 10\n"
                          "updated_at: 20\n"
                          "sort_key: 1.5\n"
                          "rel_path: cards/ab/cd/abcd1234.md\n"
                          "milestones:\n"
                          "  - start_at: 100\n"
                          "    all_day: true\n"
                          "---\n"
                          "Body text\n";

  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.milestones.empty());
}

TEST_CASE(
    "A card rewrite keeps unfamiliar milestone fields on the same ID",
    "[card_front_matter]"
) {
  auto parsed = holder::core::parse_card_file(R"(---
card_id: card
project_id: project
milestones:
  - milestone_id: first
    dates: []
    future:
      code: "001"
      label: "false"
      enabled: false
      values: &values [null, 1, "2026-11-20"]
      alias: *values
  - {milestone_id: second, start_at: 100, end_at: null, all_day: false, custom: keep}
---
Notes
)");
  REQUIRE(parsed.milestones.size() == 2);
  const auto extra = parsed.milestones.front().other_fields_yaml;
  REQUIRE_FALSE(extra.empty());
  std::swap(parsed.milestones[0], parsed.milestones[1]);
  parsed.milestones[1].description = "Edited";
  const auto text = holder::core::render_card_file(parsed);
  const auto again = holder::core::parse_card_file(text);
  REQUIRE(again.milestones.size() == 2);
  CHECK(again.milestones[0].milestone_id == "second");
  CHECK(again.milestones[0].other_fields_yaml == "custom: keep");
  CHECK(again.milestones[1].milestone_id == "first");
  CHECK(again.milestones[1].other_fields_yaml == extra);
  const auto fields = YAML::Load(extra)["future"];
  CHECK(fields["code"].Tag() == "tag:yaml.org,2002:str");
  CHECK(fields["code"].Scalar() == "001");
  CHECK(fields["label"].Tag() == "tag:yaml.org,2002:str");
  CHECK(fields["enabled"].Tag() == "?");
  CHECK(fields["values"][0].IsNull());
  CHECK(fields["values"][1].as<int>() == 1);
  CHECK(fields["values"][2].Tag() == "tag:yaml.org,2002:str");
  CHECK(fields["alias"][2].Scalar() == "2026-11-20");
  CHECK(text.find("start_at:") == std::string::npos);
  CHECK(text.find("end_at:") == std::string::npos);
  CHECK(text.find("all_day:") == std::string::npos);
}

TEST_CASE("Milestone outcomes are independent of date roles", "[card_front_matter]") {
  const std::string card = R"(---
card_id: card
project_id: project
milestones:
  - milestone_id: first
    dates: [{role: resolved, date: "2026-02-01"}]
)";
  const std::string end = "---\nNotes\n";
  auto parsed = holder::core::parse_card_file(card + end);
  REQUIRE(parsed.milestones.size() == 1);
  auto& milestone = parsed.milestones.front();
  CHECK(milestone.outcome == "outstanding");
  CHECK(holder::core::render_card_file(parsed).find("outcome:") == std::string::npos);
  for (const auto* outcome : {"completed", "cancelled", "skipped"}) {
    milestone.outcome = outcome;
    const auto again = holder::core::parse_card_file(holder::core::render_card_file(parsed));
    REQUIRE(again.milestones.size() == 1);
    CHECK(again.milestones[0].outcome == outcome);
    CHECK(again.milestones[0].dates == milestone.dates);
    CHECK(again.milestones[0].other_fields_yaml.empty());
  }
  milestone.outcome = "finished";
  CHECK_THROWS(holder::core::render_card_file(parsed));
}

TEST_CASE("What a newer version says about a milestone is kept", "[card_front_matter]") {
  const std::string alice = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaaa";
  const std::string bob = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbbb";
  const std::string value = GENERATE("delegated", "null", "[later]", "{state: later}", "\"001\"");
  const auto parsed = holder::core::parse_card_file(
      "---\ncard_id: card\nproject_id: project\ntitle: Meeting\ntags: [work]\nmilestones:\n"
      "  - milestone_id: first\n    outcome: " +
      value + "\n    people:\n      - {identity_id: " + alice +
      ", role: helper, share: half}\n      - {identity_id: " + bob +
      ", role: responsible}\n    dates: []\n    future: yes\n"
      "  - {milestone_id: second, outcome: completed, dates: []}\n---\nNotes\n"
  );
  CHECK(parsed.card.title == "Meeting");
  CHECK(parsed.body == "Notes\n");
  REQUIRE(parsed.milestones.size() == 2);
  CHECK(parsed.milestones[1].outcome == "completed");
  auto milestone = parsed.milestones.front();
  CHECK(milestone.outcome == "outstanding");
  CHECK(milestone.people == std::vector<holder::model::MilestonePerson>{{bob, "responsible"}});

  const auto saved = [&](const holder::model::Milestone& changed) {
    auto file = parsed;
    file.milestones[0] = changed;
    return holder::core::parse_card_file(holder::core::render_card_file(file)).milestones.at(0);
  };
  const auto fields = [](const holder::model::Milestone& from) {
    return YAML::Load(from.other_fields_yaml);
  };
  // The same however often it is saved, or two devices would seem to have changed it.
  milestone.description = "Edited";
  const auto once = saved(milestone);
  CHECK(once.description == "Edited");
  CHECK(once.outcome == "outstanding");
  CHECK(once.people == milestone.people);
  CHECK(once.other_fields_yaml == milestone.other_fields_yaml);
  CHECK(saved(once).other_fields_yaml == once.other_fields_yaml);
  CHECK(YAML::Dump(fields(once)["outcome"]) == YAML::Dump(fields(milestone)["outcome"]));
  CHECK(fields(once)["people"][0]["role"].Scalar() == "helper");
  CHECK(fields(once)["people"][0]["share"].Scalar() == "half");
  CHECK(fields(once)["future"].Scalar() == "yes");

  // Closing it here replaces only the outcome, and removing its people only those shown here.
  milestone.outcome = "completed";
  milestone.people.clear();
  const auto closed = saved(milestone);
  CHECK(closed.outcome == "completed");
  CHECK(closed.people.empty());
  CHECK_FALSE(fields(closed)["outcome"]);
  CHECK(fields(closed)["people"][0]["identity_id"].Scalar() == alice);
}

TEST_CASE("render_card_front_matter includes milestones", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "My Car";
  card.created_at = 10;
  card.updated_at = 20;
  card.sort_key = 1.5;
  card.rel_path = "cards/ab/cd/abcd1234.md";

  holder::model::Milestone milestone;
  milestone.milestone_id = "mile-1";
  milestone.project_id = "proj-1";
  milestone.card_id = "abcd1234";
  milestone.dates = {
      holder::model::milestone_date_from_legacy("start", 100, false),
      holder::model::milestone_date_from_legacy("end", 150, false)
  };
  milestone.kind = "Service";
  milestone.description = "Annual service at garage";
  milestone.created_at = 30;
  milestone.updated_at = 30;

  const auto front_matter = holder::core::render_card_front_matter(card, {}, {milestone}, {});
  REQUIRE(front_matter.find("milestones:") != std::string::npos);
  REQUIRE(front_matter.find("milestone_id: mile-1") != std::string::npos);
  REQUIRE(front_matter.find("role: start") != std::string::npos);
  REQUIRE(front_matter.find("datetime: 1970-01-01T00:01:40Z") != std::string::npos);
  REQUIRE(front_matter.find("role: end") != std::string::npos);
  REQUIRE(front_matter.find("kind: Service") != std::string::npos);
  REQUIRE(front_matter.find("description: Annual service at garage") != std::string::npos);
}

TEST_CASE(
    "render_card_front_matter writes absent end date and null text fields",
    "[card_front_matter]"
) {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "My Car";
  card.created_at = 10;
  card.updated_at = 20;
  card.sort_key = 1.5;
  card.rel_path = "cards/ab/cd/abcd1234.md";

  holder::model::Milestone milestone;
  milestone.milestone_id = "mile-1";
  milestone.project_id = "proj-1";
  milestone.card_id = "abcd1234";
  milestone.dates = {holder::model::milestone_date_from_legacy("start", 100, true)};
  milestone.created_at = 30;
  milestone.updated_at = 30;

  const auto front_matter = holder::core::render_card_front_matter(card, {}, {milestone}, {});
  const auto has_null = [&](const std::string& key) {
    return front_matter.find(key + ": ~") != std::string::npos ||
           front_matter.find(key + ": null") != std::string::npos;
  };
  REQUIRE(front_matter.find("role: end") == std::string::npos);
  REQUIRE(has_null("kind"));
  REQUIRE(has_null("description"));
}

TEST_CASE("milestones round-trip through render and parse", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "My Car";
  card.created_at = 10;
  card.updated_at = 20;
  card.sort_key = 1.5;
  card.rel_path = "cards/ab/cd/abcd1234.md";

  holder::model::Milestone milestone;
  milestone.milestone_id = "mile-1";
  milestone.project_id = "proj-1";
  milestone.card_id = "abcd1234";
  milestone.dates = {
      holder::model::milestone_date_from_legacy("start", 100, false),
      holder::model::milestone_date_from_legacy("end", 150, false)
  };
  milestone.kind = "Service";
  milestone.description = "Annual service at garage";
  milestone.created_at = 30;
  milestone.updated_at = 30;

  const auto front_matter = holder::core::render_card_front_matter(card, {}, {milestone}, {});
  const auto parsed = holder::core::parse_card_file(front_matter + "Body\n");

  REQUIRE(parsed.milestones.size() == 1);
  const auto& round_tripped = parsed.milestones[0];
  REQUIRE(round_tripped.milestone_id == milestone.milestone_id);
  REQUIRE(round_tripped.dates == milestone.dates);
  REQUIRE(round_tripped.kind == milestone.kind);
  REQUIRE(round_tripped.description == milestone.description);
  REQUIRE(round_tripped.created_at == milestone.created_at);
  REQUIRE(round_tripped.updated_at == milestone.updated_at);
}

TEST_CASE(
    "labelled calendar dates, datetimes, and undated milestones round-trip",
    "[card_front_matter]"
) {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.project_id = "proj-1";
  card.title = "Plan";
  card.rel_path = "cards/ab/cd/abcd1234.md";
  holder::model::Milestone planned;
  planned.milestone_id = "planned";
  planned.project_id = card.project_id;
  planned.card_id = card.card_id;
  planned.dates = {
      {"start", std::string("2026-10-16"), std::nullopt},
      {"resolved", std::nullopt, std::string("2026-10-17T09:30:00+01:00")}
  };
  holder::model::Milestone undated = planned;
  undated.milestone_id = "undated";
  undated.dates.clear();

  const auto raw = holder::core::render_card_front_matter(card, {}, {planned, undated}, {}) +
                   "Body\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.milestones.size() == 2);
  CHECK(parsed.milestones[0].dates == planned.dates);
  CHECK(parsed.milestones[1].dates.empty());
  CHECK(raw.find("date: 2026-10-16") != std::string::npos);
  CHECK(raw.find("datetime: 2026-10-17T09:30:00+01:00") != std::string::npos);
  CHECK(raw.find("start_at:") == std::string::npos);
}

TEST_CASE("parse_card_file falls back when front matter is unterminated", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: abcd1234\n"
                          "project_id: proj-1\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE_FALSE(parsed.has_front_matter);
  REQUIRE(parsed.body == raw);
}

TEST_CASE("parse_card_file falls back when yaml root is not a map", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "- list-item\n"
                          "---\n"
                          "Body\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE_FALSE(parsed.has_front_matter);
  REQUIRE(parsed.body == raw);
}

TEST_CASE("parse_card_file reads deleted_at when present", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: abcd1234\n"
                          "project_id: proj-1\n"
                          "title: Hello\n"
                          "created_at: 10\n"
                          "updated_at: 20\n"
                          "parent_card_id: null\n"
                          "sort_key: 1.5\n"
                          "rel_path: cards/ab/cd/abcd1234.md\n"
                          "deleted_at: 123\n"
                          "---\n"
                          "Body text\n";

  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.has_front_matter);
  REQUIRE(parsed.card.deleted_at.has_value());
  REQUIRE(parsed.card.deleted_at.value() == 123);
}

TEST_CASE("parse_card_file falls back on yaml parse exception", "[card_front_matter]") {
  const std::string raw = "---\n"
                          "card_id: [\n"
                          "---\n"
                          "Body text\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE_FALSE(parsed.has_front_matter);
  REQUIRE(parsed.body == raw);
}

TEST_CASE(
    "Invalid milestone fields do not leave partially parsed card metadata",
    "[card_front_matter][malformed-dates]"
) {
  std::string invalid;
  SECTION("dates is a map") { invalid = "    dates: {role: due, date: 2026-11-02}\n"; }
  SECTION("date entry is a scalar") { invalid = "    dates: [not-a-date-map]\n"; }
  SECTION("people is a map") { invalid = "    people: {role: participant}\n"; }
  SECTION("person has no identity") { invalid = "    people: [{role: participant}]\n"; }
  SECTION("a name in place of a person ID") {
    invalid = "    people: [{identity_id: Alice, role: responsible}]\n";
  }
  const std::string raw =
      "---\ncard_id: abcd1234\nproject_id: proj-1\ntitle: Must not be partially accepted\n"
      "links:\n  - to: other-card\n    to_type: card\n"
      "milestones:\n  - milestone_id: valid-first\n    dates: []\n"
      "  - milestone_id: invalid-second\n" +
      invalid + "---\nOriginal body\n";
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE_FALSE(parsed.has_front_matter);
  REQUIRE(parsed.card.card_id.empty());
  REQUIRE(parsed.card.title.empty());
  REQUIRE(parsed.links.empty());
  REQUIRE(parsed.milestones.empty());
  REQUIRE(parsed.body == raw);
}

TEST_CASE("Front matter is read as other editors may leave it", "[card_front_matter]") {
  for (const std::string raw :
       {"\xEF\xBB\xBF---\ncard_id: c1\n---\nBody\n",
        "--- \t\ncard_id: c1\n---  \nBody\n",
        "---\r\ncard_id: c1\r\n---\nBody\n",
        "---\n\ncard_id: c1\n---\nBody\n"}) {
    INFO(raw);
    const auto parsed = holder::core::parse_card_file(raw);
    CHECK(parsed.has_front_matter);
    CHECK_FALSE(parsed.unreadable_front_matter);
    CHECK(parsed.card.card_id == "c1");
    CHECK(parsed.body == "Body\n");
  }
  const auto no_body = holder::core::parse_card_file("---\ncard_id: c1\n---");
  CHECK(no_body.has_front_matter);
  CHECK(no_body.body.empty());
}

TEST_CASE("Any finite sort_key can be read back", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "c1";
  card.project_id = "p1";
  card.title = "Card";
  // The second is the largest that libc++'s streams can't read, the third the smallest there is.
  card.sort_key = GENERATE(
      2.2250738585072014e-308,
      2.2250738585072009e-308,
      4.9406564584124654e-324,
      1.7976931348623157e308,
      0.1
  );
  if (GENERATE(false, true)) card.sort_key = -card.sort_key;
  CAPTURE(card.sort_key);
  const auto parsed = holder::core::parse_card_file(
      holder::core::render_card_front_matter(card, {}, {}, {}) + "Body"
  );
  REQUIRE(parsed.has_front_matter);
  CHECK(parsed.card.sort_key == card.sort_key);
}

TEST_CASE(
    "A sort_key that isn't a number makes the front matter unreadable",
    "[card_front_matter]"
) {
  const std::string value = GENERATE("first", "1e999", "[1.5]", "\"\"");
  CAPTURE(value);
  const auto parsed =
      holder::core::parse_card_file("---\ncard_id: c1\nsort_key: " + value + "\n---\nBody", "c1");
  CHECK(parsed.unreadable_front_matter);
}

TEST_CASE("A leading Markdown divider is not front matter", "[card_front_matter]") {
  for (const std::string raw :
       {"---",
        "---\n",
        "---\n\n# Notes\n",
        "---\r\n\r\n# Notes\r\n",
        "---\n\n# Notes\n\n---\n\nMore",
        "---\n\nNote: [\n\n---\n",
        "---\n\n# Notes\n\n---\ncard_id: c1\n",
        "---\n\n# Notes\n\n```yaml\ncard_id: example\n```\n",
        "---\n\n# Notes\n\nReference: c1\n",
        "---\n\n# Notes\n\nSee [this card](holder://card/c1) or c1.\n",
        "---\n\n\n",
        "\n---\ncard_id: c1\n---\n",
        "----\ncard_id: c1\n---\n"}) {
    INFO(raw);
    const auto parsed = holder::core::parse_card_file(raw, "c1");
    CHECK_FALSE(parsed.has_front_matter);
    CHECK_FALSE(parsed.unreadable_front_matter);
    CHECK(parsed.body == raw);
  }
  for (const std::string raw :
       {"---\n\ncard_id: c1\ntags: [soil\n---\nBody",
        "---\n\n\ncard_id: c1\ntags: [soil\n---\nBody",
        "---\n\n\"card_id\": c1\ntags: [soil\n---\nBody",
        "---\n\ncard_id : c1\ntags: [soil\n---\nBody",
        "---\n\ncard_id c1\ntitle: No colon\n---\nBody",
        "---\n\n{card_id: 'c1', tags: [soil\n---\nBody",
        "---\n\ntitle: No ID\nrel_path: cards/c1.md\ntags: [soil\n---\nBody",
        "---\n\ntitle: Card\n\ncard_id: c1\ntags: [soil\n---\nBody",
        "---\n\n\"card_id\": c1\nupdated_at: soon\n---\nBody",
        "---\n\ncard_id : c1\nupdated_at: soon\n---\nBody",
        "---\n\ncard_id: c1\nmilestones:\n  - {milestone_id: m1, dates: [{role: due, date: x}]}\n---\n",
        "---\r\n\r\ntitle: Cut off\r\ncard_id: c1\r\n",
        "---\ntitle: [\n---\nBody",
        "---\ntitle: Cut off\n",
        "\xEF\xBB\xBF---\ntitle: [\n---\n"}) {
    INFO(raw);
    const auto parsed = holder::core::parse_card_file(raw, "c1");
    CHECK_FALSE(parsed.has_front_matter);
    CHECK(parsed.unreadable_front_matter);
    CHECK(parsed.body == raw);
  }
}

TEST_CASE("Card front matter keeps tags", "[frontmatter]") {
  using Tags = std::vector<std::string>;
  holder::model::Card card;
  card.card_id = "card";
  card.title = "Title";
  // Words YAML gives a meaning of their own come back as tags too.
  const Tags tags{"garden/roses", "worms", "null", "true", "no", "nobody"};
  const auto rendered = holder::core::render_card_front_matter(card, {}, {}, tags);
  CHECK(
      rendered.find("tags: [garden/roses, worms, \"null\", \"true\", \"no\", nobody]") !=
      std::string::npos
  );
  const auto parsed = holder::core::parse_card_file(rendered + "Body #written");
  CHECK(parsed.tags == tags);
  CHECK(parsed.body == "Body #written");
  CHECK(
      holder::core::card_tags(std::nullopt, {"worms"}, "Body #written #Worms") ==
      Tags{"worms", "written"}
  );

  // Tags typed by hand are tidied, and what is not a tag is left out without losing the card.
  const auto by_hand = holder::core::parse_card_file(
      "---\ncard_id: card\ntitle: Title\ntags: [Worms, worms, two words, 12, {a: b}, soil]\n---\nBody"
  );
  CHECK(by_hand.has_front_matter);
  CHECK(by_hand.tags == Tags{"worms", "soil"});
  const auto not_a_list = holder::core::parse_card_file("---\ncard_id: card\ntags: worms\n---\nBody"
  );
  CHECK(not_a_list.has_front_matter);
  CHECK(not_a_list.tags.empty());
}

TEST_CASE("Card front matter keeps every character", "[frontmatter]") {
  // Noncharacters, which yaml-cpp replaces when it quotes a value, beside what else needs quoting.
  for (const std::string text :
       {">\xEF\xBF\xBE", // U+FFFE
        "\xEF\xBF\xBF: \"a\" \\ b\n\xC3\xA9", // U+FFFF
        "'\xEF\xB7\x90\xEF\xB7\xAF", // U+FDD0 and U+FDEF
        "# \xF4\x8F\xBF\xBF", // U+10FFFF
        "> \xF0\x9F\x98\x80 \xEF\xBF\xBD"}) { // An emoji and U+FFFD itself
    INFO(text);
    holder::model::Card card;
    card.card_id = "card";
    card.title = text;
    holder::model::CardLink link;
    link.to_card_id = "other";
    link.kind = text;
    link.label = text;
    holder::model::Milestone milestone;
    milestone.milestone_id = "milestone";
    milestone.kind = text;
    milestone.description = text;
    const auto parsed = holder::core::parse_card_file(
        holder::core::render_card_front_matter(card, {link}, {milestone}, {}) + "Body"
    );
    REQUIRE(parsed.has_front_matter);
    CHECK(parsed.card.title == text);
    REQUIRE(parsed.links.size() == 1);
    CHECK(parsed.links[0].kind == text);
    CHECK(parsed.links[0].label == text);
    REQUIRE(parsed.milestones.size() == 1);
    CHECK(parsed.milestones[0].kind == text);
    CHECK(parsed.milestones[0].description == text);
  }
}

TEST_CASE("Fields this version doesn't know are kept as they are written", "[card_front_matter]") {
  const std::string known = "card_id: abcd1234\nproject_id: proj-1\n";
  const std::string text = GENERATE(
      "type: ai\n",
      "code: \"0123\" # Text, not a number\n",
      "\"quoted name\": yes\n",
      "prompt: |\n  Why?\n\n  title: not a field\n",
      "run:\n  model: gpt\n  steps: [1, 2]\n",
      "steps:\n- one\n- two\n",
      "base: &a {x: 1}\n",
      "empty:\n",
      "windows: line\r\n",
      "# How I felt\n# that day\nmood: calm\n",
      "caf\u00e9: \u00e9t\u00e9\n"
  );
  const bool first = GENERATE(true, false);
  INFO(text);
  const auto parsed = holder::core::parse_card_file(
      "---\n" + (first ? text + known : known + text) + "title: Hello\n---\nBody"
  );
  REQUIRE(parsed.has_front_matter);
  CHECK(parsed.card.title == "Hello");
  REQUIRE(parsed.other_fields.size() == 1);
  CHECK(parsed.other_fields[0].text == text);

  const auto written = holder::core::render_card_file(parsed);
  const auto again = holder::core::parse_card_file(written);
  REQUIRE(again.has_front_matter);
  CHECK(again.card.card_id == "abcd1234");
  CHECK(again.card.title == "Hello");
  CHECK(again.body == "Body");
  CHECK(again.other_fields == parsed.other_fields);
  CHECK(holder::core::render_card_file(again) == written);
}

TEST_CASE("Several unknown fields keep their order", "[card_front_matter]") {
  const auto parsed = holder::core::parse_card_file(
      "---\nb: 1\ncard_id: abcd1234\na: 2\nc: 3\n---\n"
  );
  REQUIRE(parsed.other_fields.size() == 3);
  CHECK(parsed.other_fields[0].name == "b");
  CHECK(parsed.other_fields[1].name == "a");
  CHECK(parsed.other_fields[2].text == "c: 3\n");
}

TEST_CASE("Comments among unknown fields are kept once", "[card_front_matter]") {
  const std::string fields = "a: 1\n# Between\nb: 2\n# After\n";
  const auto parsed = holder::core::parse_card_file(
      "---\n# Top\ncard_id: abcd1234\n" + fields + "title: Hello\n# Last\nc: 3\n---\n"
  );
  REQUIRE(parsed.other_fields.size() == 3);
  CHECK(parsed.other_fields[0].text == "a: 1\n");
  CHECK(parsed.other_fields[0].text + parsed.other_fields[1].text == fields);
  CHECK(parsed.other_fields[2].text == "# Last\nc: 3\n");
}

TEST_CASE("A line of quoted text that looks like a comment stays in it", "[card_front_matter]") {
  const auto parsed = holder::core::parse_card_file(
      "---\ncard_id: abcd1234\na: \"one\n# two\"\nb: 2\n---\n"
  );
  REQUIRE(parsed.other_fields.size() == 2);
  CHECK(parsed.other_fields[0].text == "a: \"one\n# two\"\n");
  CHECK(parsed.other_fields[1].text == "b: 2\n");
}

TEST_CASE("An unknown field that can't stand alone never spoils the file", "[card_front_matter]") {
  // An alias to another field, a field on a shared line, an odd key, and the end of the YAML.
  const std::string yaml = GENERATE(
      "card_id: &id abcd1234\ncopy: *id\nnote: kept\n",
      "{card_id: abcd1234, type: ai}\n",
      "card_id: abcd1234\n? [a, b]\n: odd\nnote: kept\n",
      "card_id: abcd1234\n? odd\n: value\nnote: kept\n",
      "card_id: abcd1234\nnote: kept\n...\nleft over\n"
  );
  INFO(yaml);
  auto parsed = holder::core::parse_card_file("---\n" + yaml + "---\nBody");
  REQUIRE(parsed.has_front_matter);
  if (yaml.find("note") != std::string::npos) {
    REQUIRE(parsed.other_fields.size() == 1);
    CHECK(parsed.other_fields[0].text == "note: kept\n");
  } else {
    CHECK(parsed.other_fields.empty());
  }
  parsed.other_fields.push_back({"last", "last: 1\n"});
  const auto again = holder::core::parse_card_file(holder::core::render_card_file(parsed));
  REQUIRE(again.has_front_matter);
  CHECK(again.card.card_id == "abcd1234");
  CHECK(again.body == "Body");
  CHECK(again.other_fields == parsed.other_fields);
}

TEST_CASE("Holder knows every field it writes", "[card_front_matter]") {
  holder::model::Card card;
  card.card_id = "abcd1234";
  card.deleted_at = 3;
  const auto raw = holder::core::render_card_front_matter(card, {}, {}, {"worms"});
  CHECK(holder::core::parse_card_file(raw).other_fields.empty());
}

TEST_CASE("A card's type and prompt are kept in its file", "[card_front_matter]") {
  holder::core::ParsedCardFile file;
  file.card.card_id = "abcd1234";
  file.card.title = "Sourdough";
  file.card.card_type = "ai";
  file.prompted = {"Why?\n\n  title: no\n---\n\"quoted\" 0123", "openai", "gpt-5.4", "length", {}};
  file.body = "Because.";
  const auto raw = holder::core::render_card_file(file);
  const auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.has_front_matter);
  CHECK(parsed.card.card_type == "ai");
  REQUIRE(parsed.prompted);
  CHECK(parsed.prompted->prompt == file.prompted->prompt);
  CHECK(parsed.prompted->provider == "openai");
  CHECK(parsed.prompted->model == "gpt-5.4");
  CHECK(parsed.prompted->outcome == "length");
  CHECK_FALSE(parsed.prompted->failure);
  CHECK(parsed.body == "Because.");
  CHECK(holder::core::render_card_file(parsed) == raw);
}

TEST_CASE("What Holder can't read in a prompt is kept with it", "[card_front_matter]") {
  const std::string field = GENERATE(
      "prompted:\n  prompt: Why?\n  tokens: 512\n  sources: [a, b]\n",
      "prompted:\n  prompt: Why?\n  model: {name: gpt, size: big}\n",
      "# Mine\nprompted: {prompt: lemon, colour: green}\n",
      "prompted:\n  prompt: Why? # Asked twice\n  effort: \"3\"\nlater: 1\n"
  );
  INFO(field);
  const auto raw = "---\ncard_id: abcd1234\ntitle: Old\n" + field + "---\nBody";
  auto parsed = holder::core::parse_card_file(raw);
  REQUIRE(parsed.prompted);
  parsed.card.title = "New";
  parsed.tags = {"added"};
  const auto saved = holder::core::render_card_file(parsed);
  CHECK(saved.find(field) != std::string::npos);
  auto again = holder::core::parse_card_file(saved);
  CHECK(again.card.title == "New");
  CHECK(again.other_fields == parsed.other_fields);
  CHECK(holder::core::same_prompt(again.prompted, parsed.prompted));

  // A changed prompt is never lost to the lines it was read from.
  again.prompted->prompt = "Why not?";
  const auto changed = holder::core::parse_card_file(holder::core::render_card_file(again));
  REQUIRE(changed.prompted);
  CHECK(changed.prompted->prompt == "Why not?");
  CHECK(
      std::ranges::count(changed.other_fields, "prompted", &holder::core::OtherCardField::name) == 1
  );
}

TEST_CASE("A type or prompt Holder can't read stays as it was written", "[card_front_matter]") {
  const std::string field = GENERATE(
      "type: recipe\n",
      "card_type:\n",
      "card_type: [ai, thread]\n",
      "prompted: yes\n",
      "prompted:\n  model: gpt\n"
  );
  INFO(field);
  const auto parsed = holder::core::parse_card_file(
      "---\ncard_id: abcd1234\n" + field + "---\nBody"
  );
  REQUIRE(parsed.has_front_matter);
  CHECK_FALSE(parsed.card.card_type);
  CHECK_FALSE(parsed.prompted);
  REQUIRE(parsed.other_fields.size() == 1);
  CHECK(parsed.other_fields[0].text == field);
}

TEST_CASE("Only cards whose type is Taggable count the tags in their text", "[card_front_matter]") {
  using Tags = std::vector<std::string>;
  const auto tags = [](const std::optional<std::string>& type) {
    return holder::core::card_tags(type, {"mine"}, "Body #written");
  };
  CHECK(tags(std::nullopt) == Tags{"mine", "written"});
  CHECK(tags("ai") == Tags{"mine"});
  CHECK(tags("thread") == Tags{"mine"});
  CHECK(tags("from-the-future") == Tags{"mine"});
}
