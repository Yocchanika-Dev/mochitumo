#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace terminal {

constexpr std::size_t WIFI_PROFILE_COUNT = 3;

struct WiFiFailoverSettings {
  uint32_t attemptTimeoutMs = 15000;
  uint32_t roundDelayMs = 10000;
};

enum class WiFiPhase { Idle, Connecting, Connected, Waiting };

// Hardware-independent connection scheduler. poll() returns a profile index to
// start, or -1. A working fallback stays connected until it actually disconnects.
class WiFiFailover {
 public:
  explicit WiFiFailover(std::array<bool, WIFI_PROFILE_COUNT> enabled,
                        WiFiFailoverSettings settings = WiFiFailoverSettings())
      : enabled_(enabled), settings_(settings) {}

  bool hasConfiguredNetwork() const { return nextEnabled(0) >= 0; }
  WiFiPhase phase() const { return phase_; }
  int profile() const { return profile_; }

  int poll(uint32_t now, bool connected) {
    if (!hasConfiguredNetwork()) return -1;
    if (connected && profile_ >= 0) {
      phase_ = WiFiPhase::Connected;
      return -1;
    }

    int next = -1;
    if (phase_ == WiFiPhase::Idle || phase_ == WiFiPhase::Connected) {
      next = nextEnabled(0);  // On loss, try main -> fallback 1 -> fallback 2.
    } else if (phase_ == WiFiPhase::Connecting) {
      if (uint32_t(now - since_) < settings_.attemptTimeoutMs) return -1;
      next = nextEnabled(profile_ + 1);
      if (next < 0) {
        phase_ = WiFiPhase::Waiting;
        since_ = now;
        return -1;
      }
    } else {
      if (uint32_t(now - since_) < settings_.roundDelayMs) return -1;
      next = nextEnabled(0);
    }
    profile_ = next;
    since_ = now;
    phase_ = WiFiPhase::Connecting;
    return profile_;
  }

 private:
  int nextEnabled(int begin) const {
    for (int i = begin; i < int(WIFI_PROFILE_COUNT); ++i) {
      if (enabled_[i]) return i;
    }
    return -1;
  }

  std::array<bool, WIFI_PROFILE_COUNT> enabled_;
  WiFiFailoverSettings settings_;
  WiFiPhase phase_ = WiFiPhase::Idle;
  int profile_ = -1;
  uint32_t since_ = 0;
};

}  // namespace terminal
