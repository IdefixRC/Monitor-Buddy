// The flasher's Christmas rules against the same cases as the firmware
// (test/fixtures/xmas-cases.json), and the generated icon table.
import { test } from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { xmasState, xmasPixel, xmasBob, xmasSnow, XMAS_SNOW_COUNT } from "../web/js/xmas.js";
import { XMAS_ICONS } from "../web/js/xmas-art.js";

const cases = JSON.parse(readFileSync(new URL("../test/fixtures/xmas-cases.json", import.meta.url), "utf8"));

// An icon from its art.json form, as tools/gen_xmas_art.py reads it.
function iconFrom(j) {
  const palette = new Array(16).fill(0);
  for (const [k, v] of Object.entries(j.palette)) palette[parseInt(k, 16)] = parseInt(v.slice(1), 16);
  const frame = (rows) => (rows ? rows.join("").split("").map((c) => (c === "." ? 0 : parseInt(c, 16))) : new Array(256).fill(0));
  return {
    name: j.name, anim: j.anim, periodMs: j.periodMs, palette, a: frame(j.a), b: frame(j.b),
    twinkleIdx: j.twinkle ? j.twinkle.index : 0,
    twinkleAlt: j.twinkle ? parseInt(j.twinkle.alt.slice(1), 16) : 0,
  };
}

test("state: the shared cases", () => {
  for (const c of cases.state) {
    const s = xmasState(c.trusted, c.month, c.mday);
    assert.equal(s.kind, c.kind, JSON.stringify(c));
    if (s.kind === "hidden") assert.deepEqual(s, { kind: "hidden", daysLeft: 0, icon: 0 });
    if ("daysLeft" in c) assert.equal(s.daysLeft, c.daysLeft);
    if ("icon" in c) assert.equal(s.icon, c.icon);
  }
});

test("state: every day 1-25 shows its own icon", () => {
  for (let d = 1; d <= 25; d++) {
    const s = xmasState(true, 12, d);
    assert.equal(s.icon, d - 1);
    assert.equal(s.daysLeft, 25 - d);
    assert.equal(s.kind, d <= 23 ? "countdown" : d === 24 ? "eve" : "day");
  }
  assert.equal(xmasState(true, 12, 0).kind, "hidden");
});

test("pixel: the shared cases", () => {
  for (const c of cases.pixel) assert.equal(xmasPixel(iconFrom(cases[c.icon]), c.x, c.y, c.ms), c.rgb, JSON.stringify(c));
});

test("bob: down, then up for every odd period", () => {
  const ic = iconFrom(cases.testIcon);
  assert.equal(xmasBob(ic, 700), 0);
  const bob = { ...ic, anim: "bob" };
  assert.equal(xmasBob(bob, 499), 0);
  assert.equal(xmasBob(bob, 500), -1);
  assert.equal(xmasBob(bob, 1000), 0);
});

test("snow: the shared cases", () => {
  assert.equal(XMAS_SNOW_COUNT, 12);
  for (const c of cases.snow) assert.deepEqual(xmasSnow(c.i, c.ms), { x: c.x, y: c.y }, JSON.stringify(c));
});

test("snow: whole pixels at any time, as the device's unsigned millis()", () => {
  for (let i = 0; i < XMAS_SNOW_COUNT; i++) {
    const { x, y } = xmasSnow(i, 4294967295);
    assert.ok(Number.isInteger(x) && Number.isInteger(y));
    assert.ok(y >= -8 && y < 172 && x >= 0 && x < 318);
  }
});

test("icons: 25, all drawn, frames change a few pixels", () => {
  assert.equal(XMAS_ICONS.length, 25);
  for (const ic of XMAS_ICONS) {
    assert.equal(ic.a.length, 256, ic.name);
    assert.equal(ic.b.length, 256, ic.name);
    assert.equal(ic.palette.length, 16, ic.name);
    assert.ok(["none", "frames", "twinkle", "bob"].includes(ic.anim), ic.name);
    assert.ok(ic.a.some((p) => p !== 0), `${ic.name} has a visible pixel`);
    let drawn = false;
    for (let y = 0; y < 16 && !drawn; y++) for (let x = 0; x < 16; x++) if (xmasPixel(ic, x, y, 0) !== -1) drawn = true;
    assert.ok(drawn, ic.name);
    const diff = ic.a.filter((p, i) => p !== ic.b[i]).length;
    if (ic.anim === "frames") assert.ok(diff >= 1 && diff <= 40, `${ic.name}: B differs in ${diff} pixels`);
    else assert.ok(ic.b.every((p) => p === 0), ic.name);
  }
});
