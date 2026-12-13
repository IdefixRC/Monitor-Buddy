#include <unity.h>
#include <string.h>
#include <string>
#include <ArduinoJson.h>
#include "settings.h"

void setUp() {}
void tearDown() {}

static Settings makeDefaults() {
  Settings s{};
  s.mount = MOUNT_LEFT;
  s.theme = 2;
  s.brightness = 180;
  strcpy(s.githubUser, "IdefixRC");
  strcpy(s.tzName, "Asia/Singapore");
  strcpy(s.tzRule, "<+08>-8");
  strcpy(s.ticker, "AAPL");
  strcpy(s.stocks[0].symbol, "AAPL"); s.stocks[0].on = true; s.stockCount = 1;
  strcpy(s.stockKey, "");
  strcpy(s.coins[0].pair, "BTC-USD"); s.coins[0].source = COIN_COINBASE; s.coins[0].on = true; s.coinCount = 1;
  strcpy(s.lat, "1.3119");
  strcpy(s.lon, "103.8149");
  s.clockFormat = CLOCK_24H;
  s.tempUnit = TEMP_CELSIUS;
  s.windUnit = WIND_KMH;
  s.night = {false, 23, 7, 26};
  for (uint8_t i = 0; i < SETTINGS_PAGE_COUNT; i++) s.pages[i] = true;
  return s;
}

static std::string dump(const Settings &s) {
  JsonDocument d;
  settingsToJson(s, d.to<JsonObject>());
  std::string out;
  serializeJson(d, out);
  return out;
}

static bool hasAdded(const AddedKeys &a, const char *key) {
  for (uint8_t i = 0; i < a.count; i++)
    if (strcmp(a.keys[i], key) == 0) return true;
  return false;
}

// Defaults as a stored file, ready to be edited by a test.
static void defaultsAsFile(JsonDocument &file) {
  settingsToJson(makeDefaults(), file.to<JsonObject>());
}

// ── settingsToJson ────────────────────────────────────────

static void test_to_json_writes_every_key() {
  JsonDocument d;
  settingsToJson(makeDefaults(), d.to<JsonObject>());
  TEST_ASSERT_EQUAL(CONFIG_VERSION, d["v"].as<int>());
  TEST_ASSERT_EQUAL_STRING("left", d["mount"]);
  TEST_ASSERT_EQUAL(2, d["theme"].as<int>());
  TEST_ASSERT_EQUAL(180, d["brightness"].as<int>());
  TEST_ASSERT_EQUAL_STRING("IdefixRC", d["github_user"]);
  TEST_ASSERT_EQUAL_STRING("Asia/Singapore", d["tz_name"]);
  TEST_ASSERT_EQUAL_STRING("<+08>-8", d["tz_rule"]);
  TEST_ASSERT_EQUAL_STRING("AAPL", d["ticker"]);
  TEST_ASSERT_EQUAL_STRING("AAPL", d["stocks"][0]["symbol"]);
  TEST_ASSERT_TRUE(d["stocks"][0]["on"].as<bool>());
  TEST_ASSERT_EQUAL(1, d["stocks"].size());
  TEST_ASSERT_EQUAL_STRING("", d["stock_key"]);
  TEST_ASSERT_EQUAL_STRING("1.3119", d["lat"]);
  TEST_ASSERT_EQUAL_STRING("103.8149", d["lon"]);
  TEST_ASSERT_EQUAL_STRING("celsius", d["temp_unit"]);
  TEST_ASSERT_EQUAL_STRING("kmh", d["wind_unit"]);
  for (uint8_t i = 0; i < SETTINGS_PAGE_COUNT; i++)
    TEST_ASSERT_TRUE(d["pages"][SETTINGS_PAGE_KEYS[i]].as<bool>());
}

// ── settingsLoad ──────────────────────────────────────────

static void test_load_without_file_keeps_defaults_and_adds_nothing() {
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), JsonVariantConst(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL_STRING(dump(makeDefaults()).c_str(), dump(out).c_str());
  TEST_ASSERT_EQUAL(0, added.count);
  TEST_ASSERT_EQUAL(0, inv.size());
}

static void test_load_applies_every_key() {
  JsonDocument file;
  deserializeJson(file,
    "{\"v\":1,\"mount\":\"right\",\"theme\":4,\"brightness\":99,\"github_user\":\"octo-cat\","
    "\"github_token\":\"\",\"github_repos\":[],"
    "\"tz_name\":\"Europe/Berlin\",\"tz_rule\":\"CET-1CEST,M3.5.0,M10.5.0/3\","
    "\"ticker\":\"AVGO\",\"stocks\":[{\"symbol\":\"AVGO\",\"on\":true}],\"stock_key\":\"abc123\",\"coins\":[{\"pair\":\"BTC-USD\",\"source\":\"coinbase\",\"on\":true}],\"lat\":\"48.1374\",\"lon\":\"11.5755\","
    "\"clock_format\":\"12h\",\"temp_unit\":\"fahrenheit\",\"wind_unit\":\"mph\","
    "\"night\":{\"enabled\":true,\"start\":22,\"end\":6,\"brightness\":40},"
    "\"pages\":{\"face\":true,\"clock\":false,\"date\":true,\"weather\":true,"
    "\"moon\":false,\"stock\":true,\"github\":true,\"coin\":true,\"xmas\":true}}");
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL(MOUNT_RIGHT, out.mount);
  TEST_ASSERT_EQUAL(4, out.theme);
  TEST_ASSERT_EQUAL_STRING("octo-cat", out.githubUser);
  TEST_ASSERT_EQUAL_STRING("Europe/Berlin", out.tzName);
  TEST_ASSERT_EQUAL_STRING("CET-1CEST,M3.5.0,M10.5.0/3", out.tzRule);
  TEST_ASSERT_EQUAL_STRING("AVGO", out.ticker);
  TEST_ASSERT_EQUAL_STRING("abc123", out.stockKey);
  TEST_ASSERT_EQUAL_STRING("48.1374", out.lat);
  TEST_ASSERT_EQUAL_STRING("11.5755", out.lon);
  TEST_ASSERT_EQUAL(TEMP_FAHRENHEIT, out.tempUnit);
  TEST_ASSERT_EQUAL(WIND_MPH, out.windUnit);
  TEST_ASSERT_EQUAL(CLOCK_12H_FORMAT, out.clockFormat);
  TEST_ASSERT_TRUE(out.night.enabled);
  TEST_ASSERT_EQUAL(22, out.night.start);
  TEST_ASSERT_EQUAL(6, out.night.end);
  TEST_ASSERT_EQUAL(40, out.night.brightness);
  TEST_ASSERT_FALSE(out.pages[1]);
  TEST_ASSERT_FALSE(out.pages[4]);
  TEST_ASSERT_TRUE(out.pages[5]);
  TEST_ASSERT_TRUE(out.pages[8]);
  TEST_ASSERT_EQUAL(0, added.count);
  TEST_ASSERT_EQUAL(0, inv.size());
}

static void test_load_missing_key_keeps_default_and_reports_it() {
  JsonDocument file;
  defaultsAsFile(file);
  file.remove("ticker");
  file["theme"] = 4;
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL(4, out.theme);
  TEST_ASSERT_EQUAL_STRING("AAPL", out.ticker);
  TEST_ASSERT_EQUAL(1, added.count);
  TEST_ASSERT_TRUE(hasAdded(added, "ticker"));
}

static void test_load_missing_page_is_reported() {
  JsonDocument file;
  defaultsAsFile(file);
  file["pages"].remove("github");
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_TRUE(out.pages[6]);
  TEST_ASSERT_TRUE(hasAdded(added, "pages.github"));
}

static void test_load_invalid_value_keeps_default() {
  JsonDocument file;
  defaultsAsFile(file);
  file["theme"] = 9;
  file["lat"] = "north";
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL(2, out.theme);
  TEST_ASSERT_EQUAL_STRING("1.3119", out.lat);
  TEST_ASSERT_FALSE(inv["theme"].isNull());
  TEST_ASSERT_FALSE(inv["lat"].isNull());
  TEST_ASSERT_EQUAL(0, added.count);
}

static void test_load_ignores_unknown_keys() {
  JsonDocument file;
  defaultsAsFile(file);
  file["future_key"] = 1;
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL_STRING(dump(makeDefaults()).c_str(), dump(out).c_str());
  TEST_ASSERT_EQUAL(0, added.count);
  TEST_ASSERT_EQUAL(0, inv.size());
}

// ── settingsMerge ─────────────────────────────────────────

static void test_merge_partial_changes_only_that_key() {
  JsonDocument patch;
  deserializeJson(patch, "{\"ticker\":\"AVGO\"}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_TRUE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  Settings expected = makeDefaults();
  strcpy(expected.ticker, "AVGO");
  strcpy(expected.stocks[0].symbol, "AVGO");
  TEST_ASSERT_EQUAL_STRING(dump(expected).c_str(), dump(out).c_str());
}

static void test_merge_partial_pages() {
  JsonDocument patch;
  deserializeJson(patch, "{\"pages\":{\"stock\":false}}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_TRUE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_FALSE(out.pages[5]);
  TEST_ASSERT_TRUE(out.pages[0]);
  TEST_ASSERT_TRUE(out.pages[6]);
}

static void test_merge_rejects_bad_values_with_errors() {
  JsonDocument patch;
  deserializeJson(patch,
    "{\"theme\":9,\"lat\":\"95\",\"mount\":\"up\",\"ticker\":\"aapl\","
    "\"temp_unit\":\"kelvin\",\"pages\":{\"clock\":\"yes\"}}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_FALSE(errs["theme"].isNull());
  TEST_ASSERT_FALSE(errs["lat"].isNull());
  TEST_ASSERT_FALSE(errs["mount"].isNull());
  TEST_ASSERT_FALSE(errs["ticker"].isNull());
  TEST_ASSERT_FALSE(errs["temp_unit"].isNull());
  TEST_ASSERT_FALSE(errs["pages.clock"].isNull());
}

static void test_merge_rejects_non_object() {
  JsonDocument patch;
  deserializeJson(patch, "[1]");
  Settings out; JsonDocument errs;
  TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_FALSE(errs["config"].isNull());
}

static void test_merge_accepts_empty_github_user_and_ignores_unknown() {
  JsonDocument patch;
  deserializeJson(patch, "{\"github_user\":\"\",\"v\":1,\"future_key\":true}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_TRUE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_EQUAL_STRING("", out.githubUser);
  TEST_ASSERT_EQUAL(0, errs.size());
}

static void test_merge_rejects_non_decimal_coordinates() {
  const char *bad[] = {" 48", "\n48", "0x1A", "1e1"};
  for (const char *v : bad) {
    JsonDocument patch;
    patch.to<JsonObject>()["lat"] = v;
    Settings out; JsonDocument errs;
    TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
    TEST_ASSERT_FALSE(errs["lat"].isNull());
  }
}

static void test_merge_rejects_nan_inf_and_out_of_range_coordinates() {
  const char *badLat[] = {"nan", "inf", "91"};
  for (const char *v : badLat) {
    JsonDocument patch;
    patch.to<JsonObject>()["lat"] = v;
    Settings out; JsonDocument errs;
    TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
    TEST_ASSERT_FALSE(errs["lat"].isNull());
  }
  JsonDocument patch;
  patch.to<JsonObject>()["lon"] = "-181";
  Settings out; JsonDocument errs;
  TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_FALSE(errs["lon"].isNull());
}

static void test_merge_accepts_etc_gmt_tz_name() {
  JsonDocument patch;
  deserializeJson(patch, "{\"tz_name\":\"Etc/GMT+8\"}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_TRUE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_EQUAL_STRING("Etc/GMT+8", out.tzName);
}

static void test_merge_rejects_url_breaking_characters() {
  JsonDocument patch;
  deserializeJson(patch, "{\"stock_key\":\"abc&symbol=X\",\"github_user\":\"a/b\"}");
  Settings out; JsonDocument errs;
  TEST_ASSERT_FALSE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_FALSE(errs["stock_key"].isNull());
  TEST_ASSERT_FALSE(errs["github_user"].isNull());
}

// ── Round trip ────────────────────────────────────────────

static void test_round_trip_through_json() {
  Settings s = makeDefaults();
  s.mount = MOUNT_RIGHT; s.theme = 0; s.windUnit = WIND_MPH; s.pages[3] = false;
  strcpy(s.tzRule, "EST5EDT,M3.2.0,M11.1.0");
  JsonDocument file;
  deserializeJson(file, dump(s));
  Settings out; AddedKeys added; JsonDocument inv;
  settingsLoad(makeDefaults(), file.as<JsonVariantConst>(), out, added, inv.to<JsonObject>());
  TEST_ASSERT_EQUAL_STRING(dump(s).c_str(), dump(out).c_str());
  TEST_ASSERT_EQUAL(0, added.count);
  TEST_ASSERT_EQUAL(0, inv.size());
}

// ── wifiValidate ──────────────────────────────────────────

static bool runWifi(const char *json, char *ssid, char *pass, JsonDocument &errs) {
  JsonDocument w;
  deserializeJson(w, json);
  return wifiValidate(w.as<JsonVariantConst>(), ssid, 33, pass, 64, errs.to<JsonObject>());
}

static void test_wifi_valid() {
  char ssid[33], pass[64]; JsonDocument errs;
  TEST_ASSERT_TRUE(runWifi("{\"ssid\":\"Home\",\"password\":\"secret123\"}", ssid, pass, errs));
  TEST_ASSERT_EQUAL_STRING("Home", ssid);
  TEST_ASSERT_EQUAL_STRING("secret123", pass);
}

static void test_wifi_open_network() {
  char ssid[33], pass[64]; JsonDocument errs;
  TEST_ASSERT_TRUE(runWifi("{\"ssid\":\"Cafe\",\"password\":\"\"}", ssid, pass, errs));
  TEST_ASSERT_EQUAL_STRING("", pass);
}

static void test_wifi_password_is_required() {
  char ssid[33], pass[64]; JsonDocument errs;
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"Cafe\"}", ssid, pass, errs));
  TEST_ASSERT_EQUAL_STRING("must be text (empty for an open network)", errs["wifi.password"] | "");
  TEST_ASSERT_TRUE(errs["wifi.ssid"].isNull());
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"Cafe\",\"password\":null}", ssid, pass, errs));
  TEST_ASSERT_EQUAL_STRING("must be text (empty for an open network)", errs["wifi.password"] | "");
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"Cafe\",\"password\":12345678}", ssid, pass, errs));
  TEST_ASSERT_FALSE(errs["wifi.password"].isNull());
}

static void test_wifi_rejects_bad_input() {
  char ssid[33], pass[64]; JsonDocument errs;
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"\",\"password\":\"secret123\"}", ssid, pass, errs));
  TEST_ASSERT_FALSE(errs["wifi.ssid"].isNull());
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"Home\",\"password\":\"short77\"}", ssid, pass, errs));
  TEST_ASSERT_FALSE(errs["wifi.password"].isNull());
  TEST_ASSERT_FALSE(runWifi("{\"ssid\":\"123456789012345678901234567890123\",\"password\":\"\"}", ssid, pass, errs));
  TEST_ASSERT_FALSE(errs["wifi.ssid"].isNull());
  TEST_ASSERT_FALSE(runWifi("\"Home\"", ssid, pass, errs));
  TEST_ASSERT_FALSE(errs["wifi"].isNull());
}

// ── tzRuleFromOffset ──────────────────────────────────────

static void test_tz_rule_whole_hours_east() {
  char r[24];
  TEST_ASSERT_TRUE(tzRuleFromOffset(8, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("<+08>-8", r);
}

static void test_tz_rule_whole_hours_west() {
  char r[24];
  TEST_ASSERT_TRUE(tzRuleFromOffset(-5, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("<-05>5", r);
}

static void test_tz_rule_half_and_quarter_hours() {
  char r[24];
  TEST_ASSERT_TRUE(tzRuleFromOffset(5.5f, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("<+0530>-5:30", r);
  TEST_ASSERT_TRUE(tzRuleFromOffset(5.75f, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("<+0545>-5:45", r);
  TEST_ASSERT_TRUE(tzRuleFromOffset(-3.5f, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("<-0330>3:30", r);
}

static void test_tz_rule_utc() {
  char r[24];
  TEST_ASSERT_TRUE(tzRuleFromOffset(0, r, sizeof r));
  TEST_ASSERT_EQUAL_STRING("UTC0", r);
}

static void test_tz_rule_rejects_out_of_range_and_small_buffer() {
  char r[24];
  TEST_ASSERT_FALSE(tzRuleFromOffset(15, r, sizeof r));
  TEST_ASSERT_FALSE(tzRuleFromOffset(-13, r, sizeof r));
  char tiny[4];
  TEST_ASSERT_FALSE(tzRuleFromOffset(8, tiny, sizeof tiny));
}

// The firmware copies its level into `current` first, so a SET without the key
// leaves it alone (src/main.cpp, mbSet).
static void test_merge_keeps_brightness_when_the_key_is_absent() {
  Settings current = makeDefaults(), out{};
  current.brightness = 120;
  JsonDocument patch, errs;
  deserializeJson(patch, "{\"theme\":1}");
  TEST_ASSERT_TRUE(settingsMerge(current, patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_EQUAL(120, out.brightness);
  TEST_ASSERT_EQUAL(1, out.theme);
}

static void test_merge_takes_a_new_brightness() {
  Settings out{};
  JsonDocument patch, errs;
  deserializeJson(patch, "{\"brightness\":200}");
  TEST_ASSERT_TRUE(settingsMerge(makeDefaults(), patch.as<JsonVariantConst>(), out, errs.to<JsonObject>()));
  TEST_ASSERT_EQUAL(200, out.brightness);
}

// ── The @MB line budget (spec §4.6) ───────────────────────

// The largest GET reply a board can really send: every text field at its
// maximum, five stocks and five coins. A key missing from a file holds its
// short default, so "every field at max" and "every path added" cannot happen
// together; after a 1.2 -> 1.3 update only the new keys are reported, which
// include the added paths. The line must fit the reply buffer with a quarter to spare.
static void test_largest_get_reply_fits_with_room() {
  Settings s = makeDefaults();
  s.mount = MOUNT_RIGHT; s.theme = 4;
  memset(s.githubUser, 'a', 39); s.githubUser[39] = '\0';
  memset(s.githubToken, 't', 254); s.githubToken[254] = '\0';
  for (uint8_t i = 0; i < SETTINGS_GITHUB_REPO_MAX; i++) {
    memset(s.githubRepos[i], 'a', 140);
    s.githubRepos[i][39] = '/';
    s.githubRepos[i][140] = '\0';
  }
  s.githubRepoCount = SETTINGS_GITHUB_REPO_MAX;
  memset(s.tzName, 'a', 64);     s.tzName[64] = '\0';
  memset(s.tzRule, 'A', 64);     s.tzRule[64] = '\0';
  memset(s.ticker, 'A', 10);     s.ticker[10] = '\0';
  for (uint8_t i = 0; i < SETTINGS_STOCK_MAX; i++) { memset(s.stocks[i].symbol, 'A', 10); s.stocks[i].symbol[10] = '\0'; s.stocks[i].on = true; }
  s.stockCount = SETTINGS_STOCK_MAX;
  memset(s.stockKey, 'k', 64);   s.stockKey[64] = '\0';
  for (uint8_t i = 0; i < SETTINGS_COIN_MAX; i++) {
    memset(s.coins[i].pair, 'A', 10); s.coins[i].pair[10] = '-'; memset(s.coins[i].pair + 11, 'B', 10); s.coins[i].pair[21] = '\0';
    s.coins[i].source = COIN_COINBASE; s.coins[i].on = true;   // the longer word
  }
  s.coinCount = SETTINGS_COIN_MAX;
  strcpy(s.lat, "-12.34567890123");
  strcpy(s.lon, "-123.4567890123");
  s.tempUnit = TEMP_FAHRENHEIT;
  s.clockFormat = CLOCK_12H_FORMAT;
  s.brightness = 255;
  s.night = {false, 23, 22, 255};
  JsonDocument d;
  d["ok"] = true; d["cmd"] = "GET"; d["id"] = 4294967295UL;
  d["v"] = CONFIG_VERSION; d["stored"] = true;
  settingsToJson(s, d["config"].to<JsonObject>());
  JsonArray added = d["added"].to<JsonArray>();
  const char *all[] = {"brightness", "github_token", "github_repos", "clock_format", "night", "coins", "pages.coin"};
  for (const char *k : all) added.add(k);
  size_t line = 4 + measureJson(d) + 1;   // "@MB " + JSON + "\n"
  TEST_ASSERT_LESS_OR_EQUAL(4096 * 3 / 4, line);
}

// The largest SET line the flasher sends: the whole config plus Wi-Fi.
static void test_largest_set_line_fits_with_room() {
  Settings s = makeDefaults();
  s.mount = MOUNT_RIGHT; s.theme = 4;
  memset(s.githubUser, 'a', 39); s.githubUser[39] = '\0';
  memset(s.githubToken, 't', 254); s.githubToken[254] = '\0';
  for (uint8_t i = 0; i < SETTINGS_GITHUB_REPO_MAX; i++) {
    memset(s.githubRepos[i], 'a', 140);
    s.githubRepos[i][39] = '/';
    s.githubRepos[i][140] = '\0';
  }
  s.githubRepoCount = SETTINGS_GITHUB_REPO_MAX;
  memset(s.tzName, 'a', 64);     s.tzName[64] = '\0';
  memset(s.tzRule, 'A', 64);     s.tzRule[64] = '\0';
  for (uint8_t i = 0; i < SETTINGS_STOCK_MAX; i++) { memset(s.stocks[i].symbol, 'A', 10); s.stocks[i].symbol[10] = '\0'; s.stocks[i].on = true; }
  s.stockCount = SETTINGS_STOCK_MAX;
  memset(s.ticker, 'A', 10);     s.ticker[10] = ' ';
  memset(s.stockKey, 'k', 64);   s.stockKey[64] = '\0';
  for (uint8_t i = 0; i < SETTINGS_COIN_MAX; i++) {
    memset(s.coins[i].pair, 'A', 10); s.coins[i].pair[10] = '-'; memset(s.coins[i].pair + 11, 'B', 10); s.coins[i].pair[21] = '\0';
    s.coins[i].source = COIN_COINBASE; s.coins[i].on = true;   // the longer word
  }
  s.coinCount = SETTINGS_COIN_MAX;
  strcpy(s.lat, "-12.34567890123");
  strcpy(s.lon, "-123.4567890123");
  s.tempUnit = TEMP_FAHRENHEIT;
  s.clockFormat = CLOCK_12H_FORMAT;
  s.brightness = 255;
  s.night = {false, 23, 22, 255};
  JsonDocument d;
  d["id"] = 4294967295UL;
  settingsToJson(s, d["config"].to<JsonObject>());
  d["wifi"]["ssid"] = std::string(32, 's');
  d["wifi"]["password"] = std::string(63, 'p');
  size_t line = 8 + measureJson(d) + 1;   // "@MB SET " + JSON + "\n"
  TEST_ASSERT_LESS_OR_EQUAL(4096 * 3 / 4, line);
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_merge_keeps_brightness_when_the_key_is_absent);
  RUN_TEST(test_merge_takes_a_new_brightness);
  RUN_TEST(test_tz_rule_whole_hours_east);
  RUN_TEST(test_tz_rule_whole_hours_west);
  RUN_TEST(test_tz_rule_half_and_quarter_hours);
  RUN_TEST(test_tz_rule_utc);
  RUN_TEST(test_tz_rule_rejects_out_of_range_and_small_buffer);
  RUN_TEST(test_to_json_writes_every_key);
  RUN_TEST(test_load_without_file_keeps_defaults_and_adds_nothing);
  RUN_TEST(test_load_applies_every_key);
  RUN_TEST(test_load_missing_key_keeps_default_and_reports_it);
  RUN_TEST(test_load_missing_page_is_reported);
  RUN_TEST(test_load_invalid_value_keeps_default);
  RUN_TEST(test_load_ignores_unknown_keys);
  RUN_TEST(test_merge_partial_changes_only_that_key);
  RUN_TEST(test_merge_partial_pages);
  RUN_TEST(test_merge_rejects_bad_values_with_errors);
  RUN_TEST(test_merge_rejects_non_object);
  RUN_TEST(test_merge_accepts_empty_github_user_and_ignores_unknown);
  RUN_TEST(test_merge_rejects_non_decimal_coordinates);
  RUN_TEST(test_merge_rejects_nan_inf_and_out_of_range_coordinates);
  RUN_TEST(test_merge_accepts_etc_gmt_tz_name);
  RUN_TEST(test_merge_rejects_url_breaking_characters);
  RUN_TEST(test_round_trip_through_json);
  RUN_TEST(test_wifi_valid);
  RUN_TEST(test_wifi_open_network);
  RUN_TEST(test_wifi_password_is_required);
  RUN_TEST(test_wifi_rejects_bad_input);
  RUN_TEST(test_largest_get_reply_fits_with_room);
  RUN_TEST(test_largest_set_line_fits_with_room);
  return UNITY_END();
}
