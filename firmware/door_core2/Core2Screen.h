#pragma once

#include <M5Unified.h>
#include "TerminalScreen.h"

class Core2Screen {
 public:
  void begin() {
    auto config = M5.config();
    config.serial_baudrate = 115200;
    M5.begin(config);
    M5.Display.setRotation(1);
    M5.Display.setBrightness(180);
  }

  void draw(const terminal::ScreenView& view, bool online, bool mock) {
    const std::string signature = view.title + "\n" + view.line1 + "\n" + view.line2 + "\n" +
                                  view.button + (online ? "1" : "0") + (mock ? "1" : "0");
    action_ = view.action;
    if (signature == signature_) return;
    signature_ = signature;
    auto& display = M5.Display;
    display.fillScreen(0x0843);
    display.setTextColor(0xFFFF, 0x0843);
    display.setTextDatum(middle_center);
    text(view.title, 40, true);
    text(view.line1, 84, false);
    text(view.line2, 112, false);
    if (view.action != terminal::ScreenAction::None) {
      display.fillRoundRect(20, 146, 280, 62, 12, 0x05D3);
      display.setTextColor(0xFFFF, 0x05D3);
      text(view.button, 177, true);
    }
    display.setTextColor(0xC618, 0x0843);
    text(mock ? "MOCK入力" : online ? "Wi-Fi接続中" : "Wi-Fi未接続", 226, false);
  }

  terminal::ScreenAction pressed() const {
    if (action_ == terminal::ScreenAction::None || M5.Touch.getCount() == 0) return terminal::ScreenAction::None;
    const auto point = M5.Touch.getDetail(0);
    if (point.wasPressed() && point.x >= 20 && point.x < 300 && point.y >= 146 && point.y < 208) return action_;
    return terminal::ScreenAction::None;
  }

 private:
  void text(const std::string& value, int y, bool large) {
    auto& display = M5.Display;
    display.setFont(large ? &fonts::efontJA_24 : &fonts::efontJA_16);
    // Fit longer guidance without clipping on the 320px display.
    const int width = display.textWidth(value.c_str());
    display.setTextSize(width > 304 ? 304.0f / width : 1.0f);
    display.drawString(value.c_str(), 160, y);
    display.setTextSize(1.0f);
  }
  std::string signature_;
  terminal::ScreenAction action_ = terminal::ScreenAction::None;
};
