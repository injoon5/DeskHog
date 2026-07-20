#include "EmuFramebuffer.h"
#include <algorithm>
#include <cstring>

EmuFramebuffer g_emuFramebuffer;

void emuFbWriteRect(int x1, int y1, int x2, int y2, const uint16_t* src) {
    if (!src) return;
    x1 = std::max(0, x1);
    y1 = std::max(0, y1);
    x2 = std::min(EMU_SCREEN_W - 1, x2);
    y2 = std::min(EMU_SCREEN_H - 1, y2);
    if (x1 > x2 || y1 > y2) return;

    std::lock_guard<std::mutex> lock(g_emuFramebuffer.mutex);
    int w = x2 - x1 + 1;
    for (int y = y1; y <= y2; ++y) {
        memcpy(
            &g_emuFramebuffer.pixels[y * EMU_SCREEN_W + x1],
            src + (y - y1) * w,
            w * sizeof(uint16_t)
        );
    }
    g_emuFramebuffer.dirty = true;
}
