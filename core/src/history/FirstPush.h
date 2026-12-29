#pragma once

#include "model/Project.h"

#include <cstddef>
#include <filesystem>

// Older versions of Holder wrote the names of cards, files, storage locations and devices into
// Git's commit messages, which are never encrypted. Before an encrypted project's first push nobody
// else has its commits, so that is the one time they can be reworded without breaking anything.
namespace holder::history {

// Whether another copy of this project's commits may exist, as far as its Git folder shows. Notes
// it there when it finds so: a project whose remote was removed or changed looks new otherwise.
// Call it before each fetch, as a fetch from an empty repository can wipe the traces of an earlier
// one, and after anything was sent or received.
bool may_be_shared(const std::filesystem::path& root);

// Rewords the commits of a project that was never pushed, so they have IDs where they had names.
// Every commit stays, with its files, author and dates; only its message and ID change. Returns how
// many messages changed. Does nothing for a project that may be shared, isn't encrypted, or whose
// people chose names in its history. Under the project's lock.
//
// The branch moves in one step once every new commit is written, so stopping partway changes
// nothing. The files, and what is staged, aren't touched.
std::size_t reword_before_first_push(const holder::model::Project& project);

} // namespace holder::history
