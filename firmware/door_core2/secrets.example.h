#pragma once

// Copy to secrets.h and set local values. Never commit secrets.h.
constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
// Tried in this order after main. Leave an SSID empty to skip that profile.
constexpr char WIFI_FALLBACK_1_SSID[] = "";
constexpr char WIFI_FALLBACK_1_PASSWORD[] = "";
constexpr char WIFI_FALLBACK_2_SSID[] = "";
constexpr char WIFI_FALLBACK_2_PASSWORD[] = "";
constexpr char API_URL[] = "http://192.168.1.100:3000/api/requests";
constexpr char DEVICE_ID[] = "terminal-01";
constexpr char DEVICE_KEY[] = "YOUR_DEVICE_KEY";

// Uncomment only for the legacy Mac + RC-S330 reader or bridge mock.
// #define TERMINAL_USE_CARD_BRIDGE
