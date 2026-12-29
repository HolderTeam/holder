#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace holder::git {

// A remote as it may travel in a file: an http(s) remote loses any user and password in it, which
// could be a token. Other remotes, such as git@github.com:..., name only a user.
std::optional<std::string> remote_for_sharing(const std::optional<std::string>& url);

// Whether two addresses are the same repository: written differently, or reached over SSH on one
// device and the web on another, when only the host and the path count. Another port is another
// server, and so is http in place of https.
bool same_repository(const std::string& a, const std::string& b);

// Where an SSH remote connects: its host, in lower case and without brackets, and its port.
// Nothing for any other kind of remote.
std::optional<std::pair<std::string, int>> ssh_server(const std::string& url);
// An SSH address with its server's name in lower case, as known_hosts has it: libgit2 looks for the
// name exactly as written. Any other address is unchanged.
std::string with_known_name(const std::string& url);
// Other ways to write the name ssh_server gives, which known_hosts won't have. Which of them work
// depends on the system.
std::vector<std::string> other_spellings(const std::string& host);
// An SSH address with its server's name written as [name], one of those.
std::string with_server_name(const std::string& url, const std::string& name);

} // namespace holder::git
