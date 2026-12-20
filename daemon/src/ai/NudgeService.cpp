#include "ai/NudgeService.h"

#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiMessageRepo.h"
#include "ai/AiNudgeRepo.h"
#include "ai/AiThreadRepo.h"
#include "api/Contract.h"
#include "card/CardFrontMatter.h"
#include "card/CardRepo.h"
#include "llm/LocalModelRunner.h"
#include "llm/RunnerModelRef.h"
#include "planning/Execution.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectRepo.h"

#include <openssl/sha.h>

#include <git2.h>
#include <unicode/uchar.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <sstream>
#include <string_view>
#include <vector>

namespace holder::ai {
namespace {

constexpr std::size_t max_title_bytes = 60;

std::string lower_copy(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return value;
}

std::string fnv1a_hex(const std::string& value) {
  std::uint64_t hash = 1469598103934665603ull;
  for (const char ch : value) {
    hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(ch));
    hash *= 1099511628211ull;
  } // LCOV_EXCL_LINE
  std::ostringstream out;
  out << std::hex << std::setfill('0') << std::setw(16) << hash;
  return out.str();
}

std::string trim_copy(const std::string& input) {
  std::size_t start = 0;
  while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start]))) {
    ++start;
  } // LCOV_EXCL_LINE
  std::size_t end = input.size();
  while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1]))) {
    --end;
  } // LCOV_EXCL_LINE
  return input.substr(start, end - start);
}

std::string truncate_for_prompt(const std::string& text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) {
    return text;
  } // LCOV_EXCL_LINE
  return text.substr(0, max_bytes);
}

std::string join_titles(const std::vector<std::string>& titles) {
  std::ostringstream out;
  bool first = true;
  for (const auto& title : titles) {
    if (!first) {
      out << "; ";
    }
    out << title;
    first = false;
  } // LCOV_EXCL_LINE
  return out.str();
}

std::string strip_wrapping_quotes(std::string value) {
  value = trim_copy(value);
  if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                            (value.front() == '\'' && value.back() == '\''))) {
    return trim_copy(value.substr(1, value.size() - 2));
  }
  return value;
}

std::string strip_list_marker(std::string value) {
  value = trim_copy(value);
  while (!value.empty() && (value.front() == '-' || value.front() == '*')) {
    value = trim_copy(value.substr(1));
  }
  std::size_t i = 0;
  while (i < value.size() && std::isdigit(static_cast<unsigned char>(value[i]))) {
    ++i;
  }
  if (i > 0 && i < value.size() && (value[i] == '.' || value[i] == ')')) {
    value = trim_copy(value.substr(i + 1));
  }
  return value;
}

// At most [max_bytes] of [text], cut at a character boundary.
std::string_view utf8_prefix(std::string_view text, std::size_t max_bytes) {
  if (text.size() <= max_bytes) return text;
  auto cut = max_bytes;
  while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0U) == 0x80U)
    --cut;
  return text.substr(0, cut);
}

std::string clean_title_text(std::string value) {
  value = strip_list_marker(value);
  if (!value.empty() && value.back() == ',') {
    value.pop_back();
    value = trim_copy(value);
  }
  value = strip_wrapping_quotes(value);
  if (!value.empty() && value.front() == '#') {
    value = trim_copy(value.substr(1));
  }
  value.erase(std::remove(value.begin(), value.end(), '`'), value.end());
  value.erase(std::remove(value.begin(), value.end(), '*'), value.end());
  value = trim_copy(value);
  if (!value.empty() && value.back() == '.') {
    value.pop_back();
    value = trim_copy(value);
  }
  if (value.size() > max_title_bytes) {
    // Cut at a character boundary: half a character can't be stored as JSON.
    value = trim_copy(std::string(utf8_prefix(value, max_title_bytes)));
  }
  return value;
}

bool valid_suggested_title(const std::string& title) {
  if (title.empty()) return false;
  if (title.find('\n') != std::string::npos) return false;
  if (title == "[" || title == "]" || title == "{" || title == "}") return false;
  if (title.find('[') != std::string::npos || title.find(']') != std::string::npos) return false;
  const auto lowered = lower_copy(title);
  if (lowered == "json" || lowered == "javascript" || lowered == "titles") return false;
  if (lower_copy(title).rfind("untitled", 0) == 0) return false;
  return true;
}

std::string markdown_heading(std::string line) {
  const auto marker_end = line.find_first_not_of('#');
  if (marker_end == 0 || marker_end > 6 || (line[marker_end] != ' ' && line[marker_end] != '\t'))
    return {};

  line = trim_copy(line.substr(marker_end));
  const auto text_end = line.find_last_not_of('#');
  if (text_end != std::string::npos && (line[text_end] == ' ' || line[text_end] == '\t'))
    line = trim_copy(line.substr(0, text_end));
  return line;
}

std::string title_from_card_opening(const std::string& body, const std::string& current_title) {
  std::istringstream lines(body);
  std::string line;
  bool first = true;
  while (std::getline(lines, line)) {
    const auto trimmed = trim_copy(line);
    if (trimmed.empty()) continue;
    const auto heading = markdown_heading(trimmed);
    const auto& candidate = heading.empty() ? trimmed : heading;
    if (first && lower_copy(candidate) == lower_copy(current_title)) {
      first = false;
      continue;
    }

    if (line.starts_with("    ") || line.starts_with('\t')) return {};
    const auto has_word = std::ranges::any_of(candidate, [](unsigned char ch) {
      return ch >= 0x80 || std::isalnum(ch);
    });
    return !heading.empty() && has_word && heading.size() <= max_title_bytes &&
                   valid_suggested_title(heading)
               ? heading
               : std::string{};
  }
  return {};
}

void add_unique_title(std::vector<std::string>& titles, const std::string& candidate) {
  const auto cleaned = clean_title_text(candidate);
  if (!valid_suggested_title(cleaned)) return;
  const auto lowered = lower_copy(cleaned);
  const auto exists = std::any_of(titles.begin(), titles.end(), [&](const std::string& existing) {
    return lower_copy(existing) == lowered;
  });
  if (!exists && titles.size() < 3) {
    titles.push_back(cleaned);
  }
}

std::vector<std::string> parse_title_suggestions(const std::string& generated) {
  std::vector<std::string> out;
  auto parse_json_array = [&](const std::string& candidate) {
    try {
      const auto parsed = nlohmann::json::parse(candidate);
      if (parsed.is_array()) {
        for (const auto& item : parsed) {
          if (item.is_string()) add_unique_title(out, item.get<std::string>());
        }
      }
    } catch (const std::exception& ex) {
      (void)ex;
    }
  };

  parse_json_array(generated);
  if (!out.empty()) {
    return out;
  }

  const auto array_start = generated.find('[');
  const auto array_end = generated.rfind(']');
  if (array_start != std::string::npos && array_end != std::string::npos &&
      array_end > array_start) {
    parse_json_array(generated.substr(array_start, array_end - array_start + 1));
    if (!out.empty()) {
      return out;
    }
  }

  std::istringstream lines(generated);
  std::string line;
  while (std::getline(lines, line) && out.size() < 3) {
    add_unique_title(out, line);
  }
  return out;
}

std::vector<std::string> generate_card_titles(
    const holder::llm::ResolvedRunnerModel& target,
    const std::string& current_title,
    const std::string& body
) {
  std::ostringstream prompt;
  prompt << "Suggest exactly three concise human-readable titles for this card.\n";
  prompt << "Constraints:\n";
  prompt << "- Output only a JSON array of exactly three strings.\n";
  prompt << "- Each title must be under 60 characters.\n";
  prompt << "- Do not include numbering, markdown, explanations, or quotes outside JSON.\n";
  prompt << "- Do not use Untitled.\n";
  prompt << "Current title: " << current_title << "\n";
  prompt << "Card body:\n" << truncate_for_prompt(trim_copy(body), 1200) << "\n";

  std::string generated;
  std::string error;
  const bool ok = target.runner->stream_generate(
      target.model_name,
      prompt.str(),
      "{}",
      [&](const std::string& chunk) {
        generated += chunk;
      },
      &error
  );
  if (!ok) return {};
  return parse_title_suggestions(generated);
}

std::string first_nonempty_line(const std::string& text) {
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    line = clean_title_text(line);
    if (!line.empty()) return line;
  }
  return "";
}

// The opening of a card, from its first non-space: titles need only its start, and segmenting a
// long card whole would cost far more.
std::string opening(std::string_view text) {
  constexpr std::size_t opening_bytes = 4096;
  const auto start = text.find_first_not_of(" \t\r\n\v\f");
  if (start == std::string_view::npos) return {};
  return std::string(utf8_prefix(text.substr(start), opening_bytes));
}

std::string first_sentence(const std::string& text) {
  auto line = opening(text);
  line = trim_copy(line.substr(0, line.find('\n')));
  // segment knows "e.g." and "3.5" don't end a sentence; text it refuses keeps the whole line.
  try {
    const auto found = holder::contract::segment({line, std::nullopt});
    if (!found.sentences.empty()) {
      const auto& first = found.sentences.front();
      line = line.substr(
          static_cast<std::size_t>(first.start),
          static_cast<std::size_t>(first.end - first.start)
      );
    }
  } catch (const std::exception&) {
  }
  return clean_title_text(line);
}

// The next character of [text] from [at]: its length, and whether it is Unicode whitespace, such
// as a non-breaking space or a line separator. An invalid byte is one non-space character.
std::pair<std::size_t, bool> next_character(std::string_view text, std::size_t at) {
  auto end = static_cast<int32_t>(at);
  UChar32 code = 0;
  const auto* bytes = reinterpret_cast<const uint8_t*>(text.data());
  U8_NEXT(bytes, end, static_cast<int32_t>(text.size()), code);
  return {static_cast<std::size_t>(end) - at, code >= 0 && u_isUWhiteSpace(code)};
}

std::string first_words_title(const std::string& text, std::size_t max_words) {
  const auto head = opening(text);
  // Words and numbers only: punctuation, symbols and emoji don't count towards the five.
  std::vector<holder::contract::Token> words;
  try {
    using holder::contract::TokenKind;
    for (auto& token : holder::contract::tokenize(
                           {head, std::nullopt, holder::contract::TokenizeRequestScheme::Segments}
         )
                           .tokens)
      if (token.kind == TokenKind::Word || token.kind == TokenKind::Number)
        words.push_back(std::move(token));
  } catch (const std::exception&) {
    return "";
  }
  if (words.empty()) return "";
  // From the first word segment finds to the last wanted, as written, so "3.5" and "e.g." keep
  // their stops. The last runs on to the next space, so "C++" and "C#" stay whole, but no further
  // than the next word, as in Chinese, which has no spaces.
  const auto start = static_cast<std::size_t>(words.front().start);
  const auto count = std::min(words.size(), max_words);
  auto end = static_cast<std::size_t>(words[count - 1].end);
  const auto limit = count < words.size() ? static_cast<std::size_t>(words[count].start)
                                          : head.size();
  while (end < limit) {
    const auto [length, space] = next_character(head, end);
    if (space) break;
    end += length;
  }
  // Whitespace between the words, line breaks included, becomes one space.
  std::string out;
  bool space_before = false;
  for (auto at = start; at < end;) {
    const auto [length, space] = next_character(head, at);
    if (space) {
      space_before = true;
    } else {
      if (space_before && !out.empty()) out += ' ';
      space_before = false;
      out.append(head, at, length);
    }
    at += length;
  }
  return clean_title_text(out);
}

std::vector<std::string> deterministic_title_suggestions(const std::string& body) {
  std::vector<std::string> out;
  add_unique_title(out, first_nonempty_line(body));
  add_unique_title(out, first_sentence(body));
  const auto short_title = first_words_title(body, 5);
  add_unique_title(out, short_title);
  if (!short_title.empty()) {
    add_unique_title(out, short_title + " Overview");
    add_unique_title(out, "Notes on " + short_title);
  }
  add_unique_title(out, "Card Summary");
  add_unique_title(out, "Key Ideas");
  while (out.size() < 3) {
    add_unique_title(out, "Title Option " + std::to_string(out.size() + 1));
  }
  return out;
}

std::optional<std::string> read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::optional<std::string> load_card_body(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  holder::project::ProjectRepo project_repo(db);
  holder::card::CardRepo card_repo(db);
  const auto project = project_repo.get(project_id);
  const auto card = card_repo.get(card_id);
  if (!project.has_value() || !card.has_value()) {
    return std::nullopt;
  } // LCOV_EXCL_LINE

  const auto raw = read_file(std::filesystem::path(project->root_path) / card->rel_path);
  if (!raw.has_value()) {
    return std::nullopt;
  } // LCOV_EXCL_LINE

  std::string plain = raw.value();
  if (project->privacy_mode == "encrypted_git") {
    if (!project->project_key_id.has_value() || project->project_key_id->empty()) {
      return std::nullopt;
    }
    try {
      plain = holder::privacy::decrypt_project_blob(
          project->project_id,
          project->project_key_id.value(),
          plain
      );
    } catch (...) {
      return std::nullopt;
    }
  } // LCOV_EXCL_LINE

  return holder::core::parse_card_file(plain).body;
}

std::vector<std::string> sibling_card_titles(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  holder::card::CardRepo card_repo(db);
  const auto card = card_repo.get(card_id);
  if (!card.has_value()) {
    return {};
  }

  std::vector<holder::model::Card> siblings;
  if (card->parent_card_id.has_value()) {
    siblings = card_repo.list_children(project_id, card->parent_card_id.value());
  } else {
    siblings = card_repo.list_roots(project_id);
  }

  std::vector<std::string> titles;
  for (const auto& sibling : siblings) {
    if (sibling.card_id == card_id) {
      continue;
    }
    if (sibling.title.empty()) {
      continue;
    }
    titles.push_back(sibling.title);
    if (titles.size() >= 8) {
      break;
    }
  }
  return titles;
}

std::optional<holder::model::Card> parent_card(
    holder::platform::Db& db,
    const std::string& card_id
) {
  holder::card::CardRepo card_repo(db);
  const auto card = card_repo.get(card_id);
  if (!card.has_value() || !card->parent_card_id.has_value()) {
    return std::nullopt;
  }
  return card_repo.get(card->parent_card_id.value());
}

std::vector<holder::model::Card> sibling_cards(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  holder::card::CardRepo card_repo(db);
  const auto card = card_repo.get(card_id);
  if (!card.has_value()) {
    return {};
  }

  std::vector<holder::model::Card> siblings;
  if (card->parent_card_id.has_value()) {
    siblings = card_repo.list_children(project_id, card->parent_card_id.value());
  } else {
    siblings = card_repo.list_roots(project_id);
  }

  siblings.erase(
      std::remove_if(
          siblings.begin(),
          siblings.end(),
          [&](const holder::model::Card& sibling) {
            return sibling.card_id == card_id;
          }
      ),
      siblings.end()
  );
  return siblings;
}

std::string card_excerpt_line(
    holder::platform::Db& db,
    const std::string& project_id,
    const holder::model::Card& card
) {
  const auto body = load_card_body(db, project_id, card.card_id);
  if (!body.has_value()) {
    return "";
  }
  const auto text = trim_copy(body.value());
  if (text.empty()) {
    return "";
  }
  std::ostringstream out;
  out << card.title << ": " << truncate_for_prompt(text, 180);
  return out.str();
}

std::vector<std::string> sibling_card_excerpts(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id,
    std::size_t limit
) {
  const auto siblings = sibling_cards(db, project_id, card_id);
  std::vector<std::string> excerpts;
  for (const auto& sibling : siblings) {
    const auto line = card_excerpt_line(db, project_id, sibling);
    if (line.empty()) {
      continue;
    }
    excerpts.push_back(line);
    if (excerpts.size() >= limit) {
      break;
    }
  }
  return excerpts;
}

std::vector<std::string> recent_project_card_excerpts(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::optional<std::string>& exclude_card_id,
    std::size_t limit
) {
  holder::card::CardRepo card_repo(db);
  auto cards = card_repo.list_all(project_id);
  std::sort(
      cards.begin(),
      cards.end(),
      [](const holder::model::Card& a, const holder::model::Card& b) {
        return a.updated_at > b.updated_at;
      }
  );

  std::vector<std::string> excerpts;
  for (const auto& card : cards) {
    if (exclude_card_id.has_value() && card.card_id == exclude_card_id.value()) {
      continue;
    }
    const auto line = card_excerpt_line(db, project_id, card);
    if (line.empty()) {
      continue;
    }
    excerpts.push_back(line);
    if (excerpts.size() >= limit) {
      break;
    }
  }
  return excerpts;
}

std::optional<std::string> latest_ai_thread_excerpt(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::optional<std::string>& card_id
) {
  holder::ai::AiThreadRepo thread_repo(db);
  const auto threads = thread_repo.list(project_id);
  std::optional<holder::model::AiThread> selected_thread;
  if (card_id.has_value()) {
    for (const auto& thread : threads) {
      if (thread.card_id.has_value() && thread.card_id.value() == card_id.value()) {
        selected_thread = thread;
        break;
      }
    }
  }
  if (!selected_thread.has_value() && !threads.empty()) {
    selected_thread = threads.front();
  }
  if (!selected_thread.has_value()) {
    return std::nullopt;
  }

  holder::ai::AiMessageRepo message_repo(db, nullptr);
  const auto messages = message_repo.list_by_thread(selected_thread->thread_id);
  if (messages.empty()) {
    return std::nullopt;
  }

  std::ostringstream out;
  const std::size_t start = (messages.size() > 4) ? (messages.size() - 4) : 0;
  for (std::size_t i = start; i < messages.size(); ++i) {
    const auto& message = messages[i];
    out << (message.role == "assistant" ? "Assistant" : "User") << ": "
        << truncate_for_prompt(trim_copy(message.content), 220) << "\n";
  }
  return trim_copy(out.str());
}

std::string build_nudge_context_summary(
    holder::platform::Db& db,
    const holder::ai::NudgeCandidateInput& input
) {
  std::ostringstream out;
  const bool title_only_candidate = input.kind == "card.title_only";
  if (input.card_id.has_value()) {
    const auto title = input.facts.value("title", "");
    if (!title.empty()) {
      out << "Current card title: " << title << "\n";
    }

    const auto& card_id = *input.card_id;
    const auto body = load_card_body(db, input.project_id, card_id);
    const auto trimmed_body = body.has_value() ? trim_copy(*body) : std::string();
    if (!trimmed_body.empty()) {
      out << "Current card body:\n" << truncate_for_prompt(trimmed_body, 700) << "\n";
    }

    const auto siblings = sibling_card_titles(db, input.project_id, card_id);
    if (!siblings.empty()) {
      out << "Sibling cards: " << join_titles(siblings) << "\n";
    }

    if (title_only_candidate && trimmed_body.empty()) {
      const auto parent = parent_card(db, input.card_id.value());
      if (parent.has_value()) {
        out << "Parent card title: " << parent->title << "\n";
        const auto parent_body = load_card_body(db, input.project_id, parent->card_id);
        if (parent_body.has_value()) {
          const auto trimmed_parent_body = trim_copy(parent_body.value());
          if (!trimmed_parent_body.empty()) {
            out << "Parent card excerpt: " << truncate_for_prompt(trimmed_parent_body, 220) << "\n";
          }
        }
      }

      const auto sibling_excerpts =
          sibling_card_excerpts(db, input.project_id, input.card_id.value(), 4);
      if (!sibling_excerpts.empty()) {
        out << "Sibling card excerpts:\n";
        for (const auto& excerpt : sibling_excerpts) {
          out << "- " << excerpt << "\n";
        }
      }

      const auto recent_excerpts =
          recent_project_card_excerpts(db, input.project_id, input.card_id, 4);
      if (!recent_excerpts.empty()) {
        out << "Recent project card excerpts:\n";
        for (const auto& excerpt : recent_excerpts) {
          out << "- " << excerpt << "\n";
        }
      }
    }
  }

  const auto ai_excerpt = latest_ai_thread_excerpt(db, input.project_id, input.card_id);
  if (ai_excerpt.has_value()) {
    out << "Recent AI thread:\n" << ai_excerpt.value() << "\n";
  }
  return trim_copy(out.str());
}

} // namespace

NudgeService::NudgeService(holder::platform::Db& db, holder::llm::RunnerRegistry* runner_registry)
    : db_(db),
      runner_registry_(runner_registry) {}

bool NudgeService::is_placeholder_title(const std::string& title) {
  return lower_copy(title).rfind("untitled", 0) == 0;
}

bool NudgeService::is_successful_push_status(const std::string& status) {
  return status == "pushed" || status == "up_to_date";
}

NudgeDecision NudgeService::evaluate_candidate(const NudgeCandidateInput& input) {
  if (input.kind == "card.title_only") {
    const auto title = input.facts.value("title", "");
    const auto body_empty = input.facts.value("body_empty", false);
    const auto doc_chars = input.facts.value("doc_chars", 0);
    const auto should_nudge = body_empty && !title.empty() && !is_placeholder_title(title) &&
                              doc_chars <= 160;
    return {
        .accepted = true,
        .should_nudge = should_nudge,
        // LCOV_EXCL_START: GCC reports ternary designated-initializer cleanup as a duplicate.
        .reason = should_nudge ? "title_only_candidate_ready" : "title_only_not_actionable",
        // LCOV_EXCL_STOP
        .nudge = std::nullopt
    };
  } // LCOV_EXCL_LINE
  if (input.kind == "card.stuck_drafting") {
    const auto autosave_count = input.facts.value("autosave_count", 0);
    const auto body_chars = input.facts.value("body_chars", 0);
    const auto should_nudge = autosave_count >= 3 && body_chars > 0 && body_chars <= 160;
    return {
        .accepted = true,
        .should_nudge = should_nudge,
        .reason = should_nudge ? "stuck_drafting_candidate_ready" : "stuck_drafting_not_actionable",
        .nudge = std::nullopt
    };
  }
  if (input.kind == "git.push_failed_repeated") {
    const auto failure_count = input.facts.value("failure_count", 0);
    const auto latest_status = input.facts.value("latest_status", "");
    const auto should_nudge = failure_count >= 2 && !is_successful_push_status(latest_status);
    return {
        .accepted = true,
        .should_nudge = should_nudge,
        .reason = should_nudge
                      ? "git_push_failure_candidate_ready" // LCOV_EXCL_LINE: designated-initializer
                                                           // cleanup duplicate.
                      : "git_push_failure_not_actionable",
        .nudge = std::nullopt
    };
  } // LCOV_EXCL_LINE
  if (input.kind == "card.title_suggestion") {
    const auto title = input.facts.value("title", "");
    const auto body_empty = input.facts.value("body_empty", true);
    const auto body_chars = input.facts.value("body_chars", 0);
    const auto should_nudge = input.card_id.has_value() && is_placeholder_title(title) &&
                              !body_empty && body_chars >= 40;
    return {
        .accepted = true,
        .should_nudge = should_nudge,
        .reason = should_nudge
                      ? "title_suggestion_candidate_ready" // LCOV_EXCL_LINE: designated-initializer
                                                           // cleanup duplicate.
                      : "title_suggestion_not_actionable",
        .nudge = std::nullopt
    };
  } // LCOV_EXCL_LINE
  return {
      .accepted = false,
      .should_nudge = false,
      .reason = "unknown_candidate_kind",
      .nudge = std::nullopt
  };
}

std::string NudgeService::build_nudge_title(const NudgeCandidateInput& input) {
  if (input.kind == "card.title_only") return "Start this card";
  if (input.kind == "card.stuck_drafting") return "Unstick this draft";
  if (input.kind == "git.push_failed_repeated") return "Fix git push";
  if (input.kind == "card.title_suggestion") return "Suggest a title";
  return "Suggestion";
}

std::string NudgeService::build_nudge_body(const NudgeCandidateInput& input) {
  if (input.kind == "card.title_only") {
    const auto title = input.facts.value("title", "");
    std::ostringstream body;
    body << "You named this card \"" << title
         << "\" but it still only has a title. Draft an opening paragraph or a short outline next.";
    return body.str();
  }
  if (input.kind == "card.stuck_drafting") {
    const auto title = input.facts.value("title", "");
    std::ostringstream body;
    body << "You have been editing \"" << title
         << "\" for a while without getting far. Try writing three bullets first, then expand one.";
    return body.str();
  }
  if (input.kind == "git.push_failed_repeated") {
    const auto latest_status = input.facts.value("latest_status", "");
    std::ostringstream body;
    body << "Git push is still failing (" << latest_status
         << "). Check auth or remote setup before trying again.";
    return body.str();
  }
  if (input.kind == "card.title_suggestion") {
    return "Pick a clearer title for this card.";
  }
  return "No suggestion available.";
}

std::string NudgeService::build_nudge_prompt(
    const NudgeCandidateInput& input,
    const std::string& deterministic_body,
    const std::string& context_summary
) {
  std::ostringstream prompt;
  prompt << "Rewrite this app nudge for a local personal knowledge tool.\n";
  prompt << "Constraints:\n";
  prompt << "- Output exactly one short paragraph.\n";
  prompt << "- Keep it under 35 words.\n";
  prompt << "- Be concrete and helpful, not chatty.\n";
  prompt << "- Do not mention AI, models, or that this was rewritten.\n";
  prompt << "- Do not use markdown bullets.\n";
  prompt << "Candidate kind: " << input.kind << "\n";
  prompt << "Facts: " << input.facts.dump() << "\n";
  if (!context_summary.empty()) {
    prompt << "Context:\n" << context_summary << "\n";
  }
  prompt << "Fallback wording: " << deterministic_body << "\n";
  prompt << "Return only the rewritten body text.";
  return prompt.str();
}

std::optional<holder::llm::ResolvedRunnerModel> NudgeService::pick_local_model_for_nudges() const {
  if (runner_registry_ != nullptr) {
    try {
      holder::ai::AiLocalModelConfigRepo repo(db_);
      const auto cfg = repo.get();
      const auto configured = holder::llm::resolve_configured_runner_model(
          cfg.has_value() ? cfg->fast_model : std::nullopt,
          runner_registry_
      );
      if (configured.has_value() && configured->runner != nullptr) {
        const auto configured_status = configured->runner->status();
        const auto it = std::find_if(
            configured_status.models.begin(),
            configured_status.models.end(),
            [&](const holder::llm::LocalModel& model) {
              return model.name == configured->model_name;
            }
        );
        if (configured_status.available && it != configured_status.models.end()) {
          return configured;
        }
      }
    } catch (const std::exception& ex) {
      (void)ex;
      // Ignore config read failures and fall back to auto-pick.
    } // LCOV_EXCL_LINE
  }

  auto* runner = runner_registry_
                     ? runner_registry_->get_client(holder::llm::RunnerRegistry::kAutoLocalRunnerId)
                     : nullptr;
  if (runner == nullptr) return std::nullopt;
  const auto status = runner->status();
  if (!status.available || status.models.empty()) return std::nullopt;

  const holder::llm::LocalModel* best = nullptr;
  for (const auto& model : status.models) {
    if (best == nullptr) {
      best = &model;
      continue;
    }
    if (model.size > 0 && (best->size == 0 || model.size < best->size)) {
      best = &model;
    }
  }
  if (best == nullptr || best->name.empty()) return std::nullopt;
  return holder::llm::ResolvedRunnerModel{
      .runner_id = holder::llm::RunnerRegistry::kAutoLocalRunnerId,
      .model_name = best->name,
      .runner = runner,
  };
}

nlohmann::json NudgeService::build_nudge_meta_json(const NudgeCandidateInput& input) const {
  if (input.kind != "card.title_suggestion" || !input.card_id.has_value()) {
    return nlohmann::json::object();
  }

  using namespace holder::contract;
  using TitleOptions = std::vector<std::string>;
  using TitleObservation = planning::ObservationWithOutput<TitleOptions>;
  const auto body = load_card_body(db_, input.project_id, input.card_id.value()).value_or("");
  const auto current_title = input.facts.value("title", "");
  const Effect observes_title{std::nullopt, Observe{ObserveFactKind::TitleUsable}};
  const Effect observes_model{std::nullopt, Observe{ObserveFactKind::ModelReady}};
  const Condition needs_source_text{SourceTextAvailable{.value = true}, std::nullopt};
  const Condition needs_model{std::nullopt, Known{KnownFactKind::ModelReady}};
  const std::string model_binding = "card_title";
  std::optional<std::string> bound_model_ref;
  const auto observe_title = [](TitleOptions titles, std::string detail) -> TitleObservation {
    return {{UsableTitle{.value = titles.front()}}, std::move(detail), false, std::move(titles)};
  };

  std::vector<planning::ActionWithOutput<TitleOptions>> actions{
      {{"read_card_opening_title", {}, {observes_title}, 1},
       [&](const State&) -> TitleObservation {
         const auto title = title_from_card_opening(body, current_title);
         if (title.empty()) return {{}, "No usable opening heading."};
         return observe_title({title}, "Found a title in the opening heading.");
       }},
      {{"resolve_card_title_model", {needs_source_text}, {observes_model}, 2},
       [&](const State&) -> TitleObservation {
         const auto model = pick_local_model_for_nudges();
         if (!model || model->runner == nullptr) return {{}, "No local title model available."};
         bound_model_ref = llm::make_runner_model_ref(model->runner_id, model->model_name);
         return {{ReadyModel{.value = model_binding}}, "Local title model is available."};
       }},
      {{"generate_card_title", {needs_model}, {observes_title}, 10},
       [&](const State& state) -> TitleObservation {
         const auto& binding = planning::find<ReadyModel>(state)->value;
         if (binding != model_binding) return {{}, "No local title model for this binding."};
         const auto model = llm::resolve_configured_runner_model(bound_model_ref, runner_registry_);
         if (!model) return {{}, "The selected local title runner is no longer available."};
         auto titles = generate_card_titles(*model, current_title, body);
         if (titles.empty()) return {{}, "The model returned no usable titles."};
         if (titles.size() < 3) {
           for (const auto& fallback : deterministic_title_suggestions(body))
             add_unique_title(titles, fallback);
         }
         return observe_title(std::move(titles), "The model suggested titles.");
       }},
      {{"suggest_stock_card_titles", {}, {observes_title}, 20},
       [&](const State&) -> TitleObservation {
         return observe_title(deterministic_title_suggestions(body), "Used stock suggestions.");
       }},
  };

  const std::atomic<bool> stop{false};
  const auto result = planning::execute(
      {{SourceTextAvailable{.value = !trim_copy(body).empty()}}},
      {{{std::nullopt, Known{KnownFactKind::TitleUsable}}}},
      std::move(actions),
      stop
  );
  for (const auto& step : result.trace.steps)
    spdlog::debug("Card title planning action {}: {}", step.action_id, step.outcome);
  spdlog::debug("Card title planning finished: {}", result.trace.status);
  return {{"suggestions", result.output.value_or(TitleOptions{})}};
}

std::string NudgeService::build_nudge_body_with_runner(const NudgeCandidateInput& input) const {
  auto deterministic = build_nudge_body(input);
  if (input.kind == "card.title_suggestion") return deterministic;
  const auto target = pick_local_model_for_nudges();
  if (!target.has_value() || target->runner == nullptr) return deterministic;

  std::string generated;
  std::string error;
  const auto context_summary = build_nudge_context_summary(db_, input);
  const auto prompt = build_nudge_prompt(input, deterministic, context_summary);
  const bool ok = target->runner->stream_generate(
      target->model_name,
      prompt,
      "{}",
      [&](const std::string& chunk) {
        generated += chunk;
      },
      &error
  );
  if (!ok) return deterministic;

  auto trimmed = trim_copy(generated);
  if (trimmed.empty()) return deterministic;
  if (trimmed.size() > 240) return deterministic;

  const auto lowered = lower_copy(trimmed);
  if (lowered.find("current card") != std::string::npos ||
      lowered.find("sibling cards") != std::string::npos ||
      lowered.find("recent ai thread") != std::string::npos ||
      lowered.find("recent project card excerpts") != std::string::npos ||
      lowered.find("parent card") != std::string::npos ||
      lowered.find("fallback wording") != std::string::npos ||
      lowered.find("candidate kind") != std::string::npos ||
      lowered.find("facts:") != std::string::npos || lowered.find('\n') != std::string::npos ||
      lowered.find('#') != std::string::npos) {
    return deterministic;
  }

  if (!trimmed.empty() && trimmed.back() == '"') {
    return deterministic;
  }
  return trimmed;
}

std::string NudgeService::build_nudge_id(const NudgeCandidateInput& input) {
  std::ostringstream key;
  key << input.kind << '\n' << input.project_id << '\n';
  if (input.card_id.has_value()) key << input.card_id.value();
  key << '\n';
  if (input.basis_fingerprint.has_value()) key << input.basis_fingerprint.value();
  key << '\n';
  if (input.basis_commit.has_value()) key << input.basis_commit.value();
  return "nudge-" + fnv1a_hex(key.str());
}

std::string NudgeService::short_content_fingerprint(const std::string& content) {
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(content.data()), content.size(), digest);
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (int i = 0; i < 6; ++i) {
    out << std::setw(2) << static_cast<unsigned int>(digest[i]);
  }
  return out.str();
}

std::optional<std::string> NudgeService::access_load_card_body(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  return load_card_body(db, project_id, card_id);
}

std::vector<std::string> NudgeService::access_sibling_card_titles(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  return sibling_card_titles(db, project_id, card_id);
}

std::vector<holder::model::Card> NudgeService::access_sibling_cards(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  return sibling_cards(db, project_id, card_id);
}

std::string NudgeService::access_card_excerpt_line(
    holder::platform::Db& db,
    const std::string& project_id,
    const holder::model::Card& card
) {
  return card_excerpt_line(db, project_id, card);
}

std::vector<std::string> NudgeService::access_recent_project_card_excerpts(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::optional<std::string>& exclude_card_id,
    std::size_t limit
) {
  return recent_project_card_excerpts(db, project_id, exclude_card_id, limit);
}

std::optional<std::string> NudgeService::current_card_fingerprint(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& card_id
) {
  holder::project::ProjectRepo project_repo(db);
  holder::card::CardRepo card_repo(db);
  const auto project = project_repo.get(project_id);
  const auto card = card_repo.get(card_id);
  if (!project.has_value() || !card.has_value()) {
    return std::nullopt;
  }

  const auto raw = read_file(std::filesystem::path(project->root_path) / card->rel_path);
  if (!raw.has_value()) {
    return std::nullopt;
  }

  std::string plain = raw.value();
  if (project->privacy_mode == "encrypted_git") {
    if (!project->project_key_id.has_value() || project->project_key_id->empty()) {
      return std::nullopt;
    }
    try {
      plain = holder::privacy::decrypt_project_blob(
          project->project_id,
          project->project_key_id.value(),
          plain
      );
    } catch (...) {
      return std::nullopt;
    }
  }

  return short_content_fingerprint(holder::core::parse_card_file(plain).body);
}

std::optional<std::string> NudgeService::current_project_head_commit(
    holder::platform::Db& db,
    const std::string& project_id
) {
  holder::project::ProjectRepo project_repo(db);
  const auto project = project_repo.get(project_id);
  if (!project.has_value()) {
    return std::nullopt;
  }

  git_repository* repo = nullptr;
  if (git_repository_open(&repo, project->root_path.c_str()) != 0 || repo == nullptr) {
    return std::nullopt;
  }

  git_reference* head = nullptr;
  const int rc = git_repository_head(&head, repo);
  if (rc != 0 || head == nullptr) {
    git_repository_free(repo);
    return std::nullopt;
  }

  const git_oid* oid = git_reference_target(head);
  std::optional<std::string> out;
  if (oid != nullptr) {
    const char* text = git_oid_tostr_s(oid);
    if (text != nullptr && text[0] != '\0') {
      out = std::string(text);
    }
  }
  git_reference_free(head);
  git_repository_free(repo);
  return out;
}

bool NudgeService::is_stale(holder::platform::Db& db, const Nudge& nudge) {
  if (nudge.basis_fingerprint.has_value()) {
    if (!nudge.card_id.has_value()) return false;
    const auto current = current_card_fingerprint(db, nudge.project_id, nudge.card_id.value());
    if (current.has_value() && current.value() != nudge.basis_fingerprint.value()) {
      return true;
    }
  }

  if (nudge.basis_commit.has_value()) {
    const auto current = current_project_head_commit(db, nudge.project_id);
    if (current.has_value() && current.value() != nudge.basis_commit.value()) {
      return true;
    }
  }

  return false;
}

NudgeDecision NudgeService::evaluate_and_record(const NudgeCandidateInput& input) {
  auto decision = evaluate_candidate(input);
  if (!decision.accepted || !decision.should_nudge) {
    return decision;
  }

  AiNudgeRepo repo(db_);
  if (const auto existing = repo.find_active_exact_match(
          input.kind,
          input.project_id,
          input.card_id,
          input.basis_fingerprint,
          input.basis_commit
      );
      existing.has_value()) {
    decision.nudge = existing;
    return decision;
  }

  repo.dismiss_stale_variants(
      input.kind,
      input.project_id,
      input.card_id,
      input.basis_fingerprint,
      input.basis_commit
  );

  Nudge nudge{
      .nudge_id = build_nudge_id(input),
      .kind = input.kind,
      .project_id = input.project_id,
      .card_id = input.card_id,
      .title = build_nudge_title(input),
      .body = build_nudge_body_with_runner(input),
      .meta_json = build_nudge_meta_json(input),
      .basis_fingerprint = input.basis_fingerprint,
      .basis_commit = input.basis_commit,
      .created_at = input.created_at,
      .dismissed = false,
  };
  auto stored = repo.create_or_get(nudge);
  if (stored.dismissed) {
    decision.should_nudge = false;
    decision.reason = "nudge_already_dismissed";
    decision.nudge = std::nullopt;
    return decision;
  }
  decision.nudge = stored;
  return decision;
}

std::vector<Nudge> NudgeService::list(
    const std::string& project_id,
    const std::optional<std::string>& card_id
) {
  AiNudgeRepo repo(db_);
  const auto active = repo.list_active(project_id, card_id);
  std::vector<Nudge> out;
  out.reserve(active.size());
  for (const auto& nudge : active) {
    if (is_stale(db_, nudge)) {
      repo.dismiss(nudge.nudge_id);
      continue;
    }
    out.push_back(nudge);
  }
  return out;
}

bool NudgeService::dismiss(const std::string& nudge_id) {
  return AiNudgeRepo(db_).dismiss(nudge_id);
}

} // namespace holder::ai
