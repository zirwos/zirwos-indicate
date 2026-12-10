// =====================================================================
// wifi_multi.ino  -  several saved Wi-Fi networks, joins the strongest one in range (1.4.0)
//
// Hooks in the main sketch:
//   setup():  wmBegin();     after prefs.begin(...)   (loads the list, moves the old single network in)
//   loop():   wmLoop();      non-blocking: scan -> pick strongest known -> connect -> NTP
// The Wi-Fi screen calls wmAdd() after a connection works, wmForget(), wmKick(), wmCount()/wmSsid().
//
// Storage (prefs "zi"): "w_n" = count, "w<i>s" = SSID, "w<i>p" = password, slot 0 = most recently used.
// Passwords are never printed, emitted or logged.
// =====================================================================
#include "esp_sntp.h"

#define WM_MAX            5
#define WM_CONNECT_MS     15000UL
#define WM_RETRY_MS       30000UL
#define WM_SCAN_MS        20000UL

enum WmState { WM_IDLE, WM_SCANNING, WM_CONNECTING, WM_UP, WM_WAIT };
static char wmS[WM_MAX][33]; static char wmP[WM_MAX][64]; static int wmN = 0;
static int wmState = WM_IDLE; static uint32_t wmT = 0;
static int8_t wmOrder[WM_MAX]; static int wmOrderN = 0, wmTry = 0;   // candidates from the last scan, strongest first
static int wmCur = -1;                                                // slot being tried / connected
static volatile bool wmGotIp = false;
volatile bool ntpSynced = false;

int wmCount() { return wmN; }
const char *wmSsid(int i) { return (i >= 0 && i < wmN) ? wmS[i] : ""; }
int wmFind(const char *ssid) { for (int i = 0; i < wmN; i++) if (!strcmp(wmS[i], ssid)) return i; return -1; }
bool wmHasPass(int i) { return i >= 0 && i < wmN && wmP[i][0]; }
const char *wmPass(int i) { return (i >= 0 && i < wmN) ? wmP[i] : ""; }   // for the Wi-Fi screen only; never shown

// Slightly below full transmit power: smaller current peaks while joining, so a weak USB supply
// doesn't dip low enough to reset the board. Plenty for a desk light.
static void wmTxPower() { WiFi.setTxPower(safeMode ? WIFI_POWER_8_5dBm : WIFI_POWER_15dBm); }

static void wmSave() {
  prefs.putUChar("w_n", wmN);
  char k[6];
  for (int i = 0; i < WM_MAX; i++) {
    snprintf(k, sizeof k, "w%ds", i);
    if (i < wmN) prefs.putString(k, wmS[i]); else prefs.remove(k);
    snprintf(k, sizeof k, "w%dp", i);
    if (i < wmN) prefs.putString(k, wmP[i]); else prefs.remove(k);
  }
}

// Newest goes to slot 0; an SSID already saved is moved up with the new password; past WM_MAX the oldest drops.
void wmAdd(const char *ssid, const char *pass) {
  if (!ssid || !*ssid) return;
  int at = wmFind(ssid);
  if (at < 0) { if (wmN < WM_MAX) wmN++; at = wmN - 1; }   // new: a free slot, or the oldest is replaced
  for (int i = at; i > 0; i--) { memcpy(wmS[i], wmS[i - 1], 33); memcpy(wmP[i], wmP[i - 1], 64); }
  strlcpy(wmS[0], ssid, 33); strlcpy(wmP[0], pass ? pass : "", 64);
  wmSave();
  wmCur = WiFi.status() == WL_CONNECTED ? wmFind(WiFi.SSID().c_str()) : -1;
}

void wmForget(int i) {
  if (i < 0 || i >= wmN) return;
  bool wasCur = WiFi.status() == WL_CONNECTED && WiFi.SSID() == String(wmS[i]);
  for (int k = i; k < wmN - 1; k++) { memcpy(wmS[k], wmS[k + 1], 33); memcpy(wmP[k], wmP[k + 1], 64); }
  wmN--; memset(wmS[wmN], 0, 33); memset(wmP[wmN], 0, 64);
  wmSave();
  char ev[48]; snprintf(ev, sizeof ev, "{\"event\":\"wifi_forget\",\"saved\":%d}", wmN); emit(ev);
  if (wasCur) { WiFi.disconnect(false); wmState = WM_IDLE; wmT = 0; }
}

// Try one saved network right now (Wi-Fi screen "Connect now", {"wifi":...} command).
void wmConnectSlot(int i) {
  if (i < 0 || i >= wmN) return;
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  WiFi.begin(wmS[i], wmP[i][0] ? wmP[i] : nullptr);
  wmTxPower();
  wmCur = i; wmOrderN = 0; wmTry = 0; wmState = WM_CONNECTING; wmT = millis();
  emit("{\"event\":\"wifi\",\"state\":\"connecting\"}");
}

// Forget the current plan and look for the strongest saved network again.
void wmKick() { if (WiFi.status() != WL_CONNECTED) { wmState = WM_IDLE; wmT = 0; } }

void wmBegin() {
  wmN = constrain((int)prefs.getUChar("w_n", 0), 0, WM_MAX);
  char k[6];
  for (int i = 0; i < wmN; i++) {
    snprintf(k, sizeof k, "w%ds", i); strlcpy(wmS[i], prefs.getString(k, "").c_str(), 33);
    snprintf(k, sizeof k, "w%dp", i); strlcpy(wmP[i], prefs.getString(k, "").c_str(), 64);
  }
  String old = prefs.getString("ssid", "");   // firmware <= 1.3.0 kept one network
  if (old.length()) { wmAdd(old.c_str(), prefs.getString("pass", "").c_str()); prefs.remove("ssid"); prefs.remove("pass"); }
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);               // this module picks the network
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t) { wmGotIp = true; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  sntp_set_time_sync_notification_cb([](struct timeval *) { ntpSynced = true; });
  if (wmN) WiFi.mode(WIFI_STA);
  wmState = WM_IDLE; wmT = 0;
}

static void wmTryNext() {
  while (wmTry < wmOrderN) {
    int i = wmOrder[wmTry++];
    if (i < wmN) { WiFi.disconnect(false); WiFi.begin(wmS[i], wmP[i][0] ? wmP[i] : nullptr); wmTxPower(); wmCur = i; wmState = WM_CONNECTING; wmT = millis(); return; }
  }
  wmState = WM_WAIT; wmT = millis();
}

void wmLoop() {
  if (wmGotIp) {                               // any connection (screen, command or ours): clock over NTP
    wmGotIp = false;
    // Time servers by address, never by name. Arduino core 3.3.12 clears the DNS cache without the lwIP
    // lock on the first lookup after connecting; with an NTP name still resolving, that asserts and reboots
    // the board (the crash loop seen on a network where NTP lookups were slow). Google and Cloudflare time.
    configTzTime(tzStr, "216.239.35.0", "162.159.200.1", "216.239.35.4");
  }
  if (ntpSynced && !timeValid) timeValid = true;
  if (wifiUiActive()) return;                  // the Wi-Fi screen drives the radio while it is open
  if (millis() < 3000) return;                 // let the supply settle after the screen and lamps start
  bool up = WiFi.status() == WL_CONNECTED;
  if (up) {
    if (wmState != WM_UP) {
      int i = wmFind(WiFi.SSID().c_str());
      if (i > 0) { char s[33], p[64]; strlcpy(s, wmS[i], 33); strlcpy(p, wmP[i], 64); wmAdd(s, p); memset(p, 0, sizeof p); }   // most recent first
      wmCur = wmFind(WiFi.SSID().c_str()); wmState = WM_UP;
      JsonDocument d; d["event"] = "wifi"; d["state"] = "connected"; d["ssid"] = WiFi.SSID(); d["rssi"] = WiFi.RSSI(); d["by"] = "auto";
      String s; serializeJson(d, s); emit(s.c_str());
    }
    return;
  }
  if (wmN == 0) { wmState = WM_IDLE; return; }
  switch (wmState) {
    case WM_UP:                                // dropped: look again
      emit("{\"event\":\"wifi\",\"state\":\"lost\"}");
      wmState = WM_IDLE; wmT = 0; break;
    case WM_IDLE:
      if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
      WiFi.disconnect(false);
      if (WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED) { wmState = WM_WAIT; wmT = millis() - WM_RETRY_MS + 3000; break; }
      wmState = WM_SCANNING; wmT = millis(); break;
    case WM_SCANNING: {
      int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING && millis() - wmT < WM_SCAN_MS) break;
      wmOrderN = 0; wmTry = 0;
      if (n > 0) {                             // known networks in range, strongest first
        int8_t best[WM_MAX]; for (int i = 0; i < WM_MAX; i++) best[i] = -128;
        for (int k = 0; k < n; k++) { int i = wmFind(WiFi.SSID(k).c_str()); if (i >= 0 && WiFi.RSSI(k) > best[i]) best[i] = WiFi.RSSI(k); }
        for (int pass = 0; pass < wmN; pass++) {
          int bi = -1; for (int i = 0; i < wmN; i++) if (best[i] > -128 && (bi < 0 || best[i] > best[bi])) bi = i;
          if (bi < 0) break;
          wmOrder[wmOrderN++] = bi; best[bi] = -128;
        }
      }
      WiFi.scanDelete();
      if (wmOrderN == 0) wmOrder[wmOrderN++] = 0;   // nothing seen (hidden network?): try the most recent anyway
      wmTryNext(); break;
    }
    case WM_CONNECTING: {
      wl_status_t st = WiFi.status();
      uint32_t el = millis() - wmT;
      if (el > WM_CONNECT_MS || (el > 4000 && (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL))) wmTryNext();
      break;
    }
    case WM_WAIT:
      if (millis() - wmT > WM_RETRY_MS) wmState = WM_IDLE;
      break;
  }
}

// {"wifi":{"ssid":..,"pass":..}} saves and joins; {"wifi_forget":"name"}; {"get":"wifi_list"} (names only, never passwords)
void wmCommand(JsonDocument &doc) {
  if (doc["wifi"].is<JsonObject>()) {
    const char *s = doc["wifi"]["ssid"] | "";
    if (*s) { wmAdd(s, doc["wifi"]["pass"] | ""); wmConnectSlot(0); }
  }
  if (doc["wifi_forget"].is<const char *>()) wmForget(wmFind(doc["wifi_forget"]));
  if (doc["get"] == "wifi_list") {
    JsonDocument o; JsonArray a = o["wifi_list"]["saved"].to<JsonArray>();
    for (int i = 0; i < wmN; i++) a.add(wmS[i]);
    o["wifi_list"]["connected"] = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
    o["wifi_list"]["rssi"] = WiFi.status() == WL_CONNECTED ? (int)WiFi.RSSI() : 0;
    o["wifi_list"]["max"] = WM_MAX;
    o["wifi_list"]["ntp"] = (bool)ntpSynced;
    String out; serializeJson(o, out); emit(out.c_str());
  }
}
