// =====================================================================
// wifi_screen.ino  -  on-screen Wi-Fi setup (scan, pick, type password, connect)
//
// Separate module (Arduino joins every .ino in this folder into one sketch).
// Hooks in the main sketch:
//   setup():      buildWifi();                 creates the (empty) screen scr[V_WIFI]
//   loop():       wifiUiLoop();                page changes, scan results, connect state machine
//   chooseView(): if (wifiUiActive()) return V_WIFI;
//   refreshView:  case V_WIFI: wifiUiUpdate();
//   Menu tile "Wi-Fi", Sources Wi-Fi line, {"show":"wifi"}  ->  wifiOpen();
//
// RAM: the list, text areas and keyboard are created only while the screen is open and are
// deleted when it closes, so internal RAM goes back to the TLS (relay) client.
// 1.4.0: several saved networks (wifi_multi.ino). Home lists them; tap one to connect now or forget it.
// The password is never printed, emitted or logged. Credentials are saved (wmAdd)
// only after the connection works;
// a failed attempt goes back to the network that was saved before.
// =====================================================================

enum WPage { WP_HOME, WP_SCAN, WP_SSID, WP_PASS, WP_CONNECTING, WP_RESULT, WP_SAVED };
static int wSavedSel = -1;   // saved network shown on WP_SAVED
#define W_CLOSE 100
#define W_MAX 8
#define W_CONNECT_TIMEOUT_MS 15000UL
#define W_IDLE_CLOSE_MS 180000UL

static bool wOn = false;
static int wPage = -1, wPending = -1;
static lv_obj_t *wBody = nullptr, *wTa = nullptr, *wKb = nullptr, *wDots = nullptr;
static bool wScanning = false, wScanDone = false; static uint32_t wScanStart = 0; static int wScanTries = 0;
static char wSsid[W_MAX][33]; static int8_t wRssi[W_MAX]; static bool wLock[W_MAX]; static int wN = 0;
static char wSel[33] = ""; static bool wSelLock = true;
static char wPass[64] = "";
static uint32_t wConnStart = 0; static bool wOk = false;
static bool wTouchedRadio = false;   // we disconnected or changed networks while open

bool wifiUiActive() { return wOn; }

static void wWipePass() { memset(wPass, 0, sizeof wPass); }

// ---------------------------------------------------------------- events (only set wPending;
// the page is rebuilt in wifiUiLoop so no widget is deleted inside its own callback)
static void onWifiBack(lv_event_t *e) {
  if (wPage == WP_CONNECTING) return;
  if (wPage == WP_SAVED) wPending = WP_HOME;
  else if (wPage == WP_SSID || wPage == WP_PASS || (wPage == WP_RESULT && !wOk)) wPending = wN ? WP_SCAN : WP_HOME;
  else if (wPage == WP_SCAN) wPending = WP_HOME;
  else wPending = W_CLOSE;
}
static void onWifiScan(lv_event_t *e) { if (wScanning) return; wPending = WP_SCAN; wN = 0; wScanDone = false; }
static void onWifiPick(lv_event_t *e) {
  int i = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
  if (i < 0) { wSel[0] = 0; wSelLock = true; wPending = WP_SSID; return; }    // Other network...
  if (i >= wN) return;
  strlcpy(wSel, wSsid[i], sizeof wSel); wSelLock = wLock[i];
  wWipePass();
  int k = wmFind(wSel);                                   // already saved: join with the saved password
  if (k >= 0 && (!wSelLock || wmHasPass(k))) { strlcpy(wPass, wmPass(k), sizeof wPass); wPending = WP_CONNECTING; return; }
  wPending = wSelLock ? WP_PASS : WP_CONNECTING;
}
static void onWifiSaved(lv_event_t *e) { wSavedSel = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)); wPending = WP_SAVED; }
static void onWifiSavedConnect(lv_event_t *e) {
  if (wSavedSel < 0 || wSavedSel >= wmCount()) return;
  strlcpy(wSel, wmSsid(wSavedSel), sizeof wSel); wSelLock = wmHasPass(wSavedSel);
  strlcpy(wPass, wmPass(wSavedSel), sizeof wPass); wPending = WP_CONNECTING;
}
static void onWifiForget(lv_event_t *e) { wmForget(wSavedSel); wSavedSel = -1; wPending = WP_HOME; }
static void onWifiShow(lv_event_t *e) {
  if (!wTa) return;
  bool hidden = lv_textarea_get_password_mode(wTa);
  lv_textarea_set_password_mode(wTa, !hidden);
  lv_obj_t *l = lv_obj_get_child((lv_obj_t *)lv_event_get_current_target(e), 0);
  if (l) lv_label_set_text(l, hidden ? "Hide" : "Show");
}
static void wSubmit() {
  if (!wTa) return;
  const char *t = lv_textarea_get_text(wTa);
  if (wPage == WP_SSID) {
    if (!t || !*t) return;
    strlcpy(wSel, t, sizeof wSel); wSelLock = true; wPending = WP_PASS;
  } else if (wPage == WP_PASS) {
    strlcpy(wPass, t ? t : "", sizeof wPass);
    if (!wPass[0]) wSelLock = false;     // typed network with no password = open network
    wPending = WP_CONNECTING;
  }
}
static void onWifiConnect(lv_event_t *e) { wSubmit(); }
static void onWifiCancel(lv_event_t *e) { wPending = wN ? WP_SCAN : WP_HOME; }
static void onWifiKb(lv_event_t *e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_READY) wSubmit();
  else if (c == LV_EVENT_CANCEL) wPending = wN ? WP_SCAN : WP_HOME;
}
static void onWifiDone(lv_event_t *e) { wPending = W_CLOSE; }
static void onWifiRetry(lv_event_t *e) { wPending = wSelLock ? WP_PASS : WP_CONNECTING; }

// ---------------------------------------------------------------- helpers
static lv_obj_t *wText(const lv_font_t *f, uint32_t c, const char *t, int w = 220) {
  lv_obj_t *l = mkLabel(wBody, f, c, t);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, w);
  return l;
}
static lv_obj_t *wBtn(const char *t, uint32_t bg, uint32_t border, uint32_t fg, lv_event_cb_t cb, int w = 220, int h = 38) {
  return mkButton(wBody, 0, 0, w, h, bg, border, 10, t, fg, cb);
}
static uint32_t wBarColor(int rssi) { return rssi > -60 ? 0x22c55e : rssi > -72 ? 0xffb800 : 0xff6b5a; }
static int wBars(int rssi) { return rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1; }

// four little bars, drawn with boxes so no extra font glyphs are needed
static void wSignal(lv_obj_t *p, int x, int y, int rssi) {
  int n = wBars(rssi); uint32_t c = wBarColor(rssi);
  for (int i = 0; i < 4; i++) {
    int h = 4 + i * 3;
    lv_obj_t *b = mkBox(p, x + i * 5, y + 13 - h, 3, h, i < n ? c : 0x3a5288, 1);
    (void)b;
  }
}

static volatile int wLastReason = 0;   // last Wi-Fi disconnect reason code (diagnostics)
static void wStartScan() {
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  int r = WiFi.scanNetworks(true, false);
  wScanning = true; wScanStart = millis();
  if (r == WIFI_SCAN_FAILED) wScanning = true;   // handled in wifiUiLoop (retry)
}

static void wCollect(int n) {
  wN = 0;
  // pick the strongest unique SSIDs
  for (int pass = 0; pass < W_MAX; pass++) {
    int best = -1; int bestR = -1000;
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i);
      if (!s.length() || s.length() > 32) continue;
      bool dup = false;
      for (int k = 0; k < wN; k++) if (!strcmp(wSsid[k], s.c_str())) { dup = true; break; }
      if (dup) continue;
      if (WiFi.RSSI(i) > bestR) { bestR = WiFi.RSSI(i); best = i; }
    }
    if (best < 0) break;
    strlcpy(wSsid[wN], WiFi.SSID(best).c_str(), 33);
    wRssi[wN] = (int8_t)max(-127, (int)WiFi.RSSI(best));
    wLock[wN] = WiFi.encryptionType(best) != WIFI_AUTH_OPEN;
    wN++;
  }
}

static void wBeginConnect() {
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  WiFi.begin(wSel, wSelLock ? wPass : nullptr);
  wConnStart = millis(); wTouchedRadio = true;
}

static void wRestoreSaved() {   // after a failed try: wifi_multi.ino looks for the strongest saved network again
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.disconnect(false);
  wmKick();
}

// ---------------------------------------------------------------- pages
static void wShow(int p) {
  if (wKb) { lv_obj_delete(wKb); wKb = nullptr; }
  wTa = nullptr; wDots = nullptr;
  lv_obj_clean(wBody);
  lv_obj_scroll_to_y(wBody, 0, LV_ANIM_OFF);
  lv_obj_set_height(wBody, SCREEN_H - 38);
  wPage = p;
  char buf[96];

  switch (p) {
    case WP_HOME: {
      bool up = WiFi.status() == WL_CONNECTED;
      lv_obj_t *card = mkBox(wBody, 0, 0, 220, 78, C_CARD, 11);
      lv_obj_t *dot = mkBox(card, 12, 15, 9, 9, up ? 0x22c55e : 0x5d6f96, 5); (void)dot;
      lv_obj_t *a = mkLabel(card, &lv_font_montserrat_14, C_WHITE, up ? "Connected" : "Not connected");
      lv_obj_set_pos(a, 28, 10);
      if (up) {
        String ss = WiFi.SSID();
        lv_obj_t *b = mkLabel(card, &lv_font_montserrat_16, C_WHITE, ss.c_str());
        lv_label_set_long_mode(b, LV_LABEL_LONG_DOT); lv_obj_set_width(b, 196); lv_obj_set_pos(b, 12, 32);
        snprintf(buf, sizeof buf, "IP %s   signal %d dBm", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
      } else {
        if (wmCount()) snprintf(buf, sizeof buf, "Looking for a saved network");
        else snprintf(buf, sizeof buf, "No network saved yet");
      }
      lv_obj_t *c = mkLabel(card, &lv_font_montserrat_12, C_MUTED, buf);
      lv_label_set_long_mode(c, LV_LABEL_LONG_DOT); lv_obj_set_width(c, 196); lv_obj_set_pos(c, 12, up ? 55 : 34);
      if (wmCount()) {
        snprintf(buf, sizeof buf, "Saved networks (%d of 5)", wmCount());
        wText(&lv_font_montserrat_12, C_MUTED, buf);
        String cur = up ? WiFi.SSID() : String("");
        for (int i = 0; i < wmCount(); i++) {
          lv_obj_t *b = wBtn(NULL, C_CARD, 0, 0, onWifiSaved, 220, 38);
          lv_obj_set_user_data(b, (void *)(intptr_t)i);
          bool on = cur == wmSsid(i);
          mkBox(b, 11, 15, 8, 8, on ? 0x22c55e : 0x3a5288, 4);
          lv_obj_t *n = mkLabel(b, &lv_font_montserrat_14, C_WHITE, wmSsid(i));
          lv_label_set_long_mode(n, LV_LABEL_LONG_DOT); lv_obj_set_width(n, 150); lv_obj_set_pos(n, 26, 10);
          lv_obj_t *c = mkLabel(b, &lv_font_montserrat_14, C_MUTED, LV_SYMBOL_RIGHT); lv_obj_align(c, LV_ALIGN_RIGHT_MID, -10, 0);
        }
      }
      wBtn(LV_SYMBOL_PLUS "  Add a network", C_BLUE, 0, C_WHITE, onWifiScan, 220, 44);
      wText(&lv_font_montserrat_12, C_MUTED, "Joins the strongest saved network in range.\n2.4 GHz only. Passwords are never shown."); 
      break;
    }
    case WP_SCAN: {
      if (wScanning || wN == 0) {
        if (!wScanning && wScanDone) {
          wText(&lv_font_montserrat_16, C_WHITE, "No networks found");
          wBtn(LV_SYMBOL_REFRESH "  Scan again", C_BLUE, 0, C_WHITE, onWifiScan);
        } else {
          wText(&lv_font_montserrat_16, C_WHITE, "Scanning...");
          wDots = wText(&lv_font_montserrat_12, C_MUTED, "Looking for 2.4 GHz networks");
          if (!wScanning) { wScanTries = 0; wStartScan(); }
        }
        lv_obj_t *o = wBtn("Other network...", C_BG, 0x3a5288, C_WHITE, onWifiPick, 220, 36);
        lv_obj_set_user_data(o, (void *)(intptr_t)-1);
        break;
      }
      String cur = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
      for (int i = 0; i < wN; i++) {
        lv_obj_t *b = wBtn(NULL, C_CARD, 0, 0, onWifiPick, 220, 42);
        lv_obj_set_user_data(b, (void *)(intptr_t)i);
        lv_obj_t *n = mkLabel(b, &lv_font_montserrat_14, C_WHITE, wSsid[i]);
        lv_label_set_long_mode(n, LV_LABEL_LONG_DOT); lv_obj_set_width(n, 160); lv_obj_set_pos(n, 10, 5);
        const char *sub = cur == wSsid[i] ? (wLock[i] ? LV_SYMBOL_OK " Connected, secured" : LV_SYMBOL_OK " Connected, open")
                                          : wmFind(wSsid[i]) >= 0 ? "Saved, tap to join" : (wLock[i] ? "Secured" : "Open network");
        lv_obj_t *s = mkLabel(b, &lv_font_montserrat_12, cur == wSsid[i] ? 0x8be3a8 : C_MUTED, sub);
        lv_obj_set_pos(s, 10, 23);
        if (wLock[i]) {   // padlock drawn from two boxes (no lock glyph in the font)
          lv_obj_t *shackle = mkBox(b, 179, 13, 8, 8, C_CARD, 4);
          lv_obj_set_style_border_color(shackle, lv_color_hex(C_MUTED), 0); lv_obj_set_style_border_width(shackle, 2, 0);
          mkBox(b, 177, 18, 12, 9, C_MUTED, 2);
        }
        wSignal(b, 196, 14, wRssi[i]);
      }
      lv_obj_t *o = wBtn("Other network...", C_BG, 0x3a5288, C_WHITE, onWifiPick, 220, 36);
      lv_obj_set_user_data(o, (void *)(intptr_t)-1);
      wBtn(LV_SYMBOL_REFRESH "  Scan again", C_BG, 0x3a5288, C_WHITE, onWifiScan, 220, 36);
      break;
    }
    case WP_SSID:
    case WP_PASS: {
      lv_obj_set_height(wBody, 100);              // keyboard owns the bottom of the screen
      if (p == WP_SSID) wText(&lv_font_montserrat_14, C_WHITE, "Network name (SSID)");
      else { snprintf(buf, sizeof buf, "Password for %s", wSel); lv_obj_t *t = wText(&lv_font_montserrat_14, C_WHITE, buf); lv_label_set_long_mode(t, LV_LABEL_LONG_DOT); }
      lv_obj_t *row = mkBox(wBody, 0, 0, 220, 36, C_BG, 0);
      lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
      wTa = lv_textarea_create(row);
      lv_obj_set_pos(wTa, 0, 0); lv_obj_set_size(wTa, p == WP_PASS ? 158 : 220, 36);
      lv_textarea_set_one_line(wTa, true);
      lv_textarea_set_max_length(wTa, p == WP_PASS ? 63 : 32);
      lv_obj_set_style_text_font(wTa, &lv_font_montserrat_14, 0);
      lv_obj_set_style_bg_color(wTa, lv_color_hex(C_CARD), 0);
      lv_obj_set_style_text_color(wTa, lv_color_hex(C_WHITE), 0);
      lv_obj_set_style_border_color(wTa, lv_color_hex(C_BLUE), 0);
      lv_obj_set_style_radius(wTa, 8, 0);
      lv_obj_set_style_pad_ver(wTa, 8, 0);
      if (p == WP_PASS) {
        lv_textarea_set_password_mode(wTa, true);
        lv_textarea_set_placeholder_text(wTa, wSelLock ? "Password" : "Leave empty if open");
        mkButton(row, 164, 0, 56, 36, C_CHIP, 0, 8, "Show", C_WHITE, onWifiShow);
      } else lv_textarea_set_placeholder_text(wTa, "Type the name");
      lv_obj_add_state(wTa, LV_STATE_FOCUSED);
      lv_obj_t *br = mkBox(wBody, 0, 0, 220, 30, C_BG, 0);
      lv_obj_set_style_bg_opa(br, LV_OPA_TRANSP, 0);
      mkButton(br, 0, 0, 106, 30, C_BG, 0x3a5288, 8, "Cancel", C_WHITE, onWifiCancel);
      mkButton(br, 114, 0, 106, 30, C_BLUE, 0, 8, p == WP_PASS ? "Connect" : "Next", C_WHITE, onWifiConnect);
      wKb = lv_keyboard_create(scr[V_WIFI]);
      lv_obj_set_size(wKb, SCREEN_W, 176);
      lv_obj_align(wKb, LV_ALIGN_BOTTOM_MID, 0, 0);
      lv_obj_set_style_text_font(wKb, &lv_font_montserrat_14, LV_PART_ITEMS);
      lv_obj_set_style_bg_color(wKb, lv_color_hex(0x0e1d3d), 0);
      lv_obj_set_style_pad_all(wKb, 3, 0);
      lv_obj_set_style_pad_gap(wKb, 3, 0);
      lv_keyboard_set_mode(wKb, LV_KEYBOARD_MODE_TEXT_LOWER);
      lv_keyboard_set_textarea(wKb, wTa);
      lv_obj_add_event_cb(wKb, onWifiKb, LV_EVENT_READY, NULL);
      lv_obj_add_event_cb(wKb, onWifiKb, LV_EVENT_CANCEL, NULL);
      break;
    }
    case WP_CONNECTING: {
      wBeginConnect();
      snprintf(buf, sizeof buf, "Connecting to\n%s", wSel);
      wText(&lv_font_montserrat_20, C_WHITE, buf);
      wDots = wText(&lv_font_montserrat_14, C_MUTED, "Up to 15 seconds");
      break;
    }
    case WP_SAVED: {
      if (wSavedSel < 0 || wSavedSel >= wmCount()) { wPending = WP_HOME; break; }
      bool on = WiFi.status() == WL_CONNECTED && WiFi.SSID() == wmSsid(wSavedSel);
      lv_obj_t *card = mkBox(wBody, 0, 0, 220, 64, C_CARD, 11);
      lv_obj_t *n = mkLabel(card, &lv_font_montserrat_16, C_WHITE, wmSsid(wSavedSel));
      lv_label_set_long_mode(n, LV_LABEL_LONG_DOT); lv_obj_set_width(n, 196); lv_obj_set_pos(n, 12, 10);
      if (on) snprintf(buf, sizeof buf, "Connected, signal %d dBm", (int)WiFi.RSSI());
      else snprintf(buf, sizeof buf, "%s", wmHasPass(wSavedSel) ? "Saved, secured" : "Saved, open network");
      lv_obj_t *s2 = mkLabel(card, &lv_font_montserrat_12, on ? 0x8be3a8 : C_MUTED, buf); lv_obj_set_pos(s2, 12, 36);
      if (!on) wBtn("Connect now", C_BLUE, 0, C_WHITE, onWifiSavedConnect, 220, 42);
      lv_obj_t *fg = wBtn("Forget this network", C_BG, 0xff6b5a, 0xff8a7a, onWifiForget, 220, 40); (void)fg;
      wText(&lv_font_montserrat_12, C_MUTED, on ? "Forgetting it disconnects now. The Indicate then\njoins another saved network if one is in range." : "The password is removed from this Indicate.");
      break;
    }
    case WP_RESULT: {
      if (wOk) {
        wText(&lv_font_montserrat_24, 0x22c55e, LV_SYMBOL_OK "  Connected");
        snprintf(buf, sizeof buf, "%s\nIP %s", wSel, WiFi.localIP().toString().c_str());
        wText(&lv_font_montserrat_14, C_WHITE, buf);
        wText(&lv_font_montserrat_12, C_MUTED, "Saved. The Indicate joins the strongest saved network in range.");
        wBtn("Done", C_BLUE, 0, C_WHITE, onWifiDone, 220, 44);
      } else {
        wText(&lv_font_montserrat_20, 0xff8a7a, "Could not connect");
        wText(&lv_font_montserrat_14, C_WHITE, "Check the password, and that it is a 2.4 GHz network.");
        if (wmCount()) wText(&lv_font_montserrat_12, C_MUTED, "Going back to your saved networks.");
        wBtn("Try again", C_BLUE, 0, C_WHITE, onWifiRetry, 220, 40);
        wBtn("Back to list", C_BG, 0x3a5288, C_WHITE, onWifiCancel, 220, 36);
      }
      break;
    }
  }
}

// ---------------------------------------------------------------- public
void buildWifi() {
  lv_obj_t *s = scr[V_WIFI] = mkScreen();
  lv_obj_t *back = mkButton(s, 6, 4, 74, 28, C_CHIP, 0, 14, NULL, 0, onWifiBack);
  lv_obj_t *bl = mkLabel(back, &lv_font_montserrat_14, C_WHITE, LV_SYMBOL_LEFT "  Back"); lv_obj_center(bl);
  lv_obj_set_ext_click_area(back, 8);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Wi-Fi");
  lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -10, 8);
  wBody = lv_obj_create(s);
  lv_obj_remove_style_all(wBody);
  lv_obj_set_pos(wBody, 0, 38); lv_obj_set_size(wBody, SCREEN_W, SCREEN_H - 38);
  lv_obj_set_style_pad_hor(wBody, 10, 0); lv_obj_set_style_pad_bottom(wBody, 8, 0);
  lv_obj_set_flex_flow(wBody, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(wBody, 7, 0);
  lv_obj_set_scroll_dir(wBody, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(wBody, LV_SCROLLBAR_MODE_AUTO);
}

void wifiOpen() {
  if (wOn) return;
  wOn = true; wPage = -1; wN = 0; wScanning = false; wScanDone = false; wScanStart = 0; wTouchedRadio = false; wOk = false;
  wPending = WP_HOME;
  lastTouchMs = millis();
}

void wifiClose() {
  if (wKb) { lv_obj_delete(wKb); wKb = nullptr; }
  wTa = nullptr; wDots = nullptr;
  lv_obj_clean(wBody);                       // give the widgets' RAM back
  if (wScanning) { WiFi.scanDelete(); wScanning = false; }
  wWipePass();
  if (wTouchedRadio && !wOk) wRestoreSaved();
  wOn = false; wPage = -1; wPending = -1;
}

void wifiUiUpdate() {
  if (!wOn || !wDots) return;
  static uint8_t k = 0; k = (k + 1) % 4;
  char buf[48];
  if (wPage == WP_CONNECTING) {
    int left = (int)((W_CONNECT_TIMEOUT_MS - min(W_CONNECT_TIMEOUT_MS, millis() - wConnStart)) / 1000);
    snprintf(buf, sizeof buf, "Waiting%.*s   %d s", k, "...", left);
    setTxt(wDots, buf);
  } else if (wPage == WP_SCAN) {
    snprintf(buf, sizeof buf, "Looking for 2.4 GHz networks%.*s", k, "...");
    setTxt(wDots, buf);
  }
}

// Bench testing / remote support over USB:
//   {"wifi_ui":"scan"|"other"|"back"}   {"wifi_ui":{"pick":0}}   {"get":"wifi_ui"}
// Never accepts or reports a password.
void wifiUiCommand(JsonDocument &doc) {
  if (doc["wifi_ui"].is<const char *>() && wOn) {
    const char *c = doc["wifi_ui"];
    if (!strcmp(c, "scan")) onWifiScan(nullptr);
    else if (!strcmp(c, "other")) { wSel[0] = 0; wSelLock = true; wPending = WP_SSID; }
    else if (!strcmp(c, "back")) onWifiBack(nullptr);
  } else if (doc["wifi_ui"]["pick"].is<int>() && wOn) {
    int i = doc["wifi_ui"]["pick"];
    if (i >= 0 && i < wN) { strlcpy(wSel, wSsid[i], sizeof wSel); wSelLock = wLock[i]; wWipePass(); wPending = wSelLock ? WP_PASS : WP_CONNECTING; }
  }
  if (doc["get"] == "wifi_ui") {
    static const char *P[] = {"home", "scan", "ssid", "pass", "connecting", "result", "saved"};
    JsonDocument o;
    o["wifi_ui"]["open"] = wOn;
    o["wifi_ui"]["page"] = (wPage >= 0 && wPage <= WP_SAVED) ? P[wPage] : "none";
    o["wifi_ui"]["pending"] = wPending;
    o["wifi_ui"]["scanning"] = wScanning;
    o["wifi_ui"]["found"] = wN;
    o["wifi_ui"]["keyboard"] = wKb != nullptr;
    o["wifi_ui"]["children"] = wBody ? (int)lv_obj_get_child_count(wBody) : 0;
    // Diagnostics without names or passwords: is a network saved, was it in the last scan, why did it drop
    bool seen = false;
    for (int k = 0; k < wN; k++) if (wmFind(wSsid[k]) >= 0) seen = true;
    o["wifi_ui"]["saved"] = wmCount();
    o["wifi_ui"]["saved_in_scan"] = seen;
    o["wifi_ui"]["status"] = (int)WiFi.status();
    o["wifi_ui"]["last_reason"] = wLastReason;
    String s; serializeJson(o, s); emit(s.c_str());
  }
}

void wifiUiLoop() {
  static bool evReg = false;
  if (!evReg) {
    evReg = true;
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) { wLastReason = info.wifi_sta_disconnected.reason; },
                 ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  if (!wOn) return;
  if (wPending >= 0) {
    int p = wPending; wPending = -1;
    if (p == W_CLOSE) { wifiClose(); return; }
    wShow(p);
  }
  if (wScanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
      // a scan can be refused while the radio is retrying a saved network: stop retrying, scan again
      if (wScanTries++ < 2) { if (WiFi.status() != WL_CONNECTED) { WiFi.disconnect(false); wTouchedRadio = true; } WiFi.scanDelete(); WiFi.scanNetworks(true, false); }
      else { wScanning = false; wScanDone = true; wN = 0; if (wPage == WP_SCAN) wShow(WP_SCAN); }
    } else if (n >= 0) {
      wCollect(n); WiFi.scanDelete(); wScanning = false; wScanDone = true;
      char ev[48]; snprintf(ev, sizeof ev, "{\"event\":\"wifi_scan\",\"found\":%d}", wN); emit(ev);
      if (wPage == WP_SCAN) wShow(WP_SCAN);
    } else if (millis() - wScanStart > 20000) {
      WiFi.scanDelete(); wScanning = false; wScanDone = true; wN = 0; if (wPage == WP_SCAN) wShow(WP_SCAN);
    }
  }
  if (wPage == WP_CONNECTING) {
    wl_status_t st = WiFi.status();
    uint32_t el = millis() - wConnStart;
    if (st == WL_CONNECTED && WiFi.SSID() == String(wSel)) {
      wmAdd(wSel, wSelLock ? wPass : "");
      wWipePass();
      // NTP starts from the GOT_IP event (wifi_multi.ino)
      JsonDocument d; d["event"] = "wifi"; d["state"] = "connected"; d["ssid"] = wSel; d["ip"] = WiFi.localIP().toString(); d["by"] = "screen";
      String s; serializeJson(d, s); emit(s.c_str());
      wOk = true; wShow(WP_RESULT);
    } else if (el > W_CONNECT_TIMEOUT_MS || (el > 4000 && (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL))) {
      wWipePass();
      emit("{\"event\":\"wifi\",\"state\":\"failed\",\"by\":\"screen\"}");
      wOk = false; wRestoreSaved(); wShow(WP_RESULT);
    }
  }
  if (wPage != WP_CONNECTING && millis() - lastTouchMs > W_IDLE_CLOSE_MS) wifiClose();
}
