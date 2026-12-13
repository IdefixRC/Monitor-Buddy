#pragma once
// Runtime settings: the values config.h used to fix at compile time, stored
// on the board in /config.json and edited over serial by the web flasher.
// Pure C++ with no Arduino headers, so it is unit-tested on the PC
// (pio test -e native). main.cpp does all file and serial I/O.
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include "schema.h"

static const int CONFIG_VERSION = 4;
static const uint8_t SETTINGS_PAGE_COUNT = 9;
// Index order matches the PAGE_* ids in main.cpp (face = 0 ... github = 6, coin = 7, xmas = 8).
extern const char *const SETTINGS_PAGE_KEYS[SETTINGS_PAGE_COUNT];

static const uint8_t SETTINGS_STOCK_MAX = 5;
// One stock slot. A slot switched off keeps its symbol; the device skips it.
struct Stock {
  char symbol[11];
  bool on;
};

static const uint8_t SETTINGS_COIN_MAX = 5;
static const uint8_t SETTINGS_GITHUB_REPO_MAX = 5;
enum : uint8_t { COIN_COINBASE = 0, COIN_FINNHUB = 1 };
// One coin slot: a Coinbase pair ("SOL-EUR") and where its price comes from.
// A slot switched off keeps its pair; the device skips it.
struct Coin {
  char    pair[22];
  uint8_t source;   // COIN_*
  bool    on;
};

// Choice settings are stored as the index of their word.
enum : uint8_t { MOUNT_LEFT = 0, MOUNT_RIGHT = 1 };
enum : uint8_t { TEMP_CELSIUS = 0, TEMP_FAHRENHEIT = 1 };
enum : uint8_t { WIND_KMH = 0, WIND_MPH = 1 };
enum : uint8_t { CLOCK_24H = 0, CLOCK_12H_FORMAT = 1 };

// Night mode: from `start` until `end` (local hours, 0-23, they differ; the
// span may cross midnight) the backlight drops to `brightness` (8-255).
struct Night {
  bool    enabled;
  uint8_t start;
  uint8_t end;
  uint8_t brightness;
};

struct Settings {
  uint8_t mount;              // MOUNT_*
  uint8_t theme;              // 0-4
  uint8_t brightness;         // 8-255: a copy of /display.json's level, which wins at boot
  char    githubUser[40];     // "" hides the GitHub page
  char    githubToken[255];
  char    githubRepos[SETTINGS_GITHUB_REPO_MAX][141];
  uint8_t githubRepoCount;
  char    tzName[65];         // IANA name, for the weather request
  char    tzRule[65];         // POSIX TZ rule, for the clock
  char    ticker[11];         // copy of stocks[0].symbol, kept for firmware 1.2
  Stock   stocks[SETTINGS_STOCK_MAX];   // slot order; stocks[0] is always on
  uint8_t stockCount;                   // 1-5
  char    stockKey[65];
  Coin    coins[SETTINGS_COIN_MAX];
  uint8_t coinCount;   // 1-5; coins[0] is always on
  char    lat[16];
  char    lon[16];
  uint8_t clockFormat;        // CLOCK_24H or CLOCK_12H_FORMAT
  uint8_t tempUnit;           // TEMP_*
  uint8_t windUnit;           // WIND_*
  Night   night;
  bool    pages[SETTINGS_PAGE_COUNT];
};

// POSIX rule for a fixed UTC offset in hours, rounded to 15 minutes:
// +8 -> "<+08>-8", -5 -> "<-05>5", 0 -> "UTC0". POSIX counts west of UTC as
// positive, so the number's sign is the reverse of the offset's.
// False outside -12..+14 h or when out is too small.
bool tzRuleFromOffset(float hours, char *out, size_t outLen);

// Paths a stored file lacked, so they got their defaults ("ticker",
// "pages.github", ...): keys[0..count).
using AddedKeys = schema::Paths;

// out = defaults, then every valid key from `stored` on top. Missing keys go
// to `added`, invalid ones to `invalid` (key -> message) and keep their
// default. A null or non-object `stored` (no file) adds nothing: there is
// nothing to compare against. Unknown keys are ignored.
void settingsLoad(const Settings &defaults, JsonVariantConst stored,
                  Settings &out, AddedKeys &added, JsonObject invalid);

// out = current with `patch` merged in (a partial object is fine; groups such as "pages"
// merge per field, lists are replaced whole). True only if every known key in the patch is valid;
// otherwise `errors` holds key -> message and out must be discarded.
// Unknown keys and "v" are ignored.
bool settingsMerge(const Settings &current, JsonVariantConst patch,
                   Settings &out, JsonObject errors);

// Every key, plus "v" = CONFIG_VERSION.
void settingsToJson(const Settings &s, JsonObject out);

// {"ssid": 1-32 chars, "password": required; "" for an open network, else
// 8-63 chars}.
// ssidLen must be >= 33 and passLen >= 64.
bool wifiValidate(JsonVariantConst wifi, char *ssid, size_t ssidLen,
                  char *pass, size_t passLen, JsonObject errors);
