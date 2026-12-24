#pragma once

#include <stdexcept>
#include <string>

namespace holder::model {

// A card's file that can't be changed safely, since its front matter can't be read or is another
// card's. It is left as it is, for someone to fix; the message names the file.
struct CardFileError : std::runtime_error {
  CardFileError(const std::string& rel_path, const std::string& problem)
      : std::runtime_error(rel_path + ": " + problem + ". Fix the file, then try again.") {}
};

} // namespace holder::model
