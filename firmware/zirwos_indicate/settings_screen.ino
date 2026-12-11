// =====================================================================
// settings_screen.ino  -  Settings (1.4.0): lamp brightness, office hours, lamp colours
//
// Hooks in the main sketch:
//   setup():       settingsBegin();  after prefs.begin(...)      buildSettings();  with the other screens
//   loop():        settingsLoop();
//   chooseView():  if (settingsActive()) return V_SETTINGS;   and  inOfficeHours()  for the screensaver
//   refreshView:   case V_SETTINGS: settingsUpdate();
//   handleLine():  settingsCommand(doc);
//   updateLeds():  ledPct, settingsPreviewLamp(), settingsPreviewAll()
//   Menu tile "Settings", {"show":"settings"}  ->  settingsOpen();
//
// Saved in prefs "zi": "led_pct", "c_red", "c_amb", "c_grn", "h_on", "h_days", "h_st", "h_en".
// Widgets exist only while the screen is open (RAM goes back to TLS when it closes).
// =====================================================================

enum SPage { SP_HOME, SP_HOURS, SP_COLOR, SP_SHOWS };
#define SP_CLOSE 100
#define SP_IDLE_CLOSE_MS 180000UL

int ledPct = LED_PCT_DEFAULT;
uint32_t lampColor[3] = {LAMP_RED_DEFAULT, LAMP_AMBER_DEFAULT, LAMP_GREEN_DEFAULT};
const uint32_t LAMP_DEFAULT[3] = {LAMP_RED_DEFAULT, LAMP_AMBER_DEFAULT, LAMP_GREEN_DEFAULT};
const char *LAMP_NAME[3] = {"Red", "Amber", "Green"};
const char *LAMP_KEY[3] = {"c_red", "c_amb", "c_grn"};
bool saverRotate = true;   // screensaver cycles logo, clock, weather when offline or after hours
bool hoursOn = HOURS_ON_DEFAULT;
uint8_t hoursDays = HOURS_DAYS_DEFAULT;
int hoursStart = HOURS_START_DEFAULT, hoursEnd = HOURS_END_DEFAULT;

static bool stOn = false;
static int stPage = -1, stPending = -1, stLamp = 0;
static lv_obj_t *stBody = nullptr;
static lv_obj_t *stPctLbl = nullptr, *stHex = nullptr, *stSwatch = nullptr, *stDefTag = nullptr, *stRgbLbl[3] = {0};
static lv_obj_t *stRgb[3] = {0}, *stStartLbl = nullptr, *stEndLbl = nullptr, *stNowLbl = nullptr, *stNowDot = nullptr;
static uint32_t stBrightTouchMs = 0;
static bool stHoursDirty = false; static uint32_t stHoursDirtyMs = 0;

bool settingsActive() { return stOn; }
int settingsPreviewLamp() { return (stOn && stPage == SP_COLOR) ? stLamp : -1; }
bool settingsPreviewAll() { return stOn && stBrightTouchMs && millis() - stBrightTouchMs < 2500; }

// ---------------------------------------------------------------- model
static void applyLampColors() {
  LOOK[ST_BUSY].lamp = lampColor[0]; LOOK[AWAY].lamp = lampColor[1]; LOOK[AVAIL].lamp = lampColor[2];
}
static void saveHours() {
  prefs.putBool("h_on", hoursOn); prefs.putUChar("h_days", hoursDays);
  prefs.putUShort("h_st", hoursStart); prefs.putUShort("h_en", hoursEnd);
  stHoursDirty = false;
}
static void markHoursDirty() { stHoursDirty = true; stHoursDirtyMs = millis(); }
void setLedPct(int p, bool save) {
  ledPct = constrain(p, LED_PCT_MIN, 100);
  if (save) prefs.putUChar("led_pct", ledPct);
}
void setLampColor(int i, uint32_t c, bool save) {
  if (i < 0 || i > 2) return;
  lampColor[i] = c & 0xffffff; applyLampColors();
  if (save) prefs.putUInt(LAMP_KEY[i], lampColor[i]);
}
// Turn the picture 180 degrees. The panel is rotated by the display driver; the touch is flipped in touchRead().
void setScreenFlip(bool on) {
  if (on == screenFlip) return;
  screenFlip = on; prefs.putBool("flip", on);
  gfx->setRotation(on ? 2 : 0);
  lv_obj_invalidate(lv_screen_active()); lv_obj_invalidate(lv_layer_top());
}

void settingsBegin() {
  screenFlip = prefs.getBool("flip", false);
  if (screenFlip) gfx->setRotation(2);
  ledPct = constrain((int)prefs.getUChar("led_pct", LED_PCT_DEFAULT), LED_PCT_MIN, 100);
  for (int i = 0; i < 3; i++) lampColor[i] = prefs.getUInt(LAMP_KEY[i], LAMP_DEFAULT[i]) & 0xffffff;
  applyLampColors();
  saverRotate = prefs.getBool("sv_rot", true);
  hoursOn = prefs.getBool("h_on", HOURS_ON_DEFAULT);
  hoursDays = prefs.getUChar("h_days", HOURS_DAYS_DEFAULT) & 0x7f;
  hoursStart = constrain((int)prefs.getUShort("h_st", HOURS_START_DEFAULT), 0, 1439);
  hoursEnd = constrain((int)prefs.getUShort("h_en", HOURS_END_DEFAULT), 0, 1439);
}

// Inside office hours the status screen stays on (no screensaver, idle clock or backlight dim).
// Needs a real clock (NTP, relay or {"time":...}); until then the Indicate behaves as outside hours.
bool inOfficeHours() {
  if (!hoursOn || !timeValid || hoursStart == hoursEnd) return false;
  time_t n = nowT(); struct tm tm; localtime_r(&n, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min, d = tm.tm_wday, pd = (d + 6) % 7;
  if (hoursStart < hoursEnd) return ((hoursDays >> d) & 1) && m >= hoursStart && m < hoursEnd;
  return (((hoursDays >> d) & 1) && m >= hoursStart) || (((hoursDays >> pd) & 1) && m < hoursEnd);   // overnight
}

// 1 = office hours (status screen stays on), 0 = after hours (lamps off, screensaver), -1 = not in use
// (office hours off, or no clock yet: behaves like 1.3.0).
int officeState() {
  if (!hoursOn || !timeValid || hoursStart == hoursEnd) return -1;
  return inOfficeHours() ? 1 : 0;
}
int officeNowCached() {
  static uint32_t at = 0; static int v = -1;
  if (!at || millis() - at > 2000) { at = millis() | 1; v = officeState(); }
  return v;
}
static void fmtMin(int m, char *out, size_t n) {
  int h = m / 60, mm = m % 60, h12 = h % 12; if (!h12) h12 = 12;
  snprintf(out, n, "%d:%02d %s", h12, mm, h < 12 ? "AM" : "PM");
}
static void fmtDays(char *out, size_t n) {
  static const char *S[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
  if (hoursDays == 0x3E) { snprintf(out, n, "Mon-Fri"); return; }
  if (hoursDays == 0x7F) { snprintf(out, n, "Every day"); return; }
  if (hoursDays == 0) { snprintf(out, n, "No days"); return; }
  out[0] = 0;
  for (int k = 1; k <= 7; k++) { int d = k % 7; if ((hoursDays >> d) & 1) { if (out[0]) strlcat(out, " ", n); strlcat(out, S[d], n); } }
}
static void hexOf(uint32_t c, char *out, size_t n) { snprintf(out, n, "#%06lX", (unsigned long)(c & 0xffffff)); }
static bool parseColor(JsonVariant v, uint32_t &c) {
  if (v.is<const char *>()) { const char *s = v; if (*s == '#') s++; if (strlen(s) != 6) return false; char *e; c = strtoul(s, &e, 16); return *e == 0; }
  if (v.is<long>()) { c = (uint32_t)v.as<long>() & 0xffffff; return true; }
  return false;
}
static int parseHHMM(const char *s) { int h, m; if (sscanf(s, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return -1; return h * 60 + m; }

// ---------------------------------------------------------------- events (pages are rebuilt in settingsLoop)
static bool stFromMenu = false;   // opened straight on Light shows: Back returns to the menu
static void onStBack(lv_event_t *e) { stPending = stPage == SP_HOME || stFromMenu ? SP_CLOSE : SP_HOME; }
static void onStGo(lv_event_t *e) { stPending = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)); }
static void onBright(lv_event_t *e) {
  setLedPct(lv_slider_get_value((lv_obj_t *)lv_event_get_target(e)), false);
  stBrightTouchMs = millis();
  char b[8]; snprintf(b, sizeof b, "%d%%", ledPct); if (stPctLbl) setTxt(stPctLbl, b);
}
static void onBrightDone(lv_event_t *e) {
  setLedPct(ledPct, true); stBrightTouchMs = millis();
  char ev[48]; snprintf(ev, sizeof ev, "{\"event\":\"brightness\",\"pct\":%d}", ledPct); emit(ev);
}
static void stColorWidgets() {
  uint32_t c = lampColor[stLamp]; char b[12];
  if (stSwatch) lv_obj_set_style_bg_color(stSwatch, lv_color_hex(c), 0);
  if (stHex) { hexOf(c, b, sizeof b); setTxt(stHex, b); }
  if (stDefTag) { if (c == LAMP_DEFAULT[stLamp]) lv_obj_remove_flag(stDefTag, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(stDefTag, LV_OBJ_FLAG_HIDDEN); }
  for (int k = 0; k < 3; k++) if (stRgbLbl[k]) { snprintf(b, sizeof b, "%lu", (unsigned long)((c >> (16 - 8 * k)) & 255)); setTxt(stRgbLbl[k], b); }
}
static void onRgb(lv_event_t *e) {
  uint32_t c = 0;
  for (int k = 0; k < 3; k++) c |= (uint32_t)(stRgb[k] ? lv_slider_get_value(stRgb[k]) : 0) << (16 - 8 * k);
  setLampColor(stLamp, c, false);
  stColorWidgets();
}
static void onRgbDone(lv_event_t *e) {
  setLampColor(stLamp, lampColor[stLamp], true);
  char h[12], ev[64]; hexOf(lampColor[stLamp], h, sizeof h);
  snprintf(ev, sizeof ev, "{\"event\":\"color\",\"lamp\":\"%s\",\"rgb\":\"%s\"}", LAMP_NAME[stLamp], h); emit(ev);
}
static void onLampTab(lv_event_t *e) { stLamp = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)); stPending = SP_COLOR; }
static void onResetLamp(lv_event_t *e) { setLampColor(stLamp, LAMP_DEFAULT[stLamp], true); emit("{\"event\":\"color\",\"reset\":\"one\"}"); stPending = SP_COLOR; }
static void onResetAll(lv_event_t *e) { for (int i = 0; i < 3; i++) setLampColor(i, LAMP_DEFAULT[i], true); emit("{\"event\":\"color\",\"reset\":\"all\"}"); stPending = SP_COLOR; }
static void onInstall(lv_event_t *e) { otaRequest(); }
// Not a page rebuild: the button stays under the finger while the screen turns.
static void onFlipToggle(lv_event_t *e) {
  setScreenFlip(!screenFlip);
  lv_obj_t *b = (lv_obj_t *)lv_event_get_current_target(e);
  lv_obj_set_style_bg_color(b, lv_color_hex(screenFlip ? C_BLUE : C_CHIP), 0);
  setTxt(lv_obj_get_child(b, 0), screenFlip ? "On" : "Off");
}
static void onFxToggle(lv_event_t *e) { fxSetHolidays(!holidaysOn); stPending = SP_SHOWS; }
static void onFxShow(lv_event_t *e) { fxPlay((int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e))); }
static void onSaverToggle(lv_event_t *e) { saverRotate = !saverRotate; prefs.putBool("sv_rot", saverRotate); stPending = SP_HOME; }
static void onHoursToggle(lv_event_t *e) { hoursOn = !hoursOn; saveHours(); stPending = SP_HOURS; }
static void onDay(lv_event_t *e) { int d = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)); hoursDays ^= (1 << d); saveHours(); stPending = SP_HOURS; }
static void onTimeStep(lv_event_t *e) {
  int v = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));   // 0/1 start -/+, 2/3 end -/+
  int &t = v < 2 ? hoursStart : hoursEnd;
  t = (t + ((v & 1) ? 15 : -15) + 1440) % 1440;
  t -= t % 15;
  char b[12]; fmtMin(t, b, sizeof b);
  lv_obj_t *l = v < 2 ? stStartLbl : stEndLbl; if (l) setTxt(l, b);
  markHoursDirty();
}

// ---------------------------------------------------------------- widgets
static lv_obj_t *stSlider(lv_obj_t *p, int x, int y, int w, int lo, int hi, int v, uint32_t ind, lv_event_cb_t cb, lv_event_cb_t done) {
  lv_obj_t *s = lv_slider_create(p);
  lv_obj_set_pos(s, x, y); lv_obj_set_size(s, w, 8);
  lv_slider_set_range(s, lo, hi); lv_slider_set_value(s, v, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(s, 4, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, lv_color_hex(ind), LV_PART_INDICATOR);
  lv_obj_set_style_radius(s, 4, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_WHITE), LV_PART_KNOB);
  lv_obj_set_style_pad_all(s, 6, LV_PART_KNOB);
  lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB);
  lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUSED);
  lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUS_KEY);
  lv_obj_set_ext_click_area(s, 12);
  lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLL_CHAIN);
  lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(s, done, LV_EVENT_RELEASED, NULL);
  return s;
}
// A tappable row card: title, muted subtitle, chevron
static lv_obj_t *stRow(int y, const char *title, const char *sub, int page) {
  lv_obj_t *b = mkButton(stBody, 0, y, 220, 50, C_CARD, 0, 11, NULL, 0, onStGo);
  lv_obj_set_user_data(b, (void *)(intptr_t)page);
  lv_obj_t *t = mkLabel(b, &lv_font_montserrat_14, C_WHITE, title); lv_obj_set_pos(t, 12, 8);
  lv_obj_t *s = mkLabel(b, &lv_font_montserrat_12, C_MUTED, sub); lv_obj_set_pos(s, 12, 29); fitLine(s, 176);
  lv_obj_t *c = mkLabel(b, &lv_font_montserrat_14, C_MUTED, LV_SYMBOL_RIGHT); lv_obj_align(c, LV_ALIGN_RIGHT_MID, -10, 0);
  return b;
}
static lv_obj_t *stTimeRow(int y, const char *name, int val, int idx) {
  lv_obj_t *card = mkBox(stBody, 0, y, 220, 44, C_CARD, 11);
  lv_obj_t *n = mkLabel(card, &lv_font_montserrat_14, C_WHITE, name); lv_obj_set_pos(n, 12, 13);
  lv_obj_t *m = mkButton(card, 82, 6, 34, 32, C_CHIP, 0, 8, LV_SYMBOL_MINUS, C_WHITE, onTimeStep);
  lv_obj_set_user_data(m, (void *)(intptr_t)(idx * 2)); lv_obj_add_event_cb(m, onTimeStep, LV_EVENT_LONG_PRESSED_REPEAT, NULL);
  lv_obj_t *p = mkButton(card, 180, 6, 34, 32, C_CHIP, 0, 8, LV_SYMBOL_PLUS, C_WHITE, onTimeStep);
  lv_obj_set_user_data(p, (void *)(intptr_t)(idx * 2 + 1)); lv_obj_add_event_cb(p, onTimeStep, LV_EVENT_LONG_PRESSED_REPEAT, NULL);
  char b[12]; fmtMin(val, b, sizeof b);
  lv_obj_t *v = mkLabel(card, &lv_font_montserrat_14, C_WHITE, b);
  lv_obj_set_width(v, 62); lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_pos(v, 117, 13);
  return v;
}

// ---------------------------------------------------------------- pages
static lv_obj_t *stTitle = nullptr;
static void stShow(int p) {
  lv_obj_clean(stBody);
  stPctLbl = stHex = stSwatch = stDefTag = stStartLbl = stEndLbl = stNowLbl = stNowDot = nullptr;
  for (int k = 0; k < 3; k++) { stRgb[k] = nullptr; stRgbLbl[k] = nullptr; }
  stPage = p;
  lv_obj_scroll_to_y(stBody, 0, LV_ANIM_OFF);
  if (p == SP_HOME) lv_obj_add_flag(stBody, LV_OBJ_FLAG_SCROLLABLE); else lv_obj_remove_flag(stBody, LV_OBJ_FLAG_SCROLLABLE);
  char buf[64];
  if (stTitle) setTxt(stTitle, p == SP_HOURS ? "Office hours" : p == SP_COLOR ? "Lamp colours" : p == SP_SHOWS ? "Light shows" : "Settings");
  switch (p) {
    case SP_HOME: {
      lv_obj_t *card = mkBox(stBody, 0, 0, 220, 62, C_CARD, 11);
      lv_obj_t *t = mkLabel(card, &lv_font_montserrat_14, C_WHITE, "Lamp brightness"); lv_obj_set_pos(t, 12, 9);
      snprintf(buf, sizeof buf, "%d%%", ledPct);
      stPctLbl = mkLabel(card, &lv_font_montserrat_14, C_WHITE, buf); lv_obj_align(stPctLbl, LV_ALIGN_TOP_RIGHT, -12, 9);
      stSlider(card, 18, 40, 184, LED_PCT_MIN, 100, ledPct, C_BLUE, onBright, onBrightDone);
      char d[40], a[12], b[12];
      fmtDays(d, sizeof d); fmtMin(hoursStart, a, sizeof a); fmtMin(hoursEnd, b, sizeof b);
      if (hoursOn) snprintf(buf, sizeof buf, "%s  %s - %s", d, a, b); else snprintf(buf, sizeof buf, "Off: screensaver any time");
      stRow(68, "Office hours", buf, SP_HOURS);
      int custom = 0; for (int i = 0; i < 3; i++) if (lampColor[i] != LAMP_DEFAULT[i]) custom++;
      lv_obj_t *r = stRow(124, "Lamp colours", custom ? (custom == 3 ? "All three adjusted" : "Adjusted") : "Default colours", SP_COLOR);
      for (int i = 0; i < 3; i++) mkBox(r, 150 + i * 14, 34, 10, 10, lampColor[i], 5);
      lv_obj_t *sv = mkBox(stBody, 0, 180, 220, 50, C_CARD, 11);
      lv_obj_t *s1 = mkLabel(sv, &lv_font_montserrat_14, C_WHITE, "Rotate screensaver"); lv_obj_set_pos(s1, 12, 8);
      lv_obj_t *s2 = mkLabel(sv, &lv_font_montserrat_12, C_MUTED, "Offline or after hours"); lv_obj_set_pos(s2, 12, 29);
      mkButton(sv, 158, 11, 52, 28, saverRotate ? C_BLUE : C_CHIP, 0, 14, saverRotate ? "On" : "Off", C_WHITE, onSaverToggle);
      lv_obj_t *ck = mkBox(stBody, 0, 236, 220, 40, C_CARD, 11);
      lv_obj_t *c1 = mkLabel(ck, &lv_font_montserrat_12, C_MUTED, "Clock"); lv_obj_set_pos(c1, 12, 4);
      bool pac = !strncmp(tzStr, "PST8PDT", 7);
      if (ntpSynced) snprintf(buf, sizeof buf, "Synced, %s", pac ? "Pacific time" : "custom zone");
      else if (timeValid) snprintf(buf, sizeof buf, "Relay time, %s", pac ? "Pacific time" : "custom zone");
      else snprintf(buf, sizeof buf, "Not set: connect Wi-Fi");
      lv_obj_t *c2 = mkLabel(ck, &lv_font_montserrat_14, C_WHITE, buf); lv_obj_set_pos(c2, 12, 19); fitLine(c2, 196);
      // Software: version and result of the last update; "Install" when the relay holds a newer one.
      lv_obj_t *fw = mkBox(stBody, 0, 282, 220, 50, C_CARD, 11);
      lv_obj_t *f1 = mkLabel(fw, &lv_font_montserrat_14, C_WHITE, "Software " FW_VERSION); lv_obj_set_pos(f1, 12, 8);
      if (otaOfferVer[0]) snprintf(buf, sizeof buf, "%s is available", otaOfferVer);
      else snprintf(buf, sizeof buf, "%s", otaMsg[0] ? otaMsg : "Up to date");
      lv_obj_t *f2 = mkLabel(fw, &lv_font_montserrat_12, C_MUTED, buf); lv_obj_set_pos(f2, 12, 29); fitLine(f2, otaOfferVer[0] ? 140 : 196);
      if (otaOfferVer[0]) mkButton(fw, 158, 11, 52, 28, C_BLUE, 0, 14, "Install", C_WHITE, onInstall);
      // Rotate the screen 180 degrees (a wing mounted on the left). Takes effect at once; the touch turns with it.
      lv_obj_t *rt = mkBox(stBody, 0, 338, 220, 50, C_CARD, 11);
      lv_obj_t *r1 = mkLabel(rt, &lv_font_montserrat_14, C_WHITE, "Rotate screen"); lv_obj_set_pos(r1, 12, 8);
      lv_obj_t *r2 = mkLabel(rt, &lv_font_montserrat_12, C_MUTED, "Turn the picture 180 degrees"); lv_obj_set_pos(r2, 12, 29); fitLine(r2, 140);
      mkButton(rt, 158, 11, 52, 28, screenFlip ? C_BLUE : C_CHIP, 0, 14, screenFlip ? "On" : "Off", C_WHITE, onFlipToggle);
      break;
    }
    case SP_HOURS: {      lv_obj_t *t = mkLabel(stBody, &lv_font_montserrat_14, C_WHITE, "Use office hours");
      lv_obj_set_pos(t, 0, 6);
      mkButton(stBody, 166, 0, 54, 28, hoursOn ? C_BLUE : C_CHIP, 0, 14, hoursOn ? "On" : "Off", C_WHITE, onHoursToggle);
      lv_obj_t *dl = mkLabel(stBody, &lv_font_montserrat_12, C_MUTED, "Days"); lv_obj_set_pos(dl, 0, 38);
      static const char *DL[7] = {"M", "T", "W", "T", "F", "S", "S"};
      for (int k = 0; k < 7; k++) {
        int d = (k + 1) % 7; bool on = (hoursDays >> d) & 1;
        lv_obj_t *b = mkButton(stBody, k * 32, 56, 28, 32, on ? C_BLUE : C_CARD, 0, 8, DL[k], on ? C_WHITE : C_MUTED, onDay);
        lv_obj_set_user_data(b, (void *)(intptr_t)d);
      }
      stStartLbl = stTimeRow(98, "Starts", hoursStart, 0);
      stEndLbl = stTimeRow(150, "Ends", hoursEnd, 1);
      stNowDot = mkBox(stBody, 0, 210, 8, 8, 0x5d6f96, 4);
      stNowLbl = mkLabel(stBody, &lv_font_montserrat_12, C_WHITE, "");
      lv_obj_set_pos(stNowLbl, 14, 205); fitLine(stNowLbl, 206);
      lv_obj_t *i = mkLabel(stBody, &lv_font_montserrat_12, C_MUTED, "After hours: lamps off and the\nscreensaver runs. Tap to wake.");
      lv_obj_set_pos(i, 0, 228);
      if (!hoursOn) for (int k = 2; k < (int)lv_obj_get_child_count(stBody); k++) lv_obj_set_style_opa(lv_obj_get_child(stBody, k), 140, 0);
      break;
    }
    case SP_SHOWS: {
      static const char *SH[10] = {"Christmas", "Halloween", "July 4th", "New Year", "Valentine", "St Patrick", "Easter", "Thanksgiving", "Rainbow", "Play all"};
      for (int i = 0; i < 10; i++) {
        lv_obj_t *b = mkButton(stBody, (i % 2) * 113, (i / 2) * 36, 107, 32, i == 9 ? C_BLUE : C_CARD, 0, 10, SH[i], C_WHITE, onFxShow);
        lv_obj_set_user_data(b, (void *)(intptr_t)i);
      }
      lv_obj_t *x = mkButton(stBody, 0, 184, 220, 30, C_BG, 0x3a5288, 10, "Stop", C_WHITE, onFxShow);
      lv_obj_set_user_data(x, (void *)(intptr_t)-1);
      lv_obj_t *hl = mkBox(stBody, 0, 222, 220, 50, C_CARD, 11);
      lv_obj_t *h1 = mkLabel(hl, &lv_font_montserrat_14, C_WHITE, "On holidays"); lv_obj_set_pos(h1, 12, 8);
      lv_obj_t *h2 = mkLabel(hl, &lv_font_montserrat_12, C_MUTED, "While you're Available"); lv_obj_set_pos(h2, 12, 29);
      mkButton(hl, 158, 11, 52, 28, holidaysOn ? C_BLUE : C_CHIP, 0, 14, holidaysOn ? "On" : "Off", C_WHITE, onFxToggle);
      break;
    }
    case SP_COLOR: {      for (int i = 0; i < 3; i++) {
        St st = i == 0 ? ST_BUSY : i == 1 ? AWAY : AVAIL;
        bool sel = i == stLamp;
        lv_obj_t *b = mkButton(stBody, i * 75, 0, 70, 30, sel ? LOOK[st].bg : C_CARD, 0, 10, LAMP_NAME[i], sel ? LOOK[st].fg : C_WHITE, onLampTab);
        lv_obj_set_user_data(b, (void *)(intptr_t)i);
      }
      lv_obj_t *sw = mkBox(stBody, 0, 38, 220, 44, C_CARD, 11);
      stSwatch = mkBox(sw, 10, 8, 28, 28, lampColor[stLamp], 14);
      lv_obj_set_style_border_color(stSwatch, lv_color_hex(0x3a5288), 0); lv_obj_set_style_border_width(stSwatch, 1, 0);
      stHex = mkLabel(sw, &lv_font_montserrat_14, C_WHITE, ""); lv_obj_set_pos(stHex, 48, 6);
      lv_obj_t *lit = mkLabel(sw, &lv_font_montserrat_12, C_MUTED, "Live on the lamp"); lv_obj_set_pos(lit, 48, 24);
      stDefTag = mkBox(sw, 0, 0, LV_SIZE_CONTENT, 18, C_CHIP, 9);
      lv_obj_set_style_pad_hor(stDefTag, 7, 0);
      lv_obj_t *dt = mkLabel(stDefTag, &lv_font_montserrat_12, C_MUTED, "Default"); lv_obj_center(dt);
      lv_obj_align(stDefTag, LV_ALIGN_RIGHT_MID, -10, 0);
      static const char *CH[3] = {"R", "G", "B"};
      static const uint32_t CI[3] = {0xff4d40, 0x22c55e, 0x1c82ff};
      for (int k = 0; k < 3; k++) {
        int y = 92 + k * 34;
        lv_obj_t *l = mkLabel(stBody, &lv_font_montserrat_14, C_MUTED, CH[k]); lv_obj_set_pos(l, 2, y);
        stRgb[k] = stSlider(stBody, 26, y + 5, 150, 0, 255, (lampColor[stLamp] >> (16 - 8 * k)) & 255, CI[k], onRgb, onRgbDone);
        stRgbLbl[k] = mkLabel(stBody, &lv_font_montserrat_14, C_WHITE, "");
        lv_obj_set_width(stRgbLbl[k], 34); lv_obj_set_style_text_align(stRgbLbl[k], LV_TEXT_ALIGN_RIGHT, 0); lv_obj_set_pos(stRgbLbl[k], 186, y);
      }
      mkButton(stBody, 0, 196, 108, 36, C_BG, 0x3a5288, 10, "Reset light", C_WHITE, onResetLamp);
      mkButton(stBody, 112, 196, 108, 36, C_BG, 0x3a5288, 10, "Reset all", C_WHITE, onResetAll);
      lv_obj_t *h = mkLabel(stBody, &lv_font_montserrat_12, C_MUTED, "Lamp updates as you drag.\nSaved when you let go.");
      lv_obj_set_pos(h, 0, 242);
      stColorWidgets();
      break;
    }
  }
}

// ---------------------------------------------------------------- public
void buildSettings() {
  lv_obj_t *s = scr[V_SETTINGS] = mkScreen();
  lv_obj_t *back = mkButton(s, 6, 4, 74, 28, C_CHIP, 0, 14, NULL, 0, onStBack);
  lv_obj_t *bl = mkLabel(back, &lv_font_montserrat_14, C_WHITE, LV_SYMBOL_LEFT "  Back"); lv_obj_center(bl);
  lv_obj_set_ext_click_area(back, 8);
  stTitle = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Settings");
  lv_obj_align(stTitle, LV_ALIGN_TOP_RIGHT, -10, 8);
  stBody = lv_obj_create(s);
  lv_obj_remove_style_all(stBody);
  lv_obj_set_pos(stBody, 10, 40); lv_obj_set_size(stBody, 220, SCREEN_H - 42);
  lv_obj_set_scroll_dir(stBody, LV_DIR_VER);          // the home page runs past the bottom (Software row)
  lv_obj_set_scrollbar_mode(stBody, LV_SCROLLBAR_MODE_OFF);
}

void settingsOpen() {
  if (stOn) return;
  stOn = true; stFromMenu = false; stPage = -1; stPending = SP_HOME; lastTouchMs = millis();
}
void lightShowsOpen() {          // Menu > Light shows
  settingsOpen();
  stFromMenu = true; stPending = SP_SHOWS;
}
void settingsClose() {
  if (stHoursDirty) saveHours();
  lv_obj_clean(stBody);
  stPctLbl = stHex = stSwatch = stDefTag = stStartLbl = stEndLbl = stNowLbl = stNowDot = nullptr;
  for (int k = 0; k < 3; k++) { stRgb[k] = nullptr; stRgbLbl[k] = nullptr; }
  stOn = false; stPage = -1; stPending = -1; stBrightTouchMs = 0;
}

void settingsUpdate() {
  if (!stOn || stPage != SP_HOURS || !stNowLbl) return;
  bool in = inOfficeHours();
  const char *t = !hoursOn ? "Off: screensaver any time"
                : !timeValid ? "Waiting for the clock (Wi-Fi)"
                : in ? "Now: in office hours" : "Now: after hours, lamps off";
  setTxt(stNowLbl, t);
  lv_obj_set_style_bg_color(stNowDot, lv_color_hex(hoursOn && in ? 0x22c55e : 0x5d6f96), 0);
}

void settingsLoop() {
  if (stHoursDirty && millis() - stHoursDirtyMs > 1500) saveHours();
  if (!stOn) return;
  if (stPending >= 0) {
    int p = stPending; stPending = -1;
    if (p == SP_CLOSE) { settingsClose(); openForced(V_MENU); return; }
    if (stPage == SP_HOURS && stHoursDirty) saveHours();
    stShow(p); settingsUpdate();
  }
  if (millis() - lastTouchMs > SP_IDLE_CLOSE_MS) settingsClose();
}

static void settingsReport() {
  JsonDocument o; JsonObject s = o["settings"].to<JsonObject>();
  s["brightness"] = ledPct;
  char h[12];
  hexOf(lampColor[0], h, sizeof h); s["colors"]["red"] = h;
  hexOf(lampColor[1], h, sizeof h); s["colors"]["amber"] = h;
  hexOf(lampColor[2], h, sizeof h); s["colors"]["green"] = h;
  JsonObject hr = s["hours"].to<JsonObject>();
  hr["on"] = hoursOn;
  JsonArray d = hr["days"].to<JsonArray>(); for (int i = 0; i < 7; i++) if ((hoursDays >> i) & 1) d.add(i);
  char t[8];
  snprintf(t, sizeof t, "%02d:%02d", hoursStart / 60, hoursStart % 60); hr["start"] = t;
  snprintf(t, sizeof t, "%02d:%02d", hoursEnd / 60, hoursEnd % 60); hr["end"] = t;
  hr["now"] = inOfficeHours();
  s["saver_rotate"] = saverRotate;
  s["ooo_msg"]["label"] = oooLabel; s["ooo_msg"]["text"] = oooText;
  s["clock"] = ntpSynced ? "ntp" : timeValid ? "set" : "unset";
  s["tz"] = tzStr;
  time_t n = nowT(); struct tm tm; localtime_r(&n, &tm); char lt[24]; strftime(lt, sizeof lt, "%Y-%m-%d %H:%M:%S", &tm); s["local"] = lt;
  String out; serializeJson(o, out); emit(out.c_str());
}

// {"brightness":60}  {"colors":{"red":"#ff2000","amber":"#ffa000","green":"#00ff40"}}  {"colors":"reset"}
// {"flip":true} turns the screen 180 degrees (persists)
// {"hours":{"on":true,"days":[1,2,3,4,5],"start":"09:00","end":"17:00"}}  {"get":"settings"}
void settingsCommand(JsonDocument &doc) {
  bool changed = false;
  if (doc["brightness"].is<int>()) { setLedPct(doc["brightness"].as<int>(), true); changed = true; }
  if (doc["colors"].is<const char *>() && !strcmp(doc["colors"], "reset")) { for (int i = 0; i < 3; i++) setLampColor(i, LAMP_DEFAULT[i], true); changed = true; }
  else if (doc["colors"].is<JsonObject>()) {
    static const char *A[3][2] = {{"red", "busy"}, {"amber", "away"}, {"green", "available"}};
    for (int i = 0; i < 3; i++) for (int k = 0; k < 2; k++) {
      uint32_t c; if (doc["colors"][A[i][k]].is<JsonVariant>() && parseColor(doc["colors"][A[i][k]], c)) { setLampColor(i, c, true); changed = true; }
    }
  }
  if (doc["saver"].is<JsonObject>() && doc["saver"]["rotate"].is<bool>()) { saverRotate = doc["saver"]["rotate"]; prefs.putBool("sv_rot", saverRotate); changed = true; }
  if (doc["flip"].is<bool>()) { setScreenFlip(doc["flip"]); changed = true; }
  if (doc["holidays"].is<bool>()) { fxSetHolidays(doc["holidays"]); changed = true; }
  if (doc["ooo_msg"].is<const char *>() && !strcmp(doc["ooo_msg"], "reset")) {
    strlcpy(oooLabel, OOO_LABEL_DEFAULT, sizeof oooLabel); strlcpy(oooText, OOO_TEXT_DEFAULT, sizeof oooText);
    prefs.remove("ooo_l"); prefs.remove("ooo_t"); changed = true;
  } else if (doc["ooo_msg"].is<JsonObject>()) {   // an empty string hides that line
    if (doc["ooo_msg"]["label"].is<const char *>()) { strlcpy(oooLabel, doc["ooo_msg"]["label"], sizeof oooLabel); prefs.putString("ooo_l", oooLabel); changed = true; }
    if (doc["ooo_msg"]["text"].is<const char *>()) { strlcpy(oooText, doc["ooo_msg"]["text"], sizeof oooText); prefs.putString("ooo_t", oooText); changed = true; }
  }
  if (doc["hours"].is<JsonObject>()) {
    JsonObject h = doc["hours"];
    if (h["on"].is<bool>()) hoursOn = h["on"];
    if (h["days"].is<JsonArray>()) { hoursDays = 0; for (int d : h["days"].as<JsonArray>()) if (d >= 0 && d <= 6) hoursDays |= 1 << d; }
    if (h["start"].is<const char *>()) { int m = parseHHMM(h["start"]); if (m >= 0) hoursStart = m; }
    if (h["end"].is<const char *>()) { int m = parseHHMM(h["end"]); if (m >= 0) hoursEnd = m; }
    saveHours(); changed = true;
  }
  if (changed && stOn) stPending = stPage < 0 ? SP_HOME : stPage;
  if (changed || doc["get"] == "settings") settingsReport();
}

// 2.0.0: what the board is set to right now, for the web app. Same names as the settings commands.
// "applied" is the version of the last web app change the board took.
String settingsSnapshot() {
  JsonDocument d;
  d["applied"] = prefs.getUInt("rs_v", 0);
  JsonObject s = d["settings"].to<JsonObject>();
  s["brightness"] = ledPct;
  static const char *CK[3] = {"red", "amber", "green"};
  char b[12];
  for (int i = 0; i < 3; i++) { hexOf(lampColor[i], b, sizeof b); s["colors"][CK[i]] = String(b); }
  s["saver"]["rotate"] = saverRotate;
  s["hours"]["on"] = hoursOn;
  JsonArray days = s["hours"]["days"].to<JsonArray>();
  for (int k = 0; k < 7; k++) if ((hoursDays >> k) & 1) days.add(k);
  snprintf(b, sizeof b, "%02d:%02d", hoursStart / 60, hoursStart % 60); s["hours"]["start"] = String(b);
  snprintf(b, sizeof b, "%02d:%02d", hoursEnd / 60, hoursEnd % 60); s["hours"]["end"] = String(b);
  s["lock"] = visitorLock;
  s["titles"] = showTitles;
  s["holidays"] = holidaysOn;
  s["flip"] = screenFlip;
  s["ooo_msg"]["label"] = String(oooLabel); s["ooo_msg"]["text"] = String(oooText);
  String out; serializeJson(d, out);
  return out;
}
