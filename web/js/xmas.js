// The Christmas page's rules, as in lib/xmas/xmas.cpp: which icon a December
// day shows, the light animations and the falling snow. The shared cases in
// test/fixtures/xmas-cases.json keep the two in step. Times are whole
// milliseconds treated as the device's unsigned 32-bit millis().
export const XMAS_ICON_SIZE = 16;
export const XMAS_ICON_COUNT = 25;
export const XMAS_SNOW_COUNT = 12;

// Hidden unless the clock is trusted and it is 1-25 December. 1-23 count down
// (daysLeft = 25 - mday), 24 is Christmas Eve, 25 is Christmas Day. The icon is
// mday - 1. Hidden gives daysLeft 0 and icon 0.
export function xmasState(trusted, month, mday) {
  if (!trusted || month !== 12 || mday < 1 || mday > 25) return { kind: "hidden", daysLeft: 0, icon: 0 };
  const kind = mday <= 23 ? "countdown" : mday === 24 ? "eve" : "day";
  return { kind, daysLeft: 25 - mday, icon: mday - 1 };
}

const u32 = (ms) => Math.floor(ms) >>> 0;

// Colour of pixel (x, y) at time ms: 0xRRGGBB, or -1 for transparent.
export function xmasPixel(icon, x, y, ms) {
  if (x < 0 || y < 0 || x >= XMAS_ICON_SIZE || y >= XMAS_ICON_SIZE) return -1;
  const step = Math.floor(u32(ms) / icon.periodMs);
  const art = icon.anim === "frames" && step % 2 === 1 ? icon.b : icon.a;
  const idx = art[y * XMAS_ICON_SIZE + x];
  if (idx === 0) return -1;
  if (icon.anim === "twinkle" && idx === icon.twinkleIdx) {
    const phase = (x * 7 + y * 13) % 4;
    return (step + phase) % 4 < 2 ? icon.palette[idx] : icon.twinkleAlt;
  }
  return icon.palette[idx];
}

// BOB: 0 or -1 (art pixels to shift up); 0 for every other kind.
export function xmasBob(icon, ms) {
  return icon.anim === "bob" && Math.floor(u32(ms) / icon.periodMs) % 2 === 1 ? -1 : 0;
}

// Snowflake i (0..XMAS_SNOW_COUNT-1) at time ms: top-left of a 2x2 flake, screen px.
export function xmasSnow(i, ms) {
  const speed = 1 + (i % 3);
  const fall = Math.floor(u32(ms) / 100) * speed;
  return {
    x: ((i * 53 + 17) % 316) + (Math.floor(fall / 20) % 2),
    y: ((i * 41 + fall) % 180) - 8,
  };
}
