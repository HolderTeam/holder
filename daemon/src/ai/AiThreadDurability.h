#pragma once

#include "model/AiThread.h"
#include "platform/Db.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>

namespace holder::ai {

std::filesystem::path checked_ai_thread_manifest_path(
    const std::filesystem::path& root,
    const std::string& thread_id
);

// Mutations whose project file is rendered from the changed database rows.
void write_ai_metadata(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::function<void()>& change
);
void create_ai_thread(holder::platform::Db& db, const holder::model::AiThread& thread);

void persist_ai_thread(
    holder::platform::Db& db,
    const holder::model::AiThread& thread,
    const std::string& commit_message = "Update AI thread metadata"
);
// Removes every file of a thread: its messages, its saved state and its manifest.
void remove_ai_thread_files(holder::platform::Db& db, const holder::model::AiThread& thread);
std::size_t backfill_ai_thread_manifests(holder::platform::Db& db);

} // namespace holder::ai
