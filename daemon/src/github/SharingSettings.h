#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace holder::github {

// This device's choices about sharing, kept in a file beside the database, which can be rebuilt.
class SharingSettings {
 public:
  explicit SharingSettings(std::filesystem::path path);

  // Whether devices may be added to this project's repository without asking: off until the owner
  // turns it on, for that project and that repository. Off too when the file can't be read.
  bool automatic_approval(const std::string& project_id, const std::string& repository) const;
  // Throws std::runtime_error when the choice can't be saved.
  void set_automatic_approval(
      const std::string& project_id,
      const std::string& repository,
      bool on
  );

 private:
  using Choice = std::pair<std::string, std::string>; // project, repository in lower case

  std::vector<Choice> read() const;

  std::filesystem::path path_;
  mutable std::mutex mutex_;
};

} // namespace holder::github
