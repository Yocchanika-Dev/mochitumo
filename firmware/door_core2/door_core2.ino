#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <M5Unified.h>
#include <M5UnitUnified.h>
#include <M5UnitUnifiedNFC.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <esp_random.h>
#include <time.h>

#include "DoorConfig.h"
#include "RequestPolicy.h"

namespace {
constexpr uint32_t pollMs = 150;
constexpr uint32_t retryMs = 2000;
constexpr uint16_t timeoutMs = 4000;
constexpr time_t earliestValidTime = 1704067200;  // 2024-01-01 UTC

m5::unit::UnitUnified units;
m5::unit::UnitNFC reader;
m5::nfc::NFCLayerF felica{reader};
door::CardPresence presence;
bool ready{};
bool wasOnline{};
uint32_t lastPoll{};
uint32_t nextAttempt{};
unsigned attempts{};
String pendingBody;

void status(const char* text) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.println(text);
}

bool online() {
    return WiFi.status() == WL_CONNECTED && time(nullptr) >= earliestValidTime;
}

void sendRequest() {
    int code = -1;
    JsonDocument reply;
    if (online()) {
        WiFiClientSecure tls;
        tls.setCACert(door::caCert);
        tls.setHandshakeTimeout(4);
        HTTPClient http;
        http.setConnectTimeout(timeoutMs);
        http.setTimeout(timeoutMs);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        if (http.begin(tls, door::requestUrl)) {
            http.useHTTP10(true);
            http.addHeader("Content-Type", "application/json");
            http.addHeader("X-Device-Id", door::deviceId);
            http.addHeader("X-Device-Key", door::deviceKey);
            code = http.POST(pendingBody);
            if (code == 200 || code == 201 || code == 409) {
                if (deserializeJson(reply, http.getStream(), DeserializationOption::NestingLimit(4))) {
                    reply.clear();
                }
            }
            http.end();
        }
    }

    if (door::retry(code, ++attempts)) {
        nextAttempt = millis() + retryMs;
        status("Connection issue. Retrying...");
        return;
    }

    pendingBody = "";
    if ((code == 200 || code == 201) && reply["success"] == true &&
        reply["status"] == "requesting" && strncmp(reply["request_id"] | "", "req_", 4) == 0) {
        status("Request accepted. Check LINE.");
    } else if (code == 409 && reply["error"] == "ACTIVE_REQUEST_EXISTS") {
        status("Request already active. Check LINE.");
    } else if (code == 401 || code == 426) {
        status("Door configuration error.");
    } else if (code == 403 || code == 404) {
        status("Card unavailable. Contact staff.");
    } else if (code <= 0 || code >= 500 || code == 429 || code == 200 || code == 201) {
        status("Could not confirm. Check LINE.");
    } else {
        status("Request rejected. Contact staff.");
    }
}

void pollCard(uint32_t now) {
    if (now - lastPoll < pollMs) return;
    lastPoll = now;
    using namespace m5::nfc::f;
    PICC card;
    const bool found = felica.polling(card, system_code_wildcard, RequestCode::None, TimeSlot::Slot1);
    if (!presence.observe(found)) return;

    char uid[17];
    door::encodeHex(card.idm, sizeof(card.idm), uid);
    uint8_t random[16];
    esp_fill_random(random, sizeof(random));
    char uuid[37];
    door::formatUuid(random, uuid);
    JsonDocument request;
    request["card_uid"] = uid;
    request["action"] = "request";
    request["client_request_id"] = uuid;
    serializeJson(request, pendingBody);
    nextAttempt = now;
    attempts = 0;
    status("Sending request...");
}
}

void setup() {
    M5.begin();
    if (strncmp(door::requestUrl, "https://", 8) != 0) {
        status("Configure an HTTPS request URL.");
        return;
    }

    auto config = reader.config();
    config.mode = m5::nfc::NFC::F;
    reader.config(config);
    Wire.begin(32, 33, 400000);
    ready = units.add(reader, Wire) && units.begin();
    if (!ready) {
        status("NFC reader unavailable.");
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(door::ssid, door::password);
    configTime(0, 0, "ntp.nict.jp", "pool.ntp.org");
    status("Waiting for Wi-Fi and clock...");
}

void loop() {
    M5.update();
    delay(1);
    if (!ready) return;
    if (pendingBody.length()) {
        if (static_cast<int32_t>(millis() - nextAttempt) >= 0) sendRequest();
        return;
    }
    const bool connected = online();
    if (connected != wasOnline) {
        status(connected ? "Tap your student card." : "Waiting for Wi-Fi and clock...");
        wasOnline = connected;
    }
    if (!connected) return;
    units.update();
    pollCard(millis());
}
