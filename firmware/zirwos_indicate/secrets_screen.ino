// =====================================================================
// secrets_screen.ino  -  relay address, ingest key and Power Automate URLs behind a PIN
//
// Separate module (Arduino joins every .ino in this folder into one sketch).
// Hooks in the main sketch:
//   setup():      buildSecrets();            empty screen scr[V_SECRETS], loads the lockout counter
//   loop():       secretsLoop();             deferred page changes, 45 s auto-hide
//   chooseView(): if (secretsActive()) return V_SECRETS;
//   refreshView:  case V_SECRETS: secretsUpdate();   lockout countdown
//   Menu tile "Secrets", {"show":"secrets"}  ->  secretsOpen();
//
// PIN: 4-6 digits. Only a salted SHA-256 is stored (prefs "pin_salt", "pin_hash"), never the PIN.
// 5 wrong tries lock the pad for 30 s, then 60, 120 ... capped at 10 min; the counter ("pin_fail")
// survives a reboot. There is deliberately no serial/BLE command to reset the PIN: erase prefs
// (reflash with "Erase all flash") to start over.
// The PIN only gates the on-screen view: NVS is not encrypted, so someone with the board and a
// USB cable could still read the ingest key from flash.
// Widgets are created on open and deleted on exit; secret text never stays in a label after leaving.
// The device key is never shown.
// =====================================================================
#include <mbedtls/sha256.h>
#include <esp_random.h>

enum SxPage { SX_CREATE1, SX_CREATE2, SX_ENTER, SX_LIST, SX_DETAIL };
#define SX_CLOSE 100
#define SX_IDLE_MS 45000UL

static bool sxOn = false;
static int sxPage = -1, sxPending = -1;
static lv_obj_t *sxBody = nullptr, *sxDot[6], *sxMsg = nullptr, *sxPad = nullptr;
static char sxPin[8] = "", sxFirst[8] = "", sxNote[64] = "";
static uint32_t sxFails = 0, sxLockUntil = 0;
static int sxItem = 0; static bool sxQr = true;

bool secretsActive() { return sxOn; }

static void sxWipe() { memset(sxPin, 0, sizeof sxPin); memset(sxFirst, 0, sizeof sxFirst); }
static uint32_t sxLockSecs(uint32_t f) { return f < 5 ? 0 : min(600UL, 30UL << min(f - 5, 5UL)); }
static bool sxLocked() { return sxLockUntil && (int32_t)(sxLockUntil - millis()) > 0; }
static bool sxHasPin() { return prefs.getString("pin_hash", "").length() == 64; }

static void sxHash(const char *salt, const char *pin, char out[65]) {
  char in[48]; unsigned char h[32];
  int n = snprintf(in, sizeof in, "zi:%s:%s", salt, pin);
  mbedtls_sha256((const unsigned char *)in, n, h, 0);
  memset(in, 0, sizeof in);
  for (int i = 0; i < 32; i++) sprintf(out + 2 * i, "%02x", h[i]);
  out[64] = 0;
}

// value i: 0 relay URL, 1 ingest key, 2 Teams URL, 3 calendar URL. grouped: key in groups of 4.
static bool sxValue(int i, char *out, size_t n, bool grouped) {
  out[0] = 0;
  String url = prefs.getString("r_url", ""), id = prefs.getString("r_id", "");
  if (i == 0) { if (!url.length()) return false; strlcpy(out, url.c_str(), n); return true; }
  if (i == 2 || i == 3) { if (!url.length() || !id.length()) return false; snprintf(out, n, "%s/v1/d/%s/%s", url.c_str(), id.c_str(), i == 2 ? "teams" : "calendar"); return true; }
  String k = prefs.getString("r_ingest", "");
  if (!k.length()) return false;
  if (!grouped) { strlcpy(out, k.c_str(), n); return true; }
  size_t o = 0; const char *p = k.c_str();
  if (!strncmp(p, "zin_", 4)) { o = strlcpy(out, "zin_ ", n); p += 4; }
  for (int c = 0; *p && o + 2 < n; c++, p++) { if (c && c % 4 == 0) out[o++] = ' '; out[o++] = *p; }
  out[o] = 0;
  return true;
}
static const char *SX_NAME[4] = {"Relay address", "Ingest key", "Teams presence URL", "Calendar URL"};

// ---------------------------------------------------------------- events (deferred page changes)
static void onSxBack(lv_event_t *e) { sxPending = sxPage == SX_DETAIL ? SX_LIST : SX_CLOSE; }
static void onSxCard(lv_event_t *e) { sxItem = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e)); sxQr = true; sxPending = SX_DETAIL; }
static void onSxToggleQr(lv_event_t *e) { sxQr = !sxQr; sxPending = SX_DETAIL; }

static void sxShowDots() {
  int n = strlen(sxPin);
  for (int i = 0; i < 6; i++) if (sxDot[i]) {
    lv_obj_set_style_bg_opa(sxDot[i], i < n ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(sxDot[i], i < 4 || i < n ? LV_OPA_COVER : 110, 0);
  }
}
static void sxSetMsg(const char *m, uint32_t c) { if (sxMsg) { lv_obj_set_style_text_color(sxMsg, lv_color_hex(c), 0); setTxt(sxMsg, m); } }

static void sxSubmit() {
  int n = strlen(sxPin);
  if (n < 4) { sxSetMsg("Use 4 to 6 digits", 0xffb800); return; }
  if (sxPage == SX_CREATE1) { strlcpy(sxFirst, sxPin, sizeof sxFirst); memset(sxPin, 0, sizeof sxPin); sxNote[0] = 0; sxPending = SX_CREATE2; return; }
  if (sxPage == SX_CREATE2) {
    if (strcmp(sxFirst, sxPin)) { sxWipe(); strlcpy(sxNote, "Those didn't match. Start again.", sizeof sxNote); sxPending = SX_CREATE1; return; }
    char salt[17], h[65];
    snprintf(salt, sizeof salt, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
    sxHash(salt, sxPin, h);
    prefs.putString("pin_salt", salt); prefs.putString("pin_hash", h); prefs.putUInt("pin_fail", 0);
    sxFails = 0; sxLockUntil = 0; sxWipe(); memset(h, 0, sizeof h);
    emit("{\"event\":\"secrets\",\"pin\":\"created\"}");
    sxPending = SX_LIST; return;
  }
  if (sxPage == SX_ENTER) {
    if (sxLocked()) return;
    char h[65]; sxHash(prefs.getString("pin_salt", "").c_str(), sxPin, h);
    String want = prefs.getString("pin_hash", "");
    uint8_t diff = want.length() == 64 ? 0 : 1;
    for (int i = 0; i < 64 && i < (int)want.length(); i++) diff |= (uint8_t)(h[i] ^ want[i]);
    memset(h, 0, sizeof h); sxWipe();
    if (!diff) { sxFails = 0; sxLockUntil = 0; prefs.putUInt("pin_fail", 0); sxPending = SX_LIST; return; }
    sxFails++; prefs.putUInt("pin_fail", sxFails);
    char m[48];
    if (sxFails >= 5) { sxLockUntil = millis() + sxLockSecs(sxFails) * 1000UL; snprintf(m, sizeof m, "Locked for %lu s", (unsigned long)sxLockSecs(sxFails)); }
    else snprintf(m, sizeof m, "Wrong PIN, %lu %s left", (unsigned long)(5 - sxFails), 5 - sxFails == 1 ? "try" : "tries");
    emit("{\"event\":\"secrets\",\"pin\":\"wrong\"}");
    sxShowDots(); sxSetMsg(m, 0xff8a7a);
  }
}
static void onSxKey(lv_event_t *e) {
  int k = (int)(intptr_t)lv_obj_get_user_data((lv_obj_t *)lv_event_get_current_target(e));
  if (sxPage == SX_ENTER && sxLocked()) return;
  int n = strlen(sxPin);
  if (k >= 0 && k <= 9) { if (n < 6) { sxPin[n] = '0' + k; sxPin[n + 1] = 0; } }
  else if (k == 10) { if (n) sxPin[n - 1] = 0; }
  else if (k == 11) { sxSubmit(); return; }
  sxShowDots();
  if (sxMsg && sxPage != SX_ENTER) sxSetMsg(sxNote, 0xffb800);
}

// ---------------------------------------------------------------- pages
static void sxPinPage(const char *prompt) {
  lv_obj_set_layout(sxBody, LV_LAYOUT_NONE);
  lv_obj_t *p = mkLabel(sxBody, &lv_font_montserrat_16, C_WHITE, prompt);
  lv_obj_set_width(p, 220); lv_obj_set_style_text_align(p, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_pos(p, 0, 2);
  for (int i = 0; i < 6; i++) {
    sxDot[i] = mkBox(sxBody, 43 + i * 24, 30, 14, 14, C_WHITE, 7);
    lv_obj_set_style_border_color(sxDot[i], lv_color_hex(C_WHITE), 0); lv_obj_set_style_border_width(sxDot[i], 2, 0);
  }
  sxMsg = mkLabel(sxBody, &lv_font_montserrat_12, 0xffb800, sxNote);
  fitLine(sxMsg, 220); lv_obj_set_style_text_align(sxMsg, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_pos(sxMsg, 0, 52);
  static const char *K[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", LV_SYMBOL_BACKSPACE, "0", LV_SYMBOL_OK};
  static const int8_t V[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0, 11};
  for (int i = 0; i < 12; i++) {
    bool ok = V[i] == 11, del = V[i] == 10;
    lv_obj_t *b = mkButton(sxBody, (i % 3) * 75, 74 + (i / 3) * 50, 70, 46, ok ? C_BLUE : del ? C_CHIP : C_CARD, 0, 10, NULL, 0, onSxKey);
    lv_obj_set_user_data(b, (void *)(intptr_t)V[i]);
    lv_obj_t *l = mkLabel(b, &lv_font_montserrat_24, C_WHITE, K[i]); lv_obj_center(l);
  }
  sxShowDots();
}

static void sxShow(int p) {
  lv_obj_clean(sxBody);                         // deletes every label holding secret text
  for (int i = 0; i < 6; i++) sxDot[i] = nullptr;
  sxMsg = nullptr;
  lv_obj_scroll_to_y(sxBody, 0, LV_ANIM_OFF);
  sxPage = p;
  memset(sxPin, 0, sizeof sxPin);
  char v[176];

  switch (p) {
    case SX_CREATE1: sxPinPage("Create a PIN (4-6 digits)"); break;
    case SX_CREATE2: sxPinPage("Enter the same PIN again"); break;
    case SX_ENTER:   sxNote[0] = 0; sxPinPage("Enter PIN"); secretsUpdate(); break;
    case SX_LIST: {
      lv_obj_set_layout(sxBody, LV_LAYOUT_FLEX);
      lv_obj_set_flex_flow(sxBody, LV_FLEX_FLOW_COLUMN);
      bool any = false;
      for (int i = 0; i < 4; i++) {
        if (!sxValue(i, v, sizeof v, true)) continue;
        any = true;
        lv_obj_t *c = mkButton(sxBody, 0, 0, 220, LV_SIZE_CONTENT, C_CARD, 0, 11, NULL, 0, onSxCard);
        lv_obj_set_user_data(c, (void *)(intptr_t)i);
        lv_obj_set_style_pad_all(c, 10, 0);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_row(c, 4, 0);
        char t[64];
        if (i == 1) snprintf(t, sizeof t, "Ingest key  -  device %.20s", prefs.getString("r_id", "").c_str());
        else snprintf(t, sizeof t, "%s", SX_NAME[i]);
        lv_obj_t *tl = mkLabel(c, &lv_font_montserrat_12, C_MUTED, t); fitLine(tl, 200);
        lv_obj_t *vl = mkLabel(c, &lv_font_unscii_16, C_WHITE, v);
        lv_label_set_long_mode(vl, LV_LABEL_LONG_WRAP); lv_obj_set_width(vl, 200);
        if (i == 1) { lv_obj_t *h = mkLabel(c, &lv_font_montserrat_12, C_MUTED, "Header: x-zirwos-key"); fitLine(h, 200); }
      }
      if (!any) {
        lv_obj_t *e = mkLabel(sxBody, &lv_font_montserrat_14, C_WHITE, "Nothing stored yet.\n\nOn your PC run\nindicate-setup.ps1 -RelayOnly\nto send the relay address and\ningest key to this Indicate.");
        lv_obj_set_width(e, 220); lv_label_set_long_mode(e, LV_LABEL_LONG_WRAP);
      } else {
        lv_obj_t *h = mkLabel(sxBody, &lv_font_montserrat_12, C_MUTED, "Tap a card for a QR code.\nHides itself after 45 s.");
        lv_obj_set_width(h, 220); lv_label_set_long_mode(h, LV_LABEL_LONG_WRAP);
      }
      break;
    }
    case SX_DETAIL: {
      lv_obj_set_layout(sxBody, LV_LAYOUT_NONE);
      if (!sxValue(sxItem, v, sizeof v, sxItem == 1)) { sxPending = SX_LIST; break; }
      lv_obj_t *tap = mkBox(sxBody, 0, 0, 220, SCREEN_H - 46, C_BG, 0);    // tap anywhere: QR on/off
      lv_obj_set_style_bg_opa(tap, LV_OPA_TRANSP, 0);
      lv_obj_add_flag(tap, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_add_event_cb(tap, onSxToggleQr, LV_EVENT_CLICKED, NULL);
      lv_obj_t *t = mkLabel(tap, &lv_font_montserrat_14, C_MUTED, SX_NAME[sxItem]); fitLine(t, 220);
      int avail = (SCREEN_H - 46) - 22 - (sxQr ? 166 : 22);
      static const lv_font_t *F[] = {&lv_font_montserrat_28, &lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_16, &lv_font_montserrat_14};
      const lv_font_t *f = F[4];
      for (int i = 0; i < 5; i++) {
        lv_point_t sz; lv_text_get_size(&sz, v, F[i], 0, 0, 220, LV_TEXT_FLAG_NONE);
        if (sz.y <= avail) { f = F[i]; break; }
      }
      lv_obj_t *vl = mkLabel(tap, f, C_WHITE, v);
      lv_label_set_long_mode(vl, LV_LABEL_LONG_WRAP); lv_obj_set_width(vl, 220); lv_obj_set_pos(vl, 0, 22);
#if LV_USE_QRCODE
      if (sxQr) {
        char raw[176]; sxValue(sxItem, raw, sizeof raw, false);
        lv_obj_t *qbg = mkBox(tap, 38, SCREEN_H - 46 - 160, 144, 144, C_WHITE, 6);
        lv_obj_t *qr = lv_qrcode_create(qbg);
        lv_qrcode_set_size(qr, 132);
        lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
        lv_qrcode_set_light_color(qr, lv_color_hex(0xffffff));
        lv_qrcode_update(qr, raw, strlen(raw));
        lv_obj_center(qr);
        memset(raw, 0, sizeof raw);
      }
#endif
      lv_obj_t *h = mkLabel(tap, &lv_font_montserrat_12, C_MUTED, sxQr ? "" : "Tap to show the QR code");
      lv_obj_set_pos(h, 0, SCREEN_H - 46 - 16);
      break;
    }
  }
  memset(v, 0, sizeof v);
}

// ---------------------------------------------------------------- public
void buildSecrets() {
  lv_obj_t *s = scr[V_SECRETS] = mkScreen();
  lv_obj_t *back = mkButton(s, 6, 4, 74, 28, C_CHIP, 0, 14, NULL, 0, onSxBack);
  lv_obj_t *bl = mkLabel(back, &lv_font_montserrat_14, C_WHITE, LV_SYMBOL_LEFT "  Back"); lv_obj_center(bl);
  lv_obj_set_ext_click_area(back, 8);
  lv_obj_t *t = mkLabel(s, &lv_font_montserrat_20, C_WHITE, "Secrets");
  lv_obj_align(t, LV_ALIGN_TOP_RIGHT, -10, 8);
  sxBody = lv_obj_create(s);
  lv_obj_remove_style_all(sxBody);
  lv_obj_set_pos(sxBody, 0, 38); lv_obj_set_size(sxBody, SCREEN_W, SCREEN_H - 38);
  lv_obj_set_style_pad_hor(sxBody, 10, 0); lv_obj_set_style_pad_bottom(sxBody, 8, 0);
  lv_obj_set_style_pad_row(sxBody, 8, 0);
  lv_obj_set_scroll_dir(sxBody, LV_DIR_VER);
  sxFails = prefs.getUInt("pin_fail", 0);
  if (sxFails >= 5) sxLockUntil = millis() + sxLockSecs(sxFails) * 1000UL;   // lockout survives a reboot
}

void secretsOpen() {
  if (sxOn) return;
  sxOn = true; sxPage = -1; sxNote[0] = 0;
  sxPending = sxHasPin() ? SX_ENTER : SX_CREATE1;
  lastTouchMs = millis();
}

void secretsClose() {
  lv_obj_clean(sxBody);
  for (int i = 0; i < 6; i++) sxDot[i] = nullptr;
  sxMsg = nullptr; sxWipe(); sxNote[0] = 0;
  sxOn = false; sxPage = -1; sxPending = -1;
  openForced(V_MENU);
}

void secretsUpdate() {
  if (!sxOn || sxPage != SX_ENTER || !sxMsg) return;
  if (sxLocked()) {
    char m[48]; snprintf(m, sizeof m, "Too many tries. Wait %lu s", (unsigned long)((sxLockUntil - millis() + 999) / 1000));
    sxSetMsg(m, 0xff8a7a);
  } else if (sxLockUntil) { sxLockUntil = 0; sxSetMsg("Try again", C_MUTED); }
}

void secretsLoop() {
  if (!sxOn) return;
  if (sxPending >= 0) {
    int p = sxPending; sxPending = -1;
    if (p == SX_CLOSE) { secretsClose(); return; }
    sxShow(p);
  }
  if (millis() - lastTouchMs > SX_IDLE_MS) secretsClose();
}

// {"get":"secrets"} for bench checks: never returns a value, only what is stored and the page.
void secretsCommand(JsonDocument &doc) {
  if (doc["get"] != "secrets") return;
  static const char *P[] = {"create1", "create2", "enter", "list", "detail"};
  char b[200];
  snprintf(b, sizeof b, "{\"secrets\":{\"open\":%s,\"page\":\"%s\",\"pin_set\":%s,\"fails\":%lu,\"locked_s\":%lu,\"ingest\":%s,\"qr\":%s}}",
           sxOn ? "true" : "false", sxPage >= 0 && sxPage <= SX_DETAIL ? P[sxPage] : "none", sxHasPin() ? "true" : "false",
           (unsigned long)sxFails, sxLocked() ? (unsigned long)((sxLockUntil - millis()) / 1000) : 0UL,
           prefs.getString("r_ingest", "").length() ? "true" : "false", LV_USE_QRCODE ? "true" : "false");
  emit(b);
}
