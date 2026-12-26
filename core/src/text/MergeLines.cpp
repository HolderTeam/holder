#include "text/MergeLines.h"

#include <git2.h>

namespace holder::text {

std::optional<std::string> merge_lines(
    const std::string& base,
    const std::string& mine,
    const std::string& theirs
) {
  // libgit2 keeps a process-wide reference count; take one for good, as GitRepo does.
  static const int initialized = git_libgit2_init();
  (void)initialized;
  const auto input = [](const std::string& text) {
    git_merge_file_input in{};
    git_merge_file_input_init(&in, GIT_MERGE_FILE_INPUT_VERSION);
    in.ptr = text.data();
    in.size = text.size();
    return in;
  };
  const auto ancestor = input(base);
  const auto ours = input(mine);
  const auto other = input(theirs);
  git_merge_file_options options{};
  git_merge_file_options_init(&options, GIT_MERGE_FILE_OPTIONS_VERSION);
  options.flags = GIT_MERGE_FILE_DEFAULT;
  git_merge_file_result result{};
  if (git_merge_file(&result, &ancestor, &ours, &other, &options) < 0) {
    // LCOV_EXCL_START - libgit2 fails here only when it cannot allocate.
    git_merge_file_result_free(&result);
    return std::nullopt;
    // LCOV_EXCL_STOP
  }
  std::optional<std::string> merged;
  if (result.automergeable) merged.emplace(result.ptr, result.len);
  git_merge_file_result_free(&result);
  return merged;
}

} // namespace holder::text
