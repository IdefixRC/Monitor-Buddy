#include "github.h"

const char *githubRunStatus(uint8_t step) {
  static const char *const statuses[] = {
    "success", "failure", "queued", "in_progress", "cancelled", "timed_out", "startup_failure",
  };
  return step < GH_STEP_PULLS ? statuses[step] : nullptr;
}

GithubResult githubClassify(int httpStatus) {
  switch (httpStatus) {
    case 200: return GH_RESULT_OK;
    case 301:   // renamed or moved (redirects are not followed)
    case 404:   // missing, or private and not shared with the token
    case 410:   // deleted
    case 422:   // search: the repository can't be searched
    case 451:   // blocked for legal reasons
      return GH_RESULT_REPO_ERROR;
    default:    // 401 token, 403/429 rate limit or permission, 5xx, < 0 network
      return GH_RESULT_FATAL;
  }
}

void GithubProgress::reset() {
  repo = step = failedRepos = 0;
  counts = {};
  repoCounts = {};
}

static void addCounts(GithubCounts &to, const GithubCounts &from) {
  to.success        += from.success;
  to.failure        += from.failure;
  to.queued         += from.queued;
  to.running        += from.running;
  to.cancelled      += from.cancelled;
  to.timedOut       += from.timedOut;
  to.startupFailure += from.startupFailure;
  to.pulls          += from.pulls;
}

bool GithubProgress::add(int count, uint8_t repoCount) {
  GithubCounts &c = repoCounts;
  switch (step) {
    case GH_STEP_SUCCESS:         c.success        += count; break;
    case GH_STEP_FAILURE:         c.failure        += count; break;
    case GH_STEP_QUEUED:          c.queued         += count; break;
    case GH_STEP_RUNNING:         c.running        += count; break;
    case GH_STEP_CANCELLED:       c.cancelled      += count; break;
    case GH_STEP_TIMED_OUT:       c.timedOut       += count; break;
    case GH_STEP_STARTUP_FAILURE: c.startupFailure += count; break;
    case GH_STEP_PULLS:           c.pulls          += count; break;
  }
  if (++step < GH_STEP_COUNT) return false;
  addCounts(counts, repoCounts);
  repoCounts = {};
  step = 0;
  return ++repo >= repoCount;
}

bool GithubProgress::skipRepo(uint8_t repoCount) {
  repoCounts = {};
  step = 0;
  failedRepos++;
  return ++repo >= repoCount;
}

int githubTotalCount(JsonVariantConst doc, bool search) {
  if (search && !(doc["incomplete_results"].is<bool>() && !doc["incomplete_results"].as<bool>())) return -1;
  JsonVariantConst n = doc["total_count"];
  return n.is<int>() && n.as<int>() >= 0 ? n.as<int>() : -1;
}
