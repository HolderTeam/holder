#pragma once

#include "git/GitOps.h"
#include "model/Project.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace holder::ai {

// Whether a project path holds an AI message, live or in Trash.
bool is_ai_message_path(const std::string& relative_path);

// A message file's bytes, encrypted when the project is. Throws when the project has no key.
std::string encode_ai_message_file(const holder::model::Project& project, const std::string& text);

// A message file's text. Older versions of Holder saved messages unencrypted even in an encrypted
// project, so such a file is read as it is.
std::string decode_ai_message_file(const holder::model::Project& project, const std::string& raw);

// Whether a message file's bytes are encrypted.
bool is_ai_message_encrypted(std::string_view raw);

// Encrypts the messages an older version of Holder saved unencrypted in an encrypted project, in a
// commit of its own, and returns how many there were. That includes any whose encryption was
// interrupted before it was committed. Call it before a push. Earlier commits still
// hold the unencrypted text, unless history/FirstPush.h can still change them. Does nothing while a
// recovered project waits for its first pull.
std::size_t encrypt_plain_ai_messages(
    holder::git::GitOps& git,
    const holder::model::Project& project
);

} // namespace holder::ai
