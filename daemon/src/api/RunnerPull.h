#pragma once

#include "api/HttpError.h"
#include "api/generated/DaemonTypes.h"

#include <stdexcept>
#include <string>

namespace holder::llm {
class RunnerRegistry;
struct RunnerPullJob;
} // namespace holder::llm

namespace holder::api {

// A pull job's status as the status route and the pull event stream report it.
RunnerPullJob pull_job_status(const holder::llm::RunnerPullJob& job, const std::string& runner_id);

struct RunnerNotConfigured : std::runtime_error {
  RunnerNotConfigured()
      : std::runtime_error("Runner not configured.") {}
};

struct PullJobNotFound : std::runtime_error {
  PullJobNotFound()
      : std::runtime_error("Pull job not found.") {}
};

// The runner is configured but not answering.
struct RunnerUnavailable : CodedError {
  RunnerUnavailable()
      : CodedError("runner_unavailable", "Local model runner unavailable.") {}
};

} // namespace holder::api
