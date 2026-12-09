#pragma once

#include <ArduinoJson.h>
#include <cstdint>
#include <string>

namespace terminal {

struct Settings {
  unsigned maxRetries = 2;  // Additional automatic attempts, not total attempts.
  uint32_t retryDelayMs = 2000;
  uint32_t cooldownMs = 1000;
};

enum class State { Idle, Ready, Waiting, Succeeded, Rejected, Exhausted, ProtocolError };
enum class RestoreResult { Restored, InvalidRecord, IdentityMismatch };

struct HttpResponse {
  int status;
  std::string body;
};

struct Result {
  int httpStatus = 0;
  std::string error;
  std::string requestId;
  std::string studentId;
  std::string status;
  std::string existingRequestId;
  std::string existingStatus;
};

inline bool terminalError(const std::string& error) {
  return error == "INVALID_REQUEST" || error == "DEVICE_AUTH_FAILED" ||
         error == "CARD_DISABLED" || error == "CARD_NOT_REGISTERED" ||
         error == "ACTIVE_REQUEST_EXISTS" || error == "IDEMPOTENCY_CONFLICT";
}

inline bool knownStatus(const std::string& status) {
  return status == "requesting" || status == "approved" || status == "rented" ||
         status == "returned" || status == "cancelled";
}

// Hardware-independent operation lifecycle. POST always uses the frozen body.
class RequestFlow {
 public:
  explicit RequestFlow(Settings settings = Settings()) : settings_(settings) {}

  bool canStart(uint32_t now) const {
    return (state_ == State::Idle || state_ == State::Succeeded || state_ == State::Rejected) &&
           (!hasStarted_ || uint32_t(now - lastStarted_) >= settings_.cooldownMs);
  }

  bool start(const std::string& cardUid, const std::string& id, uint32_t now) {
    if (!canStart(now) || cardUid.empty() || id.empty()) return false;
    JsonDocument document;
    document["card_uid"] = cardUid;
    document["action"] = "request";
    document["client_request_id"] = id;
    body_.clear();
    serializeJson(document, body_);
    clientRequestId_ = id;
    result_ = Result();
    retriesUsed_ = 0;
    hasStarted_ = true;
    lastStarted_ = now;
    state_ = State::Ready;
    return true;
  }

  bool due(uint32_t now) const {
    return state_ == State::Ready ||
           (state_ == State::Waiting && uint32_t(now - retrySince_) >= settings_.retryDelayMs);
  }

  // After uncertain outcomes, forbid a new UUID. Manual 't' sends this body once.
  // Also permits a successful operation to be replayed for the T2 idempotency check.
  bool replay() {
    if (state_ != State::Exhausted && state_ != State::ProtocolError &&
        state_ != State::Succeeded) return false;
    retriesUsed_ = settings_.maxRetries;
    state_ = State::Ready;
    return true;
  }

  void receive(const HttpResponse& response, uint32_t now) {
    if (!due(now)) return;
    result_ = Result();
    result_.httpStatus = response.status;
    JsonDocument document;
    const bool jsonOk = !deserializeJson(document, response.body) && document.is<JsonObject>();
    if (jsonOk) {
      result_.error = document["error"] | "";
      result_.existingRequestId = document["existing_request_id"] | "";
      result_.existingStatus = document["existing_status"] | "";
    }

    // Retry 429 and 5xx like main; documented terminal errors still take priority.
    if ((response.status >= 400 && response.status < 500 && response.status != 429) || terminalError(result_.error)) {
      if (result_.error.empty()) result_.error = "HTTP_CLIENT_ERROR";
      state_ = State::Rejected;
      return;
    }
    if (response.status <= 0 || response.status == 429 ||
        (response.status >= 500 && response.status < 600)) {
      if (result_.error.empty()) {
        result_.error = response.status <= 0 ? "TRANSPORT_ERROR" : "INTERNAL_ERROR";
      }
      if (retriesUsed_ < settings_.maxRetries) {
        ++retriesUsed_;
        retrySince_ = now;
        state_ = State::Waiting;
      } else {
        state_ = State::Exhausted;
      }
      return;
    }

    if ((response.status == 200 || response.status == 201) && jsonOk &&
        document["success"].is<bool>() && document["success"].as<bool>() &&
        result_.error.empty()) {
      result_.requestId = document["request_id"] | "";
      result_.studentId = document["student_id"] | "";
      result_.status = document["status"] | "";
      if (!result_.requestId.empty() && !result_.studentId.empty() && knownStatus(result_.status)) {
        state_ = State::Succeeded;
        return;
      }
    }
    // Unknown HTTP codes/malformed successes are not evidence of request failure.
    if (result_.error.empty()) result_.error = "UNEXPECTED_RESPONSE";
    state_ = State::ProtocolError;
  }

  State state() const { return state_; }
  const std::string& body() const { return body_; }
  const std::string& clientRequestId() const { return clientRequestId_; }
  const Result& result() const { return result_; }
  unsigned retriesUsed() const { return retriesUsed_; }

  // Internal durable record. Credentials are never included; the POST body stays
  // byte-for-byte identical, including after power loss or firmware restart.
  std::string checkpoint(const std::string& apiUrl, const std::string& deviceId) const {
    if (state_ == State::Idle || body_.empty()) return "";
    JsonDocument document;
    document["version"] = 1;
    document["api_url"] = apiUrl;
    document["device_id"] = deviceId;
    document["body"] = body_;
    document["state"] = static_cast<unsigned>(state_);
    auto result = document["result"].to<JsonObject>();
    result["http_status"] = result_.httpStatus;
    result["error"] = result_.error;
    result["request_id"] = result_.requestId;
    result["student_id"] = result_.studentId;
    result["status"] = result_.status;
    result["existing_request_id"] = result_.existingRequestId;
    result["existing_status"] = result_.existingStatus;
    std::string saved;
    serializeJson(document, saved);
    return saved;
  }

  RestoreResult restoreCheckpoint(const std::string& saved, const std::string& apiUrl,
                                  const std::string& deviceId, uint32_t now) {
    JsonDocument document;
    if (deserializeJson(document, saved) || !document.is<JsonObject>() ||
        !document["version"].is<int>() || document["version"].as<int>() != 1 ||
        !document["api_url"].is<const char*>() || !document["device_id"].is<const char*>() ||
        !document["body"].is<const char*>() || !document["state"].is<unsigned>() ||
        !document["result"].is<JsonObject>()) return RestoreResult::InvalidRecord;
    const unsigned state = document["state"].as<unsigned>();
    if (state == unsigned(State::Idle) || state > unsigned(State::ProtocolError)) return RestoreResult::InvalidRecord;
    if (apiUrl != (document["api_url"] | "") || deviceId != (document["device_id"] | "")) {
      return RestoreResult::IdentityMismatch;
    }
    const std::string body = document["body"] | "";
    JsonDocument payload;
    if (deserializeJson(payload, body) || !payload.is<JsonObject>() || payload.size() != 3 ||
        !payload["card_uid"].is<const char*>() || !payload["client_request_id"].is<const char*>() ||
        std::string(payload["action"] | "") != "request" ||
        std::string(payload["card_uid"] | "").empty() ||
        std::string(payload["client_request_id"] | "").empty()) return RestoreResult::InvalidRecord;
    const JsonObjectConst result = document["result"].as<JsonObjectConst>();
    if (!result["http_status"].is<int>()) return RestoreResult::InvalidRecord;
    for (const char* key : {"error", "request_id", "student_id", "status", "existing_request_id", "existing_status"}) {
      if (!result[key].is<const char*>()) return RestoreResult::InvalidRecord;
    }
    Result restored;
    restored.httpStatus = result["http_status"].as<int>();
    restored.error = result["error"].as<std::string>();
    restored.requestId = result["request_id"].as<std::string>();
    restored.studentId = result["student_id"].as<std::string>();
    restored.status = result["status"].as<std::string>();
    restored.existingRequestId = result["existing_request_id"].as<std::string>();
    restored.existingStatus = result["existing_status"].as<std::string>();
    const State previous = static_cast<State>(state);
    if (previous == State::Succeeded &&
        ((restored.httpStatus != 200 && restored.httpStatus != 201) || !restored.error.empty() ||
         restored.requestId.empty() || restored.studentId.empty() || !knownStatus(restored.status))) {
      return RestoreResult::InvalidRecord;
    }
    if (previous == State::Rejected &&
        !((restored.httpStatus >= 400 && restored.httpStatus < 500) || terminalError(restored.error))) {
      return RestoreResult::InvalidRecord;
    }
    body_ = body;
    clientRequestId_ = payload["client_request_id"].as<std::string>();
    result_ = restored;
    hasStarted_ = true;
    lastStarted_ = now;
    retriesUsed_ = settings_.maxRetries;
    // Reboots cannot replenish automatic retries. Unresolved operations wait for t.
    state_ = (previous == State::Succeeded || previous == State::Rejected) ? previous : State::Exhausted;
    return RestoreResult::Restored;
  }

 private:
  Settings settings_;
  State state_ = State::Idle;
  std::string body_;
  std::string clientRequestId_;
  Result result_;
  unsigned retriesUsed_ = 0;
  bool hasStarted_ = false;
  uint32_t lastStarted_ = 0;
  uint32_t retrySince_ = 0;
};

}  // namespace terminal
