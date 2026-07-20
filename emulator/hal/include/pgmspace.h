#pragma once
#include <Arduino.h>
#define PROGMEM
#define PGM_P const char*
#define FPSTR(p) (p)
#define pgm_read_byte(addr) (*(const unsigned char*)(addr))
inline void* memcpy_P(void* dest, const void* src, size_t n) { return memcpy(dest, src, n); }
