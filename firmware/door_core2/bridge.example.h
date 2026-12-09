#pragma once

// Copy to bridge.h. Use the IP of the Mac with RC-S330, not the Backend IP.
// bridge.h is local-only. The same key is read by tools/card_bridge.py.
constexpr bool CARD_USE_MOCK = false;
constexpr char CARD_BRIDGE_URL[] = "http://192.168.1.100:3001/bridge/card-reads/claim";
constexpr char CARD_BRIDGE_KEY[] = "REPLACE_WITH_BRIDGE_KEY";
