#pragma once

#include <chrono>

namespace holder::git {

/// Whether this libgit2 needs [limit_git_sockets]: before 1.9.3 its own time limit doesn't end a
/// wait for an SSH server that has gone silent. Only on Linux, where distributions have those.
bool git_sockets_need_limit();

/// Makes libgit2 connect through sockets of ours, which give up on a server once it has kept Git
/// waiting for [limit]. For the whole process. Only when [git_sockets_need_limit].
void limit_git_sockets(std::chrono::milliseconds limit);

} // namespace holder::git
