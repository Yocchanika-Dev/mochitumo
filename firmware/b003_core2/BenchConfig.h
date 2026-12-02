#pragma once
#include <stdint.h>

namespace bench {
constexpr int nfcSda = 32;
constexpr int nfcScl = 33;
constexpr int servoGpio = 26;
constexpr unsigned unlockAngle = 90;
constexpr unsigned lockAngle = 0;
constexpr uint32_t settleMs = 1000;
constexpr unsigned minPulseUs = 1000;
constexpr unsigned maxPulseUs = 2000;
static_assert(unlockAngle <= 180 && lockAngle <= 180, "Servo angle out of range");
static_assert(servoGpio != nfcSda && servoGpio != nfcScl, "Servo conflicts with NFC");
static_assert(settleMs > 0 && settleMs < 8000, "Leave time for Backend result delivery");
}
