#include <unity.h>
#include <fstream>
#include <sstream>
#include <string>
#include <string.h>
#include <stdlib.h>
#include <ArduinoJson.h>
#include "xmas.h"

void setUp() {}
void tearDown() {}

static JsonDocument cases;
static bool casesRead = false;

static void readCases() {
  std::ifstream f("test/fixtures/xmas-cases.json", std::ios::binary);
  std::stringstream ss; ss << f.rdbuf();
  casesRead = !deserializeJson(cases, ss.str());
}

static void test_cases_read() {
  TEST_ASSERT_TRUE(casesRead);
  TEST_ASSERT_TRUE(cases["state"].size() > 0);
}

static const char *kindName(XmasKind k) {
  switch (k) {
    case XMAS_COUNTDOWN: return "countdown";
    case XMAS_EVE: return "eve";
    case XMAS_DAY: return "day";
    default: return "hidden";
  }
}

// An icon from its art.json form, as tools/gen_xmas_art.py reads it.
static XmasIcon iconFrom(JsonObjectConst j) {
  XmasIcon ic;
  memset(&ic, 0, sizeof ic);
  ic.name = j["name"];
  for (JsonPairConst p : j["palette"].as<JsonObjectConst>())
    ic.palette[strtol(p.key().c_str(), nullptr, 16)] = strtoul(p.value().as<const char *>() + 1, nullptr, 16);
  const char *anim = j["anim"];
  ic.anim = strcmp(anim, "frames") == 0 ? XMAS_ANIM_FRAMES
          : strcmp(anim, "twinkle") == 0 ? XMAS_ANIM_TWINKLE
          : strcmp(anim, "bob") == 0 ? XMAS_ANIM_BOB : XMAS_ANIM_NONE;
  ic.periodMs = j["periodMs"];
  const char *frames[2] = {"a", "b"};
  uint8_t *dst[2] = {ic.a, ic.b};
  for (int f = 0; f < 2; f++) {
    JsonArrayConst rows = j[frames[f]];
    if (rows.isNull()) continue;
    TEST_ASSERT_EQUAL(16, rows.size());
    for (int y = 0; y < 16; y++) {
      const char *row = rows[y];
      TEST_ASSERT_EQUAL(16, strlen(row));
      for (int x = 0; x < 16; x++)
        dst[f][y * 16 + x] = row[x] == '.' ? 0 : (uint8_t)strtol(std::string(1, row[x]).c_str(), nullptr, 16);
    }
  }
  if (!j["twinkle"].isNull()) {
    ic.twinkleIdx = j["twinkle"]["index"];
    ic.twinkleAlt = strtoul(j["twinkle"]["alt"].as<const char *>() + 1, nullptr, 16);
  }
  return ic;
}

// ── xmasState ─────────────────────────────────────────────

static void test_state_cases() {
  for (JsonObjectConst c : cases["state"].as<JsonArrayConst>()) {
    const XmasState s = xmasState(c["trusted"], c["month"], c["mday"]);
    TEST_ASSERT_EQUAL_STRING(c["kind"].as<const char *>(), kindName(s.kind));
    if (s.kind == XMAS_HIDDEN) {
      TEST_ASSERT_EQUAL(0, s.daysLeft);
      TEST_ASSERT_EQUAL(0, s.icon);
    }
    if (c["daysLeft"].is<int>()) TEST_ASSERT_EQUAL(c["daysLeft"].as<int>(), s.daysLeft);
    if (c["icon"].is<int>()) TEST_ASSERT_EQUAL(c["icon"].as<int>(), s.icon);
  }
}

static void test_state_every_day() {
  for (uint8_t d = 1; d <= 25; d++) {
    const XmasState s = xmasState(true, 12, d);
    TEST_ASSERT_NOT_EQUAL(XMAS_HIDDEN, s.kind);
    TEST_ASSERT_EQUAL(d - 1, s.icon);
    TEST_ASSERT_EQUAL(25 - d, s.daysLeft);
    TEST_ASSERT_EQUAL(d <= 23 ? XMAS_COUNTDOWN : d == 24 ? XMAS_EVE : XMAS_DAY, s.kind);
  }
  TEST_ASSERT_EQUAL(XMAS_HIDDEN, xmasState(true, 12, 0).kind);
}

// ── xmasPixel, xmasBob, xmasSnow ──────────────────────────

static void test_pixel_cases() {
  for (JsonObjectConst c : cases["pixel"].as<JsonArrayConst>()) {
    const XmasIcon ic = iconFrom(cases[c["icon"].as<const char *>()]);
    TEST_ASSERT_EQUAL_INT32(c["rgb"].as<int32_t>(), xmasPixel(ic, c["x"], c["y"], c["ms"]));
  }
}

static void test_bob() {
  XmasIcon ic = iconFrom(cases["testIcon"]);
  TEST_ASSERT_EQUAL(0, xmasBob(ic, 700));          // frames never bob
  ic.anim = XMAS_ANIM_BOB;
  TEST_ASSERT_EQUAL(0, xmasBob(ic, 499));
  TEST_ASSERT_EQUAL(-1, xmasBob(ic, 500));
  TEST_ASSERT_EQUAL(0, xmasBob(ic, 1000));
}

static void test_snow_cases() {
  for (JsonObjectConst c : cases["snow"].as<JsonArrayConst>()) {
    int16_t x, y;
    xmasSnow(c["i"], c["ms"], &x, &y);
    TEST_ASSERT_EQUAL(c["x"].as<int>(), x);
    TEST_ASSERT_EQUAL(c["y"].as<int>(), y);
  }
}

// ── The icon table ────────────────────────────────────────

static void test_icons() {
  TEST_ASSERT_EQUAL(25, XMAS_ICON_COUNT);
  for (uint8_t i = 0; i < XMAS_ICON_COUNT; i++) {
    const XmasIcon &ic = XMAS_ICONS[i];
    TEST_ASSERT_NOT_NULL(ic.name);
    TEST_ASSERT_TRUE(ic.periodMs >= 100 && ic.periodMs <= 5000);
    bool drawn = false;
    int diff = 0;
    for (int p = 0; p < 256; p++) {
      if (ic.a[p]) drawn = true;
      if (ic.a[p] != ic.b[p]) diff++;
    }
    TEST_ASSERT_TRUE_MESSAGE(drawn, ic.name);
    if (ic.anim == XMAS_ANIM_FRAMES) {
      TEST_ASSERT_TRUE_MESSAGE(diff >= 1 && diff <= 40, ic.name);
    } else {
      for (int p = 0; p < 256; p++) TEST_ASSERT_EQUAL_MESSAGE(0, ic.b[p], ic.name);
    }
  }
}

int main() {
  UNITY_BEGIN();
  readCases();
  RUN_TEST(test_cases_read);
  RUN_TEST(test_state_cases);
  RUN_TEST(test_state_every_day);
  RUN_TEST(test_pixel_cases);
  RUN_TEST(test_bob);
  RUN_TEST(test_snow_cases);
  RUN_TEST(test_icons);
  return UNITY_END();
}
