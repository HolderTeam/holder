#pragma once

namespace holder::platform {

// On Windows, spdlog's own default logger looks up stdout's handle once and writes to that number
// for good. When a program replaces stdout, Windows can give the number to the next file it opens,
// and log lines then go into that file: they have damaged Holder's database (#137). This gives the
// default logger an output that asks for stdout each time. A logger the host has chosen stays,
// and other systems need nothing. It only works when Core and the program share one C runtime, as
// Holder's Windows builds do (vcpkg's x64-windows, not x64-windows-static).
void follow_stdout_when_logging();

} // namespace holder::platform
