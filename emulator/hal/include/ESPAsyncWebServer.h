#pragma once
// ESPAsyncWebServer stub — CaptivePortal is not compiled into the emulator;
// emulator/portal provides the same card APIs.
#include <Arduino.h>
#include <functional>

class AsyncWebServerRequest;
class AsyncWebServer {
public:
    AsyncWebServer(uint16_t) {}
    void begin() {}
    void end() {}
};
class AsyncWebServerRequest {};
