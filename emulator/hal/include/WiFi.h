#pragma once

#include <Arduino.h>

#define WL_IDLE_STATUS 0
#define WL_CONNECTED 3
#define WL_DISCONNECTED 6
#define WIFI_AUTH_OPEN 0
#define WIFI_AUTH_WPA2_PSK 3

#ifndef WIFI_STA
#define WIFI_STA 1
#define WIFI_AP 2
#define WIFI_AP_STA 3
#define WIFI_OFF 0
#endif

class IPAddress {
public:
    IPAddress() = default;
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
        _o[0] = a; _o[1] = b; _o[2] = c; _o[3] = d;
    }
    String toString() const {
        char buf[32];
        snprintf(buf, sizeof(buf), "%u.%u.%u.%u", _o[0], _o[1], _o[2], _o[3]);
        return String(buf);
    }
private:
    uint8_t _o[4] = {127, 0, 0, 1};
};

class WiFiClass {
public:
    int status() const { return _connected ? WL_CONNECTED : WL_DISCONNECTED; }
    bool begin(const char*, const char* = nullptr) { _connected = true; return true; }
    void disconnect(bool = true) { _connected = false; }
    void mode(int) {}
    void softAP(const char*, const char* = nullptr) {}
    void softAPdisconnect(bool = true) {}
    IPAddress localIP() { return IPAddress(127, 0, 0, 1); }
    IPAddress softAPIP() { return IPAddress(192, 168, 4, 1); }
    int RSSI() { return -40; }
    String SSID() { return _ssid; }
    void setSSID(const String& s) { _ssid = s; }
    void setConnected(bool c) { _connected = c; }
    int scanNetworks() { return 0; }
    String SSID(uint8_t) { return String(); }
    int32_t RSSI(uint8_t) { return 0; }
    uint8_t encryptionType(uint8_t) { return WIFI_AUTH_OPEN; }
private:
    bool _connected = true;
    String _ssid = "DeskHog-Emu";
};

inline WiFiClass WiFi;

// Unused on host; present so WifiInterface.h compiles
typedef int WiFiEvent_t;
