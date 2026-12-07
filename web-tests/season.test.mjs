import { test } from "node:test";
import assert from "node:assert/strict";
import { christmasWindow, isChristmasSeason, seasonFrom } from "../web/js/season.js";

const at = (iso) => Date.parse(iso);

test("the window is 1-25 December somewhere on Earth", () => {
  assert.deepEqual(christmasWindow(2026), { start: at("2026-11-30T10:00:00Z"), end: at("2026-12-26T12:00:00Z") });
});

test("edges: on from 30 Nov 10:00 UTC, off from 26 Dec 12:00 UTC", () => {
  assert.equal(isChristmasSeason(at("2026-11-30T09:59:59.999Z")), false);
  assert.equal(isChristmasSeason(at("2026-11-30T10:00:00Z")), true);
  assert.equal(isChristmasSeason(at("2026-12-26T11:59:59.999Z")), true);
  assert.equal(isChristmasSeason(at("2026-12-26T12:00:00Z")), false);
});

test("every year, nothing hard-coded", () => {
  assert.equal(isChristmasSeason(at("2031-12-10T00:00:00Z")), true);
  assert.equal(isChristmasSeason(at("2027-07-01T00:00:00Z")), false);
  assert.equal(isChristmasSeason(at("2027-01-01T00:00:00Z")), false);
});

test("?season= overrides the date", () => {
  const july = at("2027-07-01T00:00:00Z");
  const dec = at("2026-12-10T00:00:00Z");
  assert.equal(seasonFrom(new URLSearchParams("season=christmas"), july), "christmas");
  assert.equal(seasonFrom(new URLSearchParams("season=none"), dec), null);
  assert.equal(seasonFrom(new URLSearchParams(""), dec), "christmas");
  assert.equal(seasonFrom(new URLSearchParams(""), july), null);
});

import { S } from "../web/js/strings.js";
test("the Christmas greeting is the normal one with Ho ho ho in front", () => {
  assert.equal(S.start.sayChristmas, `Ho ho ho, I'm Monitor Buddy.${S.start.say.slice("Hi, I'm Monitor Buddy.".length)}`);
});
