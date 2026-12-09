#pragma once

#include <cstring>

namespace terminal {
inline bool isHttps(const char* url) {
  return url && std::strncmp(url, "https://", 8) == 0;
}

inline bool transportConfigured(const char* url, const char* caCert, bool allowTestHttp) {
  if (isHttps(url)) return caCert && caCert[0] != '\0';
  return allowTestHttp && url && std::strncmp(url, "http://", 7) == 0;
}

inline bool transportReady(const char* url, bool wifiConnected, long long unixTime) {
  // HTTPS certificate validity requires a synchronized clock, not just Wi-Fi.
  return wifiConnected && (!isHttps(url) || unixTime >= 1704067200LL);
}
}  // namespace terminal
