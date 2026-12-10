// Shared state between the main loop, the relay task, system_health.ino and ota.ino (2.0.0).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// ---- knock delivery (relay_client.ino) ----
enum KnockState { KN_NONE = 0, KN_SENDING, KN_DELIVERED, KN_QUEUED, KN_FAILED };
extern volatile int relayKnockState;
void relayKnock(long at);
bool relayAnswered();

// ---- over-the-air update (ota.ino) ----
enum OtaState { OTA_IDLE = 0, OTA_DOWNLOADING, OTA_VERIFYING, OTA_INSTALLING, OTA_RESTARTING, OTA_FAILED };
extern volatile int otaState, otaPct;
extern char otaOfferVer[16];      // newest firmware the relay holds, "" if none or not newer than this one
extern char otaMsg[48];           // last result, shown in Settings

// ---- holiday light shows (effects.ino) ----
extern bool holidaysOn;
void fxSetHolidays(bool on);
bool fxFrame();
void fxPlay(int fx);
void lightShowsOpen();       // settings_screen.ino

extern bool bleReady;       // Bluetooth is on (setup open or a device connected)

// ---- health (system_health.ino) ----
extern bool safeMode;             // 3+ crashes shortly after boot: low power, relay delayed
extern char crashInfo[200];       // short summary of the stored crash report, "" if the last restart was normal
extern const char *resetName;     // why the board last restarted
