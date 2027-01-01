#pragma once

#include <string>
#include <vector>

namespace holder::llm {

struct ChatTurn;

struct SuggestionOptions {
  std::string format;
  int max_tokens = 80;
};

struct LocalModel {
  std::string name;
  std::string digest;
  long long size = 0;
  std::string modified_at;
};

struct RunnerStatus {
  bool available = false;
  bool spawn_attempted = false;
  long long last_checked = 0;
  std::string version;
  std::string error;
  std::vector<LocalModel> models;
};

struct RunnerPullProgress {
  long long completed = 0;
  long long total = 0;
  double percent = 0.0;
  std::string stage;
};

struct RunnerPullJob {
  std::string job_id;
  std::string model;
  std::string status;
  RunnerPullProgress progress;
  long long updated_at = 0;
  std::string error;
};

// Whether a pull is still in progress, rather than completed or failed.
inline bool pull_job_active(const RunnerPullJob& job) {
  return job.status == "queued" || job.status == "downloading" || job.status == "verifying";
}

} // namespace holder::llm
