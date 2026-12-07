#pragma once
// The Christmas page: which icon a December day shows, and the pixel maths for
// its light animation and the falling snow. Pure C++ with no Arduino headers,
// so it is unit-tested on the PC (pio test -e native) and compiled into the
// firmware. web/js/xmas.js holds the same rules for the flasher's preview; the
// shared cases in test/fixtures/xmas-cases.json keep the two in step.
#include <stdint.h>

enum XmasKind : uint8_t { XMAS_HIDDEN = 0, XMAS_COUNTDOWN, XMAS_EVE, XMAS_DAY };
struct XmasState { XmasKind kind; uint8_t daysLeft; uint8_t icon; };   // icon 0..24

// Hidden unless the clock is trusted and it is 1-25 December. 1-23 count down
// (daysLeft = 25 - mday), 24 is Christmas Eve, 25 is Christmas Day. The icon is
// mday - 1. Hidden gives daysLeft 0 and icon 0.
XmasState xmasState(bool clockTrusted, uint8_t month, uint8_t mday);

enum XmasAnim : uint8_t { XMAS_ANIM_NONE = 0, XMAS_ANIM_FRAMES, XMAS_ANIM_TWINKLE, XMAS_ANIM_BOB };
static const uint8_t XMAS_ICON_SIZE = 16, XMAS_ICON_COUNT = 25, XMAS_SNOW_COUNT = 12;
struct XmasIcon {
  const char *name;
  uint32_t palette[16];      // 0xRRGGBB; index 0 = transparent, unused
  uint8_t  a[256];           // frame A, row-major palette indices
  uint8_t  b[256];           // frame B (all 0 unless anim == FRAMES)
  XmasAnim anim;
  uint16_t periodMs;
  uint8_t  twinkleIdx;       // TWINKLE: the palette index that twinkles
  uint32_t twinkleAlt;       // TWINKLE: its other colour, 0xRRGGBB
};
// The 25 icons, day 1 first. Generated from lib/xmas/art.json into xmas_art.h
// by tools/gen_xmas_art.py.
extern const XmasIcon XMAS_ICONS[XMAS_ICON_COUNT];

// Colour of pixel (x, y) at time ms: 0xRRGGBB, or -1 for transparent.
int32_t xmasPixel(const XmasIcon &ic, uint8_t x, uint8_t y, uint32_t ms);
// BOB: 0 or -1 (art pixels to shift up); 0 for every other kind.
int8_t xmasBob(const XmasIcon &ic, uint32_t ms);
// Snowflake i (0..XMAS_SNOW_COUNT-1) at time ms: top-left of a 2x2 flake, screen px.
void xmasSnow(uint8_t i, uint32_t ms, int16_t *x, int16_t *y);
