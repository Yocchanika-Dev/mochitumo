#pragma once

#include <M5UnitUnified.h>
#include <M5UnitUnifiedNFC.h>
#include <wiring/m5_unit_unified_wiring.hpp>

#include "CardPresentation.h"

class DirectCardReader {
 public:
  bool begin() {
    auto config = unit_.config();
    config.mode = m5::nfc::NFC::F;
    unit_.config(config);
    return m5::unit::wiring::addI2C(units_, unit_) && units_.begin();
  }

  std::string poll(uint32_t now) {
    if (uint32_t(now - lastPoll_) < 100) return {};
    lastPoll_ = now;
    units_.update();
    using namespace m5::nfc::f;
    PICC card{};
    const bool present = layer_.polling(card, system_code_wildcard, RequestCode::None, TimeSlot::Slot1);
    if (!presentation_.poll(present)) return {};

    constexpr char hex[] = "0123456789ABCDEF";
    std::string idm;
    idm.reserve(16);
    for (const uint8_t byte : card.idm) {
      idm.push_back(hex[byte >> 4]);
      idm.push_back(hex[byte & 0x0F]);
    }
    return idm;
  }

 private:
  m5::unit::UnitUnified units_;
  m5::unit::UnitNFC unit_;
  m5::nfc::NFCLayerF layer_{unit_};
  terminal::CardPresentation presentation_;
  uint32_t lastPoll_ = 0;
};
