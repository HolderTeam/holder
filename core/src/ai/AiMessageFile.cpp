#include "ai/AiMessageFile.h"

#include "git/GitRepo.h"
#include "platform/Fs.h"
#include "platform/PathText.h"
#include "privacy/ProjectPrivacy.h"
#include "project/ProjectManifest.h"

#include <spdlog/spdlog.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace holder::ai {
namespace {

constexpr const char* kFolders[] = {"ai_messages", "trash/ai_messages"};

std::optional<std::string> read_file(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) return std::nullopt;
  return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

std::string without_carriage_returns(std::string_view text) {
  std::string out(text);
  std::erase(out, '\r');
  return out;
}

// Where the same message is kept when it is in Trash, or when it no longer is.
std::string other_place(const std::string& path) {
  constexpr std::string_view kTrash = "trash/";
  return path.starts_with(kTrash) ? path.substr(kTrash.size()) : std::string(kTrash) + path;
}

const std::string& key_id(const holder::model::Project& project) {
  if (!project.project_key_id || project.project_key_id->empty())
    throw std::runtime_error("encrypted project has no key for its AI messages");
  return *project.project_key_id;
}

} // namespace

bool is_ai_message_encrypted(std::string_view raw) {
  return raw.starts_with("HolderPriv1\n") || raw.starts_with("HolderPriv1\r\n");
}

bool is_ai_message_path(const std::string& relative_path) {
  return relative_path.starts_with("ai_messages/") ||
         relative_path.starts_with("trash/ai_messages/");
}

std::string encode_ai_message_file(const holder::model::Project& project, const std::string& text) {
  if (project.privacy_mode != "encrypted_git") return text;
  return holder::privacy::encrypt_project_blob(project.project_id, key_id(project), text);
}

std::string decode_ai_message_file(const holder::model::Project& project, const std::string& raw) {
  if (project.privacy_mode != "encrypted_git" || !is_ai_message_encrypted(raw)) return raw;
  return holder::privacy::decrypt_project_blob(project.project_id, key_id(project), raw);
}

std::size_t encrypt_plain_ai_messages(
    holder::git::GitOps& git,
    const holder::model::Project& project
) {
  if (project.privacy_mode != "encrypted_git") return 0;
  const std::filesystem::path root = path_from_utf8(project.root_path);
  auto operation = git.lock_operation(root);
  if (std::filesystem::exists(root / holder::project::kPendingRecoveryPath)) return 0;

  // Both the last commit, which is what a push sends, and the files are looked at: they differ
  // when Holder was stopped before it committed. Everything is read, checked and encrypted before
  // anything is changed. A path with no bytes only has its file staged as it is, or its removal.
  std::map<std::string, std::optional<std::string>> changes;
  // Encrypted copies of messages that were on their way to or from Trash when Holder stopped.
  std::vector<std::string> moved;
  for (const auto* folder : kFolders) {
    holder::git::GitRepo::visit_head_files(
        root,
        folder,
        [&](const std::string& path, std::string_view committed) {
          if (!path.ends_with(".md") || is_ai_message_encrypted(committed)) return;
          holder::core::require_no_link_below(root, path_from_utf8(path));
          const auto file = read_file(root / path_from_utf8(path));
          if (!file || is_ai_message_encrypted(*file)) {
            changes[path] = std::nullopt;
            if (!file) {
              // Committing only the removal would leave the message in no commit.
              const auto other = other_place(path);
              const auto copy = read_file(root / path_from_utf8(other));
              if (copy && is_ai_message_encrypted(*copy)) {
                holder::core::require_no_link_below(root, path_from_utf8(other));
                moved.push_back(other);
              }
            }
            return;
          }
          // Git may have checked it out with other line endings, which nobody typed.
          const bool same = without_carriage_returns(*file) == without_carriage_returns(committed);
          changes[path] = encode_ai_message_file(project, same ? std::string(committed) : *file);
        }
    );
    if (!std::filesystem::exists(root / folder)) continue;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / folder)) {
      if (entry.is_symlink() || !entry.is_regular_file() || entry.path().extension() != ".md")
        continue;
      if (holder::privacy::left_by_the_system(path_to_utf8(entry.path().filename()))) continue;
      const auto path = path_to_generic_utf8(entry.path().lexically_relative(root));
      if (changes.contains(path)) continue;
      const auto file = read_file(entry.path());
      if (!file)
        throw std::runtime_error("failed to read AI message: " + path_to_utf8(entry.path()));
      if (is_ai_message_encrypted(*file)) continue;
      holder::core::require_no_link_below(root, path_from_utf8(path));
      changes[path] = encode_ai_message_file(project, *file);
    }
  }
  if (changes.empty()) return 0;

  git.open_for_writing(root);
  auto paths = moved;
  for (const auto& path : moved)
    git.stage_path(path_from_utf8(path));
  for (const auto& [path, bytes] : changes) {
    if (bytes) git.write_file(path_from_utf8(path), *bytes);
    if (std::filesystem::exists(root / path_from_utf8(path))) {
      git.stage_path(path_from_utf8(path));
      paths.push_back(path);
    } else {
      git.remove_path(path_from_utf8(path));
    }
  }
  holder::privacy::assert_encryption_index_paths_safe(project.root_path, paths);
  git.commit("Encrypt AI messages");
  spdlog::info("Encrypted {} AI messages in project {}", changes.size(), project.project_id);
  return changes.size();
}

} // namespace holder::ai
