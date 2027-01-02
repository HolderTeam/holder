#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace holder::scripts {

// The program in a script's card: its first block of Python, or nothing when there is none.
std::optional<std::string> script_code(std::string_view card);

// What it says it does: the first paragraph, without titles and tags of its own, before the code.
std::string script_description(std::string_view card);

} // namespace holder::scripts
