#pragma once
#include <Arduino.h>
#include <SPI.h>

#define ST77XX_BLACK 0x0000

class Adafruit_ST7789 {
public:
    Adafruit_ST7789(SPIClass*, int8_t, int8_t, int8_t) {}
    void init(uint16_t, uint16_t) {}
    void setRotation(uint8_t) {}
    void fillScreen(uint16_t) {}
    void writePixels(uint16_t*, uint32_t) {}
};
