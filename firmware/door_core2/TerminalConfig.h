#pragma once

// Keep main's CA-verified configuration and the durable terminal's local config.
// Refuse ambiguity rather than silently selecting a different device identity.
#if __has_include("DoorConfig.h") && __has_include("secrets.h")
#error "Choose DoorConfig.h OR secrets.h; do not install both local configurations."
#endif

#if __has_include("DoorConfig.h")
#include "DoorConfig.h"
#define TERMINAL_CONFIGURED 1
constexpr auto& WIFI_SSID = door::ssid;
constexpr auto& WIFI_PASSWORD = door::password;
constexpr char WIFI_FALLBACK_1_SSID[] = "";
constexpr char WIFI_FALLBACK_1_PASSWORD[] = "";
constexpr char WIFI_FALLBACK_2_SSID[] = "";
constexpr char WIFI_FALLBACK_2_PASSWORD[] = "";
constexpr auto& API_URL = door::requestUrl;
constexpr auto& DEVICE_ID = door::deviceId;
constexpr auto& DEVICE_KEY = door::deviceKey;
constexpr auto& BACKEND_CA_CERT = door::caCert;
constexpr bool ALLOW_TEST_HTTP = false;
#else
#if __has_include("secrets.h")
#include "secrets.h"
#define TERMINAL_CONFIGURED 1
#else
#include "secrets.example.h"
#define TERMINAL_CONFIGURED 0
#endif
// Existing secrets.h still compiles, but HTTP is not implicitly authorized.
#ifndef TERMINAL_CA_CERT_PEM
#define TERMINAL_CA_CERT_PEM ""
#endif
#ifndef TERMINAL_ALLOW_INSECURE_HTTP
#define TERMINAL_ALLOW_INSECURE_HTTP 0
#endif
constexpr char BACKEND_CA_CERT[] = TERMINAL_CA_CERT_PEM;
constexpr bool ALLOW_TEST_HTTP = TERMINAL_ALLOW_INSECURE_HTTP == 1;
#endif
