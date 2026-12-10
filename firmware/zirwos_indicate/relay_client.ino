// =====================================================================
// relay_client.ino  -  Zirwos Indicate cloud relay client
//
// Separate module (Arduino joins every .ino in this folder into one sketch).
// Hooks in the main sketch:
//   setup():      relayBegin();            after prefs.begin(...)
//   loop():       relayLoop();
//   handleLine(): relayCommand(doc);       right after the Bluetooth pairing check
//   knock button: relayKnock(time);        (2.0.0) deliver a knock, retried until the relay has it
//
// A background task on core 0 does all network work:
//   GET  <url>/v1/d/<id>/poll   every few seconds (header x-zirwos-key: <device key>, If-None-Match)
//   POST <url>/v1/d/<id>/event  knocks, with retries; "nid" lets the relay drop duplicates
//   GET  <url>/v1/d/<id>/fw     a firmware update (ota.ino)
//   POST <url>/v1/d/<id>/state  the board's settings, whenever they change
// Poll answers are ordinary protocol keys (status, src, note, meeting, next, demo) plus "notes",
// "t" (server time), "fw" (update on offer) and "reboot". State is handed to the main loop through
// a queue and fed to handleLine(), so no network call ever blocks the screen.
//
// Configure once over USB serial or Bluetooth (never put keys in source code):
//   {"relay":{"url":"https://zirwos-indicate-relay.<you>.workers.dev","id":"indicate-01","key":"zdv_..."}}
//   {"relay":null}          forget it
//   {"get":"relay"}         show url, id, last result (never the key)
//   {"relay":{"poll":5}}    poll every 5 s (3..120, default 10)
// =====================================================================
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#define RELAY_POLL_DEFAULT_S 10
#define KNOCK_GIVE_UP_MS     900000UL    // 15 min

static SemaphoreHandle_t relayMx = nullptr;
static QueueHandle_t relayQ = nullptr;           // char* lines, freed by relayLoop()
static String relayUrl, relayId, relayKey, relayEtag;
static volatile uint32_t relayPollS = RELAY_POLL_DEFAULT_S;
static volatile int relayLastCode = 0;
static volatile uint32_t relayLastOkMs = 0;
static volatile bool relayKick = false;
static volatile bool relayGotOk = false;         // set by task, consumed by loop
static volatile bool relayEverOk = false;
static volatile bool relayRebootAsked = false;
static volatile uint32_t relayRebootId = 0;
static uint32_t relayNoteSeen = 0;
static char relaySrc[16] = "";
static char relayErr[96] = "";

// The knock waiting to be delivered (one: the board allows a knock every 5 minutes).
volatile int relayKnockState = KN_NONE;
static volatile bool knockPending = false;
static long knockAt = 0;
static uint32_t knockNid = 0, knockStartMs = 0, knockNextMs = 0, knockWaitMs = 2000;

// The board's settings, waiting to be reported.
static String stateBody;
static volatile bool statePending = false;
static uint32_t stateNextMs = 0;

// 1.4.0: reports whether the line really reached the main loop. Before, a full queue (8 lines: a state
// plus a burst of notes) or a failed strdup dropped the state line silently while the new ETag was still
// stored, so every later poll got "304 Not Modified" and the calendar stayed stale until a reboot.
static bool relayEnqueue(const String &s) {
  char *p = strdup(s.c_str());
  if (!p) return false;
  if (xQueueSend(relayQ, &p, pdMS_TO_TICKS(1000)) != pdTRUE) { free(p); return false; }
  return true;
}
#define RELAY_FULL_EVERY_MS   300000UL    // ask for the whole state (no ETag) every 5 min anyway
#define RELAY_WIFI_KICK_MS    300000UL    // Wi-Fi up but no good answer for 5 min: rejoin Wi-Fi
#define RELAY_RESTART_MS      900000UL    // it worked before and has been silent 15 min (or a poll stuck 90 s): restart when idle
static volatile uint32_t relayInFlightMs = 0;    // when the current request started (0 = none)
static volatile uint32_t relayFails = 0, relayDropped = 0;
static uint32_t relayFullMs = 0;

bool relayAnswered() { return relayEverOk; }

static String urlEncode(const char *s) {
  String o;
  for (; *s; s++) {
    if (isalnum((unsigned char)*s) || *s == '.' || *s == '-') o += *s;
    else { char h[4]; snprintf(h, sizeof h, "%%%02X", (unsigned char)*s); o += h; }
  }
  return o;
}

static void relayTlsSetup(WiFiClientSecure &tls) {
  tls.setInsecure();   // key-authenticated, not certificate-pinned (firmware updates are signed). Pin a CA before selling.
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  tls.setTimeout(8000);   // core 3.x: milliseconds
#else
  tls.setTimeout(8);      // core 2.x: seconds
#endif
  tls.setHandshakeTimeout(10);  // seconds
}

static void relayNoteError(int code, WiFiClientSecure &tls) {
  relayLastCode = code;
  if (code < 0) { char e[64] = ""; tls.lastError(e, sizeof e); snprintf(relayErr, sizeof relayErr, "%s | tls: %s", HTTPClient::errorToString(code).c_str(), e); } else relayErr[0] = 0;
}

static void relaySendKnock(const String &url, const String &id, const String &key) {
  char body[96];
  xSemaphoreTake(relayMx, portMAX_DELAY);
  uint32_t nid = knockNid;
  snprintf(body, sizeof body, "{\"event\":\"knock\",\"at\":%ld,\"nid\":\"%08lx\"}", knockAt, (unsigned long)nid);
  xSemaphoreGive(relayMx);
  int code = -1; String answer;
  {
    WiFiClientSecure tls; relayTlsSetup(tls);
    HTTPClient http;
    if (http.begin(tls, url + "/v1/d/" + id + "/event")) {
      http.setTimeout(15000);                       // the relay forwards to Teams before it answers
      http.addHeader("x-zirwos-key", key);
      http.addHeader("content-type", "application/json");
      relayInFlightMs = millis() | 1;
      code = http.POST((uint8_t *)body, strlen(body));
      relayInFlightMs = 0;
      relayNoteError(code, tls);
      if (code == 200) answer = http.getString();
      http.end();
    }
  }
  xSemaphoreTake(relayMx, portMAX_DELAY);
  bool same = nid == knockNid;                      // a newer knock may have replaced this one
  if (same && code == 200) {
    JsonDocument d;
    const char *fwd = !deserializeJson(d, answer) ? (d["fwd"] | "") : "";
    knockPending = false;
    relayKnockState = !strcmp(fwd, "pending") ? KN_QUEUED : KN_DELIVERED;
  } else if (same) {
    knockNextMs = millis() + knockWaitMs;
    knockWaitMs = min(knockWaitMs * 2, (uint32_t)30000);
    if (millis() - knockStartMs > 20000UL) relayKnockState = KN_FAILED;   // tell the visitor; keep trying quietly
  }
  xSemaphoreGive(relayMx);
}

// 2.0.0: tell the relay what the board is set to, so the web app shows the real values.
static void relaySendState(const String &url, const String &id, const String &key) {
  xSemaphoreTake(relayMx, portMAX_DELAY);
  String body = stateBody;
  xSemaphoreGive(relayMx);
  int code = -1;
  {
    WiFiClientSecure tls; relayTlsSetup(tls);
    HTTPClient http;
    if (http.begin(tls, url + "/v1/d/" + id + "/state")) {
      http.setTimeout(8000);
      http.addHeader("x-zirwos-key", key);
      http.addHeader("content-type", "application/json");
      relayInFlightMs = millis() | 1;
      code = http.POST((uint8_t *)body.c_str(), body.length());
      relayInFlightMs = 0;
      relayNoteError(code, tls);
      http.end();
    }
  }
  xSemaphoreTake(relayMx, portMAX_DELAY);
  if (code == 200 && body == stateBody) statePending = false;
  else stateNextMs = millis() + (code == 200 ? 0 : 30000);
  xSemaphoreGive(relayMx);
}

static void relayPoll(const String &url, const String &id, const String &key, String etag, uint32_t seen) {
  if (!relayFullMs || millis() - relayFullMs > RELAY_FULL_EVERY_MS) { etag = ""; relayFullMs = millis(); }
  WiFiClientSecure tls; relayTlsSetup(tls);
  HTTPClient http;
  String full = url + "/v1/d/" + id + "/poll?n=" + String(seen) + "&fw=" FW_VERSION "&rssi=" + String(WiFi.RSSI()) +
                "&up=" + String(millis() / 1000) + "&heap=" + String(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024) +
                "&rr=" + urlEncode(resetName) + (safeMode ? "&safe=1" : "") + (relayRebootId ? "&rb=" + String(relayRebootId) : String(""));
  if (crashInfo[0]) full += "&crash=" + urlEncode(crashInfo);
  if (!http.begin(tls, full)) { relayLastCode = -1; relayFails++; return; }
  http.setTimeout(8000);
  http.addHeader("x-zirwos-key", key);
  if (etag.length()) http.addHeader("If-None-Match", etag);
  const char *hdrs[] = {"ETag"};
  http.collectHeaders(hdrs, 1);
  relayInFlightMs = millis() | 1;
  int code = http.GET();
  relayInFlightMs = 0;
  if (code != 200 && code != 304) relayFails++;
  relayNoteError(code, tls);
  if (code == 200 && http.getSize() < 65536) {
    String body = http.getString();
    String newTag = http.header("ETag");
    JsonDocument doc;
    if (!deserializeJson(doc, body)) {
      uint32_t maxSeen = seen;
      JsonDocument notesDoc; notesDoc.set(doc["notes"]);
      long t = doc["t"] | 0L;
      doc.remove("notes"); doc.remove("t");
      if (doc["fw"].is<JsonObject>()) otaOffer(doc["fw"]); else if (otaState == OTA_IDLE) otaOfferVer[0] = 0;
      doc.remove("fw");
      uint32_t rb = doc["reboot"] | 0; doc.remove("reboot");    // "Restart" pressed in the web app
      if (rb && rb != relayRebootId) { relayRebootId = rb; relayRebootAsked = true; }
      if (t > 1700000000) doc["_t"] = t;                   // relayLoop decides whether the clock needs it
      if (!doc["status"].is<const char *>()) doc["_nosrc"] = true;  // relay has no data yet: leave demo alone
      String line; serializeJson(doc, line);
      bool ok = relayEnqueue(line);                          // the state (calendar) first, notes after
      for (JsonObject n : notesDoc.as<JsonArray>()) {
        if (!ok) break;
        JsonDocument one;
        one["notify"]["src"] = n["src"] | "App";
        one["notify"]["from"] = n["from"] | "";
        one["notify"]["text"] = n["text"] | "";
        String nl; serializeJson(one, nl);
        if (!relayEnqueue(nl)) { ok = false; break; }
        uint32_t nid = n["id"] | 0; if (nid > maxSeen) maxSeen = nid;
      }
      xSemaphoreTake(relayMx, portMAX_DELAY);
      relayNoteSeen = maxSeen;
      relayEtag = ok ? newTag : String("");                 // not delivered: ask for everything again next time
      xSemaphoreGive(relayMx);
      if (!ok) relayDropped++;
      relayLastOkMs = millis(); relayGotOk = true; relayEverOk = true;
    }
  } else if (code == 304) {
    relayLastOkMs = millis(); relayGotOk = true; relayEverOk = true;
  }
  http.end();
}

static void relayTask(void *) {
  uint32_t last = 0;
  if (safeMode) vTaskDelay(pdMS_TO_TICKS(30000));     // let the board settle before any TLS traffic
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(200));
    if (knockPending && millis() - knockStartMs > KNOCK_GIVE_UP_MS) { knockPending = false; relayKnockState = KN_FAILED; }
    bool pollDue = relayKick || !last || millis() - last >= relayPollS * 1000UL;
    bool knockDue = knockPending && (int32_t)(millis() - knockNextMs) >= 0;
    bool stateDue = statePending && relayEverOk && (int32_t)(millis() - stateNextMs) >= 0;
    if (!pollDue && !knockDue && !stateDue && !otaPending()) continue;
    if (WiFi.status() != WL_CONNECTED) {
      if (knockPending && millis() - knockStartMs > 20000UL) relayKnockState = KN_FAILED;
      if (pollDue) { relayKick = false; last = millis(); }
      continue;
    }
    xSemaphoreTake(relayMx, portMAX_DELAY);
    String url = relayUrl, id = relayId, key = relayKey, etag = relayEtag;
    uint32_t seen = relayNoteSeen;
    xSemaphoreGive(relayMx);
    if (!url.length() || !id.length() || !key.length()) { relayKick = false; last = millis(); continue; }
    if (knockDue) relaySendKnock(url, id, key);
    else if (stateDue) relaySendState(url, id, key);
    else if (otaPending() && relayEverOk) otaRun(url, id, key);
    else if (pollDue) { relayKick = false; last = millis(); relayPoll(url, id, key, etag, seen); }
  }
}

void relayKnock(long at) {
  if (!relayUrl.length() || !relayId.length() || !relayKey.length()) { relayKnockState = KN_NONE; return; }
  xSemaphoreTake(relayMx, portMAX_DELAY);
  knockAt = at; knockNid = esp_random() | 1; knockStartMs = millis(); knockNextMs = millis(); knockWaitMs = 2000;
  knockPending = true; relayKnockState = KN_SENDING;
  prefs.putUInt("kn_id", knockNid); prefs.putLong("kn_at", at);       // survives a restart mid-send
  xSemaphoreGive(relayMx);
}

void relayBegin() {
  relayMx = xSemaphoreCreateMutex();
  relayQ = xQueueCreate(8, sizeof(char *));
  relayUrl = prefs.getString("r_url", "");
  relayId = prefs.getString("r_id", "");
  relayKey = prefs.getString("r_key", "");
  relayNoteSeen = prefs.getUInt("rn_seen", 0);   // survives reboots: a card already shown is not shown again after every restart
  relayRebootId = prefs.getUInt("rb_id", 0);
  relayPollS = constrain((int)prefs.getUInt("r_poll", RELAY_POLL_DEFAULT_S), 3, 120);
  uint32_t kid = prefs.getUInt("kn_id", 0);
  if (kid) {                                      // a knock that had not been delivered when the board restarted
    knockNid = kid; knockAt = prefs.getLong("kn_at", 0);
    knockStartMs = millis(); knockNextMs = millis(); knockPending = true;
  }
  xTaskCreatePinnedToCore(relayTask, "relay", 16384, nullptr, 1, nullptr, 0);
}

// Main loop: apply whatever the task fetched. Runs on the LVGL thread, so handleLine is safe.
void relayLoop() {
  char *p;
  while (relayQ && xQueueReceive(relayQ, &p, 0) == pdTRUE) {
    JsonDocument doc;
    if (!deserializeJson(doc, p)) {
      long t = doc["_t"] | 0L;
      if (t && (!timeValid || labs((long)nowT() - t) > 120)) doc["time"] = t;
      doc.remove("_t");
      bool empty = doc["_nosrc"] | false; doc.remove("_nosrc");
      if (empty) { doc.remove("meeting"); doc.remove("next"); doc.remove("demo"); doc.remove("agenda"); }
      if (doc["src"].is<const char *>()) strlcpy(relaySrc, doc["src"], sizeof relaySrc);
      String line; serializeJson(doc, line);
      if (line != "{}") handleLine(line.c_str(), false);
    }
    free(p);
  }
  static uint32_t savedSeen = 0xffffffffu;
  if (savedSeen == 0xffffffffu) savedSeen = relayNoteSeen;
  if (relayNoteSeen != savedSeen) { savedSeen = relayNoteSeen; prefs.putUInt("rn_seen", savedSeen); }
  static uint32_t stateChecked = 0; static String stateLast;
  if (millis() - stateChecked > 2000UL) {                  // changed on the board (or over USB)? report it
    stateChecked = millis();
    String now = settingsSnapshot();
    if (now != stateLast) {
      stateLast = now;
      xSemaphoreTake(relayMx, portMAX_DELAY);
      stateBody = now; statePending = true; stateNextMs = millis();
      xSemaphoreGive(relayMx);
    }
  }
  static bool knockStored = true;
  if (knockPending) knockStored = true;
  else if (knockStored) { knockStored = false; if (prefs.getUInt("kn_id", 0)) { prefs.remove("kn_id"); prefs.remove("kn_at"); } }
  if (relayRebootAsked && millis() - lastTouchMs > 15000UL && !setupOn && otaState == OTA_IDLE) {
    relayRebootAsked = false;
    prefs.putUInt("rb_id", relayRebootId);          // once per request
    emit("{\"event\":\"relay\",\"state\":\"restart\",\"why\":\"asked from the web app\"}");
    delay(100);
    ESP.restart();
  }
  if (relayGotOk) {   // keep the source "alive" on the Sources screen even when nothing changed (304)
    relayGotOk = false;
    if (relaySrc[0]) noteSource(!strcasecmp(relaySrc, "Outlook") ? "Teams" : relaySrc);
  }
  // Self-healing (1.4.0): a relay that stops answering used to stay stuck until someone rebooted.
  static uint32_t badSince = 0; static bool kicked = false;
  bool configured = relayUrl.length() && relayId.length() && relayKey.length();
  bool good = !configured || WiFi.status() != WL_CONNECTED || otaState != OTA_IDLE || (relayLastOkMs && millis() - relayLastOkMs < 60000UL);
  if (good) { badSince = 0; kicked = false; }
  else if (!badSince) badSince = millis();
  uint32_t bad = badSince ? millis() - badSince : 0;
  uint32_t inf = relayInFlightMs, nowm = millis();      // signed compare: the task may set it between the two reads
  int32_t infAge = inf ? (int32_t)(nowm - inf) : 0;
  bool hung = inf && infAge > 90000;
  if (bad > RELAY_WIFI_KICK_MS && !kicked) {
    kicked = true;
    emit("{\"event\":\"relay\",\"state\":\"rejoin_wifi\"}");
    WiFi.disconnect(false); wmKick();
  }
  // 2.0.0: "silent" only restarts if the relay answered at some point since boot. On a network that blocks
  // it, a restart changes nothing and used to repeat every 15 minutes.
  bool silent = bad > RELAY_RESTART_MS && relayEverOk;
  if ((silent || hung) && millis() - lastTouchMs > 60000UL && !setupOn && !wifiUiActive() && otaState == OTA_IDLE) {
    char ev[96]; snprintf(ev, sizeof ev, "{\"event\":\"relay\",\"state\":\"restart\",\"why\":\"%s\",\"age_ms\":%ld,\"bad_ms\":%lu}", hung ? "stuck" : "silent", (long)infAge, (unsigned long)bad);
    emit(ev);
    delay(100);
    ESP.restart();
  }
}

// For the status-screen dot: 0 = no Wi-Fi, 1 = Wi-Fi but relay silent > 60 s (or never answered), 2 = OK.
// With no relay configured, Wi-Fi alone counts as OK.
int relayHealth() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  if (!relayUrl.length()) return 2;
  return relayLastOkMs && millis() - relayLastOkMs < 60000UL ? 2 : 1;
}

static String relayMask(const String &k) { return k.length() > 8 ? k.substring(0, 4) + "..." + k.substring(k.length() - 3) : (k.length() ? "set" : ""); }

// Called from handleLine() with every parsed command.
void relayCommand(JsonDocument &doc) {
  if (doc.containsKey("relay")) {
    JsonVariant r = doc["relay"];
    xSemaphoreTake(relayMx, portMAX_DELAY);
    if (r.isNull()) {
      relayUrl = relayId = relayKey = relayEtag = ""; relayNoteSeen = 0;
      prefs.remove("r_url"); prefs.remove("r_id"); prefs.remove("r_key"); prefs.remove("r_ingest");
    } else if (r.is<JsonObject>()) {
      if (r["url"].is<const char *>()) { relayUrl = (const char *)r["url"]; while (relayUrl.endsWith("/")) relayUrl.remove(relayUrl.length() - 1); prefs.putString("r_url", relayUrl); }
      if (r["id"].is<const char *>()) { relayId = (const char *)r["id"]; prefs.putString("r_id", relayId); }
      if (r["key"].is<const char *>()) { relayKey = (const char *)r["key"]; prefs.putString("r_key", relayKey); }
      if (r["ingest"].is<const char *>()) prefs.putString("r_ingest", (const char *)r["ingest"]);   // for the Secrets screen only; never echoed
      if (r["poll"].is<int>()) { relayPollS = constrain((int)r["poll"], 3, 120); prefs.putUInt("r_poll", relayPollS); }
      relayEtag = ""; relayNoteSeen = 0;
    }
    xSemaphoreGive(relayMx);
    relayKick = true;
    doc["get"] = "relay";
  }
  if (doc["get"] == "relay") {
    JsonDocument o;
    xSemaphoreTake(relayMx, portMAX_DELAY);
    o["relay"]["url"] = relayUrl; o["relay"]["id"] = relayId; o["relay"]["key"] = relayMask(relayKey);
    xSemaphoreGive(relayMx);
    o["relay"]["ingest"] = prefs.getString("r_ingest", "").length() ? "set" : "";
    o["relay"]["poll_s"] = relayPollS;
    o["relay"]["wifi"] = WiFi.status() == WL_CONNECTED;
    o["relay"]["ip"] = WiFi.localIP().toString();
    o["relay"]["last_code"] = relayLastCode;
    o["relay"]["last_err"] = relayErr;
    o["relay"]["heap_int"] = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    o["relay"]["heap_int_max"] = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    o["relay"]["heap_int_min"] = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    o["relay"]["last_ok_s_ago"] = relayLastOkMs ? (long)((millis() - relayLastOkMs) / 1000) : -1L;
    o["relay"]["fails"] = relayFails;
    o["relay"]["dropped"] = relayDropped;
    o["relay"]["full_s_ago"] = relayFullMs ? (long)((millis() - relayFullMs) / 1000) : -1L;
    o["relay"]["uptime_s"] = millis() / 1000;
    o["relay"]["reset"] = resetName;
    o["relay"]["safe"] = safeMode;
    o["relay"]["update"] = otaOfferVer;
    String s; serializeJson(o, s); emit(s.c_str());
  }
}
