#pragma once

#include "git/PushResult.h"
#include "git/RemoteProbe.h"

#include <chrono>

// Git's network operations in a process of their own, which Holder can end when it hangs or
// survive when it crashes (#1072). Holder starts itself with this argument, once for each
// operation, and they talk in lines of JSON over the helper's input and output:
//
//   to the helper:   the request, then an answer to each question
//   from the helper: {"progress": true} while a transfer moves on, {"ask": …} for credentials,
//                    and last {"result": …} or {"error": …}
//
// The input closing tells the helper that Holder has gone or has its result.
namespace holder::git {

inline constexpr const char* kGitHelperArgument = "--git-helper";

// How often the helper reports progress at most.
inline constexpr std::chrono::milliseconds kGitHelperReports{200};

// Does the one operation asked for on the standard input. Returns the exit code.
int run_git_helper();

} // namespace holder::git
