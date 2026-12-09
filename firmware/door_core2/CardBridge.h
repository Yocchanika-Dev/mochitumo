#pragma once

#include "RequestFlow.h"

namespace terminal {

// Internal Mac -> Core2 payload. This is NOT a Backend request payload.
inline std::string cardUidFromBridge(const HttpResponse& response, const std::string& expectedSession = "") {
  if (response.status != 200) return "";
  JsonDocument document;
  if (deserializeJson(document, response.body) || !document.is<JsonObject>()) return "";
  const std::string uid = document["card_uid"] | "";
  const std::string scanId = document["scan_id"] | "";
  if (!expectedSession.empty() && expectedSession != (document["session_id"] | "")) return "";
  if (scanId.empty() || uid.size() != 16) return "";
  for (char c : uid) {
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return "";
  }
  return uid;  // Backend still owns normalization/student lookup.
}

inline std::string bridgeEndpoint(const std::string& claimUrl, const std::string& action) {
  const std::string suffix = "/claim";
  if (claimUrl.size() < suffix.size() || claimUrl.compare(claimUrl.size() - suffix.size(), suffix.size(), suffix) != 0 ||
      (action != "start" && action != "claim" && action != "cancel")) return "";
  return claimUrl.substr(0, claimUrl.size() - suffix.size()) + "/" + action;
}

}  // namespace terminal
