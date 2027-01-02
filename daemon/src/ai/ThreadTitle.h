#pragma once

#include "index/FtsIndexer.h"
#include "llm/RunnerRegistry.h"
#include "platform/Db.h"

#include <optional>
#include <string>

namespace holder::ai {

// Gives a thread that still has its automatic name a title from [prompt], without a model.
// Returns the title when it is only the prompt's first words, for improve_thread_title.
std::optional<std::string> title_thread_from_prompt(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::optional<std::string>& thread_id,
    const std::string& prompt,
    long long updated_at
);

// Replaces [stopgap] with a title from a local model, if there is one: the configured fast model,
// or else one [runner] has. Loading a model takes a while, so call it once the reply is complete.
// It does not throw.
void improve_thread_title(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    holder::llm::RunnerRegistry* runner_registry,
    holder::llm::RunnerClient* runner,
    const std::string& thread_id,
    const std::string& stopgap,
    const std::string& prompt,
    const std::string& reply,
    long long updated_at
);

} // namespace holder::ai
