#include <ArduinoJson.h>
#include <M5Unified.h>
#include <M5UnitUnified.h>
#include <M5UnitUnifiedNFC.h>
#include <Wire.h>
#include <esp_log.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>
#include <nvs.h>

#include "BenchConfig.h"

namespace {
constexpr char DEVICE[] = "BIKE03";
constexpr char RELAY[] = "RELAY01";
constexpr char BIKE[] = "B003";
constexpr size_t MAX_LINE = 1024;
constexpr size_t MAX_ID = 128;
constexpr uint32_t TAP_RETRY_MS = 2000;
constexpr uint32_t POLL_MS = 150;
constexpr unsigned CLEAR_POLLS = 3;
constexpr unsigned PWM_HZ = 50;
constexpr unsigned PWM_BITS = 14;
constexpr char HEX_DIGITS[] = "0123456789ABCDEF";

enum class Outcome : uint8_t { pending, succeeded, failed };
struct Command {
    char id[MAX_ID + 1]{};
    char request[MAX_ID + 1]{};
    bool unlock{};
    Outcome outcome{Outcome::pending};
};

nvs_handle_t journal;
bool journalReady{};
bool readerReady{};
bool armed{};
unsigned clearPolls{};
uint32_t lastPoll{};
m5::unit::UnitUnified units;
m5::unit::UnitNFC reader;
m5::nfc::NFCLayerF felica{reader};

char tapUid[17]{};
char tapId[37]{};
uint32_t lastTapSend{};
unsigned tapAttempts{};
bool tapPending{};
char line[MAX_LINE + 1]{};
size_t used{};
bool dropping{};

void status(const char* text) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.println(text);
}

void encodeHex(const uint8_t* bytes, size_t count, char* out) {
    for (size_t i = 0; i < count; ++i) {
        *out++ = HEX_DIGITS[bytes[i] >> 4];
        *out++ = HEX_DIGITS[bytes[i] & 15];
    }
    *out = 0;
}

void newTapId() {
    uint8_t bytes[16];
    esp_fill_random(bytes, sizeof(bytes));
    bytes[6] = (bytes[6] & 0x0F) | 0x40;
    bytes[8] = (bytes[8] & 0x3F) | 0x80;
    char hex[33];
    encodeHex(bytes, sizeof(bytes), hex);
    snprintf(tapId, sizeof(tapId), "%.8s-%.4s-%.4s-%.4s-%.12s",
             hex, hex + 8, hex + 12, hex + 16, hex + 20);
}

void frame(JsonDocument& doc, const char* type) {
    doc["v"] = 1;
    doc["message_type"] = type;
    doc["device_id"] = DEVICE;
    doc["relay_id"] = RELAY;
}

void send(const JsonDocument& doc) {
    char payload[MAX_LINE + 2];
    const size_t length = measureJson(doc);
    if (!length || length > MAX_LINE) return;
    serializeJson(doc, payload, sizeof(payload));
    payload[length] = '\n';
    Serial.write(reinterpret_cast<const uint8_t*>(payload), length + 1);
}

void reply(const Command& command, const char* type, const char* result = nullptr) {
    JsonDocument doc;
    frame(doc, type);
    doc["bike_id"] = BIKE;
    doc["request_id"] = command.request;
    doc["command_id"] = command.id;
    if (result) doc["result"] = result;
    send(doc);
}

void sendResult(const Command& command) {
    const bool ok = command.outcome == Outcome::succeeded;
    reply(command, "result", command.unlock ? (ok ? "unlock_success" : "unlock_failed")
                                           : (ok ? "lock_success" : "lock_failed"));
}

bool journalKey(const char* id, char (&key)[16]) {
    uint8_t digest[32];
    if (mbedtls_sha256(reinterpret_cast<const uint8_t*>(id), strlen(id), digest, 0) != 0)
        return false;
    key[0] = 'c';
    encodeHex(digest, 7, key + 1);
    return true;
}

bool save(const char* key, const Command& command) {
    if (nvs_set_blob(journal, key, &command, sizeof(command)) == ESP_OK &&
        nvs_commit(journal) == ESP_OK) return true;
    journalReady = false;
    status("Journal write failed");
    return false;
}

bool drive(bool unlock) {
    const unsigned angle = unlock ? bench::unlockAngle : bench::lockAngle;
    const unsigned pulse = bench::minPulseUs +
                           (bench::maxPulseUs - bench::minPulseUs) * angle / 180;
    const unsigned duty = pulse * (1u << PWM_BITS) / (1000000u / PWM_HZ);
    if (!ledcAttach(bench::servoGpio, PWM_HZ, PWM_BITS)) return false;
    const bool applied = ledcWrite(bench::servoGpio, duty);
    if (applied) delay(bench::settleMs);
    const bool detached = ledcDetach(bench::servoGpio);
    pinMode(bench::servoGpio, OUTPUT);
    digitalWrite(bench::servoGpio, LOW);
    return applied && detached;
}

bool copyId(JsonVariantConst value, char (&target)[MAX_ID + 1]) {
    const JsonString id = value.as<JsonString>();
    if (id.isNull() || !id.size() || id.size() > MAX_ID || strlen(id.c_str()) != id.size())
        return false;
    for (size_t i = 0; i < id.size(); ++i) {
        const char c = id.c_str()[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    memcpy(target, id.c_str(), id.size() + 1);
    return true;
}

void handleCommand(JsonDocument& doc) {
    if (!journalReady || doc["bike_id"] != BIKE) return;
    Command command{};
    if (!copyId(doc["command_id"], command.id) || !copyId(doc["request_id"], command.request))
        return;
    if (doc["action"] == "unlock") command.unlock = true;
    else if (doc["action"] != "lock") return;

    char key[16];
    if (!journalKey(command.id, key)) return;
    Command saved{};
    size_t length = sizeof(saved);
    const esp_err_t error = nvs_get_blob(journal, key, &saved, &length);
    if (error == ESP_OK) {
        if (length != sizeof(saved) || strncmp(saved.id, command.id, sizeof(saved.id)) ||
            strncmp(saved.request, command.request, sizeof(saved.request)) ||
            saved.unlock != command.unlock) {
            status("Journal ID conflict");
            return;
        }
        reply(command, "ack");
        if (saved.outcome == Outcome::pending) {
            saved.outcome = Outcome::failed;
            status("Interrupted command");
            if (!save(key, saved)) return;
        }
        sendResult(saved);
        return;
    }
    if (error != ESP_ERR_NVS_NOT_FOUND) {
        journalReady = false;
        status("Journal read failed");
        return;
    }
    if (!save(key, command)) return;
    reply(command, "ack");
    const bool ok = drive(command.unlock);
    command.outcome = ok ? Outcome::succeeded : Outcome::failed;
    if (save(key, command)) sendResult(command);
}

void receiveLine() {
    JsonDocument doc;
    if (deserializeJson(doc, line, used, DeserializationOption::NestingLimit(3)) ||
        !doc["v"].is<int>() || doc["v"] != 1 ||
        doc["device_id"] != DEVICE || doc["relay_id"] != RELAY) return;

    if (doc["message_type"] == "command") handleCommand(doc);
    else if (tapPending && doc["message_type"] == "card_tap_result" &&
             doc["client_request_id"] == tapId) {
        tapPending = false;
        memset(tapUid, 0, sizeof(tapUid));
    }
}

void readSerial() {
    for (unsigned budget = 2048; budget && Serial.available(); --budget) {
        const int byte = Serial.read();
        if (byte < 0) break;
        if (byte == '\n') {
            if (!dropping && used) receiveLine();
            used = 0;
            dropping = false;
        } else if (!dropping) {
            if (used < MAX_LINE) line[used++] = static_cast<char>(byte);
            else dropping = true;
        }
    }
}

void serviceTap(uint32_t now) {
    if (!tapPending || (tapAttempts && now - lastTapSend < TAP_RETRY_MS)) return;
    if (tapAttempts == 3) {
        tapPending = false;
        memset(tapUid, 0, sizeof(tapUid));
        status("Tap reply timeout");
        return;
    }
    JsonDocument doc;
    frame(doc, "card_tap");
    doc["action"] = "unlock";
    doc["card_uid"] = tapUid;
    doc["client_request_id"] = tapId;
    send(doc);
    ++tapAttempts;
    lastTapSend = now;
}

void pollCards(uint32_t now) {
    if (!readerReady || !journalReady || now - lastPoll < POLL_MS) return;
    lastPoll = now;
    using namespace m5::nfc::f;
    PICC card;
    if (!felica.polling(card, system_code_wildcard, RequestCode::None, TimeSlot::Slot1)) {
        if (clearPolls < CLEAR_POLLS && ++clearPolls == CLEAR_POLLS) armed = true;
        return;
    }
    clearPolls = 0;
    if (!armed) return;
    armed = false;
    if (tapPending) return;
    encodeHex(card.idm, sizeof(card.idm), tapUid);
    newTapId();
    tapPending = true;
    tapAttempts = 0;
}
}  // namespace

void setup() {
    esp_log_level_set("*", ESP_LOG_NONE);
    M5.begin();
    M5.Log.setLogLevel(m5::log_target_serial, ESP_LOG_NONE);
    Serial.setRxBufferSize(2048);
    Serial.begin(115200, SERIAL_8N1);
    Serial.setDebugOutput(false);
    Serial.write('\n');  // Delimit ESP32 ROM boot output before the first JSON frame.

    journalReady = nvs_open("b003-cmd-v1", NVS_READWRITE, &journal) == ESP_OK;
    auto config = reader.config();
    config.mode = m5::nfc::NFC::F;
    reader.config(config);
    Wire.begin(bench::nfcSda, bench::nfcScl, 400000);
    readerReady = units.add(reader, Wire) && units.begin();
    status(!journalReady ? "Journal unavailable" :
           !readerReady ? "NFC unavailable" : "B003 bench ready");
}

void loop() {
    readSerial();
    units.update();
    pollCards(millis());
    serviceTap(millis());
    delay(1);
}
