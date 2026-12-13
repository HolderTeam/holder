#pragma once

#include <filesystem>
#include <memory>

namespace holder::platform {

// Prepare removal of a managed file relative to an owner-selected root.
// The root may be an alias. Links beneath it are rejected, and remove()
// operates through handles acquired during preparation.
class ProjectFileRemoval {
 public:
  ProjectFileRemoval(const std::filesystem::path& root, const std::filesystem::path& relative);
  ~ProjectFileRemoval();

  bool found() const;
  bool remove();

 private:
  struct Native;
  std::unique_ptr<Native> native_;
};

} // namespace holder::platform
