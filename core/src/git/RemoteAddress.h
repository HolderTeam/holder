#pragma once

#include <optional>
#include <string>

namespace holder::git {

// A remote as it may travel in a file: an http(s) remote loses any user and password in it, which
// could be a token. Other remotes, such as git@github.com:..., name only a user.
std::optional<std::string> remote_for_sharing(const std::optional<std::string>& url);

// Whether two addresses are the same repository reached in different ways: SSH on one device and
// HTTPS on another, say. Only the host and the path count.
bool same_repository(const std::string& a, const std::string& b);

} // namespace holder::git
