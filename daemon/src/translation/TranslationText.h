#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace holder::translation {

// Return a translation-only copy if this page has likely physical line wraps.
// The extraction remains the authoritative text for reading, search and history.
std::optional<std::string> reflow_prose(std::string_view page, std::string_view language);

} // namespace holder::translation
