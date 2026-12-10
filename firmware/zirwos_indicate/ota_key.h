// Public half of YOUR firmware signing key.
//
// This placeholder makes the board refuse every over-the-air update, which is the safe default.
// Run  node relay/publish-firmware.js --init  once: it creates your private key
// (firmware/OTA-SIGNING-KEY-do-not-share.pem, never commit it) and rewrites this file with the
// matching public key. Then build and flash over USB once; after that, updates can go over Wi-Fi.
#pragma once
static const char OTA_PUBLIC_KEY[] = "NO-KEY-YET: run node relay/publish-firmware.js --init";