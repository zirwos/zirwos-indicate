// Zirwos Indicate firmware - board and behaviour settings
// Board: Waveshare ESP32-S3-Touch-LCD-2.8 (V2: CST3530 touch at I2C 0x58)
#pragma once

#define FW_VERSION      "2.1.1"

// ---- Pins (Waveshare schematic, confirmed on the bench) ----
#define PIN_LED         18
#define LCD_MOSI        45
#define LCD_MISO        46
#define LCD_SCK         40
#define LCD_CS          42
#define LCD_DC          41
#define LCD_RST         39
#define LCD_BL           5
#define TP_SDA           1
#define TP_SCL           3
#define TP_RST           2

#define SCREEN_W       240
#define SCREEN_H       320

// ---- Touch orientation. Set from the bench corner test if taps land mirrored. ----
#define TOUCH_SWAP_XY    0
#define TOUCH_FLIP_X     0
#define TOUCH_FLIP_Y     0

// ---- Lamps: 3 lamps x 7 WS2812B, lamp 0 = red (top), 1 = amber, 2 = green ----
#define NUM_LEDS        21
#define LEDS_PER_LAMP    7
#define LED_CAP        102      // 40% of 255. Do not raise on USB power. The brightness slider scales below this.
#define LED_PCT_DEFAULT 100     // brightness slider default (% of LED_CAP)
#define LED_PCT_MIN       5
// Default lamp colours (Settings > Lamp colours > Reset)
#define LAMP_RED_DEFAULT   0xff0000
#define LAMP_AMBER_DEFAULT 0xffa000
#define LAMP_GREEN_DEFAULT 0x00ff00
// Office hours default: on, Monday to Friday, 9:00 to 17:00 (minutes after midnight)
#define HOURS_ON_DEFAULT    true
#define HOURS_DAYS_DEFAULT  0x3E    // bit 0 = Sunday ... bit 6 = Saturday
#define HOURS_START_DEFAULT 540
#define HOURS_END_DEFAULT   1020
#define AFTER_HOURS_SAVER_MS  60000UL   // after office hours: screensaver 1 min after the last touch, lamps off

// ---- Timing ----
#define UNDO_MS               4000UL
#define LONG_PRESS_MS         3000UL   // hold anywhere except the colour block = Bluetooth setup
#define BLOCK_HOLD_MS         1200     // hold the colour block = status picker (visitor lock)
#define PICKER_TIMEOUT_MS     8000UL
#define LOCK_HINT_MS          2000UL
#define SETUP_TIMEOUT_MS    300000UL   // Bluetooth setup closes after 5 min
#define SCREENSAVER_AFTER_MS 900000UL  // 15 min without a touch (not while Busy)
#define DIM_AFTER_MS         600000UL  // backlight to 20% after 10 min idle
#define COUNTDOWN_SECONDS       300    // meeting countdown from 5 min out
#define PRE_PULSE_SECONDS       120    // red lamp breathes for the last 2 min
#define KNOCK_COOLDOWN_MS    300000UL
#define SOURCE_STALE_MS      900000UL  // a source silent 15 min is ignored

#define BL_FULL          255
#define BL_DIM            51       // 20%

#define DEFAULT_TZ   "PST8PDT,M3.2.0,M11.1.0"
#define DEFAULT_OWNER "Me"        // your first name; set it in the setup web app or with {"owner":"Alex"}
#define OOO_SWEEP_MS 10000.0f   // out-of-office fade: one full sweep (was 4 s)
#define MEETING_BREATH_MS 5000UL   // in a meeting: one slow breath of the red lamp
