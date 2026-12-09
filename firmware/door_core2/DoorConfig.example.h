#pragma once

namespace door {
constexpr char ssid[] = "YOUR_SSID";
constexpr char password[] = "YOUR_WIFI_PASSWORD";
constexpr char requestUrl[] = "https://backend.example.org/api/requests";
constexpr char deviceId[] = "YOUR_DOOR_DEVICE_ID";
constexpr char deviceKey[] = "YOUR_DOOR_DEVICE_KEY";
constexpr char caCert[] = R"PEM(-----BEGIN CERTIFICATE-----
PASTE_THE_TRUSTED_CA_CERTIFICATE_HERE
-----END CERTIFICATE-----
)PEM";
}
