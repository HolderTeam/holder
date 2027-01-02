#pragma once

#include <filesystem>
#include <string>
#include <string_view>

// Paths as text, which is UTF-8 everywhere in Core: in its API, in the database, in Holder's files,
// and for SQLite and libgit2. On Windows, std::filesystem's own conversions to and from std::string
// use the region's encoding instead, and throw for letters it lacks. So don't use path::string() in
// Core, nor make a path of a std::string that can have more than ASCII. What the environment says,
// such as HOME, isn't UTF-8 there.

namespace holder {

inline std::filesystem::path path_from_utf8(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// As this system writes it: with backslashes on Windows.
inline std::string path_to_utf8(const std::filesystem::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}

// With "/" everywhere, as in Git and in Holder's files.
inline std::string path_to_generic_utf8(const std::filesystem::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

} // namespace holder
