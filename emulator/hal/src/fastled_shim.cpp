#include <FastLED.h>

const CRGB CRGB::Black{0, 0, 0};
SimNeoPixelState g_simNeoPixel;
CFastLED FastLED;

void CFastLED::show() {
    if (!_leds || _n <= 0) return;
    float scale = g_simNeoPixel.brightness / 255.f;
    g_simNeoPixel.r = (uint8_t)(_leds[0].r * scale);
    g_simNeoPixel.g = (uint8_t)(_leds[0].g * scale);
    g_simNeoPixel.b = (uint8_t)(_leds[0].b * scale);
}
