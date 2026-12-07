#include "xmas.h"
#include "xmas_art.h"

XmasState xmasState(bool clockTrusted, uint8_t month, uint8_t mday) {
  if (!clockTrusted || month != 12 || mday < 1 || mday > 25) return {XMAS_HIDDEN, 0, 0};
  const XmasKind kind = mday <= 23 ? XMAS_COUNTDOWN : (mday == 24 ? XMAS_EVE : XMAS_DAY);
  return {kind, (uint8_t)(25 - mday), (uint8_t)(mday - 1)};
}

int32_t xmasPixel(const XmasIcon &ic, uint8_t x, uint8_t y, uint32_t ms) {
  if (x >= XMAS_ICON_SIZE || y >= XMAS_ICON_SIZE) return -1;
  const uint32_t step = ms / ic.periodMs;
  const uint8_t *art = (ic.anim == XMAS_ANIM_FRAMES && step % 2 == 1) ? ic.b : ic.a;
  const uint8_t idx = art[y * XMAS_ICON_SIZE + x];
  if (idx == 0) return -1;
  if (ic.anim == XMAS_ANIM_TWINKLE && idx == ic.twinkleIdx) {
    const uint32_t phase = (x * 7u + y * 13u) % 4u;
    return (int32_t)((step + phase) % 4u < 2u ? ic.palette[idx] : ic.twinkleAlt);
  }
  return (int32_t)ic.palette[idx];
}

int8_t xmasBob(const XmasIcon &ic, uint32_t ms) {
  return (ic.anim == XMAS_ANIM_BOB && (ms / ic.periodMs) % 2 == 1) ? -1 : 0;
}

void xmasSnow(uint8_t i, uint32_t ms, int16_t *x, int16_t *y) {
  const uint32_t speed = 1u + i % 3u;          // px per 100 ms
  const uint32_t fall = (ms / 100u) * speed;
  *y = (int16_t)((int32_t)((i * 41u + fall) % 180u) - 8);
  *x = (int16_t)((i * 53u + 17u) % 316u + (fall / 20u) % 2u);
}
