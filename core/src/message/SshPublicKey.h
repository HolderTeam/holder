// OpenSSH public keys, as a device request carries them: "type base64", without a comment.
#pragma once

#include <array>
#include <string>
#include <string_view>

namespace holder::message {

// Every key type a device may ask to be added with.
inline constexpr std::array<std::string_view, 7> kSshKeyTypes{
    "ssh-ed25519",
    "ssh-rsa",
    "ecdsa-sha2-nistp256",
    "ecdsa-sha2-nistp384",
    "ecdsa-sha2-nistp521",
    "sk-ssh-ed25519@openssh.com",
    "sk-ecdsa-sha2-nistp256@openssh.com",
};

// Whether [base64] is a complete key of [type], with nothing missing or left over.
bool is_complete_ssh_key(std::string_view type, std::string_view base64);

// The fingerprint of [key], a complete "type base64" key, as ssh-keygen -l and GitHub show it.
std::string ssh_key_fingerprint(const std::string& key);

} // namespace holder::message
