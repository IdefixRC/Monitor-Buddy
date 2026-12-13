import { test, mock } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { THEMES, themeColors, pageList, textWidth, moonPhase, moonLabel, PageCycle, HOLD_MS, CYCLE_MS, formatCount, followerTextSize, subDotY, formatCoinPrice, currencyOf, clickStep, coinPriceSize, usableCoins, drawCoin, drawStock, drawGithubSummary, GITHUB_PREVIEW_STEPS, textPath, SHOWN_ORDER, GLYPHS, drawClock } from "../web/js/preview.js";
import { previewPageFor, previewConfig, newFormState, DEFAULTS } from "../web/js/form.js";
import { BASELINE_PATHS, PATHS_BY_CFG } from "../web/js/settings.js";

const main = readFileSync(new URL("../src/main.cpp", import.meta.url), "utf8");
const all = { face: true, clock: true, date: true, weather: true, moon: true, stock: true, github: true };

test("page list mirrors buildPageList", () => {
  const c = { github_user: "octocat", stock_key: "k", pages: all };
  assert.deepEqual(pageList(c), ["face", "clock", "date", "weather", "moon", "stock", "github"]);
  assert.deepEqual(pageList({ ...c, stock_key: "" }), ["face", "clock", "date", "weather", "moon", "stock", "github"]);
  assert.deepEqual(pageList({ ...c, github_user: "" }), ["face", "clock", "date", "weather", "moon", "stock", "github"]);
  assert.deepEqual(pageList({ ...c, pages: { clock: true, moon: true } }), ["clock", "moon"]);
  // Nothing left: the face, so the screen is never blank.
  assert.deepEqual(pageList({ github_user: "", stock_key: "", pages: { stock: true, github: true } }), ["stock", "github"]);
  assert.deepEqual(pageList({ pages: {} }), ["face"]);
  assert.deepEqual(pageList(undefined), ["face"]);
});

test("five themes; Classic is all white; out-of-range falls back to Classic", () => {
  assert.equal(THEMES.length, 5);
  assert.ok(Object.values(THEMES[0]).every((v) => v === "#ffffff"));
  assert.equal(themeColors(9), THEMES[0]);
  assert.equal(themeColors(2), THEMES[2]);
});

test("theme colours are the 8-bit values written in applyTheme", () => {
  const hex = (r, g, b) => "#" + [r, g, b].map((n) => n.toString(16).padStart(2, "0")).join("");
  const start = main.indexOf("void applyTheme() {");
  const body = main.slice(start, main.indexOf("float clampFloat", start));
  const used = new Set([...body.matchAll(/rgb\((\d+),\s*(\d+),\s*(\d+)\)/g)].map((m) => hex(+m[1], +m[2], +m[3])));
  const ours = new Set(THEMES.flatMap((t) => Object.values(t)).filter((v) => v !== "#ffffff"));
  assert.deepEqual([...ours].sort(), [...used].sort());
  assert.equal(THEMES[2].priceDown, "#ff505a");
  assert.equal(THEMES[3].time, "#ffb428");
  assert.equal(THEMES[4].sec, "#3cc8c8");
  assert.equal(THEMES[1].time, "#ffffff");
});

test("pixel text advances 6 px per character times the size", () => {
  assert.equal(textWidth("AVGO", 4), 96);
  assert.equal(textPath(" ", 0, 0, 2), "");
  // "-" is one 5-pixel run on row 3.
  assert.equal(textPath("-", 10, 20, 2), "M10 26h10v2h-10z");
  assert.equal(textPath("—", 10, 20, 2), textPath("-", 10, 20, 2));
});

test("GitHub summaries use themed, readable counts and preserve the update warning", () => {
  const c = THEMES[2];
  const counts = { success: 12, failure: 99999, queued: 100000, running: 0, pulls: 99999 };
  const actions = drawGithubSummary(c, 1, counts, true);
  assert.ok(actions.includes(`fill="${c.ghLogo}"`));
  assert.ok(actions.includes(`fill="${c.priceUp}" d="${textPath("12", 150, 35, 4)}"`));
  assert.ok(actions.includes(`fill="${c.priceDown}" d="${textPath("99999", 230, 35, 2)}"`));
  assert.ok(actions.includes(`fill="${c.ghNum}" d="${textPath("100k", 150, 94, 3)}"`));
  assert.ok(actions.includes(textPath("RUN", 230, 128, 1)));
  assert.ok(actions.includes(textPath("UPDATE FAILED", 121, 145, 1)));
  const pulls = drawGithubSummary(c, 2, counts);
  const logo = actions.match(/^<path [^>]+>/)?.[0];
  assert.ok(logo, "Actions screen has the GitHub logo");
  assert.match(logo, /transform="translate\(14 30\) scale\(2\)"/);
  assert.ok(pulls.startsWith(logo), "Pull requests uses the same logo and position");
  assert.ok(pulls.includes(`fill="${c.ghNum}" d="${textPath("99999", 150, 22, 5)}"`));
  assert.ok(pulls.includes(textPath("OPEN", 150, 78, 2)));
  assert.ok(pulls.includes(textPath("PULL REQUESTS", 150, 110, 1)));
  assert.ok(!pulls.includes(textPath("UPDATE FAILED", 121, 145, 1)));
});

test("firmware uses the same GitHub bitmap on profile and summary screens", () => {
  const github = main.slice(main.indexOf("void drawGithub() {"), main.indexOf("// ── Captive-portal screen"));
  const logos = github.match(/drawBitmapScaled\(14, \(SCREEN_H - (?:GH_H \* scale|lh)\) \/ 2, bmp_github, GH_W, GH_H, scale, COL_GHLOGO\)/g);
  assert.equal(logos?.length, 2);
  assert.match(github, /gfx->print\(more \? "ACTIONS - LAST 24H 2\/2" : "ACTIONS - LAST 24H 1\/2"\)/);
  assert.match(github, /gfx->print\("PULL REQUESTS"\)/);
  assert.match(github, /len <= 3 \? 4 : len <= 4 \? 3 : 2/);
});

test("the second Actions page shows cancelled, timed out and startup failures like the firmware", () => {
  const c = THEMES[2];
  const counts = { success: 1, failure: 2, queued: 3, running: 4, cancelled: 5, timedOut: 1234, startupFailure: 7, pulls: 0 };
  const first = drawGithubSummary(c, 1, counts);
  const second = drawGithubSummary(c, 1, counts, false, 1);
  assert.ok(first.includes(textPath("ACTIONS - LAST 24H 1/2", 150, 14, 1)));
  assert.ok(second.includes(textPath("ACTIONS - LAST 24H 2/2", 150, 14, 1)));
  assert.ok(second.includes(`fill="${c.value}" d="${textPath("5", 150, 35, 4)}"`));
  assert.ok(second.includes(`fill="${c.priceDown}" d="${textPath("1234", 230, 35, 3)}"`));
  assert.ok(second.includes(`fill="${c.priceDown}" d="${textPath("7", 150, 94, 4)}"`));
  for (const [label, x, y] of [["CANCELLED", 150, 69], ["TIMED OUT", 230, 69], ["START FAIL", 150, 128]]) {
    assert.ok(second.includes(textPath(label, x, y, 1)), label);
    assert.ok(x + textWidth(label, 1) <= (x === 150 ? 230 : 306), `${label} fits its column`);
  }
  assert.ok(!second.includes(textPath("PASS", 150, 69, 1)), "first-page labels are gone");
  assert.ok(!second.includes(textPath("2", 230, 35, 4)), "first-page counts are gone");

  const github = main.slice(main.indexOf("void drawGithub() {"), main.indexOf("// ── Captive-portal screen"));
  assert.match(github, /moreLabels\[\] = \{"CANCELLED", "TIMED OUT", "START FAIL"\}/);
  assert.match(github, /moreValues\[\] = \{s\.cancelled, s\.timedOut, s\.startupFailure\}/);
  assert.match(github, /moreColors\[\] = \{COL_VALUE, COL_PRICE_DOWN, COL_PRICE_DOWN\}/);
});

test("firmware flips the Actions pages with a vertical swipe and resets them on a tap", () => {
  assert.match(main, /!touchDark && githubActionsShown\(\)\) \{\s*(?:\/\/[^\n]*\n\s*)*githubActionsPage = dy > 0 \? 1 : 0;/);
  assert.match(main, /githubSub = \(githubSub \+ 1\) % 3;\s*githubActionsPage = 0;/);
});

test("the preview's GitHub clicks walk profile, both Actions pages, then pull requests", () => {
  assert.deepEqual(GITHUB_PREVIEW_STEPS, [
    { index: 0, page: 0 }, { index: 1, page: 0 }, { index: 1, page: 1 }, { index: 2, page: 0 },
  ]);
});

test("GitHub Actions counts fit their columns across font-size boundaries", () => {
  const c = THEMES[2];
  for (const [value, formatted, size] of [[0, "0", 4], [999, "999", 4], [1000, "1000", 3],
    [9999, "9999", 3], [99999, "99999", 2], [100000, "100k", 3]]) {
    const actions = drawGithubSummary(c, 1, { success: value, failure: value, queued: 0, running: 0 });
    assert.ok(actions.includes(textPath(formatted, 230, 35, size)), formatted);
    assert.ok(textWidth(formatted, size) <= 80, formatted);
  }
});

test("moon phase uses drawMoon's epoch and synodic month", () => {
  // 2000-01-06 18:14 UTC was a new moon; drawMoon's reference is close to it.
  const m = moonPhase(new Date(Date.UTC(2000, 0, 6, 18, 14) + new Date(2000, 0, 6).getTimezoneOffset() * 60000));
  assert.ok(m.age < 0.5 || m.age > 29, `age ${m.age}`);
  assert.equal(moonLabel(m.phase), "NEW MOON");
  assert.equal(moonLabel(0.5), "FULL MOON");
  assert.equal(moonLabel(0.25), "FIRST QUARTER");
});

// ── The page cycle and the hold after a change (GUI review, 2026-10-12) ──

function cycleWith(pages, opts = {}) {
  const seen = [];
  const c = new PageCycle({ onChange: () => seen.push(c.page), ...opts });
  c.setPages(pages);
  return { c, seen };
}
const timers = (t) => { mock.timers.enable({ apis: ["setInterval", "setTimeout"] }); t.after(() => mock.timers.reset()); };

test("the cycle advances every CYCLE_MS", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather"]);
  assert.equal(c.page, "face");
  mock.timers.tick(CYCLE_MS);
  assert.equal(c.page, "clock");
  mock.timers.tick(CYCLE_MS);
  assert.equal(c.page, "weather");
});

test("showPage jumps, holds for HOLD_MS, then the cycle resumes", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather", "stock"]);
  assert.equal(HOLD_MS >= 5000, true);
  assert.equal(c.showPage("weather"), true);
  assert.equal(c.page, "weather");
  mock.timers.tick(HOLD_MS - 1);
  assert.equal(c.page, "weather", "still held");
  mock.timers.tick(1); // the hold ends and the cycle restarts (mock timers: a timer set during tick() waits for the next tick)
  mock.timers.tick(CYCLE_MS);
  assert.equal(c.page, "stock", "cycling again after the hold");
});

test("a further change restarts the hold, and jumps if it belongs elsewhere", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather"]);
  c.showPage("weather");
  mock.timers.tick(4000);
  c.showPage("clock");
  assert.equal(c.page, "clock");
  mock.timers.tick(4000);
  assert.equal(c.page, "clock", "the hold restarted at the second change");
  c.showPage(null); // theme: no jump, hold again
  mock.timers.tick(HOLD_MS - 1);
  assert.equal(c.page, "clock");
  mock.timers.tick(1); // the hold ends and the cycle restarts (mock timers: a timer set during tick() waits for the next tick)
  mock.timers.tick(CYCLE_MS);
  assert.equal(c.page, "weather");
});

test("a page that is off or hidden is not shown, and nothing is held", (t) => {
  timers(t);
  const { c, seen } = cycleWith(["face", "clock"]);
  assert.equal(c.showPage("stock"), false);
  assert.deepEqual(seen, []);
  assert.equal(c.holding, false);
  mock.timers.tick(CYCLE_MS);
  assert.equal(c.page, "clock", "the cycle carried on");
});

test("paused: a jump still shows the page, and the cycle stays paused after the hold", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather"]);
  c.setPaused(true);
  c.showPage("weather");
  assert.equal(c.page, "weather");
  mock.timers.tick(HOLD_MS + CYCLE_MS * 3);
  assert.equal(c.page, "weather");
  assert.equal(c.cycling, false);
});

test("reduced motion: jumps work, there is never an automatic cycle", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather"], { reduced: () => true });
  assert.equal(c.cycling, false);
  c.showPage("clock");
  mock.timers.tick(HOLD_MS + CYCLE_MS * 3);
  assert.equal(c.page, "clock");
});

test("a click on the preview ends a hold and moves on", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "weather"]);
  c.showPage("clock");
  c.next();
  assert.equal(c.page, "weather");
  assert.equal(c.holding, false);
  assert.equal(c.cycling, true);
});

test("which page a setting jumps to", () => {
  const cfg = { pages: { face: true, moon: true, stock: false } };
  for (const k of ["temp_unit", "wind_unit", "city", "lat", "lon"]) assert.equal(previewPageFor(k, cfg), "weather", k);
  for (const k of ["tz_name", "tz_rule"]) assert.equal(previewPageFor(k, cfg), "clock", k);
  for (const k of ["ticker", "stock_key"]) assert.equal(previewPageFor(k, cfg), "stock", k);
  assert.equal(previewPageFor("stockslot.2", cfg), "stock", "typing in a stock slot");
  assert.equal(previewPageFor("github_user", cfg), "github");
  assert.equal(previewPageFor("mount", cfg), "face");
  assert.equal(previewPageFor("theme", cfg), "moon", "clock and date are off: the first themed page that is on");
  assert.equal(previewPageFor("pages.moon", cfg), "moon", "switched on");
  assert.equal(previewPageFor("pages.stock", cfg), null, "switched off");
  for (const k of ["wifi.ssid", "wifi.password", "wifi.configure", undefined]) assert.equal(previewPageFor(k, cfg), null, String(k));
});

test("a theme change jumps to a page that shows the theme", () => {
  const all = { face: true, clock: true, date: true, weather: true, moon: true, stock: true, github: true };
  const cfg = (pages, more = {}) => ({ stock_key: "k", github_user: "octocat", pages: { ...all, ...pages }, ...more });
  assert.equal(previewPageFor("theme", cfg({})), "clock");
  assert.equal(previewPageFor("theme", cfg({ clock: false })), "date");
  assert.equal(previewPageFor("theme", cfg({ clock: false, date: false, weather: false })), "moon");
  // Hidden pages are skipped: stock without a key, GitHub without a user.
  const onlyHidden = { clock: false, date: false, weather: false, moon: false };
  assert.equal(previewPageFor("theme", cfg(onlyHidden, { stock_key: "" })), "stock", "the preview shows it before the key is in");
  assert.equal(previewPageFor("theme", cfg(onlyHidden, { stock_key: "", github_user: "" })), "stock");
  // Only the face: nothing themed to show, so it stays.
  assert.equal(previewPageFor("theme", { pages: { face: true } }), "stay");
});

test("the Check buttons jump to their pages, like editing the fields", () => {
  const cfg = { stock_key: "k", github_user: "octocat", pages: { face: true, stock: true, github: true } };
  assert.equal(previewPageFor("check.stock", cfg), "stock");
  assert.equal(previewPageFor("check.github", cfg), "github");
});

test("a fresh check result restarts the hold on its page; a hidden page is never shown", (t) => {
  timers(t);
  const { c } = cycleWith(["face", "clock", "stock", "github"]);
  c.showPage("stock");             // the press
  mock.timers.tick(4000);
  c.showPage("stock");             // the result, 4 s later
  mock.timers.tick(HOLD_MS - 1);
  assert.equal(c.page, "stock", "held for a full HOLD_MS after the result");
  c.setPages(["face", "clock", "stock"]); // GitHub hidden (user emptied)
  assert.equal(c.showPage("github"), false);
  assert.equal(c.page, "stock");
});

test("formatCount follows the owner-approved rule, like display_fmt.cpp", () => {
  const cases = [[0, "0"], [9999, "9999"], [10000, "10000"], [24553, "24553"], [99999, "99999"],
    [100000, "100k"], [245999, "245k"], [999999, "999k"], [1000000, "1.0M"], [1250000, "1.2M"],
    [9999999, "9.9M"], [10000000, "10M"], [123456789, "123M"], [-5, "0"]];
  for (const [n, want] of cases) assert.equal(formatCount(n), want, String(n));
});

test("followerTextSize: 5 for exactly five characters, else 6", () => {
  for (const [s, want] of [["0", 6], ["9999", 6], ["10000", 5], ["99999", 5], ["245k", 6], ["1.2M", 6], ["123M", 6]]) {
    assert.equal(followerTextSize(s), want, s);
  }
});

test("a 5-digit follower count fits the screen at its size", () => {
  const f = formatCount(24553);
  assert.ok(150 + textWidth(f, followerTextSize(f)) <= 320);
});

test("subDotY mirrors the firmware", () => {
  assert.equal(subDotY(0, 2, 172), 79);
  assert.equal(subDotY(1, 2, 172), 93);
  assert.equal(subDotY(4, 5, 172), 114);
});

// ── The coin page (Task 8) ────────────────────────────────

test("the preview shows a Coin page only for a target with coins", () => {
  const cfg = { ...DEFAULTS, pages: { ...DEFAULTS.pages }, stock_key: "k", github_user: "octocat" };
  const old = newFormState(cfg, { flow: "update", supported: BASELINE_PATHS });
  assert.ok(old.config.pages.coin, "the form still holds the coin page and the coin");
  assert.equal(pageList(previewConfig(old)).includes("coin"), false);
  assert.ok(pageList(previewConfig(old)).includes("stock"), "the single ticker still shows");
  const next = newFormState(cfg, { flow: "update", supported: PATHS_BY_CFG[2] });
  assert.equal(pageList(previewConfig(next)).includes("coin"), true);
});

test("pageList follows the device's shown order (coin after stock)", () => {
  const cfg = { pages: { face: true, clock: true, date: true, weather: true, moon: true, stock: true, github: true, coin: true }, stock_key: "k", github_user: "u", coins: [{ pair: "BTC-USD", source: "coinbase", on: true }] };
  assert.deepEqual(pageList(cfg), ["face", "clock", "date", "weather", "moon", "stock", "coin", "github"]);
});

test("the coin page shows with a coin that is on, even before the Finnhub key is in", () => {
  const base = { pages: { coin: true }, coins: [{ pair: "BTC-USD", source: "coinbase", on: true }] };
  assert.deepEqual(pageList(base), ["coin"]);
  assert.deepEqual(pageList({ ...base, pages: { coin: false, clock: true } }), ["clock"]);
  assert.deepEqual(pageList({ ...base, coins: [{ pair: "BTC-USD", source: "coinbase", on: false }] }), ["face"]);
  assert.deepEqual(pageList({ ...base, coins: [] }), ["face"]);
  assert.deepEqual(pageList({ ...base, coins: undefined }), ["face"]);
  // The Buddy needs the key for Finnhub; the preview shows the page anyway.
  const fh = { pages: { coin: true }, coins: [{ pair: "BTC-USD", source: "finnhub", on: true }] };
  assert.deepEqual(pageList(fh), ["coin"]);
  assert.deepEqual(pageList({ ...fh, stock_key: "k" }), ["coin"]);
  assert.equal(usableCoins({ ...fh, coins: [...fh.coins, { pair: "ETH-USD", source: "coinbase", on: true }] }).length, 2);
});

test("formatCoinPrice and currencyOf mirror the firmware", () => {
  assert.equal(formatCoinPrice(104532.123), "104532.12");
  assert.equal(formatCoinPrice(0.00001234), "0.00001234");
  assert.deepEqual(currencyOf("SOL-EUR"), { mark: "euro", code: "EUR" });
  assert.deepEqual(currencyOf("BTC-SGD"), { mark: "code", code: "SGD" });
});

test("currencyOf: USDT is a dollar, GBP a pound", () => {
  assert.deepEqual(currencyOf("BTC-USDT"), { mark: "dollar", code: "USDT" });
  assert.deepEqual(currencyOf("BTC-USD"), { mark: "dollar", code: "USD" });
  assert.deepEqual(currencyOf("ETH-GBP"), { mark: "pound", code: "GBP" });
  assert.deepEqual(currencyOf("NOQUOTE"), { mark: "code", code: "NOQUOTE" });
});

test("formatCoinPrice edge cases match snprintf", () => {
  assert.equal(formatCoinPrice(0.99995), "1.0000");        // rounds up to 1 at the 4 decimals kept below 1
  assert.equal(formatCoinPrice(0.99994), "0.9999");
  assert.equal(formatCoinPrice(0.99999), "1.0000");
  assert.equal(formatCoinPrice(1), "1.00");
  assert.equal(formatCoinPrice(2.125), "2.12");            // exact tie: round half to even, like glibc
  assert.equal(formatCoinPrice(2.375), "2.38");
  assert.equal(formatCoinPrice(0), "0.00");
  assert.equal(formatCoinPrice(-5), "0.00");
  assert.equal(formatCoinPrice(NaN), "0.00");
  assert.equal(formatCoinPrice(Infinity), "0.00");
  assert.equal(formatCoinPrice(-Infinity), "0.00");
  assert.equal(formatCoinPrice(0.5), "0.5000");
  assert.equal(formatCoinPrice(1e-15), "0.000000000000"); // decimals capped at 12
});

test("the coin price line takes the largest size 6..3 that fits 288 px", () => {
  assert.equal(coinPriceSize(1, 4), 6);    // $0.50 : 5 chars
  assert.equal(coinPriceSize(1, 8), 5);    // $104532.12 -> 9 chars * 30 = 270
  assert.equal(coinPriceSize(1, 9), 4);
  assert.equal(coinPriceSize(1, 11), 4);   // 12 * 24 = 288 fits exactly
  assert.equal(coinPriceSize(1, 12), 3);
  assert.equal(coinPriceSize(4, 9), 3);    // "SGD " + 9 chars = 13 * 24 = 312 > 288
  assert.equal(coinPriceSize(1, 40), 3);   // never below 3
});

test("a click steps through the entries, then goes to the next page", () => {
  assert.deepEqual(clickStep(0, 3), { index: 1, nextPage: false });
  assert.deepEqual(clickStep(1, 3), { index: 2, nextPage: false });
  assert.deepEqual(clickStep(2, 3), { index: 0, nextPage: true });
  assert.deepEqual(clickStep(0, 1), { index: 0, nextPage: true });
  assert.deepEqual(clickStep(0, 0), { index: 0, nextPage: true });
});

test("drawCoin draws both styles, samples and live prices, and the two states", () => {
  const c = THEMES[2];
  const cb = { pair: "BTC-USD", source: "coinbase" };
  const fh = { pair: "SOL-EUR", source: "finnhub" };
  for (const e of [cb, fh, { pair: "BTC-SGD", source: "coinbase" }, { pair: "DOGE-USDT", source: "finnhub" }]) {
    const svg = drawCoin(c, e, {});
    assert.ok(svg.length > 100);
    assert.doesNotMatch(svg, /NaN|undefined|Infinity/);
  }
  // Coinbase draws a chart (line and live dot); Finnhub does not.
  assert.match(drawCoin(c, cb, {}), /<polyline/);
  assert.doesNotMatch(drawCoin(c, fh, {}), /<polyline/);
  // The price comes from the Check result, keyed by source and pair.
  const live = { coinPrices: { "coinbase:BTC-USD": 12345.67 } };
  assert.ok(drawCoin(c, cb, live).includes(textPath("$12345.67", 17, 22, 5)));
  // Finnhub with only a price: no reference, so dashes and the "up" colour.
  const fhLive = drawCoin(c, fh, { coinPrices: { "finnhub:SOL-EUR": 150.5 } });
  // The device prints formatCoinPrice(0) = "0.00" for a value it does not have.
  assert.ok(fhLive.includes(textPath("OPEN  0.00", 150, 92, 2)));
  assert.ok(fhLive.includes(textPath("LOW   0.00", 150, 140, 2)));
  assert.doesNotMatch(fhLive, /NaN/);
  assert.doesNotMatch(fhLive, new RegExp(c.priceDown));
  assert.ok(drawCoin(c, cb, { coinStates: { "coinbase:BTC-USD": "notfound" } }).includes(textPath("NOT FOUND", 79, 56, 3)));
  assert.ok(drawCoin(c, cb, { coinStates: { "coinbase:BTC-USD": "updating" } }).includes(textPath("UPDATING", 88, 74, 3)));
});

test("SHOWN_ORDER equals PAGE_SHOW_ORDER in src/main.cpp", () => {
  const m = /PAGE_SHOW_ORDER\[\]\s*=\s*\{([^}]*)\}/.exec(main);
  assert.ok(m, "PAGE_SHOW_ORDER found");
  const fromCpp = m[1].split(",").map((s) => s.trim().replace(/^PAGE_/, "").toLowerCase()).filter(Boolean);
  assert.deepEqual([...SHOWN_ORDER], fromCpp);
});

test("the preview's pound and euro glyphs equal the firmware's rows", () => {
  const rows = (name) => {
    const m = new RegExp(String.raw`${name}\[7\]\s*=\s*\{([^}]*)\}`).exec(main);
    assert.ok(m, `${name} found`);
    return m[1].split(",").map((s) => parseInt(s.trim(), 16));
  };
  // Bit 4 is the leftmost of the 5 columns.
  const draw = (bytes) => bytes.map((b) => [4, 3, 2, 1, 0].map((bit) => ((b >> bit) & 1 ? "#" : ".")).join("")).join("|");
  assert.equal(GLYPHS["£"], draw(rows("GLYPH_POUND")));
  assert.equal(GLYPHS["€"], draw(rows("GLYPH_EURO")));
});

test("drawClock shows AM/PM in a 12-hour config and nothing extra in 24-hour", () => {
  const c = themeColors(0);
  const am = `<path fill="${c.sec}" d="${textPath("AM", 282, 22, 2)}"/>`;
  const pm = `<path fill="${c.sec}" d="${textPath("PM", 282, 22, 2)}"/>`;
  const morning = new Date(2026, 0, 5, 9, 41, 7);
  const evening = new Date(2026, 0, 5, 21, 41, 7);
  assert.ok(drawClock(c, morning, false, true).includes(am));
  assert.ok(!drawClock(c, morning, false, true).includes(pm));
  assert.ok(drawClock(c, evening, false, true).includes(pm));
  assert.ok(!drawClock(c, evening, false, false).includes(pm));
  assert.ok(!drawClock(c, morning, false, false).includes(am));
  // No leading zero: 9 o'clock draws one hour digit fewer than 24-hour "09".
  const rects = (svg) => (svg.match(/<rect/g) || []).length;
  assert.ok(rects(drawClock(c, morning, false, true)) < rects(drawClock(c, morning, false, false)));
});

test("a checked coin keeps its change and high/low on the page", () => {
  const c = THEMES[2];
  const coin = { pair: "BTC-USD", source: "coinbase", on: true, slot: 0 };
  const live = { coinPrices: { "coinbase:BTC-USD": 110 }, coinStats: { "coinbase:BTC-USD": { open: 100, high: 120, low: 90, ref: 100 } } };
  const svg = drawCoin(c, coin, live);
  assert.ok(svg.includes(textPath("+10.00%", 14, 120, 2)), "the change");
  assert.ok(svg.includes(textPath("H 120.00  L 90.00", 14, 144, 1)), "high and low");
});

test("a checked stock keeps its change and open, high, low on the page", () => {
  const c = THEMES[2];
  const cfg = { stocks: [{ symbol: "AAPL", on: true }] };
  const entry = { symbol: "AAPL" };
  const live = { prices: { AAPL: 110 }, stockStats: { AAPL: { open: 105, high: 120, low: 90, ref: 100 } } };
  const svg = drawStock(c, cfg, live, entry);
  assert.ok(svg.includes(textPath("+10.00%", 14, 132, 2)), "the change");
  assert.ok(svg.includes(textPath("OPEN  105.00", 150, 92, 2)), "open");
  // Down: the price colour follows the change.
  const down = drawStock(c, cfg, { prices: { AAPL: 90 }, stockStats: live.stockStats }, entry);
  assert.ok(down.includes(c.priceDown));
  // Sample values before any Check.
  assert.ok(drawStock(c, cfg, {}, entry).includes(textPath("+1.24%", 14, 132, 2)));
});

// ── The Christmas page (Task 6) ───────────────────────────

import { SEASONAL_PAGES, drawXmas } from "../web/js/preview.js";
import { S } from "../web/js/strings.js";

test("pageList shows the Christmas page when it is on, and SEASONAL_PAGES names it", () => {
  assert.deepEqual(SEASONAL_PAGES, ["xmas"]);
  assert.deepEqual(pageList({ pages: { face: true, xmas: true } }), ["face", "xmas"]);
  assert.deepEqual(pageList({ pages: { xmas: true } }), ["xmas"]);
});

test("drawXmas counts the days in December and uses a sample day outside it", () => {
  const c = themeColors(0);
  const live = drawXmas(c, new Date(2026, 11, 14), 0);
  assert.ok(live.includes(textPath("11", 132, 18, 8)));
  assert.ok(live.includes(textPath("DAYS TILL", 132, 86, 3)));
  const sample = drawXmas(c, new Date(2026, 6, 1), 0);
  assert.ok(sample.includes(textPath("5", 132, 18, 8)));
  assert.ok(drawXmas(c, new Date(2026, 11, 24), 0).includes(textPath("EVE", 132, 78, 6)));
  assert.ok(drawXmas(c, new Date(2026, 11, 25), 0).includes(textPath("MERRY", 132, 40, 5)));
  assert.match(live, /shape-rendering="crispEdges"/);
});

test("the Seasonal strings exist", () => {
  assert.equal(S.form.seasonal, "Seasonal");
  assert.ok(S.form.xmasLabel && S.form.xmasNote && S.previewXmasSample);
});
