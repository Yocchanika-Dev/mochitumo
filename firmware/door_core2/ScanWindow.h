#pragma once

#include "CardBridge.h"

namespace terminal {

enum class ScanPhase { Idle, Arming, Waiting, Complete, TimedOut, Failed, Cancelled };

class ScanWindow {
 public:
  explicit ScanWindow(uint32_t timeoutMs = 30000, uint32_t pollMs = 300)
      : timeoutMs_(timeoutMs), pollMs_(pollMs) {}
  bool active() const { return phase_ == ScanPhase::Arming || phase_ == ScanPhase::Waiting; }
  ScanPhase phase() const { return phase_; }
  const std::string& sessionId() const { return sessionId_; }
  const std::string& error() const { return error_; }
  bool start(const std::string& id, uint32_t now) {
    if (active() || id.empty()) return false;
    sessionId_ = id;
    uid_.clear();
    error_.clear();
    since_ = now;
    attempted_ = false;
    failures_ = 0;
    phase_ = ScanPhase::Arming;
    return true;
  }
  void tick(uint32_t now) {
    if (active() && uint32_t(now - since_) >= timeoutMs_) phase_ = ScanPhase::TimedOut;
  }
  uint32_t remainingMs(uint32_t now) const {
    const uint32_t elapsed = uint32_t(now - since_);
    return active() && elapsed < timeoutMs_ ? timeoutMs_ - elapsed : 0;
  }
  bool due(uint32_t now) const {
    return active() && uint32_t(now - since_) < timeoutMs_ &&
           (!attempted_ || uint32_t(now - attemptedAt_) >= pollMs_);
  }
  void attempted(uint32_t now) { attempted_ = true; attemptedAt_ = now; }
  void receive(const HttpResponse& response, uint32_t now) {
    tick(now);
    if (!active()) return;
    attempted(now);
    if (response.status <= 0 || response.status == 500) {
      if (++failures_ >= 3) { phase_ = ScanPhase::Failed; error_ = "BRIDGE_UNREACHABLE"; }
      return;
    }
    failures_ = 0;
    if (response.status == 410) { phase_ = ScanPhase::TimedOut; return; }
    if (phase_ == ScanPhase::Waiting && response.status == 204) return;
    if (response.status == 200) {
      if (phase_ == ScanPhase::Arming) {
        JsonDocument document;
        if (!deserializeJson(document, response.body) && document.is<JsonObject>() &&
            sessionId_ == (document["session_id"] | "") && document["expires_in_ms"].is<unsigned>() &&
            document["expires_in_ms"].as<unsigned>() > 0) {
          phase_ = ScanPhase::Waiting;
          return;
        }
      } else {
        uid_ = cardUidFromBridge(response, sessionId_);
        if (!uid_.empty()) { phase_ = ScanPhase::Complete; return; }
      }
    }
    phase_ = ScanPhase::Failed;
    error_ = "INVALID_BRIDGE_RESPONSE";
  }
  void cancel() { if (active()) { phase_ = ScanPhase::Cancelled; uid_.clear(); } }
  void reset() { if (!active()) { phase_ = ScanPhase::Idle; uid_.clear(); } }
  std::string takeCard() {
    if (phase_ != ScanPhase::Complete) return "";
    const std::string uid = uid_;
    uid_.clear();
    phase_ = ScanPhase::Idle;
    return uid;
  }

 private:
  ScanPhase phase_ = ScanPhase::Idle;
  std::string sessionId_;
  std::string uid_;
  std::string error_;
  uint32_t timeoutMs_;
  uint32_t pollMs_;
  uint32_t since_ = 0;
  uint32_t attemptedAt_ = 0;
  bool attempted_ = false;
  unsigned failures_ = 0;
};

}  // namespace terminal
