#pragma once

#include "card/CardPaths.h"
#include "git/GitRepo.h"

#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include <git2.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace holder::test {

// As Git for Windows does by default: the files a pull writes get Windows line endings, which Git
// doesn't have itself. Does that to these cards.
inline void use_windows_line_endings(
    const std::filesystem::path& root,
    const std::vector<std::string>& card_ids
) {
  git_repository* repo = nullptr;
  REQUIRE(git_repository_open(&repo, root.string().c_str()) == 0);
  git_config* config = nullptr;
  REQUIRE(git_repository_config(&config, repo) == 0);
  REQUIRE(git_config_set_bool(config, "core.autocrlf", 1) == 0);
  git_config_free(config);
  git_repository_free(repo);
  holder::git::GitRepo git;
  git.open_existing(root);
  for (const auto& id : card_ids) {
    const auto path = holder::core::card_rel_path(id);
    auto text = git.read_blob_at(git.head_oid().value(), path).value();
    for (auto at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + 2))
      text.insert(at, 1, '\r');
    std::ofstream(root / path, std::ios::binary) << text;
    // Notes the file's new size, as a pull does. Git has the same content as before.
    git.stage_path(path);
    REQUIRE(git.path_is_clean(path));
  }
}

} // namespace holder::test
