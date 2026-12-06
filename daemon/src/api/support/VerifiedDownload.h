#pragma once

#include <atomic>
#include <filesystem>
#include <string_view>

namespace holder::api::support {

void download_file(
    const char* url,
    long long expected_size,
    const std::filesystem::path& destination,
    std::atomic<long long>& received,
    const std::atomic<bool>& stop,
    long timeout_seconds = 0
);

bool matches_file_checksum(
    const std::filesystem::path& path,
    std::string_view expected,
    const std::atomic<bool>& stop
);

} // namespace holder::api::support
