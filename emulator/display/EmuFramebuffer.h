#pragma once

#include <cstdint>
#include <mutex>

constexpr int EMU_SCREEN_W = 240;
constexpr int EMU_SCREEN_H = 135;

struct EmuFramebuffer {
    uint16_t pixels[EMU_SCREEN_W * EMU_SCREEN_H] = {};
    std::mutex mutex;
    bool dirty = true;
};

extern EmuFramebuffer g_emuFramebuffer;

void emuFbWriteRect(int x1, int y1, int x2, int y2, const uint16_t* src);
