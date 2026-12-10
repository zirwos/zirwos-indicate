// =====================================================================
// ota.ino  -  firmware updates over Wi-Fi (2.0.0)
//
// The relay holds one firmware file plus its version, SHA-256 and a signature made on your own PC
// (publish-firmware.js). The board installs it only if the signature checks out against the public
// key in ota_key.h, so neither the relay nor anything between can put other code on the board.
//
// New firmware starts "on trial": it must reach the relay within 10 minutes, otherwise (or if it
// crashes first) the board goes back to the previous version by itself.
//
// otaOffer()   from the relay task, with the "fw" object of a poll answer
// otaRun()     from the relay task (blocking download)
// otaLoop()    main loop: trial period and the progress screen
// =====================================================================
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include "esp_ota_ops.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "ota_key.h"

volatile int otaState = OTA_IDLE, otaPct = 0;
char otaOfferVer[16] = "";
char otaMsg[48] = "";
static volatile bool otaWanted = false;
static char otaSha[65] = "";
static uint8_t otaSig[80];
static size_t otaSigLen = 0, otaSize = 0;
static bool otaTrial = false;
static lv_obj_t *otaCover = nullptr, *otaCoverText = nullptr, *otaCoverBar = nullptr;

static long verNum(const char *v) {
  int a = 0, b = 0, c = 0;
  if (sscanf(v, "%d.%d.%d", &a, &b, &c) < 2) return -1;
  return a * 1000000L + b * 1000L + c;
}

void otaBegin() {
  esp_ota_img_states_t st;
  otaTrial = esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
  // We tried a version and are not running it: it was rolled back. Don't take that one again by itself.
  String tried = prefs.getString("ota_try", "");
  if (tried.length() && tried != FW_VERSION) {
    prefs.putString("ota_bad", tried);
    prefs.remove("ota_try");
    snprintf(otaMsg, sizeof otaMsg, "%s did not start, kept %s", tried.c_str(), FW_VERSION);
  }
}

void otaOffer(JsonVariantConst fw) {
  const char *v = fw["v"] | "";
  const char *sha = fw["sha"] | "";
  const char *sig = fw["sig"] | "";
  size_t size = fw["size"] | 0;
  if (otaState != OTA_IDLE && otaState != OTA_FAILED) return;
  if (verNum(v) <= verNum(FW_VERSION) || strlen(sha) != 64 || !size || size > 0x300000) { otaOfferVer[0] = 0; return; }
  size_t n = strlen(sig) / 2;
  if (n < 64 || n > sizeof otaSig) { otaOfferVer[0] = 0; return; }
  for (size_t i = 0; i < n; i++) { char h[3] = {sig[2 * i], sig[2 * i + 1], 0}; otaSig[i] = strtoul(h, nullptr, 16); }
  otaSigLen = n; otaSize = size;
  strlcpy(otaSha, sha, sizeof otaSha);
  strlcpy(otaOfferVer, v, sizeof otaOfferVer);
  if ((fw["go"] | false) && prefs.getString("ota_bad", "") != v) otaWanted = true;   // "Update" pressed in the web app
}

void otaRequest() { if (otaOfferVer[0]) { otaMsg[0] = 0; otaWanted = true; } }   // "Install" pressed on the board
bool otaPending() { return otaWanted && otaOfferVer[0]; }

static void otaFail(const char *why) {
  strlcpy(otaMsg, why, sizeof otaMsg);
  otaState = OTA_FAILED;
  char ev[96]; snprintf(ev, sizeof ev, "{\"event\":\"ota\",\"state\":\"failed\",\"why\":\"%s\"}", why); emit(ev);
}

// "zirwos-fw|<version>|<sha256 hex>" signed with ECDSA P-256.
static bool signatureOk(const char *ver, const char *shaHex) {
  char msg[128];
  int n = snprintf(msg, sizeof msg, "zirwos-fw|%s|%s", ver, shaHex);
  uint8_t h[32];
  mbedtls_sha256((const uint8_t *)msg, n, h, 0);
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  bool ok = mbedtls_pk_parse_public_key(&pk, (const uint8_t *)OTA_PUBLIC_KEY, sizeof OTA_PUBLIC_KEY) == 0 &&
            mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, h, sizeof h, otaSig, otaSigLen) == 0;
  mbedtls_pk_free(&pk);
  return ok;
}

void otaRun(const String &base, const String &id, const String &key) {
  otaWanted = false;
  char ver[16]; strlcpy(ver, otaOfferVer, sizeof ver);
  size_t size = otaSize;
  if (!ver[0] || !signatureOk(ver, otaSha)) { otaFail("Update is not signed, ignored"); return; }
  otaPct = 0; otaState = OTA_DOWNLOADING;
  emit("{\"event\":\"ota\",\"state\":\"downloading\"}");

  uint8_t *img = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!img) { otaFail("Not enough memory"); return; }
  size_t got = 0;
  {
    WiFiClientSecure tls;
    tls.setInsecure();                 // the file is checked against our signature instead
    tls.setHandshakeTimeout(15);
    HTTPClient http;
    if (!http.begin(tls, base + "/v1/d/" + id + "/fw?v=" + ver)) { free(img); otaFail("Download could not start"); return; }
    http.setTimeout(15000);
    http.addHeader("x-zirwos-key", key);
    int code = http.GET();
    if (code == 200) {
      WiFiClient *s = http.getStreamPtr();
      uint32_t last = millis();
      while (got < size && millis() - last < 20000UL) {
        size_t avail = s->available();
        if (!avail) { if (!s->connected()) break; vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        int r = s->readBytes(img + got, min(avail, min(size - got, (size_t)4096)));
        if (r > 0) { got += r; last = millis(); otaPct = got * 100 / size; }
      }
    }
    http.end();
  }
  if (got != size) { free(img); otaFail("Download was cut off"); return; }

  otaState = OTA_VERIFYING;
  uint8_t h[32]; char hex[65];
  mbedtls_sha256(img, size, h, 0);
  for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", h[i]);
  if (strcmp(hex, otaSha)) { free(img); otaFail("File does not match, ignored"); return; }

  otaState = OTA_INSTALLING; otaPct = 0;
  const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t ota = 0;
  uint8_t *chunk = (uint8_t *)heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!part || size > part->size || !chunk || esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) {
    free(chunk); free(img); otaFail("No space for the update"); return;
  }
  bool ok = true;
  for (size_t off = 0; ok && off < size; off += 4096) {
    size_t n = min((size_t)4096, size - off);
    memcpy(chunk, img + off, n);
    ok = esp_ota_write(ota, chunk, n) == ESP_OK;
    otaPct = (off + n) * 100 / size;
    vTaskDelay(1);
  }
  free(chunk); free(img);
  if (!ok) { esp_ota_abort(ota); otaFail("Writing failed"); return; }
  if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK) { otaFail("The image was rejected"); return; }
  prefs.putString("ota_try", ver);
  otaState = OTA_RESTARTING;
  emit("{\"event\":\"ota\",\"state\":\"restarting\"}");
  vTaskDelay(pdMS_TO_TICKS(1500));
  ESP.restart();
}

static void otaScreen() {
  static uint32_t shown = 0, failedAt = 0;
  if (otaState == OTA_IDLE) return;
  if (millis() - shown < 200) return;
  shown = millis();
  lastTouchMs = millis();                       // keep the screen bright while updating
  if (otaState == OTA_FAILED) {
    if (!failedAt) failedAt = millis();
    else if (millis() - failedAt > 6000) { failedAt = 0; otaState = OTA_IDLE; if (otaCover) { lv_obj_delete(otaCover); otaCover = nullptr; } return; }
  }
  if (!otaCover) {
    otaCover = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(otaCover);
    lv_obj_set_size(otaCover, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_color(otaCover, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(otaCover, LV_OPA_COVER, 0);
    lv_obj_add_flag(otaCover, LV_OBJ_FLAG_CLICKABLE);          // swallow taps underneath
    lv_obj_t *t = mkLabel(otaCover, &lv_font_montserrat_20, C_WHITE, "Updating");
    lv_obj_align(t, LV_ALIGN_CENTER, 0, -40);
    otaCoverText = mkLabel(otaCover, &lv_font_montserrat_14, C_MUTED, "");
    lv_obj_set_width(otaCoverText, 220); lv_obj_set_style_text_align(otaCoverText, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(otaCoverText, LV_ALIGN_CENTER, 0, 30);
    mkBox(otaCover, 30, 160, 180, 8, C_TRACK, 4);
    otaCoverBar = mkBox(otaCover, 30, 160, 1, 8, C_BLUE, 4);
  }
  char b[72];
  switch (otaState) {
    case OTA_DOWNLOADING: snprintf(b, sizeof b, "Downloading %s  %d%%", otaOfferVer, otaPct); break;
    case OTA_VERIFYING: snprintf(b, sizeof b, "Checking the signature"); break;
    case OTA_INSTALLING: snprintf(b, sizeof b, "Installing  %d%%\nKeep it plugged in", otaPct); break;
    case OTA_RESTARTING: snprintf(b, sizeof b, "Restarting"); break;
    default: snprintf(b, sizeof b, "%s", otaMsg); break;
  }
  setTxt(otaCoverText, b);
  lv_obj_set_width(otaCoverBar, max(1, 180 * otaPct / 100));
}

void otaLoop() {
  otaScreen();
  if (!otaTrial) return;
  if (relayAnswered() && millis() > 60000UL) {
    otaTrial = false;
    esp_ota_mark_app_valid_cancel_rollback();
    prefs.remove("ota_try"); prefs.remove("ota_bad");
    snprintf(otaMsg, sizeof otaMsg, "Updated to %s", FW_VERSION);
    emit("{\"event\":\"ota\",\"state\":\"confirmed\"}");
  } else if (millis() > 600000UL) {
    emit("{\"event\":\"ota\",\"state\":\"rollback\"}");
    delay(100);
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}
