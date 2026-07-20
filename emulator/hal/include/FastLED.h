#pragma once

#include <Arduino.h>
#include <cstdint>

struct CRGB {
    uint8_t r = 0, g = 0, b = 0;
    CRGB() = default;
    CRGB(uint8_t r_, uint8_t g_, uint8_t b_) : r(r_), g(g_), b(b_) {}
    CRGB(uint32_t c) : r((c >> 16) & 0xFF), g((c >> 8) & 0xFF), b(c & 0xFF) {}
    static const CRGB Black;
};

struct SimNeoPixelState {
    uint8_t r = 0, g = 0, b = 0;
    uint8_t brightness = 255;
};

extern SimNeoPixelState g_simNeoPixel;

class CFastLED {
public:
    template<int CHIPSET, int DATA_PIN, int RGB_ORDER>
    void addLeds(CRGB* leds, int n) {
        _leds = leds;
        _n = n;
        (void)CHIPSET;
        (void)DATA_PIN;
        (void)RGB_ORDER;
    }
    void setBrightness(uint8_t b) { g_simNeoPixel.brightness = b; }
    void show();
private:
    CRGB* _leds = nullptr;
    int _n = 0;
};

extern CFastLED FastLED;

enum { WS2812B = 0, GRB = 0 };

#ifndef NEOPIXEL_POWER
#define NEOPIXEL_POWER 21
#endif
#ifndef NEOPIXEL_POWER_ON
#define NEOPIXEL_POWER_ON HIGH
#endif
