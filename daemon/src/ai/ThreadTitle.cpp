#include "ai/ThreadTitle.h"

#include "ai/AiLocalModelConfigRepo.h"
#include "ai/AiThreadDurability.h"
#include "ai/AiThreadRepo.h"
#include "ai/TitleText.h"
#include "api/Contract.h"
#include "core/ActivityTracker.h"
#include "llm/RunnerModelRef.h"
#include "planning/Execution.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::ai {

using namespace title_text;

namespace {

std::string collapse_whitespace(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  bool in_space = false;
  for (const char ch : input) {
    if (std::isspace(static_cast<unsigned char>(ch))) {
      if (!out.empty() && !in_space) {
        out.push_back(' ');
      }
      in_space = true;
      continue;
    }
    out.push_back(ch);
    in_space = false;
  }
  return trim_copy(out);
}

// "Thread " and the time, from Desktop, or "AI Thread " and the start of an ID, from core's
// rebuild.
bool is_automatic_title(std::string_view title) {
  const auto rest_is = [&](std::string_view prefix, std::string_view allowed) {
    return title.size() > prefix.size() && title.starts_with(prefix) &&
           title.find_first_not_of(allowed, prefix.size()) == title.npos;
  };
  return rest_is("Thread ", "0123456789") || rest_is("AI Thread ", "0123456789abcdefABCDEF-");
}

bool should_refresh_thread_title(const std::string& current_title, const std::string& prompt) {
  const auto normalized_title = collapse_whitespace(current_title);
  if (normalized_title.empty()) return true;
  if (is_automatic_title(normalized_title)) return true;
  const auto prompt_seed = collapse_whitespace(std::string(utf8_prefix(prompt, 80)));
  return !prompt_seed.empty() && normalized_title == prompt_seed;
}

std::string model_prompt(const std::string& prompt, const std::string& assistant_text) {
  std::ostringstream prompt_ss;
  prompt_ss << "Write a short human-readable thread title for this conversation.\n";
  prompt_ss << "Constraints:\n";
  prompt_ss << "- Output only the title.\n";
  prompt_ss << "- Keep it under 7 words.\n";
  prompt_ss << "- No quotes, no markdown, no trailing punctuation.\n";
  prompt_ss << "User:\n" << utf8_prefix(prompt, 600) << "\n\n";
  if (!assistant_text.empty()) {
    prompt_ss << "Assistant:\n" << utf8_prefix(assistant_text, 600) << "\n\n";
  }
  prompt_ss << "Title:";

  return prompt_ss.str();
}

// The title in a model's answer, or empty.
std::string title_from_model(const std::string& generated) {
  const auto title = clean_title_text(collapse_whitespace(generated));
  if (!valid_suggested_title(title)) return {};
  if (title.find(':') != std::string::npos) return {};
  if (title.rfind("User", 0) == 0 || title.rfind("Assistant", 0) == 0 ||
      title.rfind("Title", 0) == 0) {
    return {};
  }
  return title;
}

void save_thread_title(
    holder::platform::Db& db,
    holder::model::AiThread thread,
    const std::string& title,
    long long updated_at
) {
  if (title == thread.title) return;
  write_ai_metadata(db, thread.project_id, [&] {
    AiThreadRepo repo(db);
    auto current = repo.get(thread.thread_id);
    if (!current || current->project_id != thread.project_id || current->title != thread.title)
      return;
    current->title = title;
    current->updated_at = std::max<long long>(updated_at, current->updated_at);
    repo.update_title(current->thread_id, title, current->updated_at);
    persist_ai_thread(db, *current);
  });
}

using TitleAction = planning::ActionWithOutput<std::string>;
using TitleObservation = planning::ObservationWithOutput<std::string>;

const contract::Effect kObservesTitle{
    std::nullopt,
    contract::Observe{contract::ObserveFactKind::TitleUsable}
};

TitleObservation observe_title(std::string title, std::string found, std::string missing) {
  if (title.empty()) return {{}, std::move(missing)};
  return {{contract::UsableTitle{.value = title}}, std::move(found), false, std::move(title)};
}

// Runs [actions] in order of cost until one gives a usable title.
planning::ExecutionWithOutput<std::string> plan_title(std::vector<TitleAction> actions) {
  const std::atomic<bool> stop{false};
  auto result = planning::execute(
      {{contract::SourceTextAvailable{.value = true}}},
      {{{std::nullopt, contract::Known{contract::KnownFactKind::TitleUsable}}}},
      std::move(actions),
      stop
  );
  for (const auto& step : result.trace.steps)
    spdlog::debug("Thread title planning action {}: {}", step.action_id, step.outcome);
  spdlog::debug("Thread title planning finished: {}", result.trace.status);
  return result;
}

} // namespace

std::optional<std::string> title_thread_from_prompt(
    holder::platform::Db& db,
    const std::optional<std::string>& thread_id,
    const std::string& prompt,
    long long updated_at
) {
  if (!thread_id) return std::nullopt;
  const auto thread = AiThreadRepo(db).get(*thread_id);
  if (!thread || !should_refresh_thread_title(thread->title, prompt)) return std::nullopt;

  bool stopgap = false;
  const auto result = plan_title({
      {{"read_prompt_heading", {}, {kObservesTitle}, 1},
       [&](const contract::State&) {
         return observe_title(
             title_from_opening_heading(prompt, ""),
             "Found a title in the prompt's heading.",
             "The prompt does not open with a usable heading."
         );
       }},
      {{"read_prompt_sentence", {}, {kObservesTitle}, 2},
       [&](const contract::State&) {
         return observe_title(
             title_from_opening_sentence(prompt),
             "The prompt's opening sentence is a title.",
             "The prompt's opening sentence is not a usable title."
         );
       }},
      {{"use_first_prompt_words", {}, {kObservesTitle}, 20},
       [&](const contract::State&) {
         stopgap = true;
         auto title = first_words_title(prompt, 8);
         if (!valid_suggested_title(title)) title.clear();
         return observe_title(
             std::move(title),
             "Used the prompt's first words.",
             "The prompt has no words to use."
         );
       }},
  });
  const auto title = result.output.value_or(thread->title);
  try {
    save_thread_title(db, *thread, title, updated_at);
  } catch (const std::exception& ex) {
    // Another program may have the project locked. The answer is saved, so the run hasn't failed.
    spdlog::warn("Cannot save AI thread title: {}", ex.what());
  }
  return stopgap ? std::optional(title) : std::nullopt;
}

void improve_thread_title(
    holder::platform::Db& db,
    holder::llm::RunnerRegistry* runner_registry,
    holder::llm::RunnerClient* runner,
    const std::string& thread_id,
    const std::string& stopgap,
    const std::string& prompt,
    const std::string& reply,
    long long updated_at
) {
  // A daemon started with --idle-exit must not stop while the model writes a title.
  const auto activity_scope = holder::core::activity().begin();
  try {
    const std::atomic<bool> stop{false};
    const auto request = model_prompt(prompt, reply);
    const auto ask = [&](llm::RunnerClient* client, std::optional<std::string_view> model) {
      // Long enough to load a model over the one that has just answered.
      constexpr auto timeout = std::chrono::seconds(30);
      const auto answer = client != nullptr
                              ? client->generate_local_suggestion(request, stop, model, timeout)
                              : std::nullopt;
      return observe_title(
          title_from_model(answer.value_or("")),
          "The model suggested a title.",
          "No model, or no usable title from it."
      );
    };
    const auto result = plan_title({
        {{"ask_fast_model_for_title", {}, {kObservesTitle}, 5},
         [&](const contract::State&) {
           const auto config = AiLocalModelConfigRepo(db).get();
           const auto fast = llm::resolve_configured_runner_model(
               config ? config->fast_model : std::nullopt,
               runner_registry
           );
           return fast ? ask(fast->runner, fast->model_name) : ask(nullptr, std::nullopt);
         }},
        {{"ask_installed_model_for_title", {}, {kObservesTitle}, 10},
         [&](const contract::State&) {
           return ask(runner, std::nullopt);
         }},
    });
    if (!result.output) return;
    // Someone may have renamed or deleted the thread while the model was working.
    const auto thread = AiThreadRepo(db).get(thread_id);
    if (thread && thread->title == stopgap)
      save_thread_title(db, *thread, *result.output, updated_at);
  } catch (const std::exception& ex) {
    // The run is already complete: a title is not worth failing it for.
    spdlog::warn("Cannot improve AI thread title: {}", ex.what());
  }
}

} // namespace holder::ai
