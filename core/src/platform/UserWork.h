#pragma once

// People's work, as derived work sees it: whether a save, or other work someone waits for, is
// queued or running in this process. Derived work, such as counting a project's terms, asks
// between small pieces and stops early when it is, so it never holds people up for longer than
// one piece. The host answers through holder_register_user_work; without one, nothing waits.

#include <functional>

namespace holder::platform {

// Replaces the check for this process; an empty function means nothing is ever waiting.
void set_user_work(std::function<bool()> waiting);

// Whether people's work is waiting. A check that fails counts as nothing waiting.
bool user_work_waiting();

} // namespace holder::platform
