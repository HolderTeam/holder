#pragma once

namespace holder::platform {

// Lowers the calling thread's scheduling priority, for work nobody waits on, such as derived
// data. Best effort: where the system refuses, the thread keeps its priority.
void lower_current_thread_priority();

} // namespace holder::platform
