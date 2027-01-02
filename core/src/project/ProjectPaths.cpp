#include "project/ProjectPaths.h"

#include "platform/PathText.h"
#include "text/Ascii.h"

#include <stdexcept>
#include <unordered_set>

namespace holder::core {

namespace {

constexpr std::size_t kLongestSlug = 64;

} // namespace

std::string slugify(const std::string& input) {
  std::string out;
  bool prev_dash = false;
  for (const char c : input) {
    const unsigned char ch = static_cast<unsigned char>(c);
    if (ch > 127) {
      continue;
    }
    if (holder::text::ascii::is_space(ch)) {
      if (!out.empty() && !prev_dash) {
        out.push_back('-');
        prev_dash = true;
      }
      continue;
    }
    if (holder::text::ascii::is_letter_or_digit(ch) || ch == '_' || ch == '-') {
      char lower = static_cast<char>(holder::text::ascii::to_lower(ch));
      if (lower == '-') {
        if (!out.empty() && !prev_dash) {
          out.push_back('-');
          prev_dash = true;
        }
      } else {
        out.push_back(lower);
        prev_dash = false;
      }
    }
  }
  // Windows allows 260 characters for a whole path, and Git needs some of them inside this folder.
  if (out.size() > kLongestSlug) out.resize(kLongestSlug);
  while (!out.empty() && out.back() == '-') {
    out.pop_back();
  }
  if (out.empty()) {
    out = "project";
  }
  return out;
} // LCOV_EXCL_LINE

std::string name_from_folder(const std::filesystem::path& root) {
  std::string name = path_to_utf8(root.filename());
  if (name.empty()) return "Project";

  for (char& ch : name) {
    if (ch == '-' || ch == '_') ch = ' ';
  }

  bool capitalize = true;
  for (char& ch : name) {
    if (holder::text::ascii::is_space(static_cast<unsigned char>(ch))) {
      capitalize = true;
      continue;
    }
    ch = capitalize
             ? static_cast<char>(holder::text::ascii::to_upper(static_cast<unsigned char>(ch)))
             : static_cast<char>(holder::text::ascii::to_lower(static_cast<unsigned char>(ch)));
    capitalize = false;
  }
  return name;
}

std::string unique_project_root(
    const std::filesystem::path& base_root,
    const std::string& slug,
    const std::vector<holder::model::Project>& existing
) {
  std::unordered_set<std::string> used;
  used.reserve(existing.size());
  for (const auto& project : existing) {
    used.insert(project.root_path);
  }

  for (int attempt = 1; attempt <= 1000; ++attempt) {
    std::string suffix;
    if (attempt > 1) {
      suffix = "-" + std::to_string(attempt);
    }
    const auto candidate = path_to_utf8((base_root / (slug + suffix)));
    if (used.find(candidate) != used.end()) {
      continue;
    }
    if (std::filesystem::exists(path_from_utf8(candidate))) {
      continue;
    }
    return candidate;
  }
  throw std::runtime_error("Unable to generate unique project root path.");
}

} // namespace holder::core
