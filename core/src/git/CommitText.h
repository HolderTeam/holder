#pragma once

#include <string>
#include <string_view>

namespace holder::git {

/// Text or a file name from a Git repository, as valid UTF-8. Git keeps the bytes it was given, so
/// older tools can have left another encoding. Valid UTF-8 stays as it is. Anything else is read as
/// Windows-1252, which includes Latin-1's letters: "Amélie" comes out right, other encodings show
/// the wrong letters, and text that differs still differs.
std::string readable_text(std::string_view text);

} // namespace holder::git
