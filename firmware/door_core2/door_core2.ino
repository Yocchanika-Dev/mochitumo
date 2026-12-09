#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <esp_system.h>
#include <time.h>

#include "RequestFlow.h"
#include "ScanWindow.h"
#include "Core2Screen.h"
#include "WiFiFailover.h"
#include "NvsOperationStore.h"
#include "TerminalConfig.h"
#include "TransportPolicy.h"

#ifdef TERMINAL_USE_CARD_BRIDGE
constexpr bool DIRECT_NFC = false;
constexpr bool readerReady = true;
#if __has_include("bridge.h")
#include "bridge.h"
#else
#include "bridge.example.h"
#endif
#else
#include "DirectCardReader.h"
constexpr bool DIRECT_NFC = true;
constexpr bool CARD_USE_MOCK = false;
DirectCardReader directReader;
bool readerReady = false;
#endif

// Local PoC defaults; these values are not part of the Backend contract.
constexpr unsigned MAX_RETRIES = 2;
constexpr uint32_t RETRY_DELAY_MS = 2000;
constexpr uint32_t TRIGGER_COOLDOWN_MS = 1000;
constexpr uint16_t HTTP_TIMEOUT_MS = 5000;
constexpr int32_t CONNECT_TIMEOUT_MS = 3000;
constexpr uint32_t WIFI_ATTEMPT_TIMEOUT_MS = 15000;
constexpr uint32_t WIFI_ROUND_DELAY_MS = 10000;
#ifdef TERMINAL_USE_CARD_BRIDGE
constexpr char MOCK_CARD_IDM[] = "012E5CE5D8107067";
#endif

struct WiFiProfile {
  const char* ssid;
  const char* password;
};

const WiFiProfile wifiProfiles[terminal::WIFI_PROFILE_COUNT] = {
  {WIFI_SSID, WIFI_PASSWORD},
  {WIFI_FALLBACK_1_SSID, WIFI_FALLBACK_1_PASSWORD},
  {WIFI_FALLBACK_2_SSID, WIFI_FALLBACK_2_PASSWORD}
};

terminal::WiFiFailoverSettings wifiSettings() {
  terminal::WiFiFailoverSettings settings;
  settings.attemptTimeoutMs = WIFI_ATTEMPT_TIMEOUT_MS;
  settings.roundDelayMs = WIFI_ROUND_DELAY_MS;
  return settings;
}

terminal::WiFiFailover wifiFailover(
  {{WIFI_SSID[0] != '\0', WIFI_FALLBACK_1_SSID[0] != '\0', WIFI_FALLBACK_2_SSID[0] != '\0'}},
  wifiSettings());

void serviceWiFi() {
  const terminal::WiFiPhase before = wifiFailover.phase();
  const int profile = wifiFailover.poll(millis(), WiFi.status() == WL_CONNECTED);
  if (profile >= 0) {
    Serial.printf("Wi-Fi: trying profile %d/3 (main, fallback 1, fallback 2).\n", profile + 1);
    WiFi.disconnect(false, false);
    WiFi.begin(wifiProfiles[profile].ssid, wifiProfiles[profile].password);
  } else if (wifiFailover.phase() == terminal::WiFiPhase::Connected && before != wifiFailover.phase()) {
    Serial.printf("Wi-Fi connected via profile %d/3. IP: %s; subnet mask: %s; gateway: %s\n",
                  wifiFailover.profile() + 1, WiFi.localIP().toString().c_str(),
                  WiFi.subnetMask().toString().c_str(), WiFi.gatewayIP().toString().c_str());
  } else if (wifiFailover.phase() == terminal::WiFiPhase::Waiting && before != wifiFailover.phase()) {
    Serial.printf("Wi-Fi: all configured profiles failed; restart from main in %lu ms.\n",
                  (unsigned long)WIFI_ROUND_DELAY_MS);
  }
}

terminal::Settings flowSettings() {
  terminal::Settings settings;
  settings.maxRetries = MAX_RETRIES;
  settings.retryDelayMs = RETRY_DELAY_MS;
  settings.cooldownMs = TRIGGER_COOLDOWN_MS;
  return settings;
}

terminal::NvsOperationStore operationStore;
terminal::DurableRequest requestFlow(operationStore, API_URL, DEVICE_ID, flowSettings());
bool terminalConfigured = false;
bool storageErrorReported = false;
bool resultDismissed = false;
terminal::ScanWindow scanWindow;
Core2Screen screen;

bool backendReady() {
  return terminal::transportReady(API_URL, WiFi.status() == WL_CONNECTED, time(nullptr));
}

bool beginBackendHttp(HTTPClient& http, WiFiClient& plain, WiFiClientSecure& tls, const char* url) {
  if (!backendReady() || !terminal::transportConfigured(url, BACKEND_CA_CERT, ALLOW_TEST_HTTP)) return false;
  http.setConnectTimeout(CONNECT_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.useHTTP10(true);
  if (terminal::isHttps(url)) {
    tls.setCACert(BACKEND_CA_CERT);
    tls.setHandshakeTimeout(4);
    return http.begin(tls, url);
  }
  return http.begin(plain, url);  // Explicit isolated-test HTTP only.
}

terminal::ScreenView currentView() {
  return terminal::screenView(scanWindow, requestFlow.flow(), terminalConfigured,
                              requestFlow.healthy(), backendReady(),
                              resultDismissed, millis(), DIRECT_NFC, readerReady);
}

void drawScreen() {
  screen.draw(currentView(), WiFi.status() == WL_CONNECTED, CARD_USE_MOCK);
}

void reportStorageError() {
  if (storageErrorReported) return;
  storageErrorReported = true;
  Serial.printf("NVS operation unavailable (detail %u). New requests and HTTP sends are blocked.\n",
                unsigned(requestFlow.error()));
  Serial.println("Keep stored data. Check original API URL/device ID and reconcile with Backend before clearing NVS.");
}

#ifdef TERMINAL_USE_CARD_BRIDGE
// Scan sessions are internal to the Mac input bridge; Backend payloads are unchanged.
terminal::HttpResponse postBridge(const char* action, const std::string& sessionId) {
  if (CARD_USE_MOCK) {
    JsonDocument mock;
    mock["session_id"] = sessionId;
    if (String(action) == "start") mock["expires_in_ms"] = 30000;
    else if (String(action) == "claim") { mock["card_uid"] = MOCK_CARD_IDM; mock["scan_id"] = "mock-scan"; }
    else mock["cancelled"] = true;
    std::string body;
    serializeJson(mock, body);
    return {200, body};
  }
  if (WiFi.status() != WL_CONNECTED) return {-1, ""};
  const std::string endpoint = terminal::bridgeEndpoint(CARD_BRIDGE_URL, action);
  if (endpoint.empty()) return {-1, ""};
  WiFiClient connection;
  HTTPClient http;
  http.setConnectTimeout(800);
  http.setTimeout(1000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(connection, endpoint.c_str())) return {-1, ""};
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Bridge-Key", CARD_BRIDGE_KEY);
  JsonDocument payload;
  payload["session_id"] = sessionId;
  std::string body;
  serializeJson(payload, body);
  const int status = http.POST(String(body.c_str()));
  const String response = status > 0 ? http.getString() : String();
  http.end();
  return {status, response.c_str()};
}

#endif

// Read-only diagnostics. These never create/cancel a request or change its UUID.
void printNetworkInfo() {
  Serial.printf("Wi-Fi status: %d; SSID: %s; IP: %s; subnet mask: %s; gateway: %s\n",
                int(WiFi.status()), WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(),
                WiFi.subnetMask().toString().c_str(), WiFi.gatewayIP().toString().c_str());
}

void checkBackendHealth() {
  printNetworkInfo();
  if (!backendReady()) {
    Serial.println("Health check skipped: waiting for Wi-Fi / verified TLS clock.");
    return;
  }
  std::string url = API_URL;
  const std::string suffix = "/requests";
  if (url.size() < suffix.size() || url.compare(url.size() - suffix.size(), suffix.size(), suffix) != 0) {
    Serial.println("Health check skipped: unexpected API URL suffix.");
    return;
  }
  url.replace(url.size() - suffix.size(), suffix.size(), "/health");
  WiFiClient connection;
  WiFiClientSecure tls;
  HTTPClient http;
  if (!beginBackendHttp(http, connection, tls, url.c_str())) {
    Serial.println("Health check could not initialize HTTP.");
    return;
  }
  const int status = http.GET();
  const String body = status > 0 ? http.getString() : HTTPClient::errorToString(status);
  http.end();
  Serial.printf("Health HTTP status: %d\nHealth response: %s\n", status, body.c_str());
}

// Inspect only: no request send, UUID change, or NVS modification.
void printOperationInfo() {
  const auto view = currentView();
  Serial.printf("Operation state: %u; client_request_id: %s; scan_phase: %u; healthy: %d\n",
                unsigned(requestFlow.state()), requestFlow.clientRequestId().c_str(),
                unsigned(scanWindow.phase()), int(requestFlow.healthy()));
  Serial.printf("Screen title: %s\n", view.title.c_str());
}

// Serial r/t remain available for debugging alongside the touchscreen.

char pollRequestTrigger() {
  char trigger = 0;
  while (Serial.available()) {
    const char input = Serial.read();
    if (trigger == 0 && (input == 'r' || input == 't' || input == 'h' || input == 'i' || input == 'q' || input == 'c')) trigger = input;
  }
  return trigger;  // Coalesce a burst such as "rrrr\r\n" into one operation.
}

std::string generateClientRequestId() {
  uint8_t bytes[16];
  esp_fill_random(bytes, sizeof(bytes));
  bytes[6] = (bytes[6] & 0x0F) | 0x40;
  bytes[8] = (bytes[8] & 0x3F) | 0x80;
  char uuid[37];
  snprintf(uuid, sizeof(uuid),
           "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X",
           bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
           bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
  return uuid;
}

terminal::HttpResponse postRequest(const std::string& body) {
  if (!backendReady()) {
    Serial.println("Waiting for Wi-Fi / verified TLS clock; keep the same operation for retry.");
    return {-1, ""};
  }
  WiFiClient connection;
  WiFiClientSecure tls;
  HTTPClient http;
  if (!beginBackendHttp(http, connection, tls, API_URL)) return {-1, ""};
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Id", DEVICE_ID);
  http.addHeader("X-Device-Key", DEVICE_KEY);
  const int status = http.POST(String(body.c_str()));
  const String responseBody = status > 0 ? http.getString() : String();
  http.end();
  return {status, responseBody.c_str()};
}

void printResult() {
  const terminal::Result& result = requestFlow.result();
  Serial.printf("HTTP status: %d\n", result.httpStatus);
  if (!result.error.empty()) Serial.printf("error: %s\n", result.error.c_str());
  switch (requestFlow.state()) {
    case terminal::State::Succeeded:
      Serial.printf("request_id: %s; student_id: %s; status: %s\n",
                    result.requestId.c_str(), result.studentId.c_str(), result.status.c_str());
      Serial.println("Backend response confirmed. 't': replay same operation.");
      break;
    case terminal::State::Rejected:
      if (!result.existingRequestId.empty()) {
        Serial.printf("existing_request_id: %s; existing_status: %s\n",
                      result.existingRequestId.c_str(), result.existingStatus.c_str());
      }
      if (result.error == "IDEMPOTENCY_CONFLICT") {
        Serial.println("BUG: same ID was used with a different payload; investigate terminal state.");
      }
      Serial.println("Rejected; no automatic retry.");
      break;
    case terminal::State::Waiting:
      Serial.printf("Retry %u/%u in %lu ms; frozen ID/payload retained.\n",
                    requestFlow.retriesUsed(), MAX_RETRIES, (unsigned long)RETRY_DELAY_MS);
      break;
    case terminal::State::Exhausted:
    case terminal::State::ProtocolError:
      Serial.println("Outcome uncertain. New 'r' blocked; 't' retries the same operation once.");
      Serial.println("Operation saved in NVS. After restart use 't' to send the same ID/payload once.");
      break;
    default:
      break;
  }
}

void startRequest(const std::string& uid) {
  if (requestFlow.start(uid, generateClientRequestId(), millis())) {
    resultDismissed = false;
    Serial.printf("New client_request_id: %s (saved in NVS)\n", requestFlow.clientRequestId().c_str());
  } else if (!requestFlow.healthy()) {
    reportStorageError();
  }
}

#ifdef TERMINAL_USE_CARD_BRIDGE
void serviceScan() {
  const bool wasActive = scanWindow.active();
  scanWindow.tick(millis());
  if (scanWindow.due(millis())) {
    const char* action = scanWindow.phase() == terminal::ScanPhase::Arming ? "start" : "claim";
    const terminal::HttpResponse response = postBridge(action, scanWindow.sessionId());
    scanWindow.receive(response, millis());
    if (response.status != 200 && response.status != 204) {
      Serial.printf("Card bridge HTTP status: %d\n", response.status);
    }
  }
  if (scanWindow.phase() == terminal::ScanPhase::Complete) {
    const std::string uid = scanWindow.takeCard();
    startRequest(uid);
  } else if (wasActive && !scanWindow.active()) {
    Serial.println("Card read stopped. No new Backend request created.");
    drawScreen();
    postBridge("cancel", scanWindow.sessionId());  // Best effort; remote TTL also expires.
  }
}

#else
void serviceScan() {
  if (!readerReady) return;
  // Observe the presentation even while busy so a held card cannot submit
  // when the network or request flow later becomes available.
  const std::string uid = directReader.poll(millis());
  if (!uid.empty() && backendReady() && requestFlow.canStart(millis())) {
    startRequest(uid);
  }
}
#endif

void setup() {
  screen.begin();
  if (!operationStore.begin() || !requestFlow.initialize(millis())) {
    reportStorageError();
    drawScreen();
    return;
  }
  if (!requestFlow.body().empty()) {
    Serial.printf("Restored operation: %s\n", requestFlow.clientRequestId().c_str());
    printResult();
  }
  if (!TERMINAL_CONFIGURED || !wifiFailover.hasConfiguredNetwork() ||
      !terminal::transportConfigured(API_URL, BACKEND_CA_CERT, ALLOW_TEST_HTTP)) {
    Serial.println("Configure DoorConfig.h OR secrets.h: Wi-Fi, device, HTTPS URL and trusted CA.");
    drawScreen();
    return;
  }
#ifdef TERMINAL_USE_CARD_BRIDGE
  if (!CARD_USE_MOCK && (terminal::bridgeEndpoint(CARD_BRIDGE_URL, "start").empty() ||
      CARD_BRIDGE_KEY[0] == '\0' || String(CARD_BRIDGE_KEY) == "REPLACE_WITH_BRIDGE_KEY")) {
    Serial.println("Configure bridge.h with the reader Mac LAN URL and the shared bridge key first.");
    drawScreen();
    return;
  }
#else
  readerReady = directReader.begin();
  if (!readerReady) Serial.println("NFC initialization failed. Check Port A and restart.");
#endif
  terminalConfigured = true;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false, false);
  configTime(0, 0, "ntp.nict.jp", "pool.ntp.org");
  serviceWiFi();
  Serial.println("Wi-Fi failover: main -> fallback 1 -> fallback 2. Empty SSIDs skipped.");
#ifdef TERMINAL_USE_CARD_BRIDGE
  Serial.println(CARD_USE_MOCK ? "Card input: MOCK (explicitly enabled)." : "Card input: Mac + USB reader via LAN bridge.");
  Serial.println("Tap '借りたい' (or r), wait for scan guidance, THEN present card. t: same operation replay.");
  Serial.println("Diagnostics: i = network info; h = GET /api/health; q = operation info; c = stop card-read window only.");
#else
  Serial.println("Card input: Unit NFC on Port A. Present one card after Wi-Fi connects.");
  Serial.println("Diagnostics: i = network info; h = GET /api/health; q = operation info; t = same operation replay.");
#endif
  drawScreen();
}

void loop() {
  M5.update();
  if (!terminalConfigured || !requestFlow.healthy()) {
    if (!requestFlow.healthy()) reportStorageError();
    drawScreen();
    delay(20);
    return;
  }
  serviceWiFi();
  // Process the displayed cancel action before polling for a card.
  drawScreen();
  terminal::ScreenAction action = screen.pressed();
  const char trigger = pollRequestTrigger();
  if (trigger == 'r') action = terminal::ScreenAction::Start;
  else if (trigger == 't') action = terminal::ScreenAction::Retry;
  else if (trigger == 'c') action = terminal::ScreenAction::CancelScan;

  if (trigger == 'h') checkBackendHealth();
  else if (trigger == 'i') printNetworkInfo();
  else if (trigger == 'q') printOperationInfo();

#ifdef TERMINAL_USE_CARD_BRIDGE
  if (action == terminal::ScreenAction::Start) {
    if (!scanWindow.active() && requestFlow.canStart(millis()) && backendReady()) {
      scanWindow.start(generateClientRequestId(), millis());  // Internal scan ID, not an application ID.
      resultDismissed = true;
    }
  } else if (action == terminal::ScreenAction::CancelScan && scanWindow.active()) {
    scanWindow.cancel();
    drawScreen();
    postBridge("cancel", scanWindow.sessionId());
  } else
#endif
  if (action == terminal::ScreenAction::Retry && !scanWindow.active()) {
    if (requestFlow.replay()) { scanWindow.reset(); resultDismissed = false; }
  } else if (action == terminal::ScreenAction::Dismiss) {
    scanWindow.reset();
    resultDismissed = true;
  }
  drawScreen();
  serviceScan();
  drawScreen();

  // Waiting for Wi-Fi does not spend HTTP retries or replace the operation ID.
  if (requestFlow.due(millis()) && backendReady() && requestFlow.prepareSend(millis())) {
    drawScreen();
    Serial.printf("POST client_request_id: %s\n", requestFlow.clientRequestId().c_str());
    const terminal::HttpResponse response = postRequest(requestFlow.body());
    if (!requestFlow.receive(response, millis())) reportStorageError();
    resultDismissed = false;
    // Inputs queued during HTTP are not fresh presses on the newly shown result.
    while (Serial.available()) Serial.read();
    M5.update();
    printResult();
  }
  if (!requestFlow.healthy()) reportStorageError();
  drawScreen();
  delay(10);
}
