#pragma once

// Copy to secrets.h and set local values. Never commit secrets.h.
constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
// Tried in this order after main. Leave an SSID empty to skip that profile.
constexpr char WIFI_FALLBACK_1_SSID[] = "";
constexpr char WIFI_FALLBACK_1_PASSWORD[] = "";
constexpr char WIFI_FALLBACK_2_SSID[] = "";
constexpr char WIFI_FALLBACK_2_PASSWORD[] = "";
constexpr char API_URL[] = "https://backend.example.org/api/requests";
constexpr char DEVICE_ID[] = "terminal-01";
constexpr char DEVICE_KEY[] = "YOUR_DEVICE_KEY";

// Supply the trusted server CA PEM (raw string literal is supported).
#define TERMINAL_CA_CERT_PEM ""
// Only isolated test LAN + dummy credentials. Never use 1 in production.
#define TERMINAL_ALLOW_INSECURE_HTTP 0

// Uncomment only for the legacy Mac + RC-S330 reader or bridge mock.
// #define TERMINAL_USE_CARD_BRIDGE
