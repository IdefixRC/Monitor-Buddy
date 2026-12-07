// Seasonal looks for the flasher. Christmas runs while it is 1-25 December
// anywhere on Earth: from 1 Dec 00:00 at UTC+14 to 26 Dec 00:00 at UTC-12,
// worked out from UTC so the visitor's own time zone doesn't matter.
export function christmasWindow(year) {
  return { start: Date.UTC(year, 10, 30, 10), end: Date.UTC(year, 11, 26, 12) };
}

export function isChristmasSeason(nowMs) {
  const { start, end } = christmasWindow(new Date(nowMs).getUTCFullYear());
  return nowMs >= start && nowMs < end;
}

// ?season=christmas or ?season=none for checking the look on any day.
export function seasonFrom(params, nowMs) {
  const forced = params.get("season");
  if (forced === "christmas") return "christmas";
  if (forced === "none") return null;
  return isChristmasSeason(nowMs) ? "christmas" : null;
}
