#include "card/CardFrontMatter.h"

#include "card/CardPaths.h"
#include "card/TagExtractor.h"
#include "git/GitRepo.h"
#include "model/CardFileError.h"
#include "text/YamlText.h"

#include <nlohmann/json.hpp>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <new>
#include <set>
#include <string_view>
#include <tuple>

namespace holder::core {
namespace {

constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";
constexpr const char* kPrompted = "prompted";

struct Line {
  std::string_view text; // Without its line break or trailing spaces.
  std::size_t next; // Where the next line starts.
};

Line line_at(std::string_view raw, std::size_t start) {
  const auto end = raw.find('\n', start);
  auto text = raw.substr(start, end == std::string_view::npos ? end : end - start);
  text = text.substr(0, text.find_last_not_of(" \t\r") + 1);
  return {text, end == std::string_view::npos ? raw.size() : end + 1};
}

// Whether a line is the card's own card_id or rel_path field, however broken: with a quote, a brace
// or its colon missing. The ID anywhere else, as in a link or a reference, is only text.
bool gives_card_id(std::string_view line, std::string_view card_id) {
  line.remove_prefix(std::min(line.find_first_not_of(" \t\"'{"), line.size()));
  return !card_id.empty() && (line.starts_with("card_id") || line.starts_with("rel_path")) &&
         line.find(card_id) != std::string_view::npos;
}

// Whether the text after an opening "---" is a Markdown divider's rather than front matter too
// broken to load: it starts with a blank line, and no line before the next "---" gives the card's
// ID.
bool follows_divider(std::string_view raw, std::size_t start, std::string_view card_id) {
  auto line = line_at(raw, start);
  if (!line.text.empty()) return false;
  while (line.text != "---") {
    if (gives_card_id(line.text, card_id)) return false;
    if (line.next == raw.size()) break;
    line = line_at(raw, line.next);
  }
  return true;
}

// yaml-cpp reads numbers with a stream, and libc++'s fails on one closer to zero than
// about 2.2e-308, though the emitter writes it.
double read_number(const YAML::Node& node) {
  if (double value{}; YAML::convert<double>::decode(node, value)) return value;
  const auto number = nlohmann::json::parse(node.Scalar(), nullptr, false);
  return number.is_number_float() ? number.get<double>() : node.as<double>();
}

// Whether a YAML reader may take a tag for a boolean unless it is quoted. The emitter quotes null.
bool reads_as_boolean(const std::string& tag) {
  static const std::set<std::string> words{"true", "false", "yes", "no", "on", "off", "y", "n"};
  return words.contains(tag);
}

// The fields render_card_front_matter writes itself. A type that it could not read isn't one, so
// what was written is kept. Nor is a prompt: its lines can say more than Holder reads from them.
bool is_known_field(const std::string& name, const ParsedCardFile& file) {
  if (name == "card_type") return file.card.card_type.has_value();
  static const std::set<std::string> known{
      "card_id",
      "project_id",
      "title",
      "created_at",
      "updated_at",
      "parent_card_id",
      "sort_key",
      "rel_path",
      "deleted_at",
      "tags",
      "links",
      "milestones",
  };
  return known.contains(name);
}

// Whether the lines can be written among other fields without changing what those say.
bool stands_alone(const OtherCardField& field) {
  try {
    const auto node = YAML::Load(field.text);
    return node.IsMap() && node.size() == 1 && node.begin()->first.Scalar() == field.name;
  } catch (const YAML::Exception&) {
    return false;
  }
}

// The text is copied, not written again from its value, which would lose comments and could turn
// the text "123" into a number.
std::vector<OtherCardField> read_other_fields(
    const YAML::Node& fields,
    std::string_view yaml,
    const ParsedCardFile& file
) {
  std::vector<std::size_t> starts; // Where each line starts.
  for (std::size_t at = 0; at < yaml.size(); at = line_at(yaml, at).next)
    starts.push_back(at);
  std::vector<std::pair<std::size_t, const YAML::Node>> keys;
  std::vector<YAML::Node> values;
  for (const auto& field : fields) {
    keys.emplace_back(static_cast<std::size_t>(field.first.Mark().line), field.first);
    values.push_back(field.second);
  }

  const auto is_other = [&](std::size_t i) {
    const auto& key = keys[i].second;
    return key.IsScalar() && !is_known_field(key.Scalar(), file) && key.Mark().column == 0;
  };
  // Comments right above a field are about it.
  const auto with_comments = [&](std::size_t i, std::size_t from) {
    auto first = keys[i].first;
    while (first > from && line_at(yaml, starts[first - 1]).text.starts_with("#"))
      --first;
    return first;
  };

  std::vector<OtherCardField> found;
  std::size_t copied = 0; // The line after the last one copied.
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (!is_other(i)) continue;
    const auto line = keys[i].first;
    const auto next = i + 1 < keys.size() ? keys[i + 1].first : starts.size();
    if (line >= next) continue;
    auto last = line + 1;
    // "..." ends the YAML, so nothing written after it would be read.
    while (last < next && !line_at(yaml, starts[last]).text.starts_with("..."))
      ++last;
    const auto first = with_comments(i, std::max(copied, i > 0 ? keys[i - 1].first + 1 : 0));
    const auto copy = [&](std::size_t to) {
      const auto end = to < starts.size() ? starts[to] : yaml.size();
      OtherCardField field{
          keys[i].second.Scalar(),
          std::string(yaml.substr(starts[first], end - starts[first]))
      };
      if (!stands_alone(field)) return false;
      if (to != last && YAML::Dump(YAML::Load(field.text).begin()->second) != YAML::Dump(values[i]))
        return false;
      found.push_back(std::move(field));
      copied = to;
      return true;
    };
    // The comments after it are the next field's, unless they only look like comments: a line of
    // quoted text can start with "#", and without it the value would be another.
    const auto own = last == next && i + 1 < keys.size() && is_other(i + 1)
                         ? with_comments(i + 1, line + 1)
                         : last;
    if (!copy(own) && own != last) copy(last);
  }
  return found;
}

// yaml-cpp normally emits quoted "001" or "false" as a plain scalar. Give
// quoted text an explicit string tag in the detached copy. Follow each
// collection once, even when a YAML alias points back to it.
void keep_string_tags(YAML::Node node, std::vector<YAML::Node>& visited) {
  if (node.IsScalar() && node.Tag() == "!") node.SetTag("tag:yaml.org,2002:str");
  if (!node.IsMap() && !node.IsSequence()) return;
  if (std::ranges::find(visited, node) != visited.end()) return;
  visited.push_back(node);
  if (node.IsSequence()) {
    for (const auto& item : node)
      keep_string_tags(item, visited);
  } else {
    for (const auto& field : node) {
      keep_string_tags(field.first, visited);
      keep_string_tags(field.second, visited);
    }
  }
}

bool has_unknown_role(const YAML::Node& person) {
  return person.IsMap() && person["role"].IsScalar() &&
         !holder::model::is_milestone_role(person["role"].Scalar());
}

// What a save has to keep although this version can't use it.
std::string other_milestone_fields(const YAML::Node& item) {
  static const std::set<std::string> known{
      "milestone_id",
      "dates",
      "kind",
      "description",
      "people",
      "outcome",
      "created_at",
      "updated_at",
      "start_at",
      "end_at",
      "all_day" // Consumed by the legacy date conversion.
  };
  YAML::Node other;
  for (const auto& field : item) {
    if (field.first.IsScalar() && known.contains(field.first.Scalar())) continue;
    other.force_insert(field.first, field.second);
  }
  // After the rest, wherever they were, so that writing the card doesn't change this.
  if (const auto outcome = item["outcome"];
      outcome && !(outcome.IsScalar() && holder::model::is_milestone_outcome(outcome.Scalar())))
    other["outcome"] = outcome;
  YAML::Node people;
  for (const auto& person : item["people"])
    if (has_unknown_role(person)) people.push_back(person);
  if (people.size() > 0) other["people"] = people;
  if (other.size() == 0) return {};
  auto copy = YAML::Clone(other);
  std::vector<YAML::Node> visited;
  keep_string_tags(copy, visited);
  return YAML::Dump(copy);
}

std::optional<std::string> optional_text(const YAML::Node& node) {
  if (!node || !node.IsScalar()) return std::nullopt;
  return node.Scalar();
}

// Nothing if it isn't a prompt Holder wrote.
std::optional<holder::contract::CardPrompt> read_prompted(const YAML::Node& node) {
  if (!node || !node.IsMap() || !node["prompt"] || !node["prompt"].IsScalar()) return std::nullopt;
  return holder::contract::CardPrompt{
      node["prompt"].Scalar(),
      optional_text(node["provider"]),
      optional_text(node["model"]),
      optional_text(node["outcome"]),
      optional_text(node["failure"]),
      optional_text(node["proposal"])
  };
}

void write_prompted(YAML::Emitter& out, const holder::contract::CardPrompt& prompted) {
  out << YAML::Key << kPrompted << YAML::Value << YAML::BeginMap;
  out << YAML::Key << "prompt" << YAML::Value;
  holder::text::write_yaml_text(out, prompted.prompt);
  const auto write = [&](const char* name, const std::optional<std::string>& value) {
    if (!value) return;
    out << YAML::Key << name << YAML::Value;
    holder::text::write_yaml_text(out, *value);
  };
  write("provider", prompted.provider);
  write("model", prompted.model);
  write("outcome", prompted.outcome);
  write("failure", prompted.failure);
  write("proposal", prompted.proposal);
  out << YAML::EndMap;
}

// Whether [field] holds the lines [prompted] was read from.
bool holds_prompt(const OtherCardField& field, const holder::contract::CardPrompt& prompted) {
  return field.name == kPrompted &&
         same_prompt(read_prompted(YAML::Load(field.text)[kPrompted]), prompted);
}

// Fingerprint only the text the person sees. A Git checkout may convert LF to CRLF.
// Length-prefix the title so shifting text between title and body changes the ID.
constexpr const char* kAiText = "ai_text_blob";

std::string text_id(const std::string& title, const std::string& body) {
  const auto append = [](std::string& out, const std::string& value) {
    for (std::size_t i = 0; i < value.size(); ++i) {
      if (value[i] == '\r' && i + 1 < value.size() && value[i + 1] == '\n') continue;
      out += value[i];
    }
  };
  std::string name;
  append(name, title);
  auto text = std::to_string(name.size()) + ":" + name;
  text.reserve(text.size() + body.size());
  append(text, body);
  return holder::git::GitRepo::blob_id(text);
}

OtherCardField credit_field(const std::string& title, const std::string& body, AiCredit credit) {
  const auto prefix = credit == AiCredit::Edited ? "edit-" : "";
  return {kAiText, std::string(kAiText) + ": " + prefix + text_id(title, body) + "\n"};
}

} // namespace

AiCredit ai_credit(const ParsedCardFile& file) {
  const auto& fields = file.other_fields;
  const auto it = std::ranges::find(fields, kAiText, &OtherCardField::name);
  if (it == fields.end() || std::ranges::count(fields, kAiText, &OtherCardField::name) != 1)
    return AiCredit::None;
  const auto value = YAML::Load(it->text)[kAiText];
  if (!value.IsScalar()) return AiCredit::None;
  const auto id = text_id(file.card.title, file.body);
  if (value.Scalar() == id) return AiCredit::Written;
  return value.Scalar() == "edit-" + id ? AiCredit::Edited : AiCredit::None;
}

std::vector<OtherCardField> ai_text_fields(
    const std::string& title,
    const std::string& body,
    bool credit
) {
  if (!credit) return {};
  return {credit_field(title, body, AiCredit::Written)};
}

void set_ai_credit(ParsedCardFile& file, AiCredit credit) {
  std::erase_if(file.other_fields, [](const auto& field) {
    return field.name == kAiText;
  });
  if (credit != AiCredit::None)
    file.other_fields.push_back(credit_field(file.card.title, file.body, credit));
}

bool same_prompt(
    const std::optional<holder::contract::CardPrompt>& a,
    const std::optional<holder::contract::CardPrompt>& b
) {
  if (!a || !b) return a.has_value() == b.has_value();
  return std::tie(a->prompt, a->provider, a->model, a->outcome, a->failure, a->proposal) ==
         std::tie(b->prompt, b->provider, b->model, b->outcome, b->failure, b->proposal);
}

std::string render_card_front_matter(
    const holder::model::Card& card,
    const std::vector<holder::model::CardLink>& links,
    const std::vector<holder::model::Milestone>& milestones,
    const std::vector<std::string>& tags,
    const std::vector<OtherCardField>& other_fields,
    const std::optional<holder::contract::CardPrompt>& prompted
) {
  YAML::Emitter out;
  out << YAML::BeginMap;
  out << YAML::Key << "card_id" << YAML::Value << card.card_id;
  out << YAML::Key << "project_id" << YAML::Value << card.project_id;
  if (card.card_type) {
    out << YAML::Key << "card_type" << YAML::Value;
    holder::text::write_yaml_text(out, *card.card_type);
  }
  out << YAML::Key << "title" << YAML::Value;
  holder::text::write_yaml_text(out, card.title);
  out << YAML::Key << "created_at" << YAML::Value << card.created_at;
  out << YAML::Key << "updated_at" << YAML::Value << card.updated_at;
  out << YAML::Key << "parent_card_id" << YAML::Value;
  if (card.parent_card_id.has_value()) {
    out << card.parent_card_id.value();
  } else {
    out << YAML::Null;
  }
  out << YAML::Key << "sort_key" << YAML::Value << card.sort_key;
  out << YAML::Key << "rel_path" << YAML::Value << card.rel_path;
  out << YAML::Key << "deleted_at" << YAML::Value;
  if (card.deleted_at.has_value()) {
    out << card.deleted_at.value();
  } else {
    out << YAML::Null;
  }
  out << YAML::Key << "tags" << YAML::Value << YAML::Flow << YAML::BeginSeq;
  for (const auto& tag : tags) {
    if (reads_as_boolean(tag)) out << YAML::DoubleQuoted;
    out << tag;
  }
  out << YAML::EndSeq;
  out << YAML::Key << "links" << YAML::Value << YAML::BeginSeq;
  for (const auto& link : links) {
    out << YAML::BeginMap;
    out << YAML::Key << "to" << YAML::Value << link.to_card_id;
    if (link.target_project_id.has_value())
      out << YAML::Key << "target_project_id" << YAML::Value << *link.target_project_id;
    out << YAML::Key << "to_type" << YAML::Value
        << (link.to_type.empty() ? std::string("card") : link.to_type);
    out << YAML::Key << "kind" << YAML::Value;
    holder::text::write_yaml_text(out, link.kind);
    out << YAML::Key << "created_at" << YAML::Value << link.created_at;
    if (link.label.has_value()) {
      out << YAML::Key << "label" << YAML::Value;
      holder::text::write_yaml_text(out, link.label.value());
    } else {
      out << YAML::Key << "label" << YAML::Value << YAML::Null;
    }
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;
  out << YAML::Key << "milestones" << YAML::Value << YAML::BeginSeq;
  for (const auto& milestone : milestones) {
    out << YAML::BeginMap;
    out << YAML::Key << "milestone_id" << YAML::Value << milestone.milestone_id;
    if (milestone.outcome != "outstanding") {
      holder::model::validate_milestone_outcome(milestone.outcome);
      out << YAML::Key << "outcome" << YAML::Value << milestone.outcome;
    }
    const auto other = milestone.other_fields_yaml.empty()
                           ? YAML::Node(YAML::NodeType::Map)
                           : YAML::Load(milestone.other_fields_yaml);
    const auto other_people = other["people"];
    if (!milestone.people.empty() || other_people) {
      holder::model::validate_milestone_people(milestone.people);
      out << YAML::Key << "people" << YAML::Value << YAML::BeginSeq;
      for (const auto& person : milestone.people) {
        out << YAML::BeginMap << YAML::Key << "identity_id" << YAML::Value;
        holder::text::write_yaml_text(out, person.identity_id);
        out << YAML::Key << "role" << YAML::Value << person.role << YAML::EndMap;
      }
      for (const auto& person : other_people)
        out << person;
      out << YAML::EndSeq;
    }
    out << YAML::Key << "dates" << YAML::Value << YAML::BeginSeq;
    for (const auto& value : milestone.dates) {
      out << YAML::BeginMap;
      out << YAML::Key << "role" << YAML::Value;
      holder::text::write_yaml_text(out, value.role);
      if (value.date) out << YAML::Key << "date" << YAML::Value << *value.date;
      if (value.datetime) out << YAML::Key << "datetime" << YAML::Value << *value.datetime;
      out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    out << YAML::Key << "kind" << YAML::Value;
    if (milestone.kind.has_value()) {
      holder::text::write_yaml_text(out, milestone.kind.value());
    } else {
      out << YAML::Null;
    }
    out << YAML::Key << "description" << YAML::Value;
    if (milestone.description.has_value()) {
      holder::text::write_yaml_text(out, milestone.description.value());
    } else {
      out << YAML::Null;
    }
    out << YAML::Key << "created_at" << YAML::Value << milestone.created_at;
    out << YAML::Key << "updated_at" << YAML::Value << milestone.updated_at;
    for (const auto& field : other) {
      const auto name = field.first.IsScalar() ? field.first.Scalar() : "";
      // One chosen here replaces one that isn't known.
      if (name == "people" || (name == "outcome" && milestone.outcome != "outstanding")) continue;
      out << YAML::Key << field.first << YAML::Value << field.second;
    }
    out << YAML::EndMap;
  }
  out << YAML::EndSeq;
  // A prompt that hasn't changed is written as it was read. One that has is another run's, so what
  // else the old lines said goes with them.
  const bool rewrite = prompted && std::ranges::none_of(other_fields, [&](const auto& field) {
                         return holds_prompt(field, *prompted);
                       });
  if (rewrite) write_prompted(out, *prompted);
  out << YAML::EndMap;

  auto yaml = std::string("---\n") + out.c_str() + "\n";
  for (const auto& field : other_fields)
    if (!rewrite || field.name != kPrompted) yaml += field.text;
  return yaml + "---\n";
}

std::string render_card_file(const ParsedCardFile& file) {
  return render_card_front_matter(
             file.card,
             file.links,
             file.milestones,
             file.tags,
             file.other_fields,
             file.prompted
         ) +
         file.body;
}

ParsedCardFile parse_card_for_change(const std::string& raw, const holder::model::Card& card) {
  auto parsed = parse_card_file(raw, card.card_id);
  // A card in Trash still records its live path.
  const auto path = card.deleted_at ? card_trash_rel_path(card.card_id) : card.rel_path;
  if (parsed.unreadable_front_matter)
    throw holder::model::CardFileError(path, "the YAML at the top can't be read");
  if (parsed.has_front_matter && parsed.card.card_id != card.card_id)
    throw holder::model::CardFileError(path, "the YAML at the top doesn't have this card's ID");
  assign_to_card(parsed, card);
  return parsed;
}

void assign_to_card(ParsedCardFile& parsed, const holder::model::Card& card) {
  for (auto& link : parsed.links) {
    link.project_id = card.project_id;
    link.from_card_id = card.card_id;
    if (link.created_at <= 0) link.created_at = card.created_at;
  }
  for (auto& milestone : parsed.milestones) {
    milestone.project_id = card.project_id;
    milestone.card_id = card.card_id;
    if (milestone.created_at <= 0) milestone.created_at = card.created_at;
    if (milestone.updated_at <= 0) milestone.updated_at = milestone.created_at;
  }
}

ParsedCardFile parse_card_file(const std::string& raw, std::string_view card_id) {
  ParsedCardFile parsed;
  parsed.body = raw;

  const auto opening = line_at(raw, raw.starts_with(kByteOrderMark) ? kByteOrderMark.size() : 0);
  if (opening.text != "---") return parsed;
  const bool divider = follows_divider(raw, opening.next, card_id);
  parsed.unreadable_front_matter = !divider;

  auto end = opening.next;
  auto closing = line_at(raw, end);
  while (closing.text != "---") {
    if (closing.next == raw.size()) return parsed;
    end = closing.next;
    closing = line_at(raw, end);
  }

  const std::string yaml_text = raw.substr(opening.next, end - opening.next);
  try {
    const auto node = YAML::Load(yaml_text);
    if (!node || !node.IsMap()) {
      return parsed;
    }

    parsed.has_front_matter = true;
    parsed.unreadable_front_matter = false;
    auto& card = parsed.card;

    if (node["card_id"]) card.card_id = node["card_id"].as<std::string>();
    if (node["project_id"]) card.project_id = node["project_id"].as<std::string>();
    if (const auto type = node["card_type"]; type && type.IsScalar() && !type.Scalar().empty())
      card.card_type = type.Scalar();
    parsed.prompted = read_prompted(node[kPrompted]);
    if (node["title"]) card.title = node["title"].as<std::string>();
    if (node["rel_path"]) card.rel_path = node["rel_path"].as<std::string>();
    if (const auto created_at = node["created_at"]) {
      card.created_at = created_at.as<long long>();
      parsed.has_created_at = true;
    }
    if (const auto updated_at = node["updated_at"]) {
      card.updated_at = updated_at.as<long long>();
      parsed.has_updated_at = true;
    }
    if (node["sort_key"]) card.sort_key = read_number(node["sort_key"]);

    if (node["parent_card_id"] && !node["parent_card_id"].IsNull()) {
      card.parent_card_id = node["parent_card_id"].as<std::string>();
    }
    if (node["deleted_at"] && !node["deleted_at"].IsNull()) {
      card.deleted_at = node["deleted_at"].as<long long>();
    }

    if (node["tags"] && node["tags"].IsSequence()) {
      std::vector<std::string> listed;
      for (const auto& item : node["tags"])
        if (item.IsScalar()) listed.push_back(item.Scalar());
      parsed.tags = normalize_tags(listed);
    }

    if (node["links"] && node["links"].IsSequence()) {
      for (const auto& item : node["links"]) {
        if (!item.IsMap()) continue;
        holder::model::CardLink link;
        link.project_id = card.project_id;
        link.from_card_id = card.card_id;
        if (item["to"]) link.to_card_id = item["to"].as<std::string>();
        if (item["target_project_id"] && !item["target_project_id"].IsNull())
          link.target_project_id = item["target_project_id"].as<std::string>();
        if (item["to_type"]) link.to_type = item["to_type"].as<std::string>();
        if (item["kind"]) link.kind = item["kind"].as<std::string>();
        if (link.to_type.empty()) link.to_type = "card";
        if (link.kind.empty()) link.kind = "ref";
        if (item["label"] && !item["label"].IsNull()) {
          link.label = item["label"].as<std::string>();
        }
        if (item["created_at"]) {
          link.created_at = item["created_at"].as<long long>();
        }
        if (!link.to_card_id.empty()) {
          parsed.links.push_back(std::move(link));
        }
      }
    }

    if (node["milestones"] && node["milestones"].IsSequence()) {
      for (const auto& item : node["milestones"]) {
        if (!item.IsMap()) continue;
        holder::model::Milestone milestone;
        milestone.project_id = card.project_id;
        milestone.card_id = card.card_id;
        if (item["milestone_id"]) milestone.milestone_id = item["milestone_id"].as<std::string>();
        // One that only a newer version knows closes nothing here, and is kept as it is.
        if (const auto outcome = item["outcome"];
            outcome && outcome.IsScalar() && holder::model::is_milestone_outcome(outcome.Scalar()))
          milestone.outcome = outcome.Scalar();
        if (const auto people = item["people"]) {
          if (!people.IsSequence())
            throw std::invalid_argument("milestone people must be a sequence");
          for (const auto& entry : people) {
            if (has_unknown_role(entry)) continue;
            if (!entry.IsMap() || !entry["identity_id"].IsScalar() || !entry["role"].IsScalar())
              throw std::invalid_argument("milestone person needs an identity and role");
            milestone.people.push_back({entry["identity_id"].Scalar(), entry["role"].Scalar()});
          }
          holder::model::validate_milestone_people(milestone.people);
        }
        if (item["dates"]) {
          if (!item["dates"].IsSequence())
            throw std::invalid_argument("milestone dates must be a sequence");
          for (const auto& date_node : item["dates"]) {
            if (!date_node.IsMap()) throw std::invalid_argument("milestone date must be a map");
            holder::model::MilestoneDate value;
            if (date_node["role"]) value.role = date_node["role"].as<std::string>();
            if (date_node["date"] && !date_node["date"].IsNull())
              value.date = date_node["date"].as<std::string>();
            if (date_node["datetime"] && !date_node["datetime"].IsNull())
              value.datetime = date_node["datetime"].as<std::string>();
            holder::model::validate_milestone_date(value);
            milestone.dates.push_back(std::move(value));
          }
        } else {
          // Older card files store one planned span as epoch seconds. All-day values are
          // interpreted as UTC calendar dates during this pre-release migration.
          const bool all_day = item["all_day"] && item["all_day"].as<bool>();
          const auto add_legacy = [&](const char* key, const char* role) {
            if (!item[key] || item[key].IsNull()) return;
            const auto at = item[key].as<long long>();
            milestone.dates.push_back(holder::model::milestone_date_from_legacy(role, at, all_day));
          };
          add_legacy("start_at", "start");
          add_legacy("end_at", "end");
        }
        if (item["kind"] && !item["kind"].IsNull()) {
          milestone.kind = item["kind"].as<std::string>();
        }
        if (item["description"] && !item["description"].IsNull()) {
          milestone.description = item["description"].as<std::string>();
        }
        if (item["created_at"]) milestone.created_at = item["created_at"].as<long long>();
        if (item["updated_at"]) milestone.updated_at = item["updated_at"].as<long long>();
        if (!milestone.milestone_id.empty()) {
          milestone.other_fields_yaml = other_milestone_fields(item);
          parsed.milestones.push_back(std::move(milestone));
        }
      }
    }

    parsed.other_fields = read_other_fields(node, yaml_text, parsed);
    parsed.body = raw.substr(closing.next);
    return parsed;
  } catch (const std::bad_alloc&) {
    // Resource exhaustion is not malformed input: callers must not publish a
    // valid card as raw text with its front matter exposed in the body.
    throw;
  } catch (const std::exception&) {
    // A later field can fail after identity, links or milestones were read.
    // Report no metadata rather than returning a partially accepted record.
    ParsedCardFile fallback;
    fallback.body = raw;
    // Once it has loaded as a map it is front matter, whatever is wrong with a field.
    fallback.unreadable_front_matter = !divider || parsed.has_front_matter;
    return fallback;
  }
}

} // namespace holder::core
