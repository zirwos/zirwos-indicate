// =====================================================================
// effects.ino  -  holiday light shows (2.1.0)
//
// On a holiday the lamps play a short show every 5 minutes, only while the status is Available and
// inside office hours, so a show never hides Busy, Away or Out of office. Off: Settings > Light shows.
// On demand: Menu > Light shows, {"fx":"all"} (or a name, "off", "page") over USB, or the web app.
//
// updateLeds():  fxFrame()      draws one frame and returns true while a show runs
// handleLine():  fxCommand(doc)
// =====================================================================
#define FX_EVERY_MS 300000UL    // on a holiday: every 5 minutes ...
#define FX_FOR_MS     8000UL    // ... for 8 seconds
#define FX_LEVEL      0.7f      // of the lamp brightness: all 21 LEDs lit draws more than one status lamp

enum { FX_NONE = -1, FX_CHRISTMAS, FX_HALLOWEEN, FX_JULY4, FX_NEWYEAR, FX_VALENTINE, FX_STPATRICK, FX_EASTER, FX_THANKSGIVING, FX_RAINBOW, FX_COUNT };
static const char *FX_NAME[FX_COUNT] = {"christmas", "halloween", "july4", "newyear", "valentine", "stpatrick", "easter", "thanksgiving", "rainbow"};

bool holidaysOn = true;                       // prefs "fx_on"
static int fxDemo = FX_NONE;                  // a show asked for by hand
static bool fxAll = false;
static uint32_t fxDemoStart = 0, fxDemoMs = 0;

void fxBegin() { holidaysOn = prefs.getBool("fx_on", true); }
void fxSetHolidays(bool on) { holidaysOn = on; prefs.putBool("fx_on", on); }

void fxPlay(int fx) {          // 0..FX_COUNT-1 one show, FX_COUNT all of them, -1 stop
  if (fx < 0) { fxDemo = FX_NONE; return; }
  fxAll = fx >= FX_COUNT;
  fxDemo = fxAll ? FX_CHRISTMAS : fx;
  fxDemoStart = millis();
  fxDemoMs = fxAll ? FX_COUNT * 4000UL : 12000UL;
}

// Easter Sunday (Gregorian), as month and day.
static void easterOf(int y, int &m, int &d) {
  int a = y % 19, b = y / 100, c = y % 100, e = b % 4, h = (19 * a + b - b / 4 - (b - (b + 8) / 25 + 1) / 3 + 15) % 30;
  int l = (32 + 2 * e + 2 * (c / 4) - h - c % 4) % 7, n = (a + 11 * h + 22 * l) / 451;
  m = (h + l - 7 * n + 114) / 31;
  d = (h + l - 7 * n + 114) % 31 + 1;
}

static int fxToday() {
  if (!timeValid) return FX_NONE;
  time_t now = nowT(); struct tm t; localtime_r(&now, &t);
  int m = t.tm_mon + 1, d = t.tm_mday, em, ed;
  if ((m == 12 && d == 31) || (m == 1 && d == 1)) return FX_NEWYEAR;
  if (m == 12 && d >= 20 && d <= 26) return FX_CHRISTMAS;
  if (m == 10 && d == 31) return FX_HALLOWEEN;
  if (m == 7 && d == 4) return FX_JULY4;
  if (m == 2 && d == 14) return FX_VALENTINE;
  if (m == 3 && d == 17) return FX_STPATRICK;
  if (m == 11 && t.tm_wday == 4 && d >= 22 && d <= 28) return FX_THANKSGIVING;
  easterOf(t.tm_year + 1900, em, ed);
  if (m == em && d == ed) return FX_EASTER;
  return FX_NONE;
}

static uint32_t fxHash(uint32_t a, uint32_t b) {
  uint32_t h = a * 2654435761u ^ b * 40503u;
  h ^= h >> 13; h *= 1274126177u;
  return h ^ (h >> 16);
}

static uint32_t fxPixel(int fx, int p, uint32_t ms) {
  int lamp = p / LEDS_PER_LAMP, i = p % LEDS_PER_LAMP;
  float t = ms / 1000.0f;
  switch (fx) {
    case FX_CHRISTMAS:                                   // red and green marching, white twinkles
      if (fxHash(p, ms / 180) % 17 == 0) return 0xffffff;
      return ((p + ms / 400) & 1) ? 0xff0000 : 0x00ff00;
    case FX_HALLOWEEN: {                                 // flickering pumpkin, purple in the middle
      float k = 0.25f + 0.75f * (fxHash(p, ms / 90) % 100) / 100.0f;
      return scaleRGB(lamp == 1 ? 0x8000ff : 0xff5000, k);
    }
    case FX_JULY4: {                                     // red, white and blue taking turns, with sparks
      static const uint32_t C[3] = {0xff0000, 0xffffff, 0x0030ff};
      if (fxHash(p, ms / 120) % 23 == 0) return 0xffffff;
      return scaleRGB(C[(lamp + ms / 700) % 3], i == (int)(ms / 90 % LEDS_PER_LAMP) ? 1.0f : 0.5f);
    }
    case FX_NEWYEAR: {                                   // fireworks: each lamp bursts in a new colour, then fades
      uint32_t at = ms + lamp * 430, n = at / 1300;
      float k = 1.0f - (at % 1300) / 1300.0f;
      if (fxHash(p, at / 100) % 5 == 0) k *= 0.2f;       // crackle
      return scaleRGB(strip.ColorHSV(fxHash(lamp, n) & 0xffff), k * k);
    }
    case FX_VALENTINE: {                                 // a heartbeat
      float b = fmodf(t, 1.4f);
      float k = 0.12f + 0.88f * max(0.0f, max(1.0f - fabsf(b - 0.15f) / 0.15f, 0.8f * (1.0f - fabsf(b - 0.5f) / 0.18f)));
      return scaleRGB(0xff0040, k);
    }
    case FX_STPATRICK:                                   // green shimmer, the odd gold coin
      if (fxHash(p, ms / 300) % 19 == 0) return 0xffb000;
      return scaleRGB(0x00ff20, 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * 3.0f - p * 0.6f)));
    case FX_EASTER: {                                    // drifting pastels
      return strip.ColorHSV((uint16_t)(ms * 6 + p * 3100), 130, 255);
    }
    case FX_THANKSGIVING: {                              // slow autumn leaves
      static const uint32_t C[3] = {0xff3000, 0xff8000, 0x901000};
      return scaleRGB(C[(i + lamp + ms / 900) % 3], 0.45f + 0.55f * (0.5f + 0.5f * sinf(t * 2.0f + p)));
    }
    default:
      return strip.ColorHSV((uint16_t)(ms * 20 + p * 65536 / NUM_LEDS));
  }
}

bool fxFrame() {
  int fx = FX_NONE;
  uint32_t ms = millis();
  if (fxDemo != FX_NONE) {
    uint32_t el = ms - fxDemoStart;
    if (el >= fxDemoMs) fxDemo = FX_NONE;
    else fx = fxAll ? (int)(el / 4000UL) % FX_COUNT : fxDemo;
  }
  if (fx == FX_NONE) {
    if (!holidaysOn || safeMode || ms < 20000 || ms % FX_EVERY_MS >= FX_FOR_MS) return false;
    if (officeNowCached() == 0 || effective() != AVAIL || knockScreen || ms < ledFlashUntil) return false;
    if (nextMtg.valid && nextMtg.start > nowT() && nextMtg.start - nowT() <= COUNTDOWN_SECONDS) return false;
    fx = fxToday();
    if (fx == FX_NONE) return false;
  }
  for (int p = 0; p < NUM_LEDS; p++) strip.setPixelColor(p, scaleRGB(fxPixel(fx, p, ms), FX_LEVEL));
  return true;
}

void fxCommand(JsonDocument &doc) {
  static uint32_t lastId = 0;
  const char *name = nullptr;
  if (doc["fx"].is<const char *>()) name = doc["fx"];
  else if (doc["fx"].is<JsonObject>()) {              // from the web app: play once per press
    uint32_t id = doc["fx"]["id"] | 0;
    if (id && id != lastId) { lastId = id; name = doc["fx"]["name"] | "all"; }
  }
  if (!name) return;
  if (!strcmp(name, "off")) { fxPlay(-1); return; }
  if (!strcmp(name, "page")) { lightShowsOpen(); return; }
  int fx = !strcmp(name, "all") ? FX_COUNT : FX_NONE;
  for (int i = 0; i < FX_COUNT; i++) if (!strcmp(name, FX_NAME[i])) fx = i;
  if (fx == FX_NONE) return;
  fxPlay(fx);
  char ev[48]; snprintf(ev, sizeof ev, "{\"event\":\"fx\",\"name\":\"%s\"}", fx == FX_COUNT ? "all" : FX_NAME[fx]); emit(ev);
}
