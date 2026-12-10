/* LVGL 9.x configuration for Zirwos Indicate.
 * Arduino: copy this file next to the lvgl folder in your Arduino libraries folder
 * (Documents/Arduino/libraries/lv_conf.h). Anything not set here uses LVGL's default. */
#if 1
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

/* Use the ESP32 heap (PSRAM-aware) instead of LVGL's fixed pool */
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD  16
#define LV_DPI_DEF 130

#define LV_USE_OS   LV_OS_NONE
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_DRAW_SW_COMPLEX 1
#define LV_USE_DRAW_SW 1

/* Fonts */
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_38 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_FONT_MONTSERRAT_48 1
#define LV_FONT_UNSCII_16 1     /* monospace, Secrets screen */
#define LV_FONT_DEFAULT &lv_font_montserrat_16

/* Widgets used */
#define LV_USE_ARC     1
#define LV_USE_BAR     1
#define LV_USE_BUTTON  1
#define LV_USE_IMAGE   1
#define LV_USE_LABEL   1
#define LV_USE_QRCODE  1   /* Secrets screen: scan the relay URL / key with a phone */
#define LV_LABEL_LONG_TXT_HINT 1

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1

#endif /*LV_CONF_H*/
#endif
