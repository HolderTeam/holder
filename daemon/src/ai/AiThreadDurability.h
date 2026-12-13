#pragma once

#include "model/AiThread.h"
#include "platform/Db.h"

#include <cstddef>
#include <filesystem>
#include <string>

namespace holder::ai {

std::filesystem::path checked_ai_thread_manifest_path(
    const std::filesystem::path& root,
    const std::string& thread_id
);

void persist_ai_thread(
    holder::platform::Db& db,
    const holder::model::AiThread& thread,
    const std::string& commit_message = "Update AI thread metadata"
);
void remove_ai_thread_manifest(holder::platform::Db& db, const holder::model::AiThread& thread);
std::size_t backfill_ai_thread_manifests(holder::platform::Db& db);

} // namespace holder::ai
