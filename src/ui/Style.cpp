#include "Style.h"
#ifndef DESKHOG_SIM
#include "esp_heap_caps.h"
#endif
#include <Arduino.h>
#include "fonts/fonts.h"

const lv_font_t* Style::_label_font = nullptr;
const lv_font_t* Style::_value_font = nullptr;
const lv_font_t* Style::_medium_value_font = nullptr;
const lv_font_t* Style::_large_value_font = nullptr;
const lv_font_t* Style::_largest_value_font = nullptr;
const lv_font_t* Style::_loud_noises_font = nullptr;
bool Style::_fonts_initialized = false;

void Style::initFonts() {
    if (_fonts_initialized) return;

    Serial.println("Initializing custom fonts...");
#ifndef DESKHOG_SIM
    Serial.printf("Free PSRAM: %d, Free heap: %d\n", ESP.getFreePsram(), ESP.getFreeHeap());
#endif

    _label_font = &font_label;
    _value_font = &font_value;
    _medium_value_font = &font_value_medium;
    _large_value_font = &font_value_large;
    _largest_value_font = &font_value_largest;
    _loud_noises_font = &font_loud_noises;

    _fonts_initialized = true;
#ifndef DESKHOG_SIM
    Serial.printf("Fonts loaded. Free PSRAM: %d, Free heap: %d\n", ESP.getFreePsram(), ESP.getFreeHeap());
#else
    Serial.println("Fonts loaded.");
#endif
}
