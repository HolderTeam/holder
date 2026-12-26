#include "ai/AiMessageFile.h"

#include "platform/Fs.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"

#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace holder::ai {
namespace {

constexpr const char* kFolders[] = {"ai_messages", "trash/ai_messages"};

bool is_encrypted(std::string_view raw) {
  return raw.starts_with("HolderPriv1\n") || raw.starts_with("HolderPriv1\r\n");
}

const std::string& key_id(const holder::model::Project& project) {
  if (!project.project_key_id || project.project_key_id->empty())
    throw std::runtime_error("encrypted project has no key for its AI messages");
  return *project.project_key_id;
}

} // namespace

bool is_ai_message_path(const std::string& relative_path) {
  return relative_path.starts_with("ai_messages/") ||
         relative_path.starts_with("trash/ai_messages/");
}

std::string encode_ai_message_file(const holder::model::Project& project, const std::string& text) {
  if (project.privacy_mode != "encrypted_git") return text;
  return holder::privacy::encrypt_project_blob(project.project_id, key_id(project), text);
}

std::string decode_ai_message_file(const holder::model::Project& project, const std::string& raw) {
  if (project.privacy_mode != "encrypted_git" || !is_encrypted(raw)) return raw;
  return holder::privacy::decrypt_project_blob(project.project_id, key_id(project), raw);
}

std::size_t encrypt_plain_ai_messages(
    holder::git::GitOps& git,
    const holder::model::Project& project
) {
  if (project.privacy_mode != "encrypted_git") return 0;
  const std::filesystem::path root = project.root_path;
  auto operation = git.lock_operation(root);
  if (std::filesystem::exists(root / holder::project::kPendingRecoveryPath)) return 0;

  // Everything is read, checked and encrypted before anything is changed.
  std::vector<std::pair<std::string, std::string>> writes;
  for (const auto* folder : kFolders) {
    if (!std::filesystem::exists(root / folder)) continue;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / folder)) {
      if (entry.is_symlink() || !entry.is_regular_file() || entry.path().extension() != ".md")
        continue;
      std::ifstream input(entry.path(), std::ios::binary);
      if (!input) throw std::runtime_error("failed to read AI message: " + entry.path().string());
      const std::string raw{
          std::istreambuf_iterator<char>(input),
          std::istreambuf_iterator<char>()
      };
      if (is_encrypted(raw)) continue;
      auto path = entry.path().lexically_relative(root).generic_string();
      holder::core::require_no_link_below(root, path);
      writes.emplace_back(std::move(path), encode_ai_message_file(project, raw));
    }
  }
  if (writes.empty()) return 0;

  git.open_for_writing(root);
  std::vector<std::string> paths;
  for (const auto& [path, bytes] : writes) {
    git.write_file(path, bytes);
    git.stage_path(path);
    paths.push_back(path);
  }
  holder::privacy::assert_encryption_index_paths_safe(project.root_path, paths);
  git.commit("Encrypt AI messages");
  spdlog::info("Encrypted {} AI messages in project {}", writes.size(), project.project_id);
  return writes.size();
}

} // namespace holder::ai
