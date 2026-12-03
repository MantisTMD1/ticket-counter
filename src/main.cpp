// Ticket Counter — Elecrow CrowPanel Advance 5.0" (ESP32-S3, 800x480 touchscreen)
//
//   Big green "+ Closed" button: add a closed ticket
//   Smaller "– Undo" button:     remove one added by mistake
//   Shows the clock and date. The count is saved, so it survives unplugging.

#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <driver/i2c.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <time.h>
#include <sys/time.h>

#include "config.h"
#include "pressstart_font.h"
#include "history.h"

// ---- Board wiring: Elecrow CrowPanel Advance 5.0" (V1.2+), from Elecrow's own example code ----
// The panel is 800x480 on a 16-bit parallel RGB bus; touch is a GT911 at I2C 0x5D.
class LGFX : public lgfx::LGFX_Device {
  lgfx::Bus_RGB _bus;
  lgfx::Panel_RGB _panel;
  lgfx::Touch_GT911 _touch;

 public:
  LGFX() {
    {
      auto cfg = _panel.config();
      cfg.memory_width = cfg.panel_width = 800;
      cfg.memory_height = cfg.panel_height = 480;
      cfg.offset_x = cfg.offset_y = 0;
      _panel.config(cfg);
    }
    {
      auto cfg = _panel.config_detail();
      cfg.use_psram = 1;
      _panel.config_detail(cfg);
    }
    {
      auto cfg = _bus.config();
      cfg.panel = &_panel;
      cfg.pin_d0 = GPIO_NUM_21;  // B0
      cfg.pin_d1 = GPIO_NUM_47;  // B1
      cfg.pin_d2 = GPIO_NUM_48;  // B2
      cfg.pin_d3 = GPIO_NUM_45;  // B3
      cfg.pin_d4 = GPIO_NUM_38;  // B4
      cfg.pin_d5 = GPIO_NUM_9;   // G0
      cfg.pin_d6 = GPIO_NUM_10;  // G1
      cfg.pin_d7 = GPIO_NUM_11;  // G2
      cfg.pin_d8 = GPIO_NUM_12;  // G3
      cfg.pin_d9 = GPIO_NUM_13;  // G4
      cfg.pin_d10 = GPIO_NUM_14; // G5
      cfg.pin_d11 = GPIO_NUM_7;  // R0
      cfg.pin_d12 = GPIO_NUM_17; // R1
      cfg.pin_d13 = GPIO_NUM_18; // R2
      cfg.pin_d14 = GPIO_NUM_3;  // R3
      cfg.pin_d15 = GPIO_NUM_46; // R4
      cfg.pin_henable = GPIO_NUM_42;
      cfg.pin_vsync = GPIO_NUM_41;
      cfg.pin_hsync = GPIO_NUM_40;
      cfg.pin_pclk = GPIO_NUM_39;
      cfg.freq_write = 12000000;  // Elecrow uses 16 MHz; slower leaves PSRAM bandwidth for drawing (less glitching)
      cfg.hsync_polarity = 0;
      cfg.hsync_front_porch = 8;
      cfg.hsync_pulse_width = 4;
      cfg.hsync_back_porch = 8;
      cfg.vsync_polarity = 0;
      cfg.vsync_front_porch = 8;
      cfg.vsync_pulse_width = 4;
      cfg.vsync_back_porch = 8;
      cfg.pclk_idle_high = 1;
      _bus.config(cfg);
    }
    _panel.setBus(&_bus);
    {
      auto cfg = _touch.config();
      cfg.x_min = 0;
      cfg.x_max = 800;
      cfg.y_min = 0;
      cfg.y_max = 480;
      cfg.pin_int = -1;
      cfg.pin_rst = -1;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.i2c_port = I2C_NUM_0;
      cfg.pin_sda = GPIO_NUM_15;
      cfg.pin_scl = GPIO_NUM_16;
      cfg.freq = 400000;
      cfg.i2c_addr = 0x5D;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};

bool panelCtrl(uint8_t cmd);
void startCelebration(bool weekly);
const int W = 800, H = 480;

LGFX lcd;
LGFX_Sprite frame(&lcd);  // draw into memory, then push the whole frame (no flicker)


// ---- color themes (picked in Settings) ----
struct Theme {
  const char *name;
  uint8_t bg[3];     // background
  uint8_t text[3];   // main text, "+" button
  uint8_t dim[3];    // labels, "Undo" button
  uint8_t line[3];   // divider line, pressed Undo
  uint8_t hi[3];     // flashes, goal met, pressed "+"
  uint8_t panel[3];  // Undo button / empty bar fill
};
const Theme THEMES[] = {
    {"MATRIX", {0, 0, 0}, {0, 255, 65}, {0, 143, 17}, {0, 59, 0}, {190, 255, 200}, {0, 20, 4}},
    {"AMBER", {8, 5, 0}, {255, 176, 0}, {170, 105, 0}, {72, 44, 0}, {255, 226, 150}, {28, 17, 0}},
    {"ICE", {0, 4, 10}, {0, 220, 255}, {0, 125, 165}, {0, 48, 70}, {190, 245, 255}, {0, 16, 28}},
    {"SYNTH", {12, 2, 22}, {255, 60, 200}, {150, 70, 210}, {60, 20, 90}, {255, 190, 240}, {30, 8, 46}},
    {"MONO", {0, 0, 0}, {235, 235, 235}, {130, 130, 130}, {52, 52, 52}, {255, 255, 255}, {22, 22, 22}},
    {"RUBY", {8, 0, 0}, {255, 55, 65}, {165, 35, 45}, {72, 12, 16}, {255, 185, 185}, {28, 4, 6}},
};
const int THEME_COUNT = sizeof(THEMES) / sizeof(THEMES[0]);
int themeIndex = 0;

// The colors everything draws with. applyTheme() fills them in.
uint16_t C_BG, C_TEXT, C_DIM, C_LINE, C_ADD, C_ADD_DOWN, C_SUB, C_SUB_BG, C_SUB_DOWN;
uint16_t rgb(const uint8_t *c) { return lgfx::color565(c[0], c[1], c[2]); }

// Blend between two theme colors: t = 0 gives a, 255 gives b.
uint16_t mixRGB(const uint8_t *a, const uint8_t *b, int t) {
  return lgfx::color565(a[0] + (b[0] - a[0]) * t / 255, a[1] + (b[1] - a[1]) * t / 255,
                        a[2] + (b[2] - a[2]) * t / 255);
}

void applyTheme(int i) {
  themeIndex = (i % THEME_COUNT + THEME_COUNT) % THEME_COUNT;
  const Theme &t = THEMES[themeIndex];
  C_BG = rgb(t.bg);
  C_TEXT = rgb(t.text);
  C_DIM = rgb(t.dim);
  C_LINE = rgb(t.line);
  C_ADD = C_TEXT;
  C_ADD_DOWN = rgb(t.hi);
  C_SUB = C_DIM;
  C_SUB_BG = rgb(t.panel);
  C_SUB_DOWN = C_LINE;
}

// ---- button areas ----
struct Rect {
  int x, y, w, h;
  bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
// (800x480 layout, 30 px side margins)
const Rect BTN_SUB = {30, 350, 250, 104};
const Rect BTN_ADD = {300, 350, 470, 104};
const Rect BTN_GEAR = {690, 0, 110, 104};  // settings (top-right corner; tap area is bigger than the icon)
const int DATE_RIGHT = 680;                // the date ends here, left of the gear

// settings screen
const Rect BTN_DONE = {610, 20, 160, 64};
Rect themeTile(int i) { return {30 + (i % 3) * 255, 146 + (i / 3) * 74, 230, 64}; }
const Rect BTN_DIM = {30, 328, 100, 60};
const Rect BTN_BRIGHT = {670, 328, 100, 60};
const Rect BTN_PAST = {30, 404, 230, 62};   // opens the past-days editor
const Rect BTN_CLOCK = {285, 404, 230, 62}; // opens the clock screen (time zone, 12/24 hour)
const Rect BTN_RESET = {540, 404, 230, 62}; // tap twice to clear all counts

// clock screen
const Rect TZ_PREV = {30, 150, 110, 96};
const Rect TZ_NEXT = {660, 150, 110, 96};
const Rect BTN_H12 = {30, 376, 360, 84};
const Rect BTN_H24 = {410, 376, 360, 84};

// past-days editor
const Rect BTN_PREV = {30, 120, 110, 96};   // one day further back
const Rect BTN_NEXT = {660, 120, 110, 96};  // one day forward (up to today)
const int EDIT_STEPS[4] = {-5, -1, 1, 5};
Rect editBtn(int i) { return {30 + i * 190, 376, 170, 84}; }

// ---- time zones (picked in Settings > Clock; TIMEZONE in config.h is the default) ----
struct Zone { const char *name; const char *tz; };
const Zone ZONES[] = {
  {"HAWAII", "HST10"},
  {"ALASKA", "AKST9AKDT,M3.2.0,M11.1.0"},
  {"US PACIFIC", "PST8PDT,M3.2.0,M11.1.0"},
  {"ARIZONA", "MST7"},
  {"US MOUNTAIN", "MST7MDT,M3.2.0,M11.1.0"},
  {"US CENTRAL", "CST6CDT,M3.2.0,M11.1.0"},
  {"US EASTERN", "EST5EDT,M3.2.0,M11.1.0"},
  {"ATLANTIC", "AST4ADT,M3.2.0,M11.1.0"},
  {"SAO PAULO", "<-03>3"},
  {"UTC", "UTC0"},
  {"UK / IRELAND", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"CENTRAL EUROPE", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"EASTERN EUROPE", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"INDIA", "IST-5:30"},
  {"CHINA", "CST-8"},
  {"JAPAN", "JST-9"},
  {"SYDNEY", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"NEW ZEALAND", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
};
const int ZONE_COUNT = sizeof ZONES / sizeof ZONES[0];
int zoneIndex = -1;        // -1 = TIMEZONE from config.h when it isn't in the list
bool use24h = USE_24_HOUR;
const char *tzString() { return zoneIndex >= 0 ? ZONES[zoneIndex].tz : TIMEZONE; }
const char *zoneName() { return zoneIndex >= 0 ? ZONES[zoneIndex].name : "CUSTOM"; }
int defaultZone() {
  for (int i = 0; i < ZONE_COUNT; i++)
    if (strcmp(ZONES[i].tz, TIMEZONE) == 0) return i;
  return -1;
}
void applyZone(int i) {
  zoneIndex = i < -1 || i >= ZONE_COUNT ? defaultZone() : i;
  setenv("TZ", tzString(), 1);
  tzset();
}

// ---- state ----
Preferences prefs;
History hist;               // the last 60 days of counts (see history.h)
int &count = hist.counts[0];  // today's count
uint32_t flashUntil = 0;
uint16_t flashColor = 0;
bool settingsOpen = false;
bool editorOpen = false;      // the past-days editor
bool clockOpen = false;       // the clock screen (time zone, 12/24 hour)
bool editorChanged = false;   // something was edited (saved right away on DONE, not 2 minutes later)
int editAgo = 1;              // which day the editor shows (0 = today, 1 = yesterday, ...)
uint32_t resetArmedAt = 0;    // Reset All was tapped once; a second tap within 4 s confirms
bool resetArmed() { return resetArmedAt && millis() - resetArmedAt < 4000; }
uint32_t settingsTouchedAt = 0;  // settings close by themselves after 30 s of no taps
int brightness = 100;            // backlight, 10-100 %
int pressedBtn = 0;  // 0 none, 1 add, -1 sub (for the pressed look)
bool dirty = true;
int lastMinute = -1;
bool celebratedToday = false;  // so the daily celebration plays once per day
bool celebratedWeek = false;   // so the weekly celebration plays once per week
bool weeklyCelebration = false;  // which celebration is playing
uint32_t celebrateStart = 0, celebrateUntil = 0;
bool celebrating() { return millis() < celebrateUntil; }
float barShown = -1;  // progress bar fill currently on screen (0..1); slides toward the real value

float barTarget() { return count >= DAILY_GOAL ? 1.0f : (float)count / DAILY_GOAL; }

uint32_t ntpSyncedAt = 0, wifiStartedAt = 0;
const int RESYNC_HOUR = 3;  // nightly Wi-Fi time sync at 3:00 AM
void connectWifi();
// (ntpSyncedAt = millis() when the internet time last arrived, 0 = not yet)
bool timeValid() { return time(nullptr) > 1700000000; }

// ---- battery-backed clock chip (BM8563/PCF8563 at I2C 0x51) ----
// Holds the time (in UTC) while unplugged, if a CR1220 coin cell is in its holder.
const uint8_t RTC_ADDR = 0x51;
uint8_t bcd(int v) { return ((v / 10) << 4) | (v % 10); }
int unbcd(uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); }

long long daysFromCivil(int y, int m, int d) {  // days since 1970-01-01
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097LL + doe - 719468;
}

// Returns the chip's time, or 0 if it lost power (its "voltage low" flag is set) or didn't answer.
time_t rtcRead() {
  uint8_t reg = 0x02, r[7];
  if (!lgfx::i2c::transactionWriteRead(I2C_NUM_0, RTC_ADDR, &reg, 1, r, 7, 100000).has_value()) return 0;
  if (r[0] & 0x80) return 0;  // VL: the clock stopped at some point, so the time is garbage
  int sec = unbcd(r[0] & 0x7F), min = unbcd(r[1] & 0x7F), hour = unbcd(r[2] & 0x3F);
  int day = unbcd(r[3] & 0x3F), mon = unbcd(r[5] & 0x1F), year = 2000 + unbcd(r[6]);
  return (time_t)(daysFromCivil(year, mon, day) * 86400LL + hour * 3600 + min * 60 + sec);
}

bool rtcWrite(time_t t) {
  struct tm u;
  gmtime_r(&t, &u);
  uint8_t d[8] = {0x02, bcd(u.tm_sec), bcd(u.tm_min), bcd(u.tm_hour), bcd(u.tm_mday),
                  (uint8_t)u.tm_wday, bcd(u.tm_mon + 1), bcd(u.tm_year % 100)};  // writing seconds clears VL
  return lgfx::i2c::transactionWrite(I2C_NUM_0, RTC_ADDR, d, 8, 100000).has_value();
}

// Today's day number (days since 1970-01-01 on the local calendar).
long todayNum() {
  time_t t = time(nullptr);
  struct tm lt;
  localtime_r(&t, &lt);
  return (long)dayFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
}

int currentStreak() { return hist.streak(); }

// Writing to flash briefly stops the screen from reading its picture out of PSRAM, which makes
// it glitch for a moment. So taps don't save right away: requestSave() waits until 2 minutes
// after the last tap, when you're probably not looking (unplugging within those 2 minutes
// loses only the latest taps). Midnight/Sunday resets still save immediately.
const uint32_t SAVE_DELAY_MS = 2 * 60 * 1000UL;
uint32_t saveDueAt = 0;
void requestSave() { saveDueAt = millis() + SAVE_DELAY_MS; if (!saveDueAt) saveDueAt = 1; }

void save() {
  saveDueAt = 0;
  prefs.putInt("theme", themeIndex);
  prefs.putInt("bright", brightness);
  prefs.putInt("tz", zoneIndex);
  prefs.putBool("h24", use24h);
  prefs.putBytes("hist", hist.counts, sizeof hist.counts);
  prefs.putLong("hbase", hist.base);
  prefs.putInt("hbest", hist.frozenBest);
  prefs.putBool("cele", celebratedToday);
  prefs.putBool("celewk", celebratedWeek);
}

// Moves the history forward when the date changes (at midnight, or after being unplugged).
void checkNewDay() {
  if (!timeValid()) return;
  long today = todayNum();
  long was = hist.base;
  if (was == today) return;
  if (hist.advanceTo(today) == 0 && was != 0) return;  // clock went backwards: leave it
  if (was == 0 || weekPeriodStartOf(was) != weekPeriodStartOf(today)) celebratedWeek = false;  // new week or month
  celebratedToday = false;
  save();
  dirty = true;
}

// ---- clock setting over USB:  "T<unix seconds>,<utc offset seconds>\n" ----
void handleSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (line.startsWith("T")) {
        long long epoch = atoll(line.c_str() + 1);
        // (settime.py also sends the computer's UTC offset; it's ignored so the time zone picked
        // in Settings > Clock, with its daylight-saving dates, always decides the local time.)
        struct timeval tv = {(time_t)epoch, 0};
        settimeofday(&tv, nullptr);
        rtcWrite(tv.tv_sec);  // so the time survives unplugging (needs the coin cell)
        Serial.println("OK clock set");
        checkNewDay();
        dirty = true;
      } else if (line.startsWith("L")) {  // diagnostics: send a raw byte to the panel controller
        int v = atoi(line.c_str() + 1);
        Serial.printf("panel controller <- %d: %s\n", v, panelCtrl(v) ? "ok" : "no answer");
      } else if (line == "R") {  // diagnostics: paint the panel red directly
        lcd.fillScreen(TFT_RED);
        Serial.println("OK red");
        delay(3000);
        dirty = true;
      } else if (line == "C" || line == "CW") {  // test: play the daily (C) or weekly (CW) celebration
        startCelebration(line == "CW");
        Serial.println("OK celebrating");
      } else if (line == "W") {  // test: re-sync the clock over Wi-Fi now
        if (strlen(WIFI_SSID) && WiFi.getMode() == WIFI_OFF) connectWifi();
        Serial.println("OK syncing");
      } else if (line == "?") {
        time_t rt = rtcRead();
        const char *wifi = WiFi.getMode() == WIFI_OFF ? "off" : (WiFi.status() == WL_CONNECTED ? "connected" : "connecting/failed");
        int hy, hm, hd;
        civilFromDay(hist.base, hy, hm, hd);
        Serial.printf("count=%d yesterday=%d week=%d month=%d streak=%d best=%d today=%04d-%02d-%02d clock_chip=%s now=%ld "
                      "chip=%ld wifi=%s internet_time=%s zone=%s 24h=%d\n", count, hist.get(1), hist.weekTotal(), hist.monthTotal(), hist.streak(),
                      hist.best(), hy, hm, hd, rt ? "valid" : "not set / lost power", (long)time(nullptr), (long)rt,
                      wifi, ntpSyncedAt ? "synced" : "not yet", zoneName(), use24h);
        Serial.print("last 14 days (today first):");
        for (int i = 0; i < 14; i++) Serial.printf(" %d", hist.get(i));
        Serial.println();
      }
      line = "";
    } else if (line.length() < 64) {
      line += c;
    }
  }
}

// Copy the finished frame to the panel. The panel refreshes itself from PSRAM all the time and
// heavy PSRAM traffic makes it glitch, so only rows that changed since the last frame are copied.
LGFX_Sprite shown;  // copy of what's on the panel now
bool forceFullPush = true;

void present() {
  uint16_t *cur = (uint16_t *)frame.getBuffer();
  uint16_t *old = (uint16_t *)shown.getBuffer();
  lcd.startWrite();
  if (!cur || !old || frame.getColorDepth() != 16) {  // fallback: no room for the extra copy
    frame.pushSprite(0, 0);
  } else {
    for (int y = 0; y < H; y++) {
      uint16_t *row = cur + y * W, *was = old + y * W;
      if (!forceFullPush && memcmp(row, was, W * 2) == 0) continue;
      memcpy(was, row, W * 2);
      lcd.pushImage(0, y, W, 1, (lgfx::swap565_t *)row);
    }
  }
  lcd.endWrite();
  forceFullPush = false;
}

// ---- drawing ----
// All text uses Press Start 2P, an 8-bit NES-style pixel font (src/pressstart_font.h).
// It's stored at its native 8 px size and scaled by whole numbers, so every pixel stays square:
//   3 = labels/date/small text, 4 = buttons, 5 = values/celebration title, 6 = clock/titles,
//   15 = the big count
// At scale k a capital is 7k px tall and every character is 8k px wide.
void useFont(int scale) {
  frame.setFont(&PRESS_START);
  frame.setTextSize(scale);
}

// Baseline that vertically centers capitals on cy at scale k (capitals sit 1k above the baseline).
int centerBaseline(int cy, int k) { return cy + (9 * k) / 2; }

// A rounded box with a 3 px outline (used for the Undo, brightness and other "panel" buttons).
void outlineBox(const Rect &r, int radius, uint16_t color) {
  for (int k = 0; k < 3; k++) frame.drawRoundRect(r.x + k, r.y + k, r.w - 2 * k, r.h - 2 * k, radius - k, color);
}

void drawButton(const Rect &r, const char *text, uint16_t fg, uint16_t bg, bool outline) {
  frame.fillRoundRect(r.x, r.y, r.w, r.h, 9, bg);
  if (outline) outlineBox(r, 9, fg);
  useFont(4);
  frame.setTextColor(fg);
  frame.setTextDatum(baseline_center);
  frame.drawString(text, r.x + r.w / 2, centerBaseline(r.y + r.h / 2, 4));
}

// The big count: 15x (digits are 105 px tall, 120 px wide), centered on (cx, cy).
void drawBigNumber(int value, int cx, int cy, uint16_t color, uint16_t bg) {
  char s[12];
  snprintf(s, sizeof s, "%d", value);
  useFont(15);
  frame.setTextColor(color);
  frame.setTextDatum(baseline_center);
  frame.drawString(s, cx, centerBaseline(cy, 15));
  frame.setTextSize(1);
}

// A small cog: a ring of teeth around a solid hub, with a hole in the middle.
void drawGear(int cx, int cy, uint16_t color) {
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    frame.fillCircle(cx + cosf(a) * 19, cy + sinf(a) * 19, 6, color);
  }
  frame.fillCircle(cx, cy, 17, color);
  frame.fillCircle(cx, cy, 8, C_BG);
}

void upper(char *s) {
  for (; *s; s++) *s = toupper(*s);
}

void drawScreen() {
  frame.fillScreen(C_BG);
  char buf[48];

  // ---- top row: time + date ----
  if (timeValid()) {
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    if (use24h) {
      strftime(buf, sizeof buf, "%H:%M", &lt);
    } else {
      int h12 = lt.tm_hour % 12 == 0 ? 12 : lt.tm_hour % 12;
      snprintf(buf, sizeof buf, "%d:%02d", h12, lt.tm_min);
    }
    useFont(6);
    frame.setTextColor(C_TEXT);
    frame.setTextDatum(baseline_left);
    frame.drawString(buf, 30, 80);
    if (!use24h) {
      int tw = frame.textWidth(buf);
      useFont(3);
      frame.setTextColor(C_DIM);
      frame.drawString(lt.tm_hour < 12 ? "AM" : "PM", 30 + tw + 12, 80);
    }
    strftime(buf, sizeof buf, "%a %b ", &lt);
    snprintf(buf + strlen(buf), sizeof buf - strlen(buf), "%d", lt.tm_mday);
    upper(buf);
    useFont(3);
    frame.setTextColor(C_DIM);
    frame.setTextDatum(baseline_right);
    frame.drawString(buf, DATE_RIGHT, 80);
  } else {
    useFont(6);
    frame.setTextColor(C_DIM);
    frame.setTextDatum(baseline_left);
    frame.drawString("--:--", 30, 80);
    useFont(3);
    frame.setTextDatum(baseline_right);
    frame.drawString(strlen(WIFI_SSID) ? "WI-FI..." : "SET CLOCK", DATE_RIGHT, 80);
  }
  drawGear(742, 56, C_DIM);
  frame.drawFastHLine(30, 108, W - 60, C_LINE);

  // ---- the big number ----
  bool flashing = millis() < flashUntil;
  drawBigNumber(count, W / 2, 202, flashing ? flashColor : C_TEXT, C_BG);

  bool met = count >= DAILY_GOAL;

  // ---- side columns: a small label with a value under it ----
  // (y = the label's top edge; labels are 3x = 21 px tall, values 5x = 35 px tall)
  auto stat = [&](const char *label, const char *value, int x, int y, bool right, uint16_t valueColor) {
    frame.setTextDatum(right ? baseline_right : baseline_left);
    useFont(3);
    frame.setTextColor(C_DIM);
    frame.drawString(label, x, y + 24);
    useFont(5);
    frame.setTextColor(valueColor);
    frame.drawString(value, x, y + 75);
  };
  char val[24];

  // left: this week (restarts Sundays and on the 1st) + this month
  int week = hist.weekTotal();
  snprintf(val, sizeof val, "%d/%d", week, WEEKLY_GOAL);
  stat("WEEK", val, 30, 124, false, week >= WEEKLY_GOAL ? C_ADD_DOWN : C_TEXT);
  snprintf(val, sizeof val, "%d", hist.monthTotal());
  stat("MONTH", val, 30, 212, false, C_TEXT);

  // right: yesterday + streak
  snprintf(val, sizeof val, "%d", hist.get(1));
  stat("YESTERDAY", val, W - 30, 124, true, C_TEXT);
  int s = currentStreak();
  snprintf(val, sizeof val, "x%d", s);  // like a lives counter
  stat("STREAK", val, W - 30, 212, true, s > 0 ? C_TEXT : C_DIM);

  // ---- solid loading bar ----
  const int barX = 30, barY = 306, barW = W - 60, barH = 24, pad = 4;
  frame.fillRoundRect(barX, barY, barW, barH, barH / 2, C_SUB_BG);  // track
  frame.drawRoundRect(barX, barY, barW, barH, barH / 2, C_DIM);
  const int innerW = barW - 2 * pad, innerH = barH - 2 * pad;
  int fillW = (int)(innerW * barShown + 0.5f);
  if (fillW >= innerH) {  // (narrower than its own height would look odd with round ends)
    uint16_t fillC = met ? C_ADD_DOWN : C_TEXT;
    frame.fillRoundRect(barX + pad, barY + pad, fillW, innerH, innerH / 2, fillC);
    // soft shine along the top of the fill
    frame.drawFastHLine(barX + pad + innerH / 2, barY + pad + 3, fillW - innerH,
                        met ? lgfx::color565(255, 255, 255) : C_ADD_DOWN);
  } else if (fillW > 0) {
    frame.fillCircle(barX + pad + innerH / 2, barY + pad + innerH / 2, innerH / 2, C_TEXT);
  }

  // ---- buttons ----
  drawButton(BTN_SUB, "- " SUB_TEXT, C_SUB, pressedBtn == -1 ? C_SUB_DOWN : C_SUB_BG, true);
  drawButton(BTN_ADD, "+ " ADD_TEXT, C_BG, pressedBtn == 1 ? C_ADD_DOWN : C_ADD, false);

  present();
}

// Called when the internet time arrives: save it to the clock chip for when there's no Wi-Fi.
void onTimeSynced(struct timeval *tv) {
  ntpSyncedAt = millis() ? millis() : 1;
  rtcWrite(tv->tv_sec);
  dirty = true;
}

void connectWifi() {
  if (strlen(WIFI_SSID) == 0) {
    applyZone(zoneIndex);
    return;
  }
  wifiStartedAt = millis();
  ntpSyncedAt = 0;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  sntp_set_time_sync_notification_cb(onTimeSynced);
  configTzTime(tzString(), "pool.ntp.org", "time.google.com");  // syncs once connected
}

// ---- settings screen ----
// The backlight is powered through a small helper chip at I2C 0x30 on the touch bus.
// It takes one byte: 0 = brightest, 244 = dimmest, 245 = off, and 250 switches the touch panel on.
const uint8_t PANEL_CTRL_ADDR = 0x30;

bool panelCtrl(uint8_t cmd) {
  return lgfx::i2c::transactionWrite(I2C_NUM_0, PANEL_CTRL_ADDR, &cmd, 1, 100000).has_value();
}

void setBacklight(int percent) {
  brightness = constrain(percent, 10, 100);
  panelCtrl((100 - brightness) * 244 / 100);
}

void drawSettings() {
  frame.fillScreen(C_BG);

  // header
  useFont(6);
  frame.setTextColor(C_TEXT);
  frame.setTextDatum(baseline_left);
  frame.drawString("SETTINGS", 30, 80);
  frame.fillRoundRect(BTN_DONE.x, BTN_DONE.y, BTN_DONE.w, BTN_DONE.h, 9, C_TEXT);
  useFont(3);
  frame.setTextColor(C_BG);
  frame.setTextDatum(baseline_center);
  frame.drawString("DONE", BTN_DONE.x + BTN_DONE.w / 2, centerBaseline(BTN_DONE.y + BTN_DONE.h / 2, 3));
  frame.drawFastHLine(30, 104, W - 60, C_LINE);

  // themes: each tile is drawn in its own colors
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.setTextDatum(baseline_left);
  frame.drawString("THEME", 30, 134);
  for (int i = 0; i < THEME_COUNT; i++) {
    const Theme &t = THEMES[i];
    Rect r = themeTile(i);
    bool sel = i == themeIndex;
    frame.fillRoundRect(r.x, r.y, r.w, r.h, 9, rgb(t.bg));
    int thick = sel ? 4 : 1;
    for (int k = 0; k < thick; k++)
      frame.drawRoundRect(r.x + k, r.y + k, r.w - 2 * k, r.h - 2 * k, 9 - k, sel ? rgb(t.text) : rgb(t.dim));
    if (sel) frame.fillRect(r.x + r.w - 21, r.y + 9, 9, 9, rgb(t.hi));  // little "selected" block
    useFont(3);
    frame.setTextColor(rgb(t.text));
    frame.setTextDatum(baseline_center);
    frame.drawString(t.name, r.x + r.w / 2, centerBaseline(r.y + r.h / 2, 3));
  }

  // brightness: [-] ##########  [+]
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.setTextDatum(baseline_left);
  frame.drawString("BRIGHTNESS", 30, 318);
  char pct[8];
  snprintf(pct, sizeof pct, "%d%%", brightness);
  frame.setTextDatum(baseline_right);
  frame.drawString(pct, W - 30, 318);
  for (const Rect *b : {&BTN_DIM, &BTN_BRIGHT}) {
    frame.fillRoundRect(b->x, b->y, b->w, b->h, 9, C_SUB_BG);
    outlineBox(*b, 9, C_DIM);
  }
  useFont(6);
  frame.setTextColor(C_TEXT);
  frame.setTextDatum(baseline_center);
  frame.drawString("-", BTN_DIM.x + BTN_DIM.w / 2, centerBaseline(BTN_DIM.y + BTN_DIM.h / 2, 6));
  frame.drawString("+", BTN_BRIGHT.x + BTN_BRIGHT.w / 2, centerBaseline(BTN_BRIGHT.y + BTN_BRIGHT.h / 2, 6));
  const int segs = 10, gap = 6, bx = 152, bw = 496;
  int segW = (bw - (segs - 1) * gap) / segs;
  for (int i = 0; i < segs; i++) {
    int x = bx + i * (segW + gap);
    bool on = (i + 1) * 10 <= brightness;
    frame.fillRoundRect(x, 340, segW, 36, 4, on ? C_TEXT : C_SUB_BG);
    if (!on) frame.drawRoundRect(x, 340, segW, 36, 4, C_LINE);
  }

  // bottom row: past days + reset
  frame.fillRoundRect(BTN_PAST.x, BTN_PAST.y, BTN_PAST.w, BTN_PAST.h, 9, C_SUB_BG);
  outlineBox(BTN_PAST, 9, C_DIM);
  useFont(3);
  frame.setTextDatum(baseline_center);
  frame.setTextColor(C_TEXT);
  frame.drawString("PAST DAYS", BTN_PAST.x + BTN_PAST.w / 2, centerBaseline(BTN_PAST.y + BTN_PAST.h / 2, 3));
  frame.fillRoundRect(BTN_CLOCK.x, BTN_CLOCK.y, BTN_CLOCK.w, BTN_CLOCK.h, 9, C_SUB_BG);
  outlineBox(BTN_CLOCK, 9, C_DIM);
  frame.drawString("CLOCK", BTN_CLOCK.x + BTN_CLOCK.w / 2, centerBaseline(BTN_CLOCK.y + BTN_CLOCK.h / 2, 3));
  if (resetArmed()) {
    frame.fillRoundRect(BTN_RESET.x, BTN_RESET.y, BTN_RESET.w, BTN_RESET.h, 9, C_ADD_DOWN);
    frame.setTextColor(C_BG);
    frame.drawString("TAP AGAIN", BTN_RESET.x + BTN_RESET.w / 2, centerBaseline(BTN_RESET.y + BTN_RESET.h / 2, 3));
  } else {
    frame.fillRoundRect(BTN_RESET.x, BTN_RESET.y, BTN_RESET.w, BTN_RESET.h, 9, C_SUB_BG);
    outlineBox(BTN_RESET, 9, C_DIM);
    frame.setTextColor(C_DIM);
    frame.drawString("RESET ALL", BTN_RESET.x + BTN_RESET.w / 2, centerBaseline(BTN_RESET.y + BTN_RESET.h / 2, 3));
  }

  present();
}

// ---- clock screen: time zone + 12/24 hour ----
void drawClockScreen() {
  frame.fillScreen(C_BG);
  useFont(6);
  frame.setTextColor(C_TEXT);
  frame.setTextDatum(baseline_left);
  frame.drawString("CLOCK", 30, 80);
  frame.fillRoundRect(BTN_DONE.x, BTN_DONE.y, BTN_DONE.w, BTN_DONE.h, 9, C_TEXT);
  useFont(3);
  frame.setTextColor(C_BG);
  frame.setTextDatum(baseline_center);
  frame.drawString("DONE", BTN_DONE.x + BTN_DONE.w / 2, centerBaseline(BTN_DONE.y + BTN_DONE.h / 2, 3));
  frame.drawFastHLine(30, 104, W - 60, C_LINE);

  // time zone:  [<]  US CENTRAL  [>]
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.setTextDatum(baseline_left);
  frame.drawString("TIME ZONE", 30, 138);
  for (const Rect *b : {&TZ_PREV, &TZ_NEXT}) {
    frame.fillRoundRect(b->x, b->y, b->w, b->h, 9, C_SUB_BG);
    outlineBox(*b, 9, C_DIM);
  }
  useFont(6);
  frame.setTextColor(C_TEXT);
  frame.setTextDatum(baseline_center);
  frame.drawString("<", TZ_PREV.x + TZ_PREV.w / 2, centerBaseline(TZ_PREV.y + TZ_PREV.h / 2, 6));
  frame.drawString(">", TZ_NEXT.x + TZ_NEXT.w / 2, centerBaseline(TZ_NEXT.y + TZ_NEXT.h / 2, 6));
  useFont(4);
  frame.drawString(zoneName(), W / 2, centerBaseline(TZ_PREV.y + TZ_PREV.h / 2, 4));

  // what the clock will show
  if (timeValid()) {
    char buf[16];
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    if (use24h) strftime(buf, sizeof buf, "%H:%M", &lt);
    else snprintf(buf, sizeof buf, "%d:%02d %s", lt.tm_hour % 12 ? lt.tm_hour % 12 : 12, lt.tm_min,
                  lt.tm_hour < 12 ? "AM" : "PM");
    useFont(5);
    frame.setTextColor(C_TEXT);
    frame.drawString(buf, W / 2, centerBaseline(298, 5));
  } else {
    useFont(3);
    frame.setTextColor(C_DIM);
    frame.drawString("CLOCK NOT SET", W / 2, centerBaseline(298, 3));
  }

  // 12 / 24 hour
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.setTextDatum(baseline_left);
  frame.drawString("HOURS", 30, 362);
  frame.setTextDatum(baseline_center);
  const Rect *hb[2] = {&BTN_H12, &BTN_H24};
  const char *hl[2] = {"12 HOUR", "24 HOUR"};
  for (int i = 0; i < 2; i++) {
    const Rect &r = *hb[i];
    bool sel = use24h == (i == 1);
    frame.fillRoundRect(r.x, r.y, r.w, r.h, 9, sel ? C_TEXT : C_SUB_BG);
    if (!sel) outlineBox(r, 9, C_DIM);
    useFont(4);
    frame.setTextColor(sel ? C_BG : C_DIM);
    frame.drawString(hl[i], r.x + r.w / 2, centerBaseline(r.y + r.h / 2, 4));
  }
  present();
}

void handleClockTap(int x, int y) {
  settingsTouchedAt = millis();
  if (BTN_DONE.hit(x, y)) {
    clockOpen = false;
  } else if (TZ_PREV.hit(x, y) || TZ_NEXT.hit(x, y)) {
    int step = TZ_NEXT.hit(x, y) ? 1 : -1;
    int i = zoneIndex < 0 ? (step > 0 ? 0 : ZONE_COUNT - 1) : (zoneIndex + step + ZONE_COUNT) % ZONE_COUNT;
    applyZone(i);
    lastMinute = -1;  // redraw the clock everywhere
    requestSave();
  } else if (BTN_H12.hit(x, y) || BTN_H24.hit(x, y)) {
    use24h = BTN_H24.hit(x, y);
    requestSave();
  }
  dirty = true;
}

void handleSettingsTap(int x, int y) {
  settingsTouchedAt = millis();
  if (!BTN_RESET.hit(x, y)) resetArmedAt = 0;  // any other tap cancels a pending reset
  if (BTN_DONE.hit(x, y)) {
    settingsOpen = false;
  } else if (BTN_PAST.hit(x, y)) {
    settingsOpen = false;
    editorOpen = true;
    editAgo = 1;
  } else if (BTN_CLOCK.hit(x, y)) {
    settingsOpen = false;
    clockOpen = true;
  } else if (BTN_RESET.hit(x, y)) {
    if (resetArmed()) {  // second tap: clear everything
      hist.clear();
      celebratedToday = celebratedWeek = false;
      resetArmedAt = 0;
      settingsOpen = false;
      save();
    } else {
      resetArmedAt = millis();
    }
  } else if (BTN_DIM.hit(x, y)) {
    setBacklight(brightness - 10);
    requestSave();
  } else if (BTN_BRIGHT.hit(x, y)) {
    setBacklight(brightness + 10);
    requestSave();
  } else {
    for (int i = 0; i < THEME_COUNT; i++) {
      if (themeTile(i).hit(x, y)) {
        applyTheme(i);
        requestSave();
      }
    }
  }
  dirty = true;
}

// ---- past-days editor: pick a day with < >, then -5 / -1 / +1 / +5 ----
const char *const WEEKDAY_NAMES[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
const char *const MONTH_NAMES[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                   "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

void drawEditor() {
  frame.fillScreen(C_BG);
  useFont(6);
  frame.setTextColor(C_TEXT);
  frame.setTextDatum(baseline_left);
  frame.drawString("PAST DAYS", 30, 80);
  frame.fillRoundRect(BTN_DONE.x, BTN_DONE.y, BTN_DONE.w, BTN_DONE.h, 9, C_TEXT);
  useFont(3);
  frame.setTextColor(C_BG);
  frame.setTextDatum(baseline_center);
  frame.drawString("DONE", BTN_DONE.x + BTN_DONE.w / 2, centerBaseline(BTN_DONE.y + BTN_DONE.h / 2, 3));
  frame.drawFastHLine(30, 104, W - 60, C_LINE);

  // day picker
  bool canPrev = editAgo < HIST_DAYS - 1, canNext = editAgo > 0;
  for (const Rect *b : {&BTN_PREV, &BTN_NEXT}) {
    frame.fillRoundRect(b->x, b->y, b->w, b->h, 9, C_SUB_BG);
    outlineBox(*b, 9, C_DIM);
  }
  useFont(6);
  frame.setTextColor(canPrev ? C_TEXT : C_LINE);
  frame.drawString("<", BTN_PREV.x + BTN_PREV.w / 2, centerBaseline(BTN_PREV.y + BTN_PREV.h / 2, 6));
  frame.setTextColor(canNext ? C_TEXT : C_LINE);
  frame.drawString(">", BTN_NEXT.x + BTN_NEXT.w / 2, centerBaseline(BTN_NEXT.y + BTN_NEXT.h / 2, 6));

  long day = hist.base - editAgo;
  int y, m, d;
  civilFromDay(day, y, m, d);
  char buf[32];
  snprintf(buf, sizeof buf, "%s %s %d", WEEKDAY_NAMES[weekdayOf(day)], MONTH_NAMES[m - 1], d);
  useFont(4);
  frame.setTextColor(C_TEXT);
  frame.drawString(buf, W / 2, 160);
  if (editAgo == 0) snprintf(buf, sizeof buf, "TODAY");
  else if (editAgo == 1) snprintf(buf, sizeof buf, "YESTERDAY");
  else snprintf(buf, sizeof buf, "%d DAYS AGO", editAgo);
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.drawString(buf, W / 2, 202);

  // that day's count
  int n = hist.get(editAgo);
  snprintf(buf, sizeof buf, "%d", n);
  useFont(12);
  frame.setTextColor(n >= DAILY_GOAL ? C_ADD_DOWN : C_TEXT);
  frame.drawString(buf, W / 2, centerBaseline(296, 12));

  // this week + streak, so you can see the edit land
  int week = hist.weekTotal(), stk = hist.streak();
  useFont(3);
  frame.setTextColor(C_DIM);
  frame.setTextDatum(baseline_left);
  frame.drawString("WEEK", 30, 270);
  frame.setTextDatum(baseline_right);
  frame.drawString("STREAK", W - 30, 270);
  useFont(5);
  snprintf(buf, sizeof buf, "%d/%d", week, WEEKLY_GOAL);
  frame.setTextColor(week >= WEEKLY_GOAL ? C_ADD_DOWN : C_TEXT);
  frame.setTextDatum(baseline_left);
  frame.drawString(buf, 30, 322);
  snprintf(buf, sizeof buf, "x%d", stk);
  frame.setTextColor(stk > 0 ? C_TEXT : C_DIM);
  frame.setTextDatum(baseline_right);
  frame.drawString(buf, W - 30, 322);

  // -5 -1 +1 +5
  frame.setTextDatum(baseline_center);
  for (int i = 0; i < 4; i++) {
    Rect r = editBtn(i);
    bool plus = EDIT_STEPS[i] > 0;
    frame.fillRoundRect(r.x, r.y, r.w, r.h, 9, plus ? C_ADD : C_SUB_BG);
    if (!plus) outlineBox(r, 9, C_DIM);
    snprintf(buf, sizeof buf, "%+d", EDIT_STEPS[i]);
    useFont(5);
    frame.setTextColor(plus ? C_BG : C_DIM);
    frame.drawString(buf, r.x + r.w / 2, centerBaseline(r.y + r.h / 2, 5));
  }
  present();
}

void handleEditorTap(int x, int y) {
  settingsTouchedAt = millis();
  if (BTN_DONE.hit(x, y)) {
    editorOpen = false;
    if (editorChanged) save();  // past-day edits are deliberate: save now so unplugging can't lose them
    editorChanged = false;
    // edits that reach a goal still get their celebration
    if (hist.weekTotal() >= WEEKLY_GOAL && !celebratedWeek) {
      celebratedWeek = true;
      startCelebration(true);
    } else if (count >= DAILY_GOAL && !celebratedToday) {
      celebratedToday = true;
      startCelebration(false);
    }
  } else if (BTN_PREV.hit(x, y)) {
    if (editAgo < HIST_DAYS - 1) editAgo++;
  } else if (BTN_NEXT.hit(x, y)) {
    if (editAgo > 0) editAgo--;
  } else {
    for (int i = 0; i < 4; i++) {
      if (editBtn(i).hit(x, y)) {
        hist.set(editAgo, hist.get(editAgo) + EDIT_STEPS[i]);
        editorChanged = true;
        requestSave();
      }
    }
  }
  dirty = true;
}

// ---- goal celebration: falling green characters + a "GOAL REACHED" box ----
const int RAIN_COL_W = 32, RAIN_ROW_H = 34, RAIN_TRAIL = 9;
const int RAIN_COLS = W / RAIN_COL_W;
const int RAIN_ROWS = H / RAIN_ROW_H + 1;
const char RAIN_SET[] = "0123456789ABCDEF+*#<>=$%";
float rainY[RAIN_COLS];  // head position (in rows) of each column
float rainSpeed[RAIN_COLS];
char rainChars[RAIN_COLS][RAIN_ROWS];

char randomRainChar() { return RAIN_SET[random(0, sizeof(RAIN_SET) - 1)]; }

// the weekly celebration rains faster
float rainSpeedFor() { return (0.35f + random(0, 100) / 140.0f) * (weeklyCelebration ? 1.6f : 1.0f); }

void startCelebration(bool weekly) {
  weeklyCelebration = weekly;
  for (int c = 0; c < RAIN_COLS; c++) {
    rainY[c] = -random(0, 16);
    rainSpeed[c] = rainSpeedFor();
    for (int r = 0; r < RAIN_ROWS; r++) rainChars[c][r] = randomRainChar();
  }
  celebrateStart = millis();
  celebrateUntil = celebrateStart + (weekly ? WEEKLY_CELEBRATE_SECONDS : CELEBRATE_SECONDS) * 1000UL;
}

void drawCelebration() {
  uint32_t elapsed = millis() - celebrateStart;
  frame.fillScreen(C_BG);
  useFont(3);  // rain characters
  frame.setTextDatum(top_left);
  char ch[2] = {0, 0};

  for (int c = 0; c < RAIN_COLS; c++) {
    rainY[c] += rainSpeed[c];
    int head = (int)rainY[c];
    if (head - RAIN_TRAIL > RAIN_ROWS) {  // fell off the bottom: start again at the top
      rainY[c] = -random(0, 6);
      rainSpeed[c] = rainSpeedFor();
    }
    if (random(0, 6) == 0) rainChars[c][random(0, RAIN_ROWS)] = randomRainChar();  // flicker

    for (int t = 0; t < RAIN_TRAIL; t++) {
      int row = head - t;
      if (row < 0 || row >= RAIN_ROWS) continue;
      int g = 255 * (RAIN_TRAIL - t) / RAIN_TRAIL;  // trail fades out
      uint16_t headC = weeklyCelebration ? lgfx::color565(255, 255, 255) : C_ADD_DOWN;
      frame.setTextColor(t == 0 ? headC : mixRGB(THEMES[themeIndex].bg, THEMES[themeIndex].text, g));
      ch[0] = rainChars[c][row];
      frame.drawString(ch, c * RAIN_COL_W, row * RAIN_ROW_H);
    }
  }

  // message box appears after half a second
  if (elapsed > 500) {
    const int bx = 70, by = 70, bw = 660, bh = 340;
    // blinking border (faster for the weekly one)
    uint16_t border = (elapsed / (weeklyCelebration ? 150 : 300)) % 2 ? C_TEXT : C_ADD_DOWN;
    frame.fillRoundRect(bx, by, bw, bh, 12, C_BG);
    for (int i = 0; i < 4; i++) frame.drawRoundRect(bx + i, by + i, bw - 2 * i, bh - 2 * i, 12 - i, border);
    if (weeklyCelebration) {  // second outline for the weekly one
      for (int i = 9; i < 12; i++) frame.drawRoundRect(bx + i, by + i, bw - 2 * i, bh - 2 * i, 8, C_DIM);
    }
    useFont(5);
    frame.setTextColor(weeklyCelebration ? C_ADD_DOWN : C_TEXT);
    frame.setTextDatum(baseline_center);
    frame.drawString(weeklyCelebration ? "WEEKLY GOAL!" : "GOAL REACHED", W / 2, by + 88);
    drawBigNumber(weeklyCelebration ? hist.weekTotal() : count, W / 2, by + 180, C_ADD_DOWN, C_BG);
    useFont(3);
    frame.setTextColor(C_DIM);
    frame.setTextDatum(baseline_center);
    char footer[40];
    int s = currentStreak();
    if (weeklyCelebration) {
      snprintf(footer, sizeof footer, "GREAT WEEK!");
    } else if (s >= 2) {
      snprintf(footer, sizeof footer, "%d DAY STREAK!", s);
    } else {
      snprintf(footer, sizeof footer, "NICE WORK!");
    }
    frame.drawString(footer, W / 2, by + bh - 34);
  }
  present();
}

void handleTouch() {
  static bool wasDown = false;
  static uint32_t lastAction = 0;
  uint16_t x, y;
  bool down = lcd.getTouch(&x, &y);

  if (celebrating()) {  // a new tap closes the celebration (and doesn't count)
    // The touch chip is polled and can drop out for a moment mid-press, which looks like a new
    // tap. So ignore taps for the first 0.8 s, and only after the finger has been lifted.
    static bool releasedSinceStart = false;
    if (millis() - celebrateStart < 800) releasedSinceStart = false;
    if (!down && millis() - celebrateStart >= 800) releasedSinceStart = true;
    if (down && !wasDown && releasedSinceStart) {
      celebrateUntil = 0;
      lastAction = millis();
      dirty = true;
    }
    wasDown = down;
    return;
  }

  if (editorOpen) {
    if (down && !wasDown && millis() - lastAction > 150) {
      handleEditorTap(x, y);
      lastAction = millis();
    }
    wasDown = down;
    return;
  }

  if (clockOpen) {
    if (down && !wasDown && millis() - lastAction > 150) {
      handleClockTap(x, y);
      lastAction = millis();
    }
    wasDown = down;
    return;
  }

  if (settingsOpen) {
    if (down && !wasDown && millis() - lastAction > 150) {
      handleSettingsTap(x, y);
      lastAction = millis();
    }
    wasDown = down;
    return;
  }

  if (down && !wasDown && millis() - lastAction > 150) {  // new tap
    if (BTN_GEAR.hit(x, y)) {
      settingsOpen = true;
      settingsTouchedAt = millis();
      lastAction = millis();
      dirty = true;
    } else if (BTN_ADD.hit(x, y)) {
      checkNewDay();
      count++;
      bool dailyHit = count >= DAILY_GOAL && !celebratedToday;
      bool weeklyHit = hist.weekTotal() >= WEEKLY_GOAL && !celebratedWeek;
      if (dailyHit) celebratedToday = true;
      if (weeklyHit) celebratedWeek = true;
      if (weeklyHit) {
        startCelebration(true);  // weekly wins if both happen on the same tap
      } else if (dailyHit) {
        startCelebration(false);
      }
      requestSave();
      flashColor = C_ADD_DOWN;
      flashUntil = millis() + 350;
      pressedBtn = 1;
      lastAction = millis();
      dirty = true;
    } else if (BTN_SUB.hit(x, y)) {
      if (count > 0) {
        count--;
        requestSave();
        flashColor = C_SUB;
        flashUntil = millis() + 350;
      }
      pressedBtn = -1;
      lastAction = millis();
      dirty = true;
    }
  }
  if (!down && wasDown && pressedBtn != 0) {
    pressedBtn = 0;
    dirty = true;
  }
  wasDown = down;
}

void setup() {
  Serial.begin(115200);
  prefs.begin("tickets", false);
  applyTheme(prefs.getInt("theme", 0));

  // Wake the helper chip (Elecrow's sequence): if it or the touch chip doesn't answer yet,
  // send "touch on" and pulse GPIO1 low, then try again.
  lgfx::i2c::init(I2C_NUM_0, 15, 16);
  delay(50);
  auto answers = [](uint8_t addr) {
    return lgfx::i2c::beginTransaction(I2C_NUM_0, addr, 100000, false).has_value() &&
           lgfx::i2c::endTransaction(I2C_NUM_0).has_value();
  };
  bool found = false;
  for (int tries = 0; tries < 20 && !(found = answers(0x30) && answers(0x5D)); tries++) {
    panelCtrl(250);
    pinMode(1, OUTPUT);
    digitalWrite(1, LOW);
    delay(120);
    pinMode(1, INPUT);
    delay(100);
  }
  Serial.printf("panel controller + touch: %s\n", found ? "found" : "NOT found");
  setBacklight(prefs.getInt("bright", 100));

  lcd.init();
  lcd.fillScreen(C_BG);

  frame.setPsram(true);
  frame.setColorDepth(16);
  if (!frame.createSprite(W, H)) {  // no PSRAM found: use a smaller 8-bit frame instead
    frame.setPsram(false);
    frame.setColorDepth(8);
    frame.createSprite(W, H);
  }
  shown.setPsram(true);
  shown.setColorDepth(16);
  shown.createSprite(W, H);
  Serial.printf("boot: psram=%u free_heap=%u frame=%dx%d depth=%d lcd=%dx%d bright=%d\n",
                (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreeHeap(), frame.width(), frame.height(),
                (int)frame.getColorDepth(), lcd.width(), lcd.height(), brightness);

  hist.goal = DAILY_GOAL;
  hist.skipWeekends = STREAK_SKIP_WEEKENDS;
  celebratedToday = prefs.getBool("cele", false);
  celebratedWeek = prefs.getBool("celewk", false);
  if (prefs.isKey("hbase")) {
    prefs.getBytes("hist", hist.counts, sizeof hist.counts);
    hist.base = prefs.getLong("hbase", 0);
    hist.frozenBest = prefs.getInt("hbest", 0);
  } else if (prefs.isKey("day")) {  // first start after the update: carry the old totals over
    long d = prefs.getLong("day", 0);  // yyyymmdd
    if (d > 20200101) {
      hist.base = (long)dayFromCivil(d / 10000, d / 100 % 100, d % 100);
      hist.counts[0] = prefs.getInt("count", 0);
      int y = prefs.getInt("yday", -1);
      if (y > 0) hist.counts[1] = y;
      int wd = weekdayOf(hist.base);  // the old week total had days before yesterday folded in:
      int rest = prefs.getInt("wk", 0) - hist.counts[0] - (wd >= 1 ? hist.counts[1] : 0);
      if (rest > 0 && wd >= 2) hist.counts[wd] += rest;  // put them on that week's Sunday
    }
    hist.frozenBest = prefs.getInt("best", 0);
    save();  // store it in the new format right away, so this import only ever runs once
  }

  applyZone(prefs.isKey("tz") ? prefs.getInt("tz", -1) : defaultZone());  // before Wi-Fi uses it
  use24h = prefs.getBool("h24", USE_24_HOUR);
  connectWifi();
  time_t rt = rtcRead();
  if (rt > 1700000000) {  // the clock chip kept time while unplugged
    struct timeval tv = {rt, 0};
    settimeofday(&tv, nullptr);
  }
  Serial.printf("clock chip: %s\n", rt ? "time restored" : "no valid time");
}

void loop() {
  handleSerial();
  handleTouch();

  if (saveDueAt && (int32_t)(millis() - saveDueAt) >= 0) {
    save();
    forceFullPush = true;  // repaint everything in case the flash write disturbed the panel
    dirty = true;
  }

  static bool wasFlashing = false;
  bool flashing = millis() < flashUntil;
  if (wasFlashing && !flashing) dirty = true;
  wasFlashing = flashing;

  static uint32_t lastCheck = 0;
  if (millis() - lastCheck > 1000) {
    lastCheck = millis();
    int m = -2, hour = -1;
    if (timeValid()) {
      time_t t = time(nullptr);
      struct tm lt;
      localtime_r(&t, &lt);
      m = lt.tm_min;
      hour = lt.tm_hour;
    }
    if (m != lastMinute) {
      lastMinute = m;
      checkNewDay();
      dirty = true;
      // nightly: re-sync the clock over Wi-Fi at 3:00 AM (corrects the clock chip's slow drift)
      if (hour == RESYNC_HOUR && m == 0 && strlen(WIFI_SSID) && WiFi.getMode() == WIFI_OFF) connectWifi();
    }
    // Once the time is set, turn Wi-Fi off; the board keeps time on its own while powered.
    // Wi-Fi stays on until the internet time arrives (then 10 s more), or 2 minutes at most.
    if (WiFi.getMode() != WIFI_OFF) {
      bool done = ntpSyncedAt ? millis() - ntpSyncedAt > 10000 : millis() - wifiStartedAt > 120000;
      if (done) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
      }
    }
  }

  static bool wasCelebrating = false;
  if (celebrating()) {
    static uint32_t lastFrame = 0;
    if (millis() - lastFrame > 60) {  // full-screen animation: keep PSRAM traffic modest
      lastFrame = millis();
      drawCelebration();
    }
    wasCelebrating = true;
  } else {
    if (wasCelebrating) {
      wasCelebrating = false;
      pressedBtn = 0;
      dirty = true;
    }
    // slide the loading bar toward its new length
    static uint32_t lastBarStep = 0;
    float target = barTarget();
    if (barShown < 0) barShown = target;  // first frame: no animation
    if (fabsf(barShown - target) > 0.002f && millis() - lastBarStep > 30) {
      lastBarStep = millis();
      barShown += (target - barShown) * 0.35f;
      if (fabsf(barShown - target) < 0.004f) barShown = target;
      dirty = true;
    }
    // settings close by themselves after 30 seconds of no taps
    if ((settingsOpen || clockOpen) && millis() - settingsTouchedAt > 30000) {
      settingsOpen = clockOpen = false;
      dirty = true;
    }
    if (editorOpen && millis() - settingsTouchedAt > 60000) {  // the editor closes after 1 minute of no taps
      editorOpen = false;
      if (editorChanged) save();
      editorChanged = false;
      dirty = true;
    }
    if (resetArmedAt && !resetArmed()) {  // "TAP AGAIN" timed out
      resetArmedAt = 0;
      dirty = true;
    }
    if (dirty) {
      dirty = false;
      if (editorOpen) {
        drawEditor();
      } else if (clockOpen) {
        drawClockScreen();
      } else if (settingsOpen) {
        drawSettings();
      } else {
        drawScreen();
      }
    }
  }
  delay(5);
}
