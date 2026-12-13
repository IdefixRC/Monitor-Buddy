#pragma once
#include <ArduinoJson.h>
#include <stdint.h>

// One GitHub request per step, per repository: seven Actions run counts by
// status, then the open pull request count.
enum GithubStep : uint8_t {
  GH_STEP_SUCCESS, GH_STEP_FAILURE, GH_STEP_QUEUED, GH_STEP_RUNNING,
  GH_STEP_CANCELLED, GH_STEP_TIMED_OUT, GH_STEP_STARTUP_FAILURE,
  GH_STEP_PULLS,
  GH_STEP_COUNT
};

// The Actions `status` query value for a run step; nullptr for GH_STEP_PULLS.
const char *githubRunStatus(uint8_t step);

struct GithubCounts {
  int success = 0, failure = 0, queued = 0, running = 0;
  int cancelled = 0, timedOut = 0, startupFailure = 0;
  int pulls = 0;
};

// What one response means for the pass.
enum GithubResult : uint8_t {
  GH_RESULT_OK,           // 200: use the count
  GH_RESULT_REPO_ERROR,   // this repository is gone, renamed or out of the token's reach: skip it
  GH_RESULT_FATAL,        // bad token, rate limit, server or network trouble: retry the pass
};
GithubResult githubClassify(int httpStatus);

struct GithubProgress {
  uint8_t repo = 0, step = 0;
  uint8_t failedRepos = 0;
  GithubCounts counts;     // the repositories finished so far
  GithubCounts repoCounts; // the repository in progress; joins counts when it completes

  void reset();
  // Records the current step's count. True when the last repository is done.
  bool add(int count, uint8_t repoCount);
  // Drops the current repository, including counts it already gave. True when
  // it was the last one.
  bool skipRepo(uint8_t repoCount);
};

// A count response's total_count when it is a non-negative integer, else -1.
// A search must also say incomplete_results: false: one that timed out partway
// under-counts.
int githubTotalCount(JsonVariantConst doc, bool search);
