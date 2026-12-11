// Zirwos Indicate - status light firmware
// Board: Waveshare ESP32-S3-Touch-LCD-2.8 (V2), 240x320 portrait in the swing-out wing.
// Libraries (Library Manager): lvgl 9.2.x, GFX Library for Arduino (moononournation),
//   Adafruit NeoPixel, ArduinoJson 7.x. BLE comes with the ESP32 core.
// Copy lv_conf.h next to the lvgl folder in your Arduino libraries folder.
//
// Control: one JSON object per line over USB serial (115200) or Bluetooth (setup mode).
// See PROTOCOL.md for every command.

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <lvgl.h>
#include "config.h"
#include "health.h"

// Forward declarations so Arduino's auto-generated prototypes compile
struct Dot;
struct LogoParts;

extern "C" { extern const lv_image_dsc_t img_wordmark; }

// =====================================================================
// Colours (match the design canvas)
// =====================================================================
#define C_BG       0x0b1730
#define C_CARD     0x14254a
#define C_CHIP     0x16284f
#define C_TRACK    0x1b2f5a
#define C_LINE     0x22365f
#define C_MUTED    0xb8c4de
#define C_WHITE    0xffffff
#define C_BLUE     0x1c82ff
#define C_SAVER_BG 0x0b1730

enum St { ST_BUSY = 0, AWAY, AVAIL, OOO };
struct StatusLook { const char *word; const char *sub; uint32_t bg, fg, lamp; };
StatusLook LOOK[4] = {
  {"Busy",          "In a meeting", 0xd42a20, 0xffffff, 0xff0000},
  {"Away",          "Stepped out",  0xffb800, 0x241a00, 0xffa000},
  {"Available",     "Come on in",   0x22c55e, 0x05240f, 0x00ff00},
  {"Out of office", "Back soon",    0x7c3aed, 0xffffff, 0xd02ad8},   // lamp: purple-pink
};
const char *ST_KEY[4] = {"busy", "away", "available", "ooo"};

// =====================================================================
// Hardware
// =====================================================================
Adafruit_NeoPixel strip(NUM_LEDS, PIN_LED, NEO_GRB + NEO_KHZ800);
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI, LCD_MISO);
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 0, true, SCREEN_W, SCREEN_H);
Preferences prefs;
uint8_t touchAddr = 0;

// =====================================================================
// State
// =====================================================================
struct Meeting { bool valid; char title[48]; char via[16]; time_t start, end; char with[24]; };
struct Note { char src[12]; char from[40]; char text[72]; };
struct Source { const char *name; const char *how; uint32_t lastMs; bool enabled; };

St calStatus = AVAIL;            // from sources
bool manual = false;             // set by a tap
St manualStatus = AVAIL;
time_t manualUntil = 0;
St undoPrev = AVAIL;
uint32_t undoUntil = 0;
char srcLabel[16] = "Ready";
char awayNote[40] = "Back in about 15 min";
// 2.1.3: the two lines under Out of office, set over USB or from the relay web app
// ({"ooo_msg":{"label":"..","text":".."}}, {"ooo_msg":"reset"}). Saved as prefs ooo_l / ooo_t.
#define OOO_LABEL_DEFAULT "Auto-reply is on"
#define OOO_TEXT_DEFAULT  "Urgent? Use Slack"
char oooLabel[40] = OOO_LABEL_DEFAULT;
char oooText[48] = OOO_TEXT_DEFAULT;
char oooBack[40] = "Back soon";
char backDate[12] = ""; time_t backAt = 0;   // when the out-of-office ends (relay: "back" date or "back_at" time)
extern uint8_t hoursDays;
char owner[24] = DEFAULT_OWNER;
char tzStr[48] = DEFAULT_TZ;

Meeting curMtg = {false}, nextMtg = {false};
struct AgendaEv { char title[32]; char via[12]; time_t start, end; };
AgendaEv *agenda = nullptr; int nAgenda = 0; bool agendaFromRelay = false;   // agenda is in PSRAM (allocated in setup): internal RAM is what the relay's TLS needs bool agendaFromRelay = false;   // relay "agenda": events around now; the screen shows today
static int agendaDays(AgendaEv *out, uint8_t *day, int maxN);
char curAct[12] = "";            // relay "act": call | meeting | presenting | focus ("" = none)
time_t actSince = 0;             // relay "act_since": when that activity started (ad hoc calls)
bool showTitles = true;          // prefs "titles": show meeting title and who it's with
bool focusOn = false, focusPaused = false;
time_t focusEnd = 0; int focusTotal = 1500, focusLeftPaused = 0, focusSession = 1, focusSessions = 4;
Note notes[3]; int nNotes = 0;
bool wxValid = false; int wxT = 0, wxHi = 0, wxLo = 0; char wxDesc[24] = "";

Source sources[] = {
  {"Teams + Outlook", "Power Automate flow", 0, true},
  {"Slack",           "Presence, DND, status", 0, true},
  {"Calendar",        "Private iCal link", 0, true},
  {"CI",              "Build webhooks", 0, false},
  {"Home Assistant",  "MQTT", 0, false},
  {"Phone nearby",    "Bluetooth presence", 0, false},
};
const int NSRC = sizeof(sources) / sizeof(sources[0]);

uint32_t lastTouchMs = 0;
bool knockScreen = false; uint32_t knockSentAt = 0, knockResultMs = 0; bool knockSent = false;
bool setupOn = false; uint32_t setupStart = 0; char pairCode[8] = "000000"; char devName[20] = "Indicate-0000";
bool demo = true;
uint32_t bootUntil = 0;
uint32_t ledFlashUntil = 0;
bool timeValid = false;

enum View { V_BOOT, V_STATUS, V_COUNT, V_FOCUS, V_IDLE, V_NOTIFY, V_KNOCK, V_SETUP, V_SAVER, V_SOURCES, V_MENU, V_WIFI, V_SECRETS, V_SETTINGS, V_AGENDA, V_NUM };
bool visitorLock = true;       // ON: tap on the colour does nothing, hold opens the picker (prefs "lock")
uint32_t lockHintUntil = 0, pickerUntil = 0;
bool focusHidden = false;      // Back pressed on the focus screen: stay home while it runs
time_t countHiddenFor = 0;     // Back pressed on a countdown: hide it for that meeting
int forcedView = -1; uint32_t forcedUntil = 0;
int curView = -1;

void emit(const char *json);   // to serial and BLE
extern bool saverRotate; int officeState();
extern int ledPct; extern uint32_t lampColor[3]; extern volatile bool ntpSynced;   // settings_screen.ino, wifi_multi.ino
bool blDimmed = false;         // backlight dimmed right now (first tap only wakes)

// =====================================================================
// Time helpers
// =====================================================================
time_t nowT() { return time(nullptr); }
void fmtClock(time_t t, char *out, size_t n, bool ampm = true) {
  struct tm tm; localtime_r(&t, &tm);
  int h = tm.tm_hour % 12; if (h == 0) h = 12;
  if (ampm) snprintf(out, n, "%d:%02d %s", h, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
  else snprintf(out, n, "%d:%02d", h, tm.tm_min);
}
void fmtDate(time_t t, char *out, size_t n) {
  static const char *D[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
  static const char *M[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
  struct tm tm; localtime_r(&t, &tm);
  snprintf(out, n, "%s, %s %d", D[tm.tm_wday], M[tm.tm_mon], tm.tm_mday);
}
void setClockFromBuild() {
  // Until Wi-Fi or a host sends the time, start from the build time so screens read sensibly.
  static const char *mon = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char m[4] = {0}; int d, y, hh, mm, ss;
  sscanf(__DATE__, "%3s %d %d", m, &d, &y); sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  struct tm tm = {}; tm.tm_year = y - 1900; tm.tm_mon = (strstr(mon, m) - mon) / 3; tm.tm_mday = d;
  tm.tm_hour = hh; tm.tm_min = mm; tm.tm_sec = ss; tm.tm_isdst = -1;
  time_t t = mktime(&tm); struct timeval tv = {t, 0}; settimeofday(&tv, nullptr);
}

St effective() {
  if (manual && (manualUntil == 0 || nowT() < manualUntil)) return manualStatus;
  manual = false;
  if (focusOn) return ST_BUSY;
  return calStatus;
}

// =====================================================================
// Touch (CST3530 on the V2 board, polled; INT pin ignored)
// =====================================================================
bool readTouch(int &x, int &y) {
  if (!touchAddr) return false;
  uint8_t raw[9];
  Wire.beginTransmission(touchAddr);
  Wire.write(0xD0); Wire.write(0x07); Wire.write(0x00); Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)touchAddr, 9) != 9) return false;
  for (int i = 0; i < 9; i++) raw[i] = Wire.read();
  Wire.beginTransmission(touchAddr);
  Wire.write(0xD0); Wire.write(0x00); Wire.write(0x02); Wire.write(0xAB);
  Wire.endTransmission();
  int rx = ((raw[7] & 0x0F) << 8) | raw[4];
  int ry = ((raw[7] >> 4) << 8) | raw[5];
  if (!((raw[3] & 0x0F) > 0 && (raw[8] >> 4) != 0)) return false;
#if TOUCH_SWAP_XY
  int t = rx; rx = ry; ry = t;
#endif
#if TOUCH_FLIP_X
  rx = SCREEN_W - 1 - rx;
#endif
#if TOUCH_FLIP_Y
  ry = SCREEN_H - 1 - ry;
#endif
  x = constrain(rx, 0, SCREEN_W - 1); y = constrain(ry, 0, SCREEN_H - 1);
  return true;
}

// Press bookkeeping: long press = setup, wake taps are swallowed, demo strip advances screens.
bool pressActive = false, pressConsumed = false, longFired = false;
uint32_t pressStart = 0; int pressX = 0, pressY = 0;
bool suppressClick = false;
int lastX = 0, lastY = 0;
bool screenFlip = false;   // screen turned 180 degrees (left-hinge wing); settings_screen.ino
uint32_t lastPoll = 0; bool lastDown = false;

void enterSetup();
void demoNext();

void touchRead(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  if (millis() - lastPoll >= 8) {
    lastPoll = millis();
    int x, y;
    lastDown = readTouch(x, y);
    if (lastDown) { lastX = screenFlip ? SCREEN_W - 1 - x : x; lastY = screenFlip ? SCREEN_H - 1 - y : y; }
  }
  bool down = lastDown;
  if (down && !pressActive) {                         // new press
    pressActive = true; pressStart = millis(); pressX = lastX; pressY = lastY;
    pressConsumed = false; longFired = false; suppressClick = false;
    bool asleep = (curView == V_SAVER || curView == V_IDLE) || blDimmed;
    lastTouchMs = millis();
    if (asleep) {                                     // first tap only wakes, back to home
      pressConsumed = true;
      if (forcedView == V_SAVER || forcedView == V_IDLE) forcedView = -1;
    }
    if (forcedView >= 0) forcedUntil = millis() + 120000;
  }
  if (down && pressActive && !longFired && millis() - pressStart > LONG_PRESS_MS &&
      abs(lastX - pressX) < 24 && abs(lastY - pressY) < 24 && curView != V_SETUP && curView != V_BOOT && curView != V_SETTINGS) {
    longFired = true; suppressClick = true; pressConsumed = true;
    enterSetup();
  }
  if (!down && pressActive) pressActive = false;
  data->point.x = lastX; data->point.y = lastY;
  data->state = (down && !pressConsumed) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

// =====================================================================
// LVGL display glue
// =====================================================================
uint32_t tickCb() { return millis(); }
void flushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
  uint32_t w = area->x2 - area->x1 + 1, h = area->y2 - area->y1 + 1;
  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px, w, h);
  lv_display_flush_ready(disp);
}

// =====================================================================
// UI helpers
// =====================================================================
lv_obj_t *mkScreen(uint32_t bg = C_BG) {
  lv_obj_t *s = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(s, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_pad_all(s, 0, 0);
  return s;
}
lv_obj_t *mkBox(lv_obj_t *p, int x, int y, int w, int h, uint32_t color, int radius) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
lv_obj_t *mkLabel(lv_obj_t *p, const lv_font_t *f, uint32_t color, const char *txt) {
  lv_obj_t *l = lv_label_create(p);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_label_set_text(l, txt);
  return l;
}
void fitLine(lv_obj_t *l, int w) { lv_label_set_long_mode(l, LV_LABEL_LONG_DOT); lv_obj_set_width(l, w); lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, 0))); }
void setTxt(lv_obj_t *l, const char *t) {   // skip redraws when nothing changed
  const char *c = lv_label_get_text(l);
  if (!c || strcmp(c, t)) lv_label_set_text(l, t);
}
lv_obj_t *mkButton(lv_obj_t *p, int x, int y, int w, int h, uint32_t bg, uint32_t border, int radius,
                   const char *txt, uint32_t fg, lv_event_cb_t cb) {
  lv_obj_t *b = lv_button_create(p);
  lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, radius, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(b, bg == C_BG ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
  if (border) { lv_obj_set_style_border_color(b, lv_color_hex(border), 0); lv_obj_set_style_border_width(b, 1, 0); }
  lv_obj_set_style_bg_color(b, lv_color_hex(0x2b4a8a), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
  if (txt) { lv_obj_t *l = mkLabel(b, &lv_font_montserrat_14, fg, txt); lv_obj_center(l); }
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
  return b;
}
lv_obj_t *mkChip(lv_obj_t *p, lv_obj_t **dot, lv_obj_t **lbl) {
  lv_obj_t *c = mkBox(p, 0, 0, LV_SIZE_CONTENT, 20, 0x22c55e, 10);
  lv_obj_set_style_pad_hor(c, 8, 0);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(c, 5, 0);
  *dot = mkBox(c, 0, 0, 6, 6, 0x05240f, 3);
  *lbl = mkLabel(c, &lv_font_montserrat_12, 0x05240f, "Available");
  lv_obj_align(c, LV_ALIGN_TOP_RIGHT, -10, 9);
  return c;
}
void setChip(lv_obj_t *chip, lv_obj_t *dot, lv_obj_t *lbl, St s) {
  lv_obj_set_style_bg_color(chip, lv_color_hex(LOOK[s].bg), 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(LOOK[s].fg), 0);
  lv_obj_set_style_text_color(lbl, lv_color_hex(LOOK[s].fg), 0);
  lv_label_set_text(lbl, LOOK[s].word);
}
lv_obj_t *mkRing(lv_obj_t *p, int size, uint32_t color) {
  lv_obj_t *a = lv_arc_create(p);
  lv_obj_set_size(a, size, size);
  lv_arc_set_rotation(a, 270);
  lv_arc_set_bg_angles(a, 0, 360);
  lv_arc_set_range(a, 0, 1000);
  lv_obj_remove_style(a, NULL, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, 11, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, 11, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, lv_color_hex(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
  return a;
}

void onBack(lv_event_t *e);
lv_obj_t *mkBack(lv_obj_t *p) {
  lv_obj_t *b = mkButton(p, 6, 4, 74, 28, C_CHIP, 0, 14, NULL, 0, onBack);
  lv_obj_t *l = mkLabel(b, &lv_font_montserrat_14, C_WHITE, LV_SYMBOL_LEFT "  Back");
  lv_obj_center(l);
  lv_obj_set_ext_click_area(b, 8);
  return b;
}

// =====================================================================
// Screens
// =====================================================================
lv_obj_t *scr[V_NUM];

// --- Status ---
lv_obj_t *sClock, *sSrc, *sBlock, *sWord, *sSub, *sDots[4], *sDl, *sDv, *sBarTrack, *sBar, *sHint, *sKnock, *sUndo, *sUndoLbl;
lv_obj_t *sChip, *sWifi, *sCard, *sMenuTop, *sLockHint, *sKnockSub, *sPicker;
bool sCompact = false;         // Busy/Away layout: smaller colour block + big Knock button
void onCycle(lv_event_t *e);
void onBlockTap(lv_event_t *e);
void onBlockHold(lv_event_t *e);
void onPick(lv_event_t *e);
void onUndo(lv_event_t *e);
void onKnockOpen(lv_event_t *e);
void onMenuOpen(lv_event_t *e);
void onAgendaOpen(lv_event_t *e);

void buildStatus() {
  lv_obj_t *s = scr[V_STATUS] = mkScreen();
  sClock = mkLabel(s, &lv_font_montserrat_16, C_WHITE, "--:--");
  lv_obj_set_pos(sClock, 10, 9);
  sChip = mkBox(s, 0, 0, LV_SIZE_CONTENT, 20, C_CHIP, 10);
  lv_obj_set_style_pad_hor(sChip, 8, 0);
  sSrc = mkLabel(sChip, &lv_font_montserrat_12, C_MUTED, "Teams");
  lv_label_set_long_mode(sSrc, LV_LABEL_LONG_DOT); lv_obj_set_style_max_width(sSrc, 74, 0);   // never runs into the clock
  lv_obj_center(sSrc);
  lv_obj_align(sChip, LV_ALIGN_TOP_RIGHT, -30, 9);
  sWifi = mkLabel(s, &lv_font_montserrat_14, 0x5d6f96, LV_SYMBOL_WIFI);   // colour = relay health
  lv_obj_align(sWifi, LV_ALIGN_TOP_RIGHT, -10, 11);
  sMenuTop = mkButton(s, 0, 0, 30, 24, C_CHIP, 0, 8, LV_SYMBOL_LIST, C_WHITE, onMenuOpen);   // Busy/Away layout only
  lv_obj_align(sMenuTop, LV_ALIGN_TOP_RIGHT, -32, 7);
  lv_obj_set_ext_click_area(sMenuTop, 6);
  lv_obj_add_flag(sMenuTop, LV_OBJ_FLAG_HIDDEN);

  sBlock = mkButton(s, 10, 36, 220, 168, LOOK[ST_BUSY].bg, 0, 14, NULL, 0, NULL);
  lv_obj_add_event_cb(sBlock, onBlockTap, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_event_cb(sBlock, onBlockHold, LV_EVENT_LONG_PRESSED, NULL);
  sWord = mkLabel(sBlock, &lv_font_montserrat_38, C_WHITE, "Busy");
  lv_label_set_long_mode(sWord, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(sWord, 196);
  lv_obj_set_style_text_line_space(sWord, -4, 0);
  lv_obj_set_pos(sWord, 13, 12);
  sSub = mkLabel(sBlock, &lv_font_montserrat_16, C_WHITE, "In a meeting");
  lv_label_set_long_mode(sSub, LV_LABEL_LONG_DOT); lv_obj_set_size(sSub, 196, 40);   // up to 2 lines (OOO note)
  lv_obj_align_to(sSub, sWord, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 4);
  for (int i = 0; i < 4; i++) { sDots[i] = mkBox(sBlock, 13 + i * 10, 148, 6, 6, C_WHITE, 3); }
  sLockHint = mkBox(sBlock, 0, 0, LV_SIZE_CONTENT, 22, 0x000000, 11);
  lv_obj_set_style_bg_opa(sLockHint, 90, 0);
  lv_obj_set_style_pad_hor(sLockHint, 9, 0);
  lv_obj_t *lh = mkLabel(sLockHint, &lv_font_montserrat_12, C_WHITE, "Hold to change status");
  lv_obj_center(lh);
  lv_obj_add_flag(sLockHint, LV_OBJ_FLAG_HIDDEN);

  sCard = mkBox(s, 10, 212, 220, 64, C_CARD, 11);
  lv_obj_add_flag(sCard, LV_OBJ_FLAG_CLICKABLE);                 // tap: the day's agenda
  lv_obj_add_event_cb(sCard, onAgendaOpen, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_t *chev = mkLabel(sCard, &lv_font_montserrat_12, C_MUTED, LV_SYMBOL_RIGHT);
  lv_obj_align(chev, LV_ALIGN_TOP_RIGHT, -10, 9);
  sDl = mkLabel(sCard, &lv_font_montserrat_12, C_MUTED, "");
  lv_obj_set_pos(sDl, 11, 9);
  sDv = mkLabel(sCard, &lv_font_montserrat_16, C_WHITE, "");
  lv_obj_set_pos(sDv, 11, 26);
  sBarTrack = mkBox(sCard, 11, 50, 198, 5, 0x233a68, 3);
  sBar = mkBox(sBarTrack, 0, 0, 100, 5, LOOK[ST_BUSY].bg, 3);

  sHint = mkButton(s, 10, 284, 92, 28, C_CHIP, 0, 8, LV_SYMBOL_LIST "  Menu", C_WHITE, onMenuOpen);
  // Knock: the big target for people stopping by (Busy/Away only)
  sKnock = mkButton(s, 10, 248, 220, 64, C_WHITE, 0, 14, NULL, 0, onKnockOpen);
  lv_obj_t *kl = mkLabel(sKnock, &lv_font_montserrat_24, C_BG, LV_SYMBOL_BELL "  Knock");
  lv_obj_align(kl, LV_ALIGN_CENTER, 0, -8);
  sKnockSub = mkLabel(sKnock, &lv_font_montserrat_12, 0x3a4a6b, "Let them know you're here");
  fitLine(sKnockSub, 200); lv_obj_set_style_text_align(sKnockSub, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(sKnockSub, LV_ALIGN_CENTER, 0, 17);
  sUndo = mkBox(s, 10, 284, 220, 28, C_BLUE, 8);
  sUndoLbl = mkLabel(sUndo, &lv_font_montserrat_14, C_WHITE, "Set to Busy");
  fitLine(sUndoLbl, 140);
  lv_obj_align(sUndoLbl, LV_ALIGN_LEFT_MID, 9, 0);
  mkButton(sUndo, 156, 3, 60, 22, C_WHITE, 0, 6, "Undo", C_BG, onUndo);
  lv_obj_add_flag(sUndo, LV_OBJ_FLAG_HIDDEN);

  // Status picker (hold the colour block). Covers the screen and swallows touches beneath it.
  sPicker = mkBox(s, 0, 0, SCREEN_W, SCREEN_H, C_BG, 0);
  lv_obj_set_style_bg_opa(sPicker, 245, 0);
  lv_obj_add_flag(sPicker, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *pt = mkLabel(sPicker, &lv_font_montserrat_20, C_WHITE, "Set status");
  lv_obj_set_pos(pt, 12, 12);
  lv_obj_t *ps = mkLabel(sPicker, &lv_font_montserrat_12, C_MUTED, "Holds until your meeting ends");
  lv_obj_set_pos(ps, 12, 38);
  const St pick[4] = {AVAIL, ST_BUSY, AWAY, OOO};
  for (int i = 0; i < 4; i++) {
    lv_obj_t *b = mkButton(sPicker, 10, 60 + i * 54, 220, 48, LOOK[pick[i]].bg, 0, 12, NULL, 0, onPick);
    lv_obj_set_user_data(b, (void *)(intptr_t)pick[i]);
    lv_obj_t *l = mkLabel(b, &lv_font_montserrat_24, (pick[i] == ST_BUSY || pick[i] == OOO) ? C_WHITE : C_BG, LOOK[pick[i]].word);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 14, 0);
  }
  lv_obj_t *pc = mkButton(sPicker, 10, 278, 220, 36, C_BG, 0x3a5288, 12, "Cancel", C_WHITE, onPick);
  lv_obj_set_user_data(pc, (void *)(intptr_t)-1);
  lv_obj_add_flag(sPicker, LV_OBJ_FLAG_HIDDEN);
}

// Busy/Away: shorter colour block, detail card moves up, Knock takes the bottom; Menu moves to the top strip.
void layoutStatus(bool compact) {
  if (compact == sCompact) return;
  sCompact = compact;
  int bh = compact ? 140 : 168;
  lv_obj_set_height(sBlock, bh);
  for (int i = 0; i < 4; i++) lv_obj_set_y(sDots[i], bh - 20);
  lv_obj_set_pos(sCard, 10, compact ? 182 : 212);
  lv_obj_set_height(sCard, compact ? 58 : 64);
  lv_obj_set_y(sDl, compact ? 7 : 9); lv_obj_set_y(sDv, compact ? 23 : 26); lv_obj_set_y(sBarTrack, compact ? 46 : 50);
  lv_obj_set_y(sUndo, compact ? 266 : 284);
  if (compact) { lv_obj_remove_flag(sMenuTop, LV_OBJ_FLAG_HIDDEN); lv_obj_align(sChip, LV_ALIGN_TOP_RIGHT, -68, 9); }
  else { lv_obj_add_flag(sMenuTop, LV_OBJ_FLAG_HIDDEN); lv_obj_align(sChip, LV_ALIGN_TOP_RIGHT, -30, 9); }
}
// --- Countdown ---
lv_obj_t *cChip, *cChipDot, *cChipLbl, *cClock, *cTitle, *cRing, *cDigits, *cUntil, *cVia;
void buildCountdown() {
  lv_obj_t *s = scr[V_COUNT] = mkScreen();
  cClock = mkLabel(s, &lv_font_montserrat_16, C_WHITE, "");
  lv_obj_align(cClock, LV_ALIGN_TOP_MID, 0, 9);
  mkBack(s);
  cChip = mkChip(s, &cChipDot, &cChipLbl);
  lv_obj_t *k = mkLabel(s, &lv_font_montserrat_12, 0xff8a80, "Meeting starts soon");
  lv_obj_set_pos(k, 10, 40);
  cTitle = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "");
  lv_label_set_long_mode(cTitle, LV_LABEL_LONG_DOT);
  lv_obj_set_width(cTitle, 220); lv_obj_set_height(cTitle, lv_font_get_line_height(&lv_font_montserrat_20));   // one line, "..." when long
  lv_obj_set_pos(cTitle, 10, 56);
  cRing = mkRing(s, 150, 0xff4d40);
  lv_obj_align(cRing, LV_ALIGN_TOP_MID, 0, 92);
  cDigits = mkLabel(s, &lv_font_montserrat_40, C_WHITE, "");
  lv_obj_align(cDigits, LV_ALIGN_TOP_MID, 0, 142);
  cUntil = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "");
  lv_obj_align(cUntil, LV_ALIGN_TOP_MID, 0, 188);
  lv_obj_t *card = mkBox(s, 10, 256, 220, 54, C_CARD, 11);
  cVia = mkLabel(card, &lv_font_montserrat_12, C_MUTED, "");
  fitLine(cVia, 198);
  lv_obj_set_pos(cVia, 11, 9);
  lv_obj_t *n = mkLabel(card, &lv_font_montserrat_14, C_WHITE, "Lamps turn red at the start");
  lv_obj_set_pos(n, 11, 27);
}

// --- Focus ---
lv_obj_t *fClock, *fRing, *fDigits, *fCaption, *fSession, *fPips[4], *fToggleLbl;
void onFocusToggle(lv_event_t *e);
void onFocusEnd(lv_event_t *e);
void buildFocus() {
  lv_obj_t *s = scr[V_FOCUS] = mkScreen();
  fClock = mkLabel(s, &lv_font_montserrat_16, C_WHITE, "");
  lv_obj_align(fClock, LV_ALIGN_TOP_MID, 0, 9);
  mkBack(s);
  lv_obj_t *d, *l; lv_obj_t *chip = mkChip(s, &d, &l); setChip(chip, d, l, ST_BUSY);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Focus");
  lv_obj_set_pos(t, 10, 42);
  fSession = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Session 1 of 4");
  lv_obj_align(fSession, LV_ALIGN_TOP_RIGHT, -10, 48);
  fRing = mkRing(s, 150, 0xff4d40);
  lv_obj_align(fRing, LV_ALIGN_TOP_MID, 0, 76);
  fDigits = mkLabel(s, &lv_font_montserrat_40, C_WHITE, "25:00");
  lv_obj_align(fDigits, LV_ALIGN_TOP_MID, 0, 126);
  fCaption = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "");
  fitLine(fCaption, 220); lv_obj_set_style_text_align(fCaption, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(fCaption, LV_ALIGN_TOP_MID, 0, 172);
  for (int i = 0; i < 4; i++) fPips[i] = mkBox(s, 72 + i * 25, 238, 20, 5, C_TRACK, 3);
  lv_obj_t *b1 = mkButton(s, 10, 256, 104, 54, C_WHITE, 0, 9, NULL, 0, onFocusToggle);
  fToggleLbl = mkLabel(b1, &lv_font_montserrat_14, C_BG, "Pause"); lv_obj_center(fToggleLbl);
  mkButton(s, 126, 256, 104, 54, C_BG, 0x3a5288, 9, "End focus", C_WHITE, onFocusEnd);
}

// --- Idle clock ---
lv_obj_t *iDot, *iStatus, *iTime, *iAmPm, *iDate, *iTemp, *iWx, *iNextLbl, *iNext, *iLine1, *iLine2;
void buildIdle() {
  lv_obj_t *s = scr[V_IDLE] = mkScreen(0x060e20);
  iDot = mkBox(s, 13, 18, 7, 7, 0x22c55e, 4);
  iStatus = mkLabel(s, &lv_font_montserrat_14, C_MUTED, "Available");
  lv_obj_set_pos(iStatus, 26, 13);
  iTime = mkLabel(s, &lv_font_montserrat_48, C_WHITE, "--:--");
  lv_obj_set_pos(iTime, 12, 56);
  iAmPm = mkLabel(s, &lv_font_montserrat_16, C_MUTED, "PM");
  iDate = mkLabel(s, &lv_font_montserrat_16, 0xd7def0, "");
  lv_obj_set_pos(iDate, 13, 112);
  fitLine(iDate, 214);
  iLine1 = mkBox(s, 13, 200, 214, 1, 0x1e3159, 0);
  iTemp = mkLabel(s, &lv_font_montserrat_28, C_WHITE, "");
  lv_obj_set_pos(iTemp, 13, 212);
  iWx = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "");
  lv_obj_set_pos(iWx, 13, 244);
  fitLine(iWx, 214);
  iLine2 = mkBox(s, 13, 264, 214, 1, 0x1e3159, 0);
  iNextLbl = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Next meeting");
  lv_obj_set_pos(iNextLbl, 13, 274);
  iNext = mkLabel(s, &lv_font_montserrat_14, C_WHITE, "Nothing scheduled");
  lv_label_set_long_mode(iNext, LV_LABEL_LONG_DOT);
  fitLine(iNext, 214);   // one line: two lines ran off the bottom of the screen
  lv_obj_set_pos(iNext, 13, 291);
}

// --- Notifications ---
lv_obj_t *nCount, *nBand, *nBandLbl, *nCard[3], *nBadge[3], *nBadgeLbl[3], *nFrom[3], *nText[3], *nEmpty, *nClock;
void onNoteDismiss(lv_event_t *e);
void buildNotify() {
  lv_obj_t *s = scr[V_NOTIFY] = mkScreen();
  nClock = mkLabel(s, &lv_font_montserrat_16, C_WHITE, "");
  lv_obj_align(nClock, LV_ALIGN_TOP_MID, 0, 9);
  mkBack(s);
  lv_obj_t *chip = mkBox(s, 0, 0, LV_SIZE_CONTENT, 20, C_CHIP, 10);
  lv_obj_set_style_pad_hor(chip, 8, 0);
  nCount = mkLabel(chip, &lv_font_montserrat_12, C_MUTED, "0 new"); lv_obj_center(nCount);
  lv_obj_align(chip, LV_ALIGN_TOP_RIGHT, -10, 9);
  nBand = mkBox(s, 10, 36, 220, 46, 0x22c55e, 11);
  nBandLbl = mkLabel(nBand, &lv_font_montserrat_24, 0x05240f, "Available");
  lv_obj_align(nBandLbl, LV_ALIGN_LEFT_MID, 12, 0);
  for (int i = 0; i < 3; i++) {
    nCard[i] = mkButton(s, 10, 90 + i * 66, 220, 60, C_CARD, 0, 10, NULL, 0, onNoteDismiss);
    lv_obj_set_user_data(nCard[i], (void *)(intptr_t)i);
    nBadge[i] = mkBox(nCard[i], 9, 9, 26, 26, 0xf2c94c, 7);
    nBadgeLbl[i] = mkLabel(nBadge[i], &lv_font_montserrat_12, 0x241a00, "S"); lv_obj_center(nBadgeLbl[i]);
    nFrom[i] = mkLabel(nCard[i], &lv_font_montserrat_12, C_MUTED, "");
    lv_obj_set_pos(nFrom[i], 43, 8);
    fitLine(nFrom[i], 168);
    nText[i] = mkLabel(nCard[i], &lv_font_montserrat_14, C_WHITE, "");
    lv_label_set_long_mode(nText[i], LV_LABEL_LONG_DOT);
    lv_obj_set_size(nText[i], 168, 34);
    lv_obj_set_pos(nText[i], 43, 24);
  }
  nEmpty = mkLabel(s, &lv_font_montserrat_14, C_MUTED, "All caught up");
  lv_obj_align(nEmpty, LV_ALIGN_CENTER, 0, 30);
  lv_obj_t *h = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Tap a card to dismiss");
  lv_obj_set_pos(h, 10, 296);
}

// --- Knock ---
lv_obj_t *kAsk, *kDone, *kTitle, *kSub, *kSentTxt, *kClock;
void onKnockSend(lv_event_t *e);
void onKnockClose(lv_event_t *e);
void buildKnock() {
  lv_obj_t *s = scr[V_KNOCK] = mkScreen();
  kClock = mkLabel(s, &lv_font_montserrat_16, C_WHITE, "");
  lv_obj_align(kClock, LV_ALIGN_TOP_MID, 0, 9);
  mkBack(s);
  lv_obj_t *d, *l; lv_obj_t *chip = mkChip(s, &d, &l); setChip(chip, d, l, ST_BUSY);
  kAsk = mkBox(s, 0, 30, 240, 290, C_BG, 0);
  kTitle = mkLabel(kAsk, &lv_font_montserrat_24, C_WHITE, "");
  lv_label_set_long_mode(kTitle, LV_LABEL_LONG_DOT); lv_obj_set_height(kTitle, 60);
  lv_obj_set_width(kTitle, 220);
  lv_obj_set_pos(kTitle, 10, 12);
  kSub = mkLabel(kAsk, &lv_font_montserrat_14, C_MUTED, "");
  lv_obj_set_pos(kSub, 10, 76);
  fitLine(kSub, 220);
  lv_obj_t *halo = mkBox(kAsk, 46, 104, 148, 148, 0x101f40, 74);
  lv_obj_t *halo2 = mkBox(halo, 9, 9, 130, 130, C_CHIP, 65);
  lv_obj_t *btn = mkButton(halo2, 9, 9, 112, 112, C_WHITE, 0, 56, NULL, 0, onKnockSend);
  lv_obj_t *ic = mkLabel(btn, &lv_font_montserrat_28, C_BG, LV_SYMBOL_BELL);
  lv_obj_align(ic, LV_ALIGN_CENTER, 0, -12);
  lv_obj_t *kt = mkLabel(btn, &lv_font_montserrat_20, C_BG, "Knock");
  lv_obj_align(kt, LV_ALIGN_CENTER, 0, 18);
  lv_obj_t *hint = mkLabel(kAsk, &lv_font_montserrat_12, C_MUTED, "Sends a quiet ping.\nNo sound in the room.");
  lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0); lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 262);

  kDone = mkBox(s, 0, 30, 240, 290, C_BG, 0);
  lv_obj_t *ok = mkBox(kDone, 87, 40, 66, 66, 0x22c55e, 33);
  lv_obj_t *ck = mkLabel(ok, &lv_font_montserrat_28, 0x05240f, LV_SYMBOL_OK); lv_obj_center(ck);
  lv_obj_t *t2 = mkLabel(kDone, &lv_font_montserrat_24, C_WHITE, "Knock sent");
  lv_obj_align(t2, LV_ALIGN_TOP_MID, 0, 120);
  kSentTxt = mkLabel(kDone, &lv_font_montserrat_14, 0xd7def0, "");
  lv_obj_set_style_text_align(kSentTxt, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(kSentTxt, 220); lv_label_set_long_mode(kSentTxt, LV_LABEL_LONG_WRAP);
  lv_obj_align(kSentTxt, LV_ALIGN_TOP_MID, 0, 158);
  mkButton(kDone, 10, 226, 220, 54, C_BG, 0x3a5288, 9, "Done", C_WHITE, onKnockClose);
}

// --- Setup ---
lv_obj_t *uTimer, *uCode, *uName;
void onSetupCancel(lv_event_t *e);
void buildSetup() {
  lv_obj_t *s = scr[V_SETUP] = mkScreen();
  lv_obj_t *bt = mkLabel(s, &lv_font_montserrat_14, 0x8fc0ff, LV_SYMBOL_BLUETOOTH "  Bluetooth on");
  lv_obj_set_pos(bt, 10, 10);
  uTimer = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Closes in 5:00");
  lv_obj_align(uTimer, LV_ALIGN_TOP_RIGHT, -10, 12);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_24, C_WHITE, "Setup mode");
  lv_obj_set_pos(t, 10, 38);
  lv_obj_t *sub = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Lamps breathe blue while this is open");
  lv_obj_set_pos(sub, 10, 68);
  lv_obj_t *box = mkBox(s, 10, 92, 220, 66, C_BLUE, 12);
  lv_obj_t *pl = mkLabel(box, &lv_font_montserrat_12, 0xe6f0ff, "Pairing code");
  lv_obj_set_pos(pl, 12, 8);
  uCode = mkLabel(box, &lv_font_montserrat_38, C_WHITE, "000 000");
  lv_obj_set_pos(uCode, 12, 22);
  const char *steps[3] = {"Open the Zirwos Indicate\nweb app", "", "Enter the code, then Wi-Fi\nand accounts"};
  for (int i = 0; i < 3; i++) {
    lv_obj_t *n = mkBox(s, 10, 172 + i * 38, 22, 22, C_CHIP, 11);
    char num[2] = {(char)('1' + i), 0};
    lv_obj_t *nl = mkLabel(n, &lv_font_montserrat_12, C_WHITE, num); lv_obj_center(nl);
    lv_obj_t *st = mkLabel(s, &lv_font_montserrat_14, C_WHITE, steps[i]);
    if (i == 1) fitLine(st, 190);
    lv_obj_set_pos(st, 40, 174 + i * 38);
    if (i == 1) uName = st;
  }
  mkButton(s, 10, 278, 220, 34, C_BG, 0x3a5288, 9, "Cancel", C_WHITE, onSetupCancel);
}

// --- Menu: every screen in two taps ---
void onMenuTile(lv_event_t *e);
lv_obj_t *mLockLbl, *mTitlesLbl;
void updateMenu() {
  if (mLockLbl) setTxt(mLockLbl, visitorLock ? "Visitor lock: on" : "Visitor lock: off");
  if (mTitlesLbl) setTxt(mTitlesLbl, showTitles ? "Titles: shown" : "Titles: hidden");
}
void buildMenu() {
  lv_obj_t *s = scr[V_MENU] = mkScreen();
  mkBack(s);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Menu");
  lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -10, 8);
  static const char *tiles[12] = {
    LV_SYMBOL_PLAY "  Focus 25 min", LV_SYMBOL_BELL "  Notifications", LV_SYMBOL_BELL "  Next meeting", LV_SYMBOL_CALL "  Knock",
    LV_SYMBOL_EYE_OPEN "  Clock", LV_SYMBOL_IMAGE "  Screensaver", LV_SYMBOL_REFRESH "  Sources", LV_SYMBOL_BLUETOOTH "  Setup",
    LV_SYMBOL_WIFI "  Wi-Fi", "", "", LV_SYMBOL_EYE_CLOSE "  Secrets"};
  for (int i = 0; i < 12; i++) {
    lv_obj_t *b = mkButton(s, 10 + (i % 2) * 113, 40 + (i / 2) * 40, 107, 36, C_CARD, 0, 10, NULL, 0, onMenuTile);
    lv_obj_set_user_data(b, (void *)(intptr_t)i);
    lv_obj_t *l = mkLabel(b, &lv_font_montserrat_12, C_WHITE, tiles[i]);
    fitLine(l, 99); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    if (i == 9) mLockLbl = l;
    if (i == 10) mTitlesLbl = l;
  }
  updateMenu();
  // Under the grid: Settings (brightness, office hours, lamp colours) and Light shows.
  lv_obj_t *fxb = mkButton(s, 123, 280, 107, 32, C_CARD, 0, 10, NULL, 0, onMenuTile);
  lv_obj_set_user_data(fxb, (void *)(intptr_t)13);
  lv_obj_t *fl = mkLabel(fxb, &lv_font_montserrat_12, C_WHITE, LV_SYMBOL_CHARGE "  Light shows");
  lv_obj_center(fl);
  lv_obj_t *st = mkButton(s, 10, 280, 107, 32, C_CARD, 0, 10, NULL, 0, onMenuTile);
  lv_obj_set_user_data(st, (void *)(intptr_t)12);
  lv_obj_t *sl = mkLabel(st, &lv_font_montserrat_12, C_WHITE, LV_SYMBOL_SETTINGS "  Settings");
  lv_obj_center(sl);
}
// --- Logo composition shared by boot and screensaver (centred on the screen) ---
struct Dot { int8_t dx, dy; char size; bool blue; };
const Dot MARK[] = {
  {-1,-3,'s',0},{0,-3,'L',0},{1,-3,'s',0},
  {-2,-2,'s',0},{-1,-2,'L',0},{0,-2,'L',1},{1,-2,'L',0},{2,-2,'s',0},
  {-3,-1,'s',0},{-2,-1,'L',0},{-1,-1,'L',0},{0,-1,'M',1},{1,-1,'L',0},{2,-1,'L',0},{3,-1,'s',0},
  {-3,0,'L',0},{-2,0,'L',0},{-1,0,'M',1},{0,0,'L',1},{1,0,'M',1},{2,0,'L',0},{3,0,'L',0},
  {-3,1,'s',0},{-2,1,'L',1},{-1,1,'L',1},{0,1,'L',1},{1,1,'L',1},{2,1,'L',1},{3,1,'s',0},
  {-2,2,'s',0},{-1,2,'L',0},{1,2,'L',0},{2,2,'s',0},
  {-1,3,'s',0},{0,3,'L',0},{1,3,'s',0},
};
const int NMARK = sizeof(MARK) / sizeof(MARK[0]);
const int MARK_U = 9, MARK_CY = 125;       // 2x canvas: U=18, centre y 251
int dotDiam(const Dot &d) { float k = d.size == 's' ? 0.19f : d.size == 'L' ? 0.37f : 0.30f; if (d.blue) k += 0.02f; return max(3, (int)lroundf(MARK_U * k * 2)); }

struct LogoParts { lv_obj_t *dots[NMARK]; lv_obj_t *wm; lv_obj_t *pill; };
int pillTextX = 0, pillTextY = 0, pillInkW = 0, pillTrail = 0, pillLsb = 0, pillRsb = 0;   // reported by {"get":"ui"}
LogoParts bootLogo, saverLogo;

void buildLogo(lv_obj_t *s, LogoParts &L) {
  for (int i = 0; i < NMARK; i++) {
    int d = dotDiam(MARK[i]);
    lv_obj_t *o = mkBox(s, 0, 0, d, d, MARK[i].blue ? C_BLUE : C_WHITE, LV_RADIUS_CIRCLE);
    lv_obj_align(o, LV_ALIGN_TOP_MID, MARK[i].dx * MARK_U, MARK_CY + MARK[i].dy * MARK_U - d / 2);
    L.dots[i] = o;
  }
  L.wm = lv_image_create(s);
  lv_image_set_src(L.wm, &img_wordmark);
  lv_obj_set_style_image_recolor(L.wm, lv_color_hex(C_WHITE), 0);
  lv_obj_set_style_image_recolor_opa(L.wm, LV_OPA_COVER, 0);
  lv_obj_align(L.wm, LV_ALIGN_TOP_MID, 0, 167);
  L.pill = mkBox(s, 0, 203, 110, 22, C_WHITE, 7);
  lv_obj_align(L.pill, LV_ALIGN_TOP_MID, 0, 203);
  lv_obj_t *pl = mkLabel(L.pill, &lv_font_montserrat_14, C_BG, "ROBOTICS");
  lv_obj_set_style_text_letter_space(pl, 3, 0);
  // Centre what the eye sees: measure with and without spacing to learn whether LVGL counts a trailing
  // gap after the last letter, drop it, then place the label by hand (vertically: centre the cap height).
  lv_point_t s3, s0;
  lv_text_get_size(&s3, "ROBOTICS", &lv_font_montserrat_14, 3, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  lv_text_get_size(&s0, "ROBOTICS", &lv_font_montserrat_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  int trail = (s3.x - s0.x) - 7 * 3;                 // 3 if a gap follows the last letter, else 0
  int inkW = s3.x - max(0, trail);
  lv_obj_set_size(pl, s3.x, s3.y);
  const lv_font_t *f = &lv_font_montserrat_14;
  int capTop = lv_font_get_line_height(f) - f->base_line - 10;   // Montserrat 14 cap height ~10 px
  lv_font_glyph_dsc_t gR, gS;                       // side bearings: blank pixels inside the first/last glyph
  lv_font_get_glyph_dsc(f, &gR, 'R', 'O'); lv_font_get_glyph_dsc(f, &gS, 'S', 0);
  int lsb = gR.ofs_x, rsb = (int)gS.adv_w - gS.ofs_x - gS.box_w;
  int x = (110 - (inkW - lsb - rsb)) / 2 - lsb;
  lv_obj_set_pos(pl, x, (22 - 10) / 2 - capTop);
  pillLsb = lsb; pillRsb = rsb;
  pillTextX = x; pillInkW = inkW; pillTrail = trail; pillTextY = (22 - 10) / 2 - capTop;
}

// --- Boot ---
lv_obj_t *bBar, *bText;
void buildBoot() {
  lv_obj_t *s = scr[V_BOOT] = mkScreen();
  buildLogo(s, bootLogo);
  bBar = lv_bar_create(s);
  lv_obj_set_size(bBar, 140, 3);
  lv_obj_align(bBar, LV_ALIGN_TOP_MID, 0, 280);
  lv_obj_set_style_bg_color(bBar, lv_color_hex(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(bBar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(bBar, lv_color_hex(C_BLUE), LV_PART_INDICATOR);
  lv_bar_set_range(bBar, 0, 100);
  bText = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Zirwos Indicate  " FW_VERSION);
  lv_obj_align(bText, LV_ALIGN_TOP_MID, 0, 292);
}

static void animSize(void *o, int32_t v) {
  lv_obj_t *obj = (lv_obj_t *)o;
  int i = (int)(intptr_t)lv_obj_get_user_data(obj);
  int d = dotDiam(MARK[i]);
  int sz = max(0, (int)(d * v / 100));
  lv_obj_set_size(obj, sz, sz);
  lv_obj_align(obj, LV_ALIGN_TOP_MID, MARK[i].dx * MARK_U, MARK_CY + MARK[i].dy * MARK_U - sz / 2);
}
static void animBlue(void *o, int32_t v) {   // 0 = white, 255 = brand blue
  lv_obj_set_style_bg_color((lv_obj_t *)o, lv_color_mix(lv_color_hex(C_BLUE), lv_color_hex(C_WHITE), (uint8_t)v), 0);
}
static void animOpa(void *o, int32_t v) { lv_obj_set_style_opa((lv_obj_t *)o, (lv_opa_t)v, 0); }
static void animBar(void *o, int32_t v) { lv_bar_set_value((lv_obj_t *)o, v, LV_ANIM_OFF); }

void runAnim(void *var, lv_anim_exec_xcb_t cb, int32_t a, int32_t b, uint32_t dur, uint32_t delay, lv_anim_path_cb_t path) {
  lv_anim_t an; lv_anim_init(&an);
  lv_anim_set_var(&an, var); lv_anim_set_exec_cb(&an, cb);
  lv_anim_set_values(&an, a, b); lv_anim_set_duration(&an, dur); lv_anim_set_delay(&an, delay);
  if (path) lv_anim_set_path_cb(&an, path);
  lv_anim_start(&an);
}
int blueRowDelay(int dy) { return dy == 1 ? 0 : dy == 0 ? 180 : dy == -1 ? 360 : 540; }

void playLogo(LogoParts &L, uint32_t t0);
void playBoot() {
  for (int i = 0; i < NMARK; i++) lv_obj_set_user_data(bootLogo.dots[i], (void *)(intptr_t)i);
  playLogo(bootLogo, 0);
  lv_obj_set_style_opa(bBar, 0, 0);  runAnim(bBar, animOpa, 0, 255, 300, 2700, NULL);
  lv_obj_set_style_opa(bText, 0, 0); runAnim(bText, animOpa, 0, 255, 300, 2700, NULL);
  runAnim(bBar, animBar, 0, 100, 1600, 2800, lv_anim_path_ease_in_out);
  bootUntil = millis() + 4700;
}

// --- Screensaver: the boot animation itself, loops every 9 s; small time line in boot's text slot ---
#define SAVER_LOOP_MS 9000UL   // ~2.7 s animation, ~6 s holding the finished logo, then replay
uint32_t saverPlays = 0;       // bench check: {"get":"ui"} -> saver_plays
lv_obj_t *wTime, *sbTime, *sbAmPm, *sbDate, *sbTemp, *sbWx, *sbHiLo;
#define SAVER_PAGE_MS 9000UL   // rotation: logo, clock, weather, each this long
static lv_obj_t *sbCenter(lv_obj_t *s, const lv_font_t *f, uint32_t c, int y) {
  lv_obj_t *l = mkLabel(s, f, c, "");
  lv_obj_set_width(l, SCREEN_W); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT); lv_obj_set_height(l, lv_font_get_line_height(f));
  lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
  lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
  return l;
}
void buildSaver() {
  lv_obj_t *s = scr[V_SAVER] = mkScreen(C_SAVER_BG);
  buildLogo(s, saverLogo);
  for (int i = 0; i < NMARK; i++) lv_obj_set_user_data(saverLogo.dots[i], (void *)(intptr_t)i);
  wTime = mkLabel(s, &lv_font_montserrat_14, C_MUTED, "");
  lv_obj_align(wTime, LV_ALIGN_TOP_MID, 0, 286);
  sbTime = sbCenter(s, &lv_font_montserrat_48, C_WHITE, 96);     // page 2: clock
  sbAmPm = sbCenter(s, &lv_font_montserrat_16, C_MUTED, 154);
  sbDate = sbCenter(s, &lv_font_montserrat_16, 0xd7def0, 182);
  sbTemp = sbCenter(s, &lv_font_montserrat_48, C_WHITE, 96);     // page 3: weather
  sbWx = sbCenter(s, &lv_font_montserrat_16, C_WHITE, 154);
  sbHiLo = sbCenter(s, &lv_font_montserrat_14, C_MUTED, 182);
}
void playLogo(LogoParts &L, uint32_t t0) {
  for (int i = 0; i < NMARK; i++) {
    lv_obj_t *o = L.dots[i];
    animSize(o, 0);
    uint32_t d = t0 + 150 + (uint32_t)(sqrtf(MARK[i].dx * MARK[i].dx + MARK[i].dy * MARK[i].dy) * 110);
    runAnim(o, animSize, 0, 100, 420, d, lv_anim_path_overshoot);
    if (MARK[i].blue) { animBlue(o, 0); runAnim(o, animBlue, 0, 255, 300, t0 + 1450 + blueRowDelay(MARK[i].dy), NULL); }
  }
  lv_obj_set_style_opa(L.wm, 0, 0);   runAnim(L.wm, animOpa, 0, 255, 450, t0 + 1800, lv_anim_path_ease_out);
  lv_obj_set_style_opa(L.pill, 0, 0); runAnim(L.pill, animOpa, 0, 255, 400, t0 + 2300, lv_anim_path_ease_out);
}
static void saverShowPage(int page) {   // 0 logo, 1 clock, 2 weather
  bool logo = page == 0;
  for (int i = 0; i < NMARK; i++) { if (logo) lv_obj_remove_flag(saverLogo.dots[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(saverLogo.dots[i], LV_OBJ_FLAG_HIDDEN); }
  lv_obj_t *lg[3] = {saverLogo.wm, saverLogo.pill, wTime};
  for (int k = 0; k < 3; k++) { if (logo) lv_obj_remove_flag(lg[k], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(lg[k], LV_OBJ_FLAG_HIDDEN); }
  lv_obj_t *c[3] = {sbTime, sbAmPm, sbDate}, *w[3] = {sbTemp, sbWx, sbHiLo};
  for (int k = 0; k < 3; k++) {
    if (page == 1) lv_obj_remove_flag(c[k], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(c[k], LV_OBJ_FLAG_HIDDEN);
    if (page == 2) lv_obj_remove_flag(w[k], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(w[k], LV_OBJ_FLAG_HIDDEN);
  }
}
void updateSaver(bool force) {
  time_t t = nowT(); struct tm tm; localtime_r(&t, &tm);
  static const char *D[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
  char c[16], buf[40]; fmtClock(t, c, sizeof c);
  snprintf(buf, sizeof buf, "%s  -  %s", c, D[tm.tm_wday]);
  lv_label_set_text(wTime, buf);
  static uint32_t lastPlay = 0; static int curPage = -1;
  // Rotation (Settings > Rotate screensaver): logo, clock, weather, but only when offline or after office hours.
  bool rot = saverRotate && (WiFi.status() != WL_CONNECTED || officeState() == 0);
  int pages = rot ? (wxValid ? 3 : 2) : 1;
  int page = rot ? (int)((millis() / SAVER_PAGE_MS) % pages) : 0;
  if (force) curPage = -1;
  if (page != curPage) { if (page == 0 && curPage > 0) lastPlay = 0; curPage = page; saverShowPage(page); }   // back to the logo: replay it
  if (page == 1) {
    char b[24]; fmtClock(t, b, sizeof b, false); setTxt(sbTime, b);
    setTxt(sbAmPm, tm.tm_hour < 12 ? "AM" : "PM");
    fmtDate(t, b, sizeof b); setTxt(sbDate, b);
  } else if (page == 2) {
    char b[48]; snprintf(b, sizeof b, "%d F", wxT); setTxt(sbTemp, b);
    setTxt(sbWx, wxDesc);
    snprintf(b, sizeof b, "High %d    Low %d", wxHi, wxLo); setTxt(sbHiLo, b);
  }
  if (page != 0) return;
  if (force && curView == V_BOOT) lastPlay = millis();   // boot already showed it: keep the final frame for now
  else if (force || millis() - lastPlay >= SAVER_LOOP_MS) { playLogo(saverLogo, 0); lastPlay = millis(); saverPlays++; }
}

// --- Sources / health ---
lv_obj_t *qDot[6], *qState[6], *qWifi;
void buildSources() {
  lv_obj_t *s = scr[V_SOURCES] = mkScreen();
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Sources");
  lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -10, 8);
  mkBack(s);
  lv_obj_t *card = mkBox(s, 10, 40, 220, 6 * 32 + 6, C_CARD, 10);
  for (int i = 0; i < NSRC && i < 6; i++) {
    int y = 3 + i * 32;
    qDot[i] = mkBox(card, 10, y + 12, 7, 7, 0x5d6f96, 4);
    lv_obj_t *n = mkLabel(card, &lv_font_montserrat_14, C_WHITE, sources[i].name);
    lv_obj_set_pos(n, 24, y + 2);
    lv_obj_t *h = mkLabel(card, &lv_font_montserrat_12, C_MUTED, sources[i].how);
    lv_obj_set_pos(h, 24, y + 17);
    qState[i] = mkLabel(card, &lv_font_montserrat_12, C_MUTED, "Off");
    lv_obj_align(qState[i], LV_ALIGN_TOP_RIGHT, -10, y + 9);
    if (i < 5) mkBox(card, 10, y + 31, 200, 1, C_LINE, 0);
  }
  qWifi = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "");
  lv_obj_add_flag(qWifi, LV_OBJ_FLAG_CLICKABLE); lv_obj_set_ext_click_area(qWifi, 10);
  lv_obj_add_event_cb(qWifi, [](lv_event_t *e) { wifiOpen(); }, LV_EVENT_CLICKED, NULL);
  lv_obj_set_pos(qWifi, 10, 250);
  lv_obj_t *f = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Grey dot = silent 15 min, ignored\nuntil it returns. Change sources\nin the app.");
  lv_obj_set_pos(f, 10, 270);
}

// =====================================================================
// Screen updates
// =====================================================================
int relayHealth();   // relay_client.ino
// Cycle position for the dots: Available, Busy, Away (OOO is not in the tap cycle)
int cycleIdx(St s) { return s == AVAIL ? 0 : s == ST_BUSY ? 1 : s == AWAY ? 2 : -1; }
bool onlineVia(const char *v) { return !strcasecmp(v, "Teams") || !strcasecmp(v, "Zoom") || !strcasecmp(v, "Meet") || !strcasecmp(v, "Webex"); }
// What Busy means right now, as the end of "<owner> is ...". nullptr = nothing to describe.
// A status you set yourself ignores the relay's activity but still knows about a calendar meeting.
const char *busyPhrase(time_t n) {
  const char *act = manual ? "" : curAct;
  bool mtg = curMtg.valid && curMtg.end > n;
  if (!strcmp(act, "presenting")) return "presenting";
  if (!strcmp(act, "focus")) return "focusing";
  if (!strcmp(act, "call")) return "in a call";
  if (mtg) return onlineVia(curMtg.via) ? "in a call" : "in a meeting";
  if (!strcmp(act, "meeting")) return "in a meeting";
  return nullptr;
}
// "Back at 3:00 PM" / "Back tomorrow" / "Back Monday" / "Back Mon, Dec 21". The date is moved to the next working
// day (Settings > office hours days, Mon-Fri if none), so a Mon-Fri vacation that ends Saturday says Monday.
static bool backText(char *out, size_t n) {
  time_t now = nowT(); struct tm tn; localtime_r(&now, &tn);
  struct tm td = {};
  if (backAt > now) {
    struct tm tb; localtime_r(&backAt, &tb);
    if (tb.tm_yday == tn.tm_yday && tb.tm_year == tn.tm_year) { char c[16]; fmtClock(backAt, c, sizeof c); snprintf(out, n, "Back at %s", c); return true; }
    td = tb;
  } else if (strlen(backDate) == 10) {
    td.tm_year = atoi(backDate) - 1900; td.tm_mon = atoi(backDate + 5) - 1; td.tm_mday = atoi(backDate + 8);
  } else return false;
  td.tm_hour = 12; td.tm_min = 0; td.tm_sec = 0; td.tm_isdst = -1;
  time_t tt = mktime(&td);
  uint8_t mask = hoursDays ? hoursDays : 0x3E;
  for (int i = 0; i < 7; i++) { localtime_r(&tt, &td); if ((mask >> td.tm_wday) & 1) break; tt += 86400; }
  localtime_r(&tt, &td);
  time_t noonToday = now - (tn.tm_hour * 3600 + tn.tm_min * 60 + tn.tm_sec) + 43200;
  int diff = (int)lroundf((float)(tt - noonToday) / 86400.0f);   // whole days from today (rounded: DST safe)
  static const char *D[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
  static const char *M[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  if (diff < 0) return false;                        // stale
  if (diff == 0) snprintf(out, n, "Back today");
  else if (diff == 1) snprintf(out, n, "Back tomorrow");
  else if (diff <= 6) snprintf(out, n, "Back %s", D[td.tm_wday]);
  else snprintf(out, n, "Back %.3s, %s %d", D[td.tm_wday], M[td.tm_mon], td.tm_mday);
  return true;
}
void updateStatus() {
  St s = effective(); const StatusLook &L = LOOK[s];
  char buf[64];
  time_t n = nowT();
  bool compact = (s == ST_BUSY || s == AWAY);
  layoutStatus(compact);
  fmtClock(n, buf, sizeof buf); setTxt(sClock, buf);
  // where the colour came from
  const char *src = srcLabel;
  if (manual) src = "Set by you";
  else if (!strcasecmp(srcLabel, "Outlook") || !strcasecmp(srcLabel, "Calendar")) src = "Calendar";
  else if (focusOn && s == ST_BUSY) src = "Focus";
  setTxt(sSrc, src);
  int h = relayHealth();
  lv_obj_set_style_text_color(sWifi, lv_color_hex(h == 2 ? 0x22c55e : h == 1 ? 0xffb800 : 0x5d6f96), 0);
  lv_obj_set_style_bg_color(sBlock, lv_color_hex(L.bg), 0);
  lv_obj_set_style_text_color(sWord, lv_color_hex(L.fg), 0);
  lv_obj_set_style_text_color(sSub, lv_color_hex(L.fg), 0);
  lv_obj_set_style_text_font(sWord, strlen(L.word) <= 6 ? &lv_font_montserrat_38 : &lv_font_montserrat_28, 0);
  setTxt(sWord, L.word);
  const char *sub = L.sub;
  const char *ph = s == ST_BUSY ? busyPhrase(n) : nullptr;
  bool mtgNow = curMtg.valid && curMtg.end > n;
  char subBuf[80];
  if (ph) {   // "Alex is in a call with Priya" (who/title hidden when titles are off)
    if (showTitles && mtgNow && curMtg.with[0]) snprintf(subBuf, sizeof subBuf, "%s is %s with %s", owner, ph, curMtg.with);
    else snprintf(subBuf, sizeof subBuf, "%s is %s", owner, ph);
    sub = subBuf;
  }
  else if (s == ST_BUSY) sub = focusOn ? "Focusing" : "Do not disturb";
  else if (s == OOO) {
    char bt[40];
    if (backText(bt, sizeof bt)) {   // "Back Monday", then the auto-reply note under it if there is a custom one
      bool note = oooBack[0] && strcmp(oooBack, "Back soon");
      snprintf(subBuf, sizeof subBuf, note ? "%s\n%s" : "%s", bt, oooBack); sub = subBuf;
    } else sub = oooBack[0] ? oooBack : L.sub;
  }
  setTxt(sSub, sub);
  lv_obj_align_to(sSub, sWord, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 4);
  int ci = cycleIdx(s);
  for (int i = 0; i < 4; i++) {
    if (i == 3 || ci < 0) { lv_obj_add_flag(sDots[i], LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_remove_flag(sDots[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(sDots[i], i == ci ? 16 : 6);
    lv_obj_set_x(sDots[i], 13 + (i > ci ? i * 10 + 10 : i * 10));
    lv_obj_set_style_bg_color(sDots[i], lv_color_hex(L.fg), 0);
    lv_obj_set_style_bg_opa(sDots[i], i == ci ? LV_OPA_COVER : 115, 0);
  }
  if (millis() < lockHintUntil) {
    lv_obj_remove_flag(sLockHint, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(sLockHint, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
  } else lv_obj_add_flag(sLockHint, LV_OBJ_FLAG_HIDDEN);
  // detail card
  bool bar = false; int pct = 0;
  if (focusOn) {
    setTxt(sDl, "Focus timer");
    int fl = focusPaused ? focusLeftPaused : max(0, (int)(focusEnd - n));
    snprintf(buf, sizeof buf, "%d:%02d left%s", fl / 60, fl % 60, focusPaused ? ", paused" : "");
    setTxt(sDv, buf);
    bar = true; pct = constrain(100 - 100 * fl / max(1, focusTotal), 0, 100);
  } else if (s == ST_BUSY && mtgNow) {
    char e[16]; fmtClock(curMtg.end, e, sizeof e);
    if (showTitles) snprintf(buf, sizeof buf, "%s", curMtg.title);
    else snprintf(buf, sizeof buf, "%s until %s", onlineVia(curMtg.via) ? curMtg.via : "Meeting", e);
    setTxt(sDl, buf);
    long left = (long)(curMtg.end - n);   // minutes, then seconds in the last minute
    if (left >= 60) snprintf(buf, sizeof buf, "for the next %ld min", (left + 59) / 60);
    else snprintf(buf, sizeof buf, "wrapping up, %ld s left", left);
    setTxt(sDv, buf);
    bar = true; pct = constrain((int)(100 * (n - curMtg.start) / max((time_t)1, curMtg.end - curMtg.start)), 0, 100);
  } else if (s == ST_BUSY && ph && !manual) {   // ad hoc call/presenting: nothing on the calendar
    const char *app = srcLabel[0] && strcasecmp(srcLabel, "Outlook") ? srcLabel : "Teams";
    if (!strcmp(curAct, "focus")) snprintf(buf, sizeof buf, "Focus time on %s", app);
    else snprintf(buf, sizeof buf, "On %s, not on the calendar", app);
    setTxt(sDl, buf);
    if (actSince > 0 && actSince <= n) { char e[16]; fmtClock(actSince, e, sizeof e); snprintf(buf, sizeof buf, "since %s", e); }
    else snprintf(buf, sizeof buf, "right now");
    setTxt(sDv, buf);
  } else if (s == AWAY) {
    if (nextMtg.valid && nextMtg.start > n && nextMtg.start - n < 4 * 3600) {   // back before the next meeting
      char e[16]; fmtClock(nextMtg.start, e, sizeof e);
      snprintf(buf, sizeof buf, "Away, %s at %s", nextMtg.title, e); setTxt(sDl, buf);
      snprintf(buf, sizeof buf, "Back by %s", e); setTxt(sDv, buf);
    } else { setTxt(sDl, "Away"); setTxt(sDv, awayNote); }
  } else if (s == OOO) {
    setTxt(sDl, oooLabel); setTxt(sDv, oooText);
  } else if (nextMtg.valid && nextMtg.start > n) {
    setTxt(sDl, "Next on calendar");
    char e[16]; fmtClock(nextMtg.start, e, sizeof e);
    snprintf(buf, sizeof buf, "%s at %s", nextMtg.title, e); setTxt(sDv, buf);
  } else {
    setTxt(sDl, "Calendar"); setTxt(sDv, "Nothing else today");
  }
  fitLine(sDv, 180);   // one line: a long title used to wrap into the progress bar
  fitLine(sDl, 180);
  if (bar) { lv_obj_remove_flag(sBarTrack, LV_OBJ_FLAG_HIDDEN); lv_obj_set_width(sBar, max(5, 198 * pct / 100)); lv_obj_set_style_bg_color(sBar, lv_color_hex(L.bg), 0); }
  else lv_obj_add_flag(sBarTrack, LV_OBJ_FLAG_HIDDEN);
  // bottom row
  bool undo = millis() < undoUntil;
  bool knockable = compact && !undo;
  if (undo) { snprintf(buf, sizeof buf, "Set to %s", L.word); setTxt(sUndoLbl, buf); lv_obj_remove_flag(sUndo, LV_OBJ_FLAG_HIDDEN); }
  else lv_obj_add_flag(sUndo, LV_OBJ_FLAG_HIDDEN);
  if (knockable) {
    snprintf(buf, sizeof buf, "Let %s know you're here", owner); setTxt(sKnockSub, buf);
    lv_obj_remove_flag(sKnock, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(sKnock, LV_OBJ_FLAG_HIDDEN);
  if (!undo && !compact) lv_obj_remove_flag(sHint, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(sHint, LV_OBJ_FLAG_HIDDEN);
  if (!lv_obj_has_flag(sPicker, LV_OBJ_FLAG_HIDDEN) && millis() > pickerUntil) lv_obj_add_flag(sPicker, LV_OBJ_FLAG_HIDDEN);
}
void updateCountdown() {
  time_t n = nowT(); char buf[48];
  fmtClock(n, buf, sizeof buf); setTxt(cClock, buf);
  setChip(cChip, cChipDot, cChipLbl, effective());
  setTxt(cTitle, nextMtg.title);
  long left = max(0L, (long)(nextMtg.start - n));
  if (left >= 3600) snprintf(buf, sizeof buf, "%ldh %02ldm", left / 3600, (left % 3600) / 60); else snprintf(buf, sizeof buf, "%ld:%02ld", left / 60, left % 60); setTxt(cDigits, buf);
  lv_arc_set_value(cRing, (int)min(1000L, 1000L * left / COUNTDOWN_SECONDS));
  char e[16]; fmtClock(nextMtg.start, e, sizeof e);
  snprintf(buf, sizeof buf, "until %s", e); setTxt(cUntil, buf);
  if (nextMtg.end > nextMtg.start) snprintf(buf, sizeof buf, "%s - %d min", nextMtg.via, (int)((nextMtg.end - nextMtg.start) / 60));
  else snprintf(buf, sizeof buf, "%s", nextMtg.via);
  setTxt(cVia, buf);
}

int focusLeft() { return focusPaused ? focusLeftPaused : max(0, (int)(focusEnd - nowT())); }
void updateFocus() {
  char buf[40]; fmtClock(nowT(), buf, sizeof buf); setTxt(fClock, buf);
  int left = focusLeft();
  snprintf(buf, sizeof buf, "%d:%02d", left / 60, left % 60); setTxt(fDigits, buf);
  lv_arc_set_value(fRing, (int)(1000L * left / max(1, focusTotal)));
  lv_obj_set_style_arc_color(fRing, lv_color_hex(focusPaused ? 0x6b7fa8 : 0xff4d40), LV_PART_INDICATOR);
  if (focusPaused) setTxt(fCaption, "Paused, lamps stay red");
  else { char e[16]; fmtClock(nowT() + left, e, sizeof e); snprintf(buf, sizeof buf, "Break at %s", e); setTxt(fCaption, buf); }
  snprintf(buf, sizeof buf, "Session %d of %d", focusSession, focusSessions); setTxt(fSession, buf);
  for (int i = 0; i < 4; i++) {
    uint32_t c = i < focusSession - 1 ? 0xff4d40 : i == focusSession - 1 ? 0xa9352f : C_TRACK;
    lv_obj_set_style_bg_color(fPips[i], lv_color_hex(c), 0);
    if (i < focusSessions) lv_obj_remove_flag(fPips[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(fPips[i], LV_OBJ_FLAG_HIDDEN);
  }
  setTxt(fToggleLbl, focusPaused ? "Resume" : "Pause");
}

void updateIdle() {
  time_t n = nowT(); struct tm tm; localtime_r(&n, &tm); char buf[48];
  St s = effective();
  lv_obj_set_style_bg_color(iDot, lv_color_hex(LOOK[s].bg), 0);
  setTxt(iStatus, LOOK[s].word);
  fmtClock(n, buf, sizeof buf, false); setTxt(iTime, buf);
  setTxt(iAmPm, tm.tm_hour < 12 ? "AM" : "PM");
  lv_obj_align_to(iAmPm, iTime, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -8);
  fmtDate(n, buf, sizeof buf); setTxt(iDate, buf);
  if (wxValid) {
    snprintf(buf, sizeof buf, "%d F", wxT); setTxt(iTemp, buf);
    snprintf(buf, sizeof buf, "%s, high %d, low %d", wxDesc, wxHi, wxLo); setTxt(iWx, buf);
  } else { setTxt(iTemp, ""); setTxt(iWx, "Weather appears once the relay is connected"); }
  if (nextMtg.valid && nextMtg.start > n) {
    char e[16]; fmtClock(nextMtg.start, e, sizeof e);
    struct tm tn; localtime_r(&nextMtg.start, &tn);
    setTxt(iNextLbl, tn.tm_yday != tm.tm_yday ? "Next meeting - tomorrow" : "Next meeting");
    snprintf(buf, sizeof buf, "%s  %s", e, nextMtg.title); setTxt(iNext, buf);
  } else { setTxt(iNextLbl, "Next meeting"); setTxt(iNext, "Nothing scheduled"); }
}

uint32_t badgeColor(const char *src, uint32_t &fg, char *letter) {
  if (!strcasecmp(src, "slack")) { fg = 0x241a00; strcpy(letter, "S"); return 0xf2c94c; }
  if (!strcasecmp(src, "teams")) { fg = 0x0b1730; strcpy(letter, "T"); return 0x8fa8ff; }
  if (!strcasecmp(src, "ci"))    { fg = 0xffffff; strcpy(letter, "CI"); return 0xff4d40; }
  fg = 0x0b1730; letter[0] = toupper(src[0]); letter[1] = 0; return 0xd7def0;
}
void updateNotify() {
  char buf[24]; fmtClock(nowT(), buf, sizeof buf); setTxt(nClock, buf);
  snprintf(buf, sizeof buf, "%d new", nNotes); setTxt(nCount, buf);
  St s = effective();
  lv_obj_set_style_bg_color(nBand, lv_color_hex(LOOK[s].bg), 0);
  lv_obj_set_style_text_color(nBandLbl, lv_color_hex(LOOK[s].fg), 0);
  setTxt(nBandLbl, LOOK[s].word);
  for (int i = 0; i < 3; i++) {
    if (i < nNotes) {
      lv_obj_remove_flag(nCard[i], LV_OBJ_FLAG_HIDDEN);
      uint32_t fg; char letter[3]; uint32_t bg = badgeColor(notes[i].src, fg, letter);
      lv_obj_set_style_bg_color(nBadge[i], lv_color_hex(bg), 0);
      lv_obj_set_style_text_color(nBadgeLbl[i], lv_color_hex(fg), 0);
      setTxt(nBadgeLbl[i], letter);
      char f[64]; snprintf(f, sizeof f, "%s - %s", notes[i].src, notes[i].from);
      setTxt(nFrom[i], f);
      setTxt(nText[i], notes[i].text);
    } else lv_obj_add_flag(nCard[i], LV_OBJ_FLAG_HIDDEN);
  }
  if (nNotes == 0) lv_obj_remove_flag(nEmpty, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(nEmpty, LV_OBJ_FLAG_HIDDEN);
}

void updateKnock() {
  char buf[96]; fmtClock(nowT(), buf, sizeof buf); setTxt(kClock, buf);
  St s = effective();
  const char *ph = s == ST_BUSY ? busyPhrase(nowT()) : nullptr;
  if (ph) snprintf(buf, sizeof buf, "%s is %s", owner, ph);
  else snprintf(buf, sizeof buf, s == AWAY ? "%s is away" : "%s is busy", owner);
  setTxt(kTitle, buf);
  if (s == ST_BUSY && curMtg.valid && curMtg.end > nowT()) { char e[16]; fmtClock(curMtg.end, e, sizeof e); snprintf(buf, sizeof buf, "Free at %s", e); }
  else snprintf(buf, sizeof buf, "%s", s == AWAY ? awayNote : "Knock and they'll see it");
  setTxt(kSub, buf);
  if (knockSent) {
    char e[16]; fmtClock(knockSentAt, e, sizeof e);
    int ks = relayKnockState;
    if (ks == KN_SENDING) snprintf(buf, sizeof buf, "Sending your knock...\nOne moment.");
    else if (ks == KN_QUEUED) snprintf(buf, sizeof buf, "Knock saved at %s.\n%s will get it shortly.", e, owner);
    else if (ks == KN_FAILED) snprintf(buf, sizeof buf, "Couldn't reach %s yet.\nPlease try again.", owner);
    else snprintf(buf, sizeof buf, "%s got a ping at %s.\nYou can knock again in 5 min.", owner, e);
    setTxt(kSentTxt, buf);
    lv_obj_add_flag(kAsk, LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(kDone, LV_OBJ_FLAG_HIDDEN);
  } else { lv_obj_remove_flag(kAsk, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(kDone, LV_OBJ_FLAG_HIDDEN); }
}

void updateSetup() {
  uint32_t left = (SETUP_TIMEOUT_MS - min(SETUP_TIMEOUT_MS, millis() - setupStart)) / 1000;
  char buf[32]; snprintf(buf, sizeof buf, "Closes in %lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
  setTxt(uTimer, buf);
  snprintf(buf, sizeof buf, "%.3s %.3s", pairCode, pairCode + 3); setTxt(uCode, buf);
  snprintf(buf, sizeof buf, "Pick %s", devName); setTxt(uName, buf);
}

void updateSources() {
  for (int i = 0; i < NSRC && i < 6; i++) {
    uint32_t c; const char *st; char ago[16];
    if (!sources[i].enabled) { c = 0x5d6f96; st = "Off"; }
    else if (sources[i].lastMs == 0) { c = 0x5d6f96; st = "Waiting"; }
    else if (millis() - sources[i].lastMs > SOURCE_STALE_MS) { c = 0xffb800; st = "Quiet"; }
    else { c = 0x22c55e; snprintf(ago, sizeof ago, "%lu min ago", (unsigned long)((millis() - sources[i].lastMs) / 60000)); st = ago; }
    lv_obj_set_style_bg_color(qDot[i], lv_color_hex(c), 0);
    setTxt(qState[i], st);
  }
  char buf[64];
  snprintf(buf, sizeof buf, "Wi-Fi: %s  " LV_SYMBOL_RIGHT "    v" FW_VERSION, WiFi.status() == WL_CONNECTED ? "connected" : "tap to set up");
  setTxt(qWifi, buf);
}

// --- Agenda: the next three days (tap the card on the status screen; drag to scroll) ---
#define AGENDA_MAX 30
static AgendaEv *agendaSrc = nullptr, *agendaEv = nullptr; static uint8_t *agendaDay = nullptr;
static void agendaAlloc() {   // once, in setup()
  size_t n = sizeof(AgendaEv) * (AGENDA_MAX + 2);
  agenda = (AgendaEv *)heap_caps_calloc(AGENDA_MAX, sizeof(AgendaEv), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  agendaSrc = (AgendaEv *)heap_caps_calloc(AGENDA_MAX + 2, sizeof(AgendaEv), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  agendaEv = (AgendaEv *)heap_caps_calloc(AGENDA_MAX, sizeof(AgendaEv), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  agendaDay = (uint8_t *)heap_caps_calloc(AGENDA_MAX, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  (void)n;
}
#define AGENDA_DAYS 3
lv_obj_t *aBody, *aDate;
uint32_t aSig = 0;
void buildAgenda() {
  lv_obj_t *s = scr[V_AGENDA] = mkScreen();
  mkBack(s);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Agenda");
  lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -10, 8);
  aDate = mkLabel(s, &lv_font_montserrat_12, C_MUTED, "Next 3 days. Drag to scroll."); lv_obj_set_pos(aDate, 10, 38);
  aBody = lv_obj_create(s);
  lv_obj_remove_style_all(aBody);
  lv_obj_set_pos(aBody, 10, 58); lv_obj_set_size(aBody, 220, SCREEN_H - 62);
  lv_obj_set_flex_flow(aBody, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(aBody, 6, 0); lv_obj_set_style_pad_bottom(aBody, 10, 0);
  lv_obj_set_scroll_dir(aBody, LV_DIR_VER); lv_obj_set_scrollbar_mode(aBody, LV_SCROLLBAR_MODE_OFF);
}
static long dayNum(const struct tm &t) {   // days since a fixed origin, for "how many days from today"
  int y = t.tm_year + 1900, m = t.tm_mon + 1, d = t.tm_mday;
  if (m <= 2) { y--; m += 12; }
  return 365L * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d;
}
// Events for today and the next two days, oldest first. day[i] = 0, 1 or 2. Uses the relay's list; before the
// relay sends one, falls back to the two events the device knows.
static int agendaDays(AgendaEv *out, uint8_t *day, int maxN) {
  AgendaEv *src = agendaSrc; int n = 0;
  if (agendaFromRelay) { for (int i = 0; i < nAgenda && n < AGENDA_MAX; i++) src[n++] = agenda[i]; }
  else {
    if (curMtg.valid) { strlcpy(src[n].title, curMtg.title, sizeof src[n].title); strlcpy(src[n].via, curMtg.via, sizeof src[n].via); src[n].start = curMtg.start; src[n].end = curMtg.end; n++; }
    if (nextMtg.valid) { strlcpy(src[n].title, nextMtg.title, sizeof src[n].title); strlcpy(src[n].via, nextMtg.via, sizeof src[n].via); src[n].start = nextMtg.start; src[n].end = nextMtg.end; n++; }
  }
  time_t now = nowT(); struct tm tn; localtime_r(&now, &tn); long today = dayNum(tn);
  int m = 0;
  for (int i = 0; i < n && m < maxN; i++) {
    struct tm ts; localtime_r(&src[i].start, &ts);
    long dd = dayNum(ts) - today;
    if (src[i].start <= now && now < src[i].end) dd = 0;      // running now (even if it started yesterday)
    if (dd < 0 || dd >= AGENDA_DAYS) continue;
    out[m] = src[i]; day[m] = (uint8_t)dd; m++;
  }
  for (int a = 1; a < m; a++) for (int b = a; b > 0 && out[b].start < out[b - 1].start; b--) { AgendaEv t = out[b]; out[b] = out[b - 1]; out[b - 1] = t; uint8_t u = day[b]; day[b] = day[b - 1]; day[b - 1] = u; }
  return m;
}
static void agendaHeader(int dayIdx, int count, time_t now) {
  char h[40], c[16];
  if (dayIdx == 0) strcpy(h, "Today");
  else if (dayIdx == 1) strcpy(h, "Tomorrow");
  else { static const char *D[] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
         static const char *M[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
         time_t t = now + (time_t)dayIdx * 86400; struct tm tm; localtime_r(&t, &tm); snprintf(h, sizeof h, "%s, %s %d", D[tm.tm_wday], M[tm.tm_mon], tm.tm_mday); }
  lv_obj_t *row = mkBox(aBody, 0, 0, 220, 20, C_BG, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
  lv_obj_t *l = mkLabel(row, &lv_font_montserrat_14, C_WHITE, h); lv_obj_set_pos(l, 2, 1);
  snprintf(c, sizeof c, count == 1 ? "%d event" : "%d events", count);
  lv_obj_t *r = mkLabel(row, &lv_font_montserrat_12, C_MUTED, count ? c : ""); lv_obj_align(r, LV_ALIGN_RIGHT_MID, -2, 1);
}
void updateAgenda() {
  AgendaEv *ev = agendaEv; uint8_t *day = agendaDay; int n = agendaDays(ev, day, AGENDA_MAX);
  time_t now = nowT();
  uint32_t sig = 2166136261u ^ (uint32_t)n;
  for (int i = 0; i < n; i++) {
    int st = ev[i].end <= now ? 0 : ev[i].start <= now ? 1 : 2;
    sig = (sig ^ (uint32_t)ev[i].start) * 16777619u; sig = (sig ^ (uint32_t)ev[i].end) * 16777619u;
    sig = (sig ^ (uint32_t)st) * 16777619u; sig = (sig ^ day[i]) * 16777619u;
    for (const char *c = ev[i].title; *c; c++) sig = (sig ^ (uint8_t)*c) * 16777619u;
  }
  struct tm tn; localtime_r(&now, &tn); sig = (sig ^ (uint32_t)tn.tm_yday) * 16777619u;
  if (sig == aSig) return;
  aSig = sig;
  lv_obj_clean(aBody);
  char buf[64];
  for (int d = 0; d < AGENDA_DAYS; d++) {
    int cnt = 0; for (int i = 0; i < n; i++) if (day[i] == d) cnt++;
    agendaHeader(d, cnt, now);
    if (!cnt) {
      lv_obj_t *e = mkLabel(aBody, &lv_font_montserrat_12, C_MUTED, "Nothing scheduled");
      lv_obj_set_style_pad_left(e, 2, 0);
      continue;
    }
    for (int i = 0; i < n; i++) {
      if (day[i] != d) continue;
      bool past = ev[i].end <= now, cur = !past && ev[i].start <= now;
      lv_obj_t *row = mkBox(aBody, 0, 0, 220, 50, cur ? C_BLUE : C_CARD, 11);
      char a[16], b[16]; fmtClock(ev[i].start, a, sizeof a); fmtClock(ev[i].end, b, sizeof b);
      snprintf(buf, sizeof buf, "%s - %s", a, b);
      lv_obj_t *tm = mkLabel(row, &lv_font_montserrat_12, cur ? 0xe6f0ff : C_MUTED, buf); lv_obj_set_pos(tm, 12, 7);
      lv_obj_t *via = mkLabel(row, &lv_font_montserrat_12, cur ? 0xe6f0ff : C_MUTED, cur ? "Now" : ev[i].via);
      lv_obj_align(via, LV_ALIGN_TOP_RIGHT, -12, 7);
      lv_obj_t *ti = mkLabel(row, &lv_font_montserrat_14, C_WHITE, ev[i].title);
      lv_label_set_long_mode(ti, LV_LABEL_LONG_DOT); lv_obj_set_width(ti, 196); lv_obj_set_height(ti, lv_font_get_line_height(&lv_font_montserrat_14)); lv_obj_set_pos(ti, 12, 25);
      if (past) lv_obj_set_style_opa(row, 120, 0);
    }
  }
}void openAgenda() { aSig = 0; forcedView = V_AGENDA; forcedUntil = millis() + 120000; }
void onAgendaOpen(lv_event_t *e) { if (suppressClick) return; openAgenda(); }
// =====================================================================
// View selection
// =====================================================================
int chooseView() {
  if (millis() < bootUntil) return V_BOOT;
  if (setupOn) return V_SETUP;
  if (wifiUiActive()) return V_WIFI;   // wifi_screen.ino
  if (secretsActive()) return V_SECRETS;   // secrets_screen.ino
  if (settingsActive()) return V_SETTINGS; // settings_screen.ino
  if (knockScreen) return V_KNOCK;
  if (forcedView >= 0 && millis() < forcedUntil) return forcedView;
  forcedView = -1;
  if (nNotes > 0) return V_NOTIFY;
  if (focusOn && !focusHidden) return V_FOCUS;
  St s = effective(); time_t n = nowT();
  if (nextMtg.valid && nextMtg.start > n && nextMtg.start - n <= COUNTDOWN_SECONDS && s != OOO && countHiddenFor != nextMtg.start) return V_COUNT;
  uint32_t idle = millis() - lastTouchMs;
  int oh = officeState();   // settings_screen.ino
  if (oh == 1 && saverRotate && WiFi.status() != WL_CONNECTED) oh = -1;   // offline: the screensaver may run: 1 = office hours (status stays on), 0 = after hours, -1 = not in use
  if (oh == 0 && idle > AFTER_HOURS_SAVER_MS) return V_SAVER;   // after hours: screensaver (lamps are off)
  if (idle > SCREENSAVER_AFTER_MS && s != ST_BUSY && oh != 1) return V_SAVER;
  if (s == AVAIL && idle > 60000 && oh != 1 && !(nextMtg.valid && nextMtg.start > n && nextMtg.start - n < 3600)) return V_IDLE;
  return V_STATUS;
}

void refreshView(int v) {
  switch (v) {
    case V_STATUS: updateStatus(); break;
    case V_COUNT: updateCountdown(); break;
    case V_FOCUS: updateFocus(); break;
    case V_IDLE: updateIdle(); break;
    case V_NOTIFY: updateNotify(); break;
    case V_KNOCK: updateKnock(); break;
    case V_SETUP: updateSetup(); break;
    case V_SAVER: updateSaver(false); break;
    case V_SOURCES: updateSources(); break;
    case V_MENU: updateMenu(); break;
    case V_WIFI: wifiUiUpdate(); break;
    case V_SECRETS: secretsUpdate(); break;
    case V_SETTINGS: settingsUpdate(); break;
    case V_AGENDA: updateAgenda(); break;
    default: break;
  }
}

void showView(int v) {
  if (v == curView) return;
  if (v == V_SAVER) updateSaver(true); else refreshView(v);
  // Boot hands over to the screensaver with no fade, so the logo does not jump.
  bool instant = (curView == V_BOOT && v == V_SAVER) || curView < 0;
  (void)instant;
  if (curView == V_AGENDA && v != V_AGENDA) { lv_obj_clean(aBody); aSig = 0; }   // ~20 KB of rows: give the RAM back to TLS
  lv_screen_load(scr[v]);   // instant switch: fades cost ~200 ms of full-screen blending on this chip
  curView = v;
}

// =====================================================================
// Actions
// =====================================================================
void ledFlash() { ledFlashUntil = millis() + 180; }

void setManual(St s, bool undoable) {
  St before = effective();
  manual = true; manualStatus = s;
  // A tap holds until the current meeting ends, else until the next one starts, else 1 hour.
  time_t n = nowT();
  if (curMtg.valid && curMtg.end > n) manualUntil = curMtg.end;
  else if (nextMtg.valid && nextMtg.start > n) manualUntil = nextMtg.start;
  else manualUntil = n + 3600;
  if (undoable) { undoPrev = before; undoUntil = millis() + UNDO_MS; }
  char buf[96]; snprintf(buf, sizeof buf, "{\"event\":\"status\",\"status\":\"%s\",\"by\":\"tap\",\"until\":%ld}", ST_KEY[s], (long)manualUntil);
  emit(buf);
}

// Tap cycle (visitor lock OFF): Available -> Busy -> Away -> Available. Out of office only comes
// from a source (calendar, Teams, serial/BLE); a tap while it shows goes to Available.
St nextInCycle(St s) { return s == AVAIL ? ST_BUSY : s == ST_BUSY ? AWAY : AVAIL; }
void onCycle(lv_event_t *e) {
  if (suppressClick) return;
  setManual(nextInCycle(effective()), true);
  updateStatus();
}
void onBlockTap(lv_event_t *e) {
  if (suppressClick) return;
  if (!visitorLock) { onCycle(e); return; }
  lockHintUntil = millis() + LOCK_HINT_MS;      // a tap (visitor, bump) never changes the status
  updateStatus();
}
void onBlockHold(lv_event_t *e) {
  longFired = true;                              // this press is used: no Bluetooth setup at 3 s
  pickerUntil = millis() + PICKER_TIMEOUT_MS;
  lockHintUntil = 0;
  lv_obj_remove_flag(sPicker, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(sPicker);
  updateStatus();
}
void onPick(lv_event_t *e) {
  int v = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
  lv_obj_add_flag(sPicker, LV_OBJ_FLAG_HIDDEN); pickerUntil = 0;
  if (v >= 0 && v <= OOO) setManual((St)v, true);
  updateStatus();
}
St parseStatus(const char *s, bool &ok);
// {"sim":"tap"|"hold"|"pick_busy"|"pick_away"|"pick_available"|"cancel"|"undo"|"knock"}  (bench testing over USB)
void simCommand(const char *c) {
  if (!strcmp(c, "tap")) onBlockTap(nullptr);
  else if (!strcmp(c, "hold")) onBlockHold(nullptr);
  else if (!strncmp(c, "pick_", 5) || !strcmp(c, "cancel")) {
    lv_obj_add_flag(sPicker, LV_OBJ_FLAG_HIDDEN); pickerUntil = 0;
    bool ok = false; St s = AVAIL; if (c[0] == 'p') s = parseStatus(c + 5, ok);
    if (ok) setManual(s, true);
  }
  else if (!strcmp(c, "undo") && millis() < undoUntil) onUndo(nullptr);
  else if (!strcmp(c, "knock")) { onKnockOpen(nullptr); onKnockSend(nullptr); }
  updateStatus();
  char buf[200];
  snprintf(buf, sizeof buf, "{\"sim\":\"%.16s\",\"status\":\"%s\",\"manual\":%s,\"picker\":%s,\"hint\":%s,\"undo\":%s,\"knock_btn\":%s,\"lock\":%s}",
           c, ST_KEY[effective()], manual ? "true" : "false", lv_obj_has_flag(sPicker, LV_OBJ_FLAG_HIDDEN) ? "false" : "true",
           lv_obj_has_flag(sLockHint, LV_OBJ_FLAG_HIDDEN) ? "false" : "true", millis() < undoUntil ? "true" : "false",
           lv_obj_has_flag(sKnock, LV_OBJ_FLAG_HIDDEN) ? "false" : "true", visitorLock ? "true" : "false");
  emit(buf);
}
void setVisitorLock(bool on) {
  visitorLock = on; prefs.putBool("lock", on); updateMenu();
  emit(on ? "{\"event\":\"lock\",\"on\":true}" : "{\"event\":\"lock\",\"on\":false}");
}
void setShowTitles(bool on) {
  showTitles = on; prefs.putBool("titles", on); updateMenu();
  emit(on ? "{\"event\":\"titles\",\"on\":true}" : "{\"event\":\"titles\",\"on\":false}");
}
void onUndo(lv_event_t *e) {
  manualStatus = undoPrev; undoUntil = 0;
  if (undoPrev == calStatus) manual = false;
  emit("{\"event\":\"undo\"}");
  updateStatus();
}
void onKnockOpen(lv_event_t *e) { knockScreen = true; knockSent = millis() - knockSentAt < KNOCK_COOLDOWN_MS && knockSentAt && relayKnockState != KN_FAILED; }   // a failed knock can be tried again at once
void onKnockSend(lv_event_t *e) {
  knockSent = true; knockSentAt = millis();
  char buf[64]; snprintf(buf, sizeof buf, "{\"event\":\"knock\",\"at\":%ld}", (long)nowT());
  emit(buf); relayKnock((long)nowT()); ledFlash(); updateKnock();
}
void onKnockClose(lv_event_t *e) { knockScreen = false; }
void onFocusToggle(lv_event_t *e) {
  if (focusPaused) { focusEnd = nowT() + focusLeftPaused; focusPaused = false; }
  else { focusLeftPaused = focusLeft(); focusPaused = true; }
  emit(focusPaused ? "{\"event\":\"focus\",\"state\":\"paused\"}" : "{\"event\":\"focus\",\"state\":\"running\"}");
  updateFocus();
}
void onFocusEnd(lv_event_t *e) { focusOn = false; focusHidden = false; forcedView = -1; emit("{\"event\":\"focus\",\"state\":\"ended\"}"); }
void onNoteDismiss(lv_event_t *e) {
  int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_target(e));
  if (i < 0 || i >= nNotes) return;
  for (int k = i; k < nNotes - 1; k++) notes[k] = notes[k + 1];
  nNotes--; updateNotify();
}
void onSetupCancel(lv_event_t *e);
void enterSetup();

void goHome() {
  if (curView == V_NOTIFY) nNotes = 0;                       // Back = mark all read
  if (curView == V_FOCUS) focusHidden = true;                // focus keeps running; shown on the home card
  if (curView == V_COUNT && nextMtg.valid) countHiddenFor = nextMtg.start;
  if (curView == V_KNOCK) knockScreen = false;
  forcedView = -1;
  showView(V_STATUS);
}
void onBack(lv_event_t *e) { goHome(); }
void onMenuOpen(lv_event_t *e) { forcedView = V_MENU; forcedUntil = millis() + 120000; }
void openForced(int v) { forcedView = v; forcedUntil = millis() + 120000; }
void onMenuTile(lv_event_t *e) {
  int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_target(e));
  time_t n = nowT();
  forcedView = -1;
  switch (i) {
    case 0: focusOn = true; focusPaused = false; focusHidden = false; focusTotal = 1500; focusEnd = n + focusTotal;
            focusSession = 1; focusSessions = 4; emit("{\"event\":\"focus\",\"state\":\"running\",\"minutes\":25}"); break;
    case 1:
      if (demo && nNotes == 0) {
        nNotes = 3;
        strcpy(notes[0].src, "Slack"); strcpy(notes[0].from, "#hardware"); strcpy(notes[0].text, "Priya: are the wing prints done?");
        strcpy(notes[1].src, "CI");    strcpy(notes[1].from, "zirwos-relay"); strcpy(notes[1].text, "Build #212 failed on main");
        strcpy(notes[2].src, "Teams"); strcpy(notes[2].from, "Jordan"); strcpy(notes[2].text, "2 missed messages");
      }
      openForced(V_NOTIFY); break;
    case 2:
      if (demo) { nextMtg.valid = true; strcpy(nextMtg.title, "Standup"); strcpy(nextMtg.via, "Teams"); nextMtg.start = n + 108; nextMtg.end = nextMtg.start + 900; }
      countHiddenFor = 0;
      if (nextMtg.valid) openForced(V_COUNT);
      break;
    case 3: knockScreen = true; knockSent = false; break;
    case 4: openForced(V_IDLE); break;
    case 5: openForced(V_SAVER); break;
    case 6: openForced(V_SOURCES); break;
    case 7: enterSetup(); break;
    case 8: wifiOpen(); break;
    case 9: setVisitorLock(!visitorLock); openForced(V_MENU); break;
    case 10: setShowTitles(!showTitles); openForced(V_MENU); break;
    case 11: secretsOpen(); break;
    case 12: settingsOpen(); break;
    case 13: lightShowsOpen(); break;
  }
}

// =====================================================================
// Bluetooth setup (only advertised while setup mode is open)
// =====================================================================
#define BLE_SVC "6b6f0001-7a69-7277-6f73-696e64696361"
#define BLE_RX  "6b6f0002-7a69-7277-6f73-696e64696361"
#define BLE_TX  "6b6f0003-7a69-7277-6f73-696e64696361"
BLEServer *bleServer = nullptr; BLECharacteristic *bleTx = nullptr;
bool bleReady = false, bleConnected = false, bleAuthed = false;
String bleBuf;
uint32_t perfMax = 0, perfSum = 0, perfN = 0;
void handleLine(const char *line, bool fromBle);

class SrvCb : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { bleConnected = true; bleAuthed = false; }
  void onDisconnect(BLEServer *s) override { bleConnected = false; bleAuthed = false; if (setupOn) s->getAdvertising()->start(); }
};
class RxCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String v = c->getValue().c_str();
    bleBuf += v;
    int nl;
    while ((nl = bleBuf.indexOf('\n')) >= 0) { String line = bleBuf.substring(0, nl); bleBuf.remove(0, nl + 1); handleLine(line.c_str(), true); }
    if (bleBuf.length() > 1024) bleBuf = "";
  }
};
#define BLE_NEEDS_RAM 80000
bool bleStart() {
  if (!bleReady) {
    // Bluetooth takes about 70 KB of internal RAM. Short of it, BLEDevice::init() waits forever for a
    // host task that never started and the watchdog reboots the board, so don't begin without room.
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < BLE_NEEDS_RAM) return false;
    BLEDevice::init(devName);
    bleServer = BLEDevice::createServer();
    bleServer->setCallbacks(new SrvCb());
    BLEService *svc = bleServer->createService(BLE_SVC);
    BLECharacteristic *rx = svc->createCharacteristic(BLE_RX, BLECharacteristic::PROPERTY_WRITE);
    rx->setCallbacks(new RxCb());
    bleTx = svc->createCharacteristic(BLE_TX, BLECharacteristic::PROPERTY_NOTIFY);
    bleTx->addDescriptor(new BLE2902());
    svc->start();
    bleServer->getAdvertising()->addServiceUUID(BLE_SVC);
    bleReady = true;
  }
  bleServer->getAdvertising()->start();
  return true;
}
// Give the memory back. Not from a Bluetooth callback (it would stop its own task), so loop() calls this.
void bleStop() {
  if (!bleReady) return;
  bleReady = false; bleAuthed = false; bleTx = nullptr; bleServer = nullptr;
  BLEDevice::deinit(false);
}

void enterSetup() {
  setupOn = true; setupStart = millis();
  snprintf(pairCode, sizeof pairCode, "%06lu", (unsigned long)(esp_random() % 1000000));
  if (!bleStart()) { setupOn = false; emit("{\"event\":\"setup\",\"state\":\"no memory\"}"); return; }
  emit("{\"event\":\"setup\",\"state\":\"open\"}");
}
void leaveSetup() { setupOn = false; emit("{\"event\":\"setup\",\"state\":\"closed\"}"); }
void onSetupCancel(lv_event_t *e) { leaveSetup(); }

void emit(const char *json) {
  Serial.println(json);
  if (bleConnected && bleAuthed && bleTx) { String s = String(json) + "\n"; bleTx->setValue(s.c_str()); bleTx->notify(); }
}

// =====================================================================
// Demo data and carousel (until a real source connects)
// =====================================================================
void loadDemo() {
  time_t n = nowT();
  calStatus = AVAIL; strcpy(srcLabel, "Demo");
  nextMtg.valid = true; strcpy(nextMtg.title, "Standup"); strcpy(nextMtg.via, "Teams");
  nextMtg.start = n + 50 * 60; nextMtg.end = nextMtg.start + 15 * 60;
  curMtg.valid = false;
  nAgenda = 0; agendaFromRelay = false;
  wxValid = true; wxT = 41; wxHi = 46; wxLo = 33; strcpy(wxDesc, "Cloudy");
  focusOn = false; nNotes = 0;
}
const int DEMO_ORDER[] = {V_STATUS, V_COUNT, V_FOCUS, V_IDLE, V_NOTIFY, V_KNOCK, V_SAVER, V_SOURCES};
int demoIdx = 0;
void demoNext() {
  loadDemo();
  demoIdx = (demoIdx + 1) % (sizeof(DEMO_ORDER) / sizeof(int));
  int v = DEMO_ORDER[demoIdx];
  time_t n = nowT();
  if (v == V_COUNT) { nextMtg.start = n + 108; nextMtg.end = nextMtg.start + 15 * 60; }
  if (v == V_FOCUS) { focusOn = true; focusPaused = false; focusTotal = 1500; focusEnd = n + 18 * 60 + 42; focusSession = 2; focusSessions = 4; }
  if (v == V_NOTIFY) {
    nNotes = 3;
    strcpy(notes[0].src, "Slack"); strcpy(notes[0].from, "#hardware"); strcpy(notes[0].text, "Priya: are the wing prints done?");
    strcpy(notes[1].src, "CI");    strcpy(notes[1].from, "zirwos-relay"); strcpy(notes[1].text, "Build #212 failed on main");
    strcpy(notes[2].src, "Teams"); strcpy(notes[2].from, "Jordan"); strcpy(notes[2].text, "2 missed messages");
  }
  if (v == V_KNOCK) { calStatus = ST_BUSY; curMtg = {true, "Design review", "Teams", n - 14 * 60, n + 16 * 60}; knockScreen = true; knockSent = false; }
  if (v == V_STATUS) { manual = false; }
  forcedView = (v == V_KNOCK || v == V_NOTIFY || v == V_FOCUS) ? -1 : v;
  forcedUntil = millis() + 30000;
  if (v != V_KNOCK) knockScreen = false;
}

// =====================================================================
// Commands (one JSON object per line). See PROTOCOL.md.
// =====================================================================
void noteSource(const char *src) {
  if (!src || !*src) return;
  for (int i = 0; i < NSRC; i++) if (!strncasecmp(sources[i].name, src, strlen(src) < 4 ? strlen(src) : 4)) { sources[i].lastMs = millis(); sources[i].enabled = true; }
}
bool parseMeeting(JsonVariant v, Meeting &m) {
  if (v.isNull() || !v.is<JsonObject>()) { m.valid = false; return true; }
  m.valid = true;
  strlcpy(m.title, v["title"] | "Meeting", sizeof m.title);
  strlcpy(m.via, v["via"] | "Calendar", sizeof m.via);
  m.start = v["start"] | 0L; m.end = v["end"] | 0L;
  strlcpy(m.with, v["with"] | "", sizeof m.with);
  return true;
}
St parseStatus(const char *s, bool &ok) {
  ok = true;
  if (!strcasecmp(s, "busy")) return ST_BUSY;
  if (!strcasecmp(s, "away")) return AWAY;
  if (!strcasecmp(s, "available")) return AVAIL;
  if (!strcasecmp(s, "ooo") || !strcasecmp(s, "out_of_office")) return OOO;
  ok = false; return AVAIL;
}

void handleLine(const char *line, bool fromBle) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) { if (!fromBle) Serial.println("{\"error\":\"bad json\"}"); return; }
  if (fromBle && !bleAuthed) {
    if (doc["code"].is<const char *>() && !strcmp(doc["code"], pairCode)) { bleAuthed = true; emit("{\"event\":\"paired\"}"); }
    return;
  }
  relayCommand(doc);   // relay_client.ino
  const char *src = doc["src"] | "";
  if (doc["status"].is<const char *>()) {
    bool ok; St s = parseStatus(doc["status"], ok);
    if (ok) {
      if (doc["by"] == "manual") setManual(s, false);
      else {
        // A status pushed on purpose (web app, script) beats a pick made on the device: otherwise a tap
        // on the Indicate keeps holding and the relay's change seems ignored.
        bool pushed = *src && strcmp(src, "Teams") && strcmp(src, "Outlook") && strcmp(src, "Slack") && strcmp(src, "Hours") && strcmp(src, "Demo");
        if (pushed && manual && (s != calStatus || strcmp(src, srcLabel))) { manual = false; manualUntil = 0; }
        strlcpy(backDate, doc["back"] | "", sizeof backDate); backAt = doc["back_at"] | 0L;   // out-of-office end (relay)
        calStatus = s; if (*src) strlcpy(srcLabel, src, sizeof srcLabel);
        strlcpy(curAct, doc["act"] | "", sizeof curAct);   // absent = no activity (relay always sends the full state)
        actSince = doc["act_since"] | 0L;
      }
      if (doc["note"].is<const char *>() && ((const char *)doc["note"])[0]) strlcpy(s == OOO ? oooBack : awayNote, doc["note"], sizeof awayNote);
      demo = false;
    }
  }
  if (doc["meeting"].is<JsonVariant>() && doc.containsKey("meeting")) { parseMeeting(doc["meeting"], curMtg); demo = false; }
  if (doc.containsKey("next")) { parseMeeting(doc["next"], nextMtg); demo = false; }
  if (doc["agenda"].is<JsonArray>() && agenda) {   // relay: the day's events (the Agenda screen shows today's)
    nAgenda = 0;
    for (JsonObject o : doc["agenda"].as<JsonArray>()) {
      if (nAgenda >= 30) break;
      AgendaEv &a = agenda[nAgenda++];
      strlcpy(a.title, o["title"] | "Meeting", sizeof a.title); strlcpy(a.via, o["via"] | "", sizeof a.via);
      a.start = o["start"] | 0L; a.end = o["end"] | 0L;
    }
    agendaFromRelay = true;
  }
  if (doc.containsKey("focus")) {
    JsonVariant f = doc["focus"];
    if (f.is<JsonObject>()) {
      focusTotal = (f["minutes"] | 25) * 60; focusEnd = nowT() + focusTotal; focusOn = true; focusPaused = false; focusHidden = false;
      focusSession = f["session"] | 1; focusSessions = constrain((int)(f["of"] | 4), 1, 4);
    } else focusOn = false;
  }
  if (doc["notify"].is<JsonObject>()) {
    JsonObject o = doc["notify"];
    if (nNotes == 3) { notes[2] = notes[1]; notes[1] = notes[0]; nNotes = 2; }
    else for (int k = nNotes; k > 0; k--) notes[k] = notes[k - 1];
    strlcpy(notes[0].src, o["src"] | "App", sizeof notes[0].src);
    strlcpy(notes[0].from, o["from"] | "", sizeof notes[0].from);
    strlcpy(notes[0].text, o["text"] | "", sizeof notes[0].text);
    nNotes++; ledFlash(); noteSource(notes[0].src); if (forcedView == V_MENU) forcedView = -1;
  }
  if (doc["weather"].is<JsonObject>()) {
    JsonObject w = doc["weather"];
    wxValid = true; wxT = w["t"] | 0; wxHi = w["hi"] | 0; wxLo = w["lo"] | 0; strlcpy(wxDesc, w["d"] | "", sizeof wxDesc);
  }
  if (doc["time"].is<long>()) { struct timeval tv = {(time_t)doc["time"].as<long>(), 0}; settimeofday(&tv, nullptr); timeValid = true; }
  if (doc["tz"].is<const char *>()) { strlcpy(tzStr, doc["tz"], sizeof tzStr); setenv("TZ", tzStr, 1); tzset(); prefs.putString("tz", tzStr); }
  if (doc["lock"].is<bool>()) setVisitorLock(doc["lock"].as<bool>());
  if (doc["titles"].is<bool>()) setShowTitles(doc["titles"].as<bool>());
  if (doc["sim"].is<const char *>()) simCommand(doc["sim"]);   // bench test: same handlers a touch calls
  secretsCommand(doc);   // secrets_screen.ino: {"get":"secrets"}
  wifiUiCommand(doc);                                          // wifi_screen.ino: {"wifi_ui":...}
  if (doc["owner"].is<const char *>()) { strlcpy(owner, doc["owner"], sizeof owner); prefs.putString("owner", owner); }
  wmCommand(doc);        // wifi_multi.ino: {"wifi":...} adds a network, {"wifi_forget":...}, {"get":"wifi_list"}
  settingsCommand(doc);  // settings_screen.ino: brightness, colors, hours, {"get":"settings"}
  fxCommand(doc);        // effects.ino: {"fx":"all"}
  if (doc["settings"].is<JsonObject>()) {   // relay web app: device settings, applied once per version
    uint32_t sv = doc["settings"]["v"] | 0u;
    if (sv && sv != prefs.getUInt("rs_v", 0)) {
      prefs.putUInt("rs_v", sv);
      JsonDocument tmp; tmp.set(doc["settings"]);
      settingsCommand(tmp);   // brightness, colors, saver, hours: the same fields as over USB
      if (tmp["lock"].is<bool>()) setVisitorLock(tmp["lock"].as<bool>());
      if (tmp["titles"].is<bool>()) setShowTitles(tmp["titles"].as<bool>());
      emit("{\"event\":\"settings\",\"from\":\"relay\"}");
    }
  }
  if (doc["setup"] == "close" && setupOn) leaveSetup();
  if (doc["demo"].is<bool>()) { demo = doc["demo"]; if (demo) loadDemo(); }
  if (doc["show"].is<const char *>()) {
    const char *names[V_NUM] = {"boot","status","countdown","focus","idle","notify","knock","setup","screensaver","sources","menu","wifi","secrets","settings","agenda"};
    for (int i = 0; i < V_NUM; i++) if (!strcmp(doc["show"], names[i])) {
      if (i == V_BOOT) playBoot(); else if (i == V_SETUP) enterSetup(); else if (i == V_WIFI) wifiOpen(); else if (i == V_SECRETS) secretsOpen(); else if (i == V_SETTINGS) settingsOpen(); else if (i == V_AGENDA) openAgenda(); else { forcedView = i; forcedUntil = millis() + 60000; }
    }
  }
  if (doc["get"] == "agenda" && agenda) {   // bench test: what the Agenda screen will list (counts only)
    int n = agendaDays(agendaEv, agendaDay, 30);
    char buf[120]; snprintf(buf, sizeof buf, "{\"agenda\":{\"relay\":%s,\"received\":%d,\"today\":%d}}", agendaFromRelay ? "true" : "false", nAgenda, n);
    emit(buf);
  }
  if (doc["get"] == "perf") {
    char buf[128];
    snprintf(buf, sizeof buf, "{\"perf\":{\"avg_us\":%lu,\"max_us\":%lu,\"loops\":%lu}}",
             (unsigned long)(perfN ? perfSum / perfN : 0), (unsigned long)perfMax, (unsigned long)perfN);
    emit(buf); perfMax = perfSum = perfN = 0;
  }
  if (doc["get"] == "state") {
    char buf[400];
    snprintf(buf, sizeof buf, "{\"status\":\"%s\",\"manual\":%s,\"src\":\"%s\",\"view\":%d,\"wifi\":%s,\"fw\":\"" FW_VERSION "\",\"demo\":%s,\"lock\":%s,\"titles\":%s,\"act\":\"%s\",\"bright\":%d,\"office\":%d,\"clock\":%s}",
             ST_KEY[effective()], manual ? "true" : "false", srcLabel, curView, WiFi.status() == WL_CONNECTED ? "true" : "false", demo ? "true" : "false", visitorLock ? "true" : "false",
             showTitles ? "true" : "false", curAct, ledPct, officeState(), timeValid ? "true" : "false");
    emit(buf);
  }
  if (doc["get"] == "card") {   // what the Busy/Away screen says right now (bench test without a camera)
    updateStatus();
    JsonDocument o; JsonObject c = o["card"].to<JsonObject>();
    c["word"] = lv_label_get_text(sWord); c["line"] = lv_label_get_text(sSub);
    c["label"] = lv_label_get_text(sDl); c["value"] = lv_label_get_text(sDv);
    c["bar"] = !lv_obj_has_flag(sBarTrack, LV_OBJ_FLAG_HIDDEN);
    lv_obj_update_layout(sSub);
    lv_point_t sz; lv_text_get_size(&sz, lv_label_get_text(sSub), &lv_font_montserrat_16, 0, 0, 196, LV_TEXT_FLAG_NONE);
    c["line_lines"] = (sz.y + 2) / lv_font_get_line_height(&lv_font_montserrat_16);
    String s; serializeJson(o, s); emit(s.c_str());
  }
  if (doc["get"] == "ui") {   // geometry check without a camera: pill text placement
    char buf[200];
    snprintf(buf, sizeof buf, "{\"ui\":{\"pill_w\":110,\"pill_h\":22,\"text_x\":%d,\"text_y\":%d,\"ink_w\":%d,\"trail\":%d,\"lsb\":%d,\"rsb\":%d,\"ink_left\":%d,\"ink_right\":%d,\"saver_plays\":%lu,\"ms\":%lu}}",
             pillTextX, pillTextY, pillInkW, pillTrail, pillLsb, pillRsb, pillTextX + pillLsb, 110 - (pillTextX + pillInkW - pillRsb),
             (unsigned long)saverPlays, (unsigned long)millis());
    emit(buf);
  }
  noteSource(src);
  if (curView >= 0) refreshView(curView);
}

// =====================================================================
// Lamps
// =====================================================================
uint32_t scaleRGB(uint32_t c, float k) {
  return ((uint32_t)(((c >> 16) & 255) * k) << 16) | ((uint32_t)(((c >> 8) & 255) * k) << 8) | (uint32_t)((c & 255) * k);
}
void updateLeds() {
  static uint32_t last = 0; if (millis() - last < 20) return; last = millis();
  float breathe = 0.5f - 0.5f * cosf(millis() / 1000.0f * PI);   // 2 s cycle
  strip.clear();
  strip.setBrightness((uint8_t)max(1, LED_CAP * (safeMode ? min(ledPct, 25) : ledPct) / 100));   // Settings > Lamp brightness
  int prev = settingsPreviewLamp();
  if (setupOn || otaState != OTA_IDLE) {
    for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, scaleRGB(0x1c82ff, 0.15f + 0.85f * breathe));
  } else if (prev >= 0) {             // Settings > Lamp colours: the lamp being tuned, live
    for (int i = 0; i < LEDS_PER_LAMP; i++) strip.setPixelColor(prev * LEDS_PER_LAMP + i, lampColor[prev]);
  } else if (settingsPreviewAll()) {  // dragging the brightness slider: all three lamps
    for (int l = 0; l < 3; l++) for (int i = 0; i < LEDS_PER_LAMP; i++) strip.setPixelColor(l * LEDS_PER_LAMP + i, lampColor[l]);
  } else if (fxFrame()) {             // effects.ino: holiday show, or one asked for by hand
  } else if (officeNowCached() == 0) {   // after office hours: lamps off
  } else {
    St s = effective(); uint32_t c = LOOK[s].lamp;
    if (millis() < ledFlashUntil) c = 0xffffff;
    if (s == OOO) {   // out of office: a purple-pink glow sweeps lamp 1 -> 2 -> 3 and back, each lamp fading in and out
      float ph = fmodf(millis() / OOO_SWEEP_MS, 1.0f);   // one full there-and-back sweep                       // 4 s round trip
      float pos = ph < 0.5f ? ph * 4.0f : (1.0f - ph) * 4.0f;           // 0 -> 2 -> 0
      for (int l = 0; l < 3; l++) {
        float k = max(0.0f, 1.0f - fabsf(pos - l)); k = k * k * (3.0f - 2.0f * k);   // smooth fade
        uint32_t lc = millis() < ledFlashUntil ? 0xffffff : LOOK[OOO].lamp;   // all three glow purple-pink
        for (int i = 0; i < LEDS_PER_LAMP; i++) strip.setPixelColor(l * LEDS_PER_LAMP + i, scaleRGB(lc, k));
      }
    }
    else {
      int lamp = s == ST_BUSY ? 0 : s == AWAY ? 1 : 2;
      // In a meeting or call the red lamp breathes slowly; plain Busy (and focus time) stays solid.
      const char *ph = s == ST_BUSY && millis() >= ledFlashUntil ? busyPhrase(nowT()) : nullptr;
      if (ph && strcmp(ph, "focusing")) {
        float k = 0.5f - 0.5f * cosf((millis() % MEETING_BREATH_MS) * 2.0f * PI / MEETING_BREATH_MS);
        c = scaleRGB(c, 0.2f + 0.8f * k);   // never fully off
      }
      for (int i = 0; i < LEDS_PER_LAMP; i++) strip.setPixelColor(lamp * LEDS_PER_LAMP + i, c);
    }
    time_t n = nowT();
    if (s != ST_BUSY && nextMtg.valid && nextMtg.start > n && nextMtg.start - n <= PRE_PULSE_SECONDS)
      for (int i = 0; i < LEDS_PER_LAMP; i++) strip.setPixelColor(i, scaleRGB(lampColor[0], 0.1f + 0.9f * breathe));
  }
  strip.show();
}

// Backlight PWM (core 2.x and 3.x)
void setBacklight(uint8_t v) {
  static int last = -1; if (v == last) return; last = v;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LCD_BL, v);
#else
  ledcWrite(0, v);
#endif
}

// =====================================================================
// Setup / loop
// =====================================================================
void setup() {
  Serial.begin(115200);
  delay(200);
  strip.begin(); strip.setBrightness(LED_CAP); strip.clear(); strip.show();

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LCD_BL, 5000, 8);
#else
  ledcSetup(0, 5000, 8); ledcAttachPin(LCD_BL, 0);
#endif
  setBacklight(BL_FULL);
  gfx->begin(80000000);
  gfx->fillScreen(0x0000);

  pinMode(TP_RST, OUTPUT); digitalWrite(TP_RST, LOW); delay(10); digitalWrite(TP_RST, HIGH); delay(60);
  Wire.begin(TP_SDA, TP_SCL, 400000);
  for (uint8_t a = 1; a < 127 && !touchAddr; a++) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) touchAddr = a; }

  prefs.begin("zi", false);
  sysBegin();   // system_health.ino: why we restarted, safe mode, TLS memory in PSRAM
  otaBegin();   // ota.ino
  fxBegin();    // effects.ino
  strlcpy(tzStr, prefs.getString("tz", DEFAULT_TZ).c_str(), sizeof tzStr);
  strlcpy(owner, prefs.getString("owner", DEFAULT_OWNER).c_str(), sizeof owner);
  strlcpy(oooLabel, prefs.getString("ooo_l", OOO_LABEL_DEFAULT).c_str(), sizeof oooLabel);
  strlcpy(oooText, prefs.getString("ooo_t", OOO_TEXT_DEFAULT).c_str(), sizeof oooText);
  visitorLock = prefs.getBool("lock", true);
  showTitles = prefs.getBool("titles", true);
  settingsBegin();   // settings_screen.ino: brightness, lamp colours, office hours
  setenv("TZ", tzStr, 1); tzset();
  setClockFromBuild();
  uint64_t mac = ESP.getEfuseMac();   // WiFi.macAddress() reads zeros before Wi-Fi starts
  snprintf(devName, sizeof devName, "Indicate-%02X%02X", (unsigned)((mac >> 32) & 0xFF), (unsigned)((mac >> 40) & 0xFF));
  wmBegin();   // wifi_multi.ino: saved networks; wmLoop() joins the strongest and starts NTP

  relayBegin();   // relay_client.ino

  lv_init();
  lv_tick_set_cb(tickCb);
  lv_display_t *disp = lv_display_create(SCREEN_W, SCREEN_H);
  size_t bufBytes = SCREEN_W * 20 * sizeof(uint16_t);   // one 20-line buffer: Bluetooth needs the internal RAM
  void *b1 = heap_caps_malloc(bufBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  lv_display_set_buffers(disp, b1, nullptr, bufBytes,   // the flush waits, so a second buffer adds nothing
                          LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flushCb);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchRead);
  lv_timer_set_period(lv_indev_get_read_timer(indev), 10);
  lv_indev_set_long_press_time(indev, BLOCK_HOLD_MS);   // colour-block hold opens the status picker

  buildBoot(); buildStatus(); buildCountdown(); buildFocus(); buildIdle();
  buildNotify(); buildKnock(); buildSetup(); buildSaver(); buildSources(); buildMenu(); buildWifi(); buildSecrets(); buildSettings(); buildAgenda(); agendaAlloc();

  loadDemo();
  lastTouchMs = millis();
  showView(V_BOOT);
  playBoot();
  Serial.printf("{\"event\":\"boot\",\"fw\":\"%s\",\"name\":\"%s\",\"touch\":\"0x%02X\"}\n", FW_VERSION, devName, touchAddr);
  sysReady();
}

SET_LOOP_TASK_STACK_SIZE(12 * 1024);   // room for the deeper screens now that TLS buffers live in PSRAM

String serialBuf;
uint32_t lastRefresh = 0;
void loop() {
  uint32_t t0 = micros();
  lv_timer_handler();
  uint32_t dt = micros() - t0; perfSum += dt; perfN++; if (dt > perfMax) perfMax = dt;

  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { if (serialBuf.length()) { handleLine(serialBuf.c_str(), false); serialBuf = ""; } }
    else if (serialBuf.length() < 1024) serialBuf += c;
  }

  relayLoop();   // relay_client.ino
  wifiUiLoop();  // wifi_screen.ino
  secretsLoop(); // secrets_screen.ino
  wmLoop();      // wifi_multi.ino
  settingsLoop(); // settings_screen.ino
  otaLoop();     // ota.ino
  sysLoop();     // system_health.ino
  if (setupOn && millis() - setupStart > SETUP_TIMEOUT_MS) leaveSetup();
  if (bleReady && !setupOn && !bleConnected) bleStop();   // setup closed: free Bluetooth's memory
  if (knockScreen && knockSent && millis() - knockSentAt > 8000 && millis() - knockResultMs > 6000 && relayKnockState != KN_SENDING) { knockScreen = false; }
  { static int lastKn = KN_NONE;                                // delivery result: refresh the knock screen
    if (relayKnockState != lastKn) { lastKn = relayKnockState; knockResultMs = millis(); if (knockScreen && knockSent) updateKnock(); } }
  if (knockScreen && !knockSent && millis() - lastTouchMs > 20000) knockScreen = false;
  if (focusOn && !focusPaused && nowT() >= focusEnd) { focusOn = false; emit("{\"event\":\"focus\",\"state\":\"done\"}"); ledFlash(); }
  // timeValid: set by NTP (wifi_multi.ino), the relay or {"time":...}

  int v = chooseView();
  if (v != curView) showView(v);
  if (millis() - lastRefresh > 1000) { lastRefresh = millis(); refreshView(curView); }

  blDimmed = millis() - lastTouchMs > DIM_AFTER_MS && curView != V_BOOT && !setupOn && officeNowCached() != 1;
  setBacklight(blDimmed ? BL_DIM : safeMode ? 120 : BL_FULL);
  updateLeds();
  delay(1);
}

