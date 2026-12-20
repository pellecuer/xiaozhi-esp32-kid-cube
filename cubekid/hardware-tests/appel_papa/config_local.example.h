// Optional: copy this file to config_local.h (same folder) and fill it in. Without it, the box asks for
// its Wi-Fi on its screen (QR code) and finds the PC by itself (see cubekid_reseau.h).
// config_local.h is ignored by git: your Wi-Fi password never leaves your PC.
#pragma once

// Home Wi-Fi (2.4 GHz).
#define CUBEKID_WIFI_SSID "nom-du-wifi"
#define CUBEKID_WIFI_PASSWORD "mot-de-passe-du-wifi"

// The PC that runs docker compose (the CubeKid service listens on port 8090).
#define CUBEKID_SERVER_IP "192.168.1.43"

// The Free Mobile SMS key does NOT go here: it stays on the PC, in cubekid/.env.
