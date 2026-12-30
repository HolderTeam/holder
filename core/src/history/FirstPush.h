#pragma once

#include "model/Project.h"

#include <cstddef>
#include <filesystem>

// Older versions of Holder left two things unencrypted in an encrypted project's commits: the names
// of cards, files, storage locations and devices, in Git's commit messages, and what people and AI
// wrote to each other. Before its first push nobody else has those commits, so that is the one time
// they can be replaced without breaking anything.
namespace holder::history {

// Whether another copy of this project's commits may exist, as far as its Git folder shows. Notes
// it there when it finds so: a project whose remote was removed or changed looks new otherwise.
// Call it before each fetch, as a fetch from an empty repository can wipe the traces of an earlier
// one, and after anything was sent or received.
bool may_be_shared(const std::filesystem::path& root);

// Replaces the commits of a project that was never pushed: their messages have IDs where they had
// names, unless its people chose names, and AI messages in them are encrypted. Every commit stays,
// with its author, dates and what its files say. Returns how many commits had something to hide.
// Does nothing for a project that may be shared or isn't encrypted. Under the project's lock, and
// after encrypt_plain_ai_messages (ai/AiMessageFile.h): the last commit has to be safe already.
//
// The branch moves in one step once every new commit is written, so stopping partway changes
// nothing. The project's files, and what is staged, aren't touched.
std::size_t clean_before_first_push(const holder::model::Project& project);

// The same once the first fetch of a project that wasn't shared before it has brought something:
// the folder was copied to another device before either synced, and the other one came first. Its
// commits were cleaned like this, which gives the same ones here, so the two can be joined as
// usual. Does nothing when the remote has the commits that would change, as they are.
std::size_t clean_before_first_pull(const holder::model::Project& project);

} // namespace holder::history
