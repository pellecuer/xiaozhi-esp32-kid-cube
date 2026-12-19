// Copy this file to config_local.h (same folder) and fill it in.
// config_local.h is ignored by git: your Wi-Fi password never leaves your PC.
#pragma once

// Home Wi-Fi (2.4 GHz).
#define CUBEKID_WIFI_SSID "nom-du-wifi"
#define CUBEKID_WIFI_PASSWORD "mot-de-passe-du-wifi"

// The PC that runs docker compose (the same address as for the CubeKid server), and the ntfy port.
#define CUBEKID_SERVER_IP "192.168.1.50"
#define CUBEKID_NTFY_PORT 8095

// Plan B: send through the public ntfy.sh (rings on an iPhone for sure, works away from home).
// Leave it commented out to use the ntfy on the PC above. With ntfy.sh, the topic must be hard to
// guess: anyone who knows it can read the notifications.
// #define CUBEKID_NTFY_SERVER "https://ntfy.sh"

// Topic the parent's phone subscribes to in the ntfy app. Pick something hard to guess.
#define CUBEKID_NTFY_TOPIC "cubekid-papa"

// Name shown on the box screen (never sent in the notification).
#define CUBEKID_CONTACT_NAME "papa"

// Allowed hours (24 h clock) and limits, chosen by the parent.
#define CUBEKID_CALL_FROM_HOUR 8
#define CUBEKID_CALL_TO_HOUR 20
#define CUBEKID_CALL_MIN_GAP_MIN 5   // minutes between two notifications
#define CUBEKID_CALL_MAX_PER_HOUR 3
