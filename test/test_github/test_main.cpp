#include <string.h>
#include <unity.h>
#include <ArduinoJson.h>
#include "github.h"

void setUp() {}
void tearDown() {}

// Feeds one repository: step i gets base + i.
static bool feedRepo(GithubProgress &p, int base, uint8_t repoCount) {
  bool done = false;
  for (int i = 0; i < GH_STEP_COUNT; i++) {
    TEST_ASSERT_FALSE(done);
    done = p.add(base + i, repoCount);
  }
  return done;
}

static void test_summary_accumulates_complete_repositories() {
  GithubProgress p;
  TEST_ASSERT_FALSE(feedRepo(p, 1, 2));
  TEST_ASSERT_TRUE(feedRepo(p, 11, 2));
  TEST_ASSERT_EQUAL(1 + 11, p.counts.success);
  TEST_ASSERT_EQUAL(2 + 12, p.counts.failure);
  TEST_ASSERT_EQUAL(3 + 13, p.counts.queued);
  TEST_ASSERT_EQUAL(4 + 14, p.counts.running);
  TEST_ASSERT_EQUAL(5 + 15, p.counts.cancelled);
  TEST_ASSERT_EQUAL(6 + 16, p.counts.timedOut);
  TEST_ASSERT_EQUAL(7 + 17, p.counts.startupFailure);
  TEST_ASSERT_EQUAL(8 + 18, p.counts.pulls);
  TEST_ASSERT_EQUAL(0, p.failedRepos);
  p.reset();
  TEST_ASSERT_EQUAL(0, p.repo);
  TEST_ASSERT_EQUAL(0, p.step);
  TEST_ASSERT_EQUAL(0, p.counts.pulls);
}

static void test_counts_join_only_when_the_repository_completes() {
  GithubProgress p;
  p.add(5, 1);
  TEST_ASSERT_EQUAL(0, p.counts.success);
  TEST_ASSERT_EQUAL(5, p.repoCounts.success);
}

static void test_failure_reset_discards_partial_results() {
  GithubProgress p;
  p.add(5, 1);
  p.add(2, 1);
  p.reset();
  TEST_ASSERT_TRUE(feedRepo(p, 1, 1));
  TEST_ASSERT_EQUAL(1, p.counts.success);
  TEST_ASSERT_EQUAL(2, p.counts.failure);
}

static void test_skipped_repository_drops_its_partial_counts() {
  GithubProgress p;
  TEST_ASSERT_FALSE(feedRepo(p, 1, 3));
  p.add(100, 3);                       // repo 2 gave one count, then failed
  TEST_ASSERT_FALSE(p.skipRepo(3));
  TEST_ASSERT_EQUAL(0, p.step);
  TEST_ASSERT_EQUAL(2, p.repo);
  TEST_ASSERT_TRUE(feedRepo(p, 10, 3));
  TEST_ASSERT_EQUAL(1 + 10, p.counts.success);
  TEST_ASSERT_EQUAL(8 + 17, p.counts.pulls);
  TEST_ASSERT_EQUAL(1, p.failedRepos);
}

static void test_skipping_the_last_repository_finishes_the_pass() {
  GithubProgress p;
  TEST_ASSERT_FALSE(feedRepo(p, 1, 2));
  TEST_ASSERT_TRUE(p.skipRepo(2));
  TEST_ASSERT_EQUAL(1, p.failedRepos);
  TEST_ASSERT_EQUAL(1, p.counts.success);
}

static void test_every_repository_can_fail() {
  GithubProgress p;
  TEST_ASSERT_FALSE(p.skipRepo(2));
  TEST_ASSERT_TRUE(p.skipRepo(2));
  TEST_ASSERT_EQUAL(2, p.failedRepos);
  p.reset();
  TEST_ASSERT_EQUAL(0, p.failedRepos);
}

static void test_run_statuses_match_the_github_api() {
  TEST_ASSERT_EQUAL_STRING("success", githubRunStatus(GH_STEP_SUCCESS));
  TEST_ASSERT_EQUAL_STRING("failure", githubRunStatus(GH_STEP_FAILURE));
  TEST_ASSERT_EQUAL_STRING("queued", githubRunStatus(GH_STEP_QUEUED));
  TEST_ASSERT_EQUAL_STRING("in_progress", githubRunStatus(GH_STEP_RUNNING));
  TEST_ASSERT_EQUAL_STRING("cancelled", githubRunStatus(GH_STEP_CANCELLED));
  TEST_ASSERT_EQUAL_STRING("timed_out", githubRunStatus(GH_STEP_TIMED_OUT));
  TEST_ASSERT_EQUAL_STRING("startup_failure", githubRunStatus(GH_STEP_STARTUP_FAILURE));
  TEST_ASSERT_NULL(githubRunStatus(GH_STEP_PULLS));
  TEST_ASSERT_NULL(githubRunStatus(GH_STEP_COUNT));
}

static void test_classify_separates_repository_and_pass_failures() {
  TEST_ASSERT_EQUAL(GH_RESULT_OK, githubClassify(200));
  const int repo[] = {301, 404, 410, 422, 451};
  for (int s : repo) TEST_ASSERT_EQUAL_MESSAGE(GH_RESULT_REPO_ERROR, githubClassify(s), "repo-level status");
  const int fatal[] = {-1, -11, 0, 304, 401, 403, 429, 500, 502, 503};
  for (int s : fatal) TEST_ASSERT_EQUAL_MESSAGE(GH_RESULT_FATAL, githubClassify(s), "pass-level status");
}

static void test_total_count() {
  JsonDocument d;
  deserializeJson(d, "{\"total_count\":3,\"workflow_runs\":[]}");
  TEST_ASSERT_EQUAL(3, githubTotalCount(d, false));
  deserializeJson(d, "{\"total_count\":0}");
  TEST_ASSERT_EQUAL(0, githubTotalCount(d, false));
  const char *bad[] = {"{}", "{\"total_count\":\"3\"}", "{\"total_count\":-1}",
                       "{\"message\":\"API rate limit exceeded\"}"};
  for (const char *j : bad) {
    deserializeJson(d, j);
    TEST_ASSERT_EQUAL_MESSAGE(-1, githubTotalCount(d, false), j);
  }
}

static void test_search_total_count() {
  JsonDocument d;
  deserializeJson(d, "{\"total_count\":4,\"incomplete_results\":false,\"items\":[]}");
  TEST_ASSERT_EQUAL(4, githubTotalCount(d, true));
  // A timed-out search under-counts; a missing flag is not trusted either.
  const char *bad[] = {"{\"total_count\":4,\"incomplete_results\":true}", "{\"total_count\":4}",
                       "{\"total_count\":4,\"incomplete_results\":\"false\"}",
                       "{\"total_count\":-1,\"incomplete_results\":false}"};
  for (const char *j : bad) {
    deserializeJson(d, j);
    TEST_ASSERT_EQUAL_MESSAGE(-1, githubTotalCount(d, true), j);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_summary_accumulates_complete_repositories);
  RUN_TEST(test_counts_join_only_when_the_repository_completes);
  RUN_TEST(test_failure_reset_discards_partial_results);
  RUN_TEST(test_skipped_repository_drops_its_partial_counts);
  RUN_TEST(test_skipping_the_last_repository_finishes_the_pass);
  RUN_TEST(test_every_repository_can_fail);
  RUN_TEST(test_run_statuses_match_the_github_api);
  RUN_TEST(test_classify_separates_repository_and_pass_failures);
  RUN_TEST(test_total_count);
  RUN_TEST(test_search_total_count);
  return UNITY_END();
}
