#include "api/ScriptRoutes.h"

#include "api/Contract.h"
#include "api/generated/DaemonTypes.h"
#include "capi/Context.h"
#include "index/FtsIndexer.h"
#include "scripts/ScriptText.h"
#include "scripts/Scripts.h"

#include <algorithm>
#include <utility>

namespace holder::api {
namespace {

using scripts::Script;
using scripts::ScriptNotFound;
using scripts::ScriptUnavailable;

constexpr int kPage = 200;

ScriptRun describe(const scripts::ScriptRun& run) {
  return {run.run_id, run.card_id, run.started_at, run.ended_at, run.status};
}

scripts::Scripts& require(scripts::Scripts* all) {
  if (!all) throw ScriptUnavailable("Scripts can't run here.");
  return *all;
}

// Reads from the project, in the words of these routes.
template <typename Read> auto from_project(platform::Db& db, const Read& read) {
  index::FtsIndexer fts(db);
  holder_context core(db, fts);
  try {
    return read(core);
  } catch (const contract::NotFound&) {
    throw ScriptNotFound("There is no such script.");
  } catch (const contract::Error& error) {
    throw ScriptUnavailable(error.what());
  }
}

struct Found {
  std::string revision;
  std::string title;
  std::string content;
  std::optional<std::string> code;
  Script script;
};

Found describe_card(
    const std::string& project_id,
    const std::string& card_id,
    std::string revision,
    std::string title,
    std::string content
) {
  auto code = scripts::script_code(content);
  Script script{project_id, card_id, code.value_or("")};
  return {
      std::move(revision),
      std::move(title),
      std::move(content),
      std::move(code),
      std::move(script)
  };
}

Found find(platform::Db& db, const std::string& project_id, const std::string& card_id) {
  return from_project(db, [&](holder_context& core) {
    auto card = contract::get_card(core, project_id, card_id);
    if (card.card_type != "script") throw contract::NotFound("not a script");
    return describe_card(
        project_id,
        card_id,
        std::move(card.revision),
        std::move(card.title),
        std::move(card.content)
    );
  });
}

ScriptSummary summarize(const scripts::ScriptRunner& runner, const Found& found) {
  const auto allowed = runner.permission(found.script);
  const auto runs = runner.runs(found.script.project_id, found.script.card_id);
  ScriptSummary summary;
  summary.card_id = found.script.card_id;
  summary.revision = found.revision;
  summary.title = found.title;
  summary.description = scripts::script_description(found.content);
  summary.permission = !allowed                                           ? "none"
                       : found.code && allowed->code == found.script.code ? "allowed"
                                                                          : "changed";
  if (!runs.empty()) summary.last_run = describe(runs.front());
  return summary;
}

ScriptDetails detail(const scripts::ScriptRunner& runner, const Found& found) {
  ScriptDetails details;
  details.script = summarize(runner, found);
  details.code = found.code;
  if (const auto allowed = runner.permission(found.script)) {
    details.allowed_code = allowed->code;
    details.allowed_at = allowed->allowed_at;
  }
  for (const auto& run : runner.runs(found.script.project_id, found.script.card_id))
    details.runs.push_back(describe(run));
  return details;
}

ScriptRunDetails run_details(const scripts::ScriptRunner& runner, const std::string& run_id) {
  const auto run = runner.find(run_id);
  if (!run) throw ScriptNotFound("There is no such run.");
  return {describe(*run), runner.code(run_id), runner.output(run_id)};
}

} // namespace

ScriptList list_scripts(platform::Db& db, scripts::Scripts* all, std::string project_id) {
  const auto& runner = require(all).runner;
  return from_project(db, [&](holder_context& core) {
    ScriptList listed;
    std::optional<std::string> cursor;
    do {
      const auto page = contract::list_cards(
          core,
          project_id,
          std::nullopt,
          std::nullopt,
          contract::ListCardsOrder::TitleAsc,
          kPage,
          cursor,
          true,
          false,
          contract::ListCardsCardType::Script
      );
      for (const auto& card : page.items) {
        listed.scripts.push_back(summarize(
            runner,
            describe_card(
                project_id,
                card.card_id,
                card.revision.value_or(""),
                card.title,
                card.content.value_or("")
            )
        ));
      }
      cursor = page.next_cursor;
    } while (cursor);
    return listed;
  });
}

ScriptDetails get_script(
    platform::Db& db,
    scripts::Scripts* all,
    std::string project_id,
    std::string card_id
) {
  return detail(require(all).runner, find(db, project_id, card_id));
}

ScriptDetails allow_script(
    platform::Db& db,
    scripts::Scripts* all,
    std::string project_id,
    std::string card_id,
    ScriptPermission permission
) {
  auto& runner = require(all).runner;
  const auto found = find(db, project_id, card_id);
  // Somebody allowed what they saw, which another device may have changed meanwhile.
  if (!found.code || *found.code != permission.code)
    throw scripts::ScriptBusy("The script has changed. Look at it again before you allow it.");
  runner.allow(found.script);
  return detail(runner, found);
}

ScriptDetails forbid_script(
    platform::Db& db,
    scripts::Scripts* all,
    std::string project_id,
    std::string card_id
) {
  auto& runner = require(all).runner;
  const auto found = find(db, project_id, card_id);
  runner.forbid(found.script);
  return detail(runner, found);
}

ScriptRun run_script(
    platform::Db& db,
    scripts::Scripts* all,
    std::string project_id,
    std::string card_id
) {
  auto& runner = require(all).runner;
  const auto found = find(db, project_id, card_id);
  if (!found.code) throw scripts::ScriptNotAllowed("The card has no Python to run.");
  return describe(runner.run(found.script));
}

ScriptRunDetails get_script_run(scripts::Scripts* all, std::string run_id) {
  return run_details(require(all).runner, run_id);
}

ScriptRunDetails stop_script_run(scripts::Scripts* all, std::string run_id) {
  auto& runner = require(all).runner;
  runner.stop(run_id);
  return run_details(runner, run_id);
}

} // namespace holder::api
