import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { repoPicker, repoShortName, timeAgo, staleFork, GITHUB_REPO_MAX, FORK_RECENT_DAYS } from "../web/js/form.js";
import { S } from "../web/js/strings.js";

const NOW = Date.parse("2026-11-28T12:00:00Z");
const daysAgo = (d) => new Date(NOW - d * 86400000).toISOString();
const repo = (name, more = {}) => ({ name: `octo/${name}`, private: false, fork: false, pushedAt: null, ...more });
const REPOS = [
  repo("monitor-buddy"), repo("mdterm", { private: true }), repo("transformers", { fork: true }),
  repo("techlife", { private: true }), repo("deepspeed", { fork: true, pushedAt: daysAgo(900) }), repo("Chess"),
  repo("upstream-fix", { fork: true, pushedAt: daysAgo(13) }),
];
const pickOf = (opts = {}) => repoPicker(REPOS, { now: NOW, ...opts });
const names = (rows) => rows.map((r) => repoShortName(r.name));

test("the picker lists unchosen repositories in the order given, older forks hidden by default", () => {
  const pick = pickOf({ selected: ["octo/mdterm"] });
  assert.deepEqual(names(pick.rows), ["monitor-buddy", "techlife", "Chess", "upstream-fix"]);
  assert.equal(pick.olderForks, 2);
  assert.equal(pick.hiddenMatches, 0);
  assert.equal(pick.full, false);
});

test("chosen repositories leave the list whatever their case", () => {
  const pick = pickOf({ selected: ["OCTO/Monitor-Buddy", "octo/chess"] });
  assert.deepEqual(names(pick.rows), ["mdterm", "techlife", "upstream-fix"]);
});

test("Show older forks adds them in place and counts only unchosen ones", () => {
  const pick = pickOf({ selected: ["octo/deepspeed"], showForks: true });
  assert.deepEqual(names(pick.rows), ["monitor-buddy", "mdterm", "transformers", "techlife", "Chess", "upstream-fix"]);
  assert.equal(pick.olderForks, 1);
});

test("a fork counts as older after FORK_RECENT_DAYS without a push, or with no push time", () => {
  assert.equal(FORK_RECENT_DAYS, 90);
  assert.equal(staleFork(repo("f", { fork: true, pushedAt: daysAgo(89) }), NOW), false);
  assert.equal(staleFork(repo("f", { fork: true, pushedAt: daysAgo(91) }), NOW), true);
  assert.equal(staleFork(repo("f", { fork: true, pushedAt: null }), NOW), true);
  assert.equal(staleFork(repo("f", { fork: false, pushedAt: daysAgo(5000) }), NOW), false, "only forks hide");
});

test("the filter matches the name without its owner, any case, trimmed", () => {
  assert.deepEqual(names(pickOf({ filter: "  TE " }).rows), ["mdterm", "techlife"]);
  assert.deepEqual(names(pickOf({ filter: "FIX" }).rows), ["upstream-fix"], "recent forks filter like the rest");
  assert.deepEqual(names(pickOf({ filter: "octo" }).rows), [], "the owner part never matches");
  assert.deepEqual(names(pickOf({ filter: "" }).rows), ["monitor-buddy", "mdterm", "techlife", "Chess", "upstream-fix"]);
});

test("a filter that only matches hidden older forks says how many", () => {
  const pick = pickOf({ filter: "trans" });
  assert.deepEqual(pick.rows, []);
  assert.equal(pick.hiddenMatches, 1);
  assert.equal(pickOf({ filter: "trans", showForks: true }).hiddenMatches, 0);
  assert.equal(pickOf().hiddenMatches, 0, "no filter, no hidden matches");
  assert.match(S.form.githubForkMatches(1), /1 older fork does\. Tick Show older forks to see it\.$/);
  assert.match(S.form.githubForkMatches(2), /2 older forks do\. Tick Show older forks to see them\.$/);
  assert.equal(S.form.githubShowForks(42), "Show older forks (42)");
});

test("five chosen marks the picker full", () => {
  const five = ["a", "b", "c", "d", "e"].map((n) => `octo/${n}`);
  assert.equal(pickOf({ selected: five.slice(0, 4) }).full, false);
  assert.equal(pickOf({ selected: five }).full, true);
  assert.equal(S.form.githubChosen(5), "Chosen (5 of 5)");
});

test("the picker's limit matches the settings schema and the firmware", () => {
  const settings = readFileSync(new URL("../web/js/settings.js", import.meta.url), "utf8");
  assert.match(settings, new RegExp(`name: "github_repos", kind: "list", min: 0, max: ${GITHUB_REPO_MAX},`));
  const header = readFileSync(new URL("../lib/settings/settings.h", import.meta.url), "utf8");
  assert.match(header, new RegExp(`SETTINGS_GITHUB_REPO_MAX = ${GITHUB_REPO_MAX};`));
});

test("repoShortName drops only the owner", () => {
  assert.equal(repoShortName("octo/mdterm"), "mdterm");
  assert.equal(repoShortName("octo/a.b-c_d"), "a.b-c_d");
  assert.equal(repoShortName("noslash"), "noslash");
});

test("repoShortName keeps the owner of a repository the user does not own", () => {
  assert.equal(repoShortName("Octo/mdterm", "octo"), "mdterm");
  assert.equal(repoShortName("acme/api", "octo"), "acme/api");
  assert.equal(repoShortName("noslash", "octo"), "noslash");
});

test("the filter matches an organization repository by its owner too", () => {
  const repos = [{ name: "octo/api", fork: false }, { name: "acme/web", fork: false }];
  const rows = (filter) => repoPicker(repos, { filter, user: "octo", now: NOW }).rows.map((r) => r.name);
  assert.deepEqual(rows("acme"), ["acme/web"]);
  assert.deepEqual(rows("octo"), []);
});

test("timeAgo words recent and old pushes", () => {
  const now = NOW, ago = daysAgo;
  assert.equal(timeAgo(ago(0.2), now), "today");
  assert.equal(timeAgo(ago(1.5), now), "yesterday");
  assert.equal(timeAgo(ago(3), now), "3 days ago");
  assert.equal(timeAgo(ago(29), now), "29 days ago");
  assert.equal(timeAgo(ago(31), now), "1 month ago");
  assert.equal(timeAgo(ago(200), now), "6 months ago");
  assert.equal(timeAgo(ago(364), now), "11 months ago");
  assert.equal(timeAgo(ago(400), now), "1 year ago");
  assert.equal(timeAgo(ago(3000), now), "8 years ago");
  assert.equal(timeAgo(new Date(now + 60000).toISOString(), now), "today", "clock skew never goes negative");
  assert.equal(timeAgo(null, now), "");
  assert.equal(timeAgo("not a date", now), "");
});
