// =====================================================================
// system_health.ino  -  staying up 24/7 (2.0.0)
//
//   sysBegin()     in setup(), right after prefs.begin
//   sysReady()     at the end of setup()
//   sysLoop()      every loop()
//
//  * TLS buffers live in PSRAM, so the relay no longer competes with the screen for internal RAM.
//  * A watchdog restarts the board if the screen loop freezes for 30 s.
//  * Crashes shortly after boot are counted; after three the board starts in "safe mode"
//    (dim lamps and screen, relay delayed 30 s) so a weak supply or a bad network can't loop it.
//  * The reason for the last restart, and a summary of the stored crash report, are sent to the relay.
// =====================================================================
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_core_dump.h"
#include "mbedtls/platform.h"

bool safeMode = false;
char crashInfo[200] = "";
const char *resetName = "power on";
static int bootCrashes = 0;

static void *psramCalloc(size_t n, size_t size) {
  void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static const char *resetReasonName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "low voltage";
    case ESP_RST_USB: return "USB reset";
    default: return "other";
  }
}

static void readCrashSummary() {
  if (esp_core_dump_image_check() != ESP_OK) return;
  esp_core_dump_summary_t *s = (esp_core_dump_summary_t *)malloc(sizeof *s);
  if (!s) return;
  if (esp_core_dump_get_summary(s) == ESP_OK) {
    int n = snprintf(crashInfo, sizeof crashInfo, "task %.15s pc %08lx elf %.8s bt", s->exc_task, (unsigned long)s->exc_pc, (const char *)s->app_elf_sha256);
    for (uint32_t i = 0; i < s->exc_bt_info.depth && i < 12 && n > 0 && n < (int)sizeof crashInfo - 10; i++)
      n += snprintf(crashInfo + n, sizeof crashInfo - n, " %08lx", (unsigned long)s->exc_bt_info.bt[i]);
  }
  free(s);
}

void sysBegin() {
  mbedtls_platform_set_calloc_free(psramCalloc, free);
  esp_reset_reason_t r = esp_reset_reason();
  resetName = resetReasonName(r);
  bool bad = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT || r == ESP_RST_BROWNOUT;
  bootCrashes = prefs.getUChar("bc", 0);
  if (bad) { if (bootCrashes < 250) bootCrashes++; }
  else bootCrashes = 0;
  prefs.putUChar("bc", bootCrashes);
  safeMode = bootCrashes >= 3;
  if (bad) readCrashSummary();
}

void sysReady() {
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = 30000;
  cfg.idle_core_mask = 1;      // as before: the idle task on core 0 is watched too
  cfg.trigger_panic = true;    // a freeze leaves a crash report behind, then restarts
  esp_task_wdt_reconfigure(&cfg);
  enableLoopWDT();
  char ev[320];
  snprintf(ev, sizeof ev, "{\"event\":\"health\",\"reset\":\"%s\",\"crashes\":%d,\"safe\":%s,\"crash\":\"%s\"}", resetName, bootCrashes, safeMode ? "true" : "false", crashInfo);
  emit(ev);
}

void sysLoop() {
  static bool cleared = false;
  if (!cleared && millis() > 120000UL) { cleared = true; if (bootCrashes) prefs.putUChar("bc", 0); }
  // Internal RAM nearly gone for a full minute (a leak): restart while nobody is using it.
  static uint32_t lowSince = 0, lastCheck = 0;
  if (millis() - lastCheck < 5000) return;
  lastCheck = millis();
  // Low is normal with Bluetooth on. Each use of it leaves about 2 KB behind, and it needs 80 KB to
  // start again, so after several uses a quiet restart gets the memory back before that runs out.
  static bool bleUsed = false;
  if (bleReady) bleUsed = true;
  if (bleReady || heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >= (bleUsed ? 84000u : 12000u)) { lowSince = 0; return; }
  if (!lowSince) lowSince = millis() | 1;
  else if (millis() - lowSince > 60000UL && millis() - lastTouchMs > 60000UL && !setupOn && otaState == OTA_IDLE) {
    emit("{\"event\":\"health\",\"state\":\"restart\",\"why\":\"low memory\"}");
    delay(100);
    ESP.restart();
  }
}
