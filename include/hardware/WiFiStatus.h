#pragma once

/**
 * Thin WiFi connectivity check shared by firmware and the macOS emulator.
 * Prefer this over including WiFi.h directly in UI cards.
 */
#include <WiFi.h>

inline bool deskhogIsWiFiConnected() {
    return WiFi.status() == WL_CONNECTED;
}
