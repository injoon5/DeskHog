#pragma once

#include <SDL.h>
#include <SDL_ttf.h>
#include <cstdint>

struct EmuDebugInfo {
    uint32_t lvglTotal = 0;
    uint32_t lvglFree = 0;
    uint8_t lvglUsedPct = 0;
    uint32_t cardCount = 0;
    uint8_t cardIndex = 0;
    const char* sysState = nullptr;
    float fps = 0.f;
};

struct EmuChrome {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* screenTex = nullptr;
    TTF_Font* fontRegular = nullptr;
    TTF_Font* fontMedium = nullptr;
    TTF_Font* fontSmall = nullptr;
    TTF_Font* fontTitle = nullptr;

    bool buttonDown[3] = {false, false, false}; // DOWN, CENTER, UP
    bool quit = false;
    bool screenOff = false;
    bool focusMode = false; // screen-only, black bg

    int winW = 0, winH = 0;
    int scale = 3;
    int screenX = 0, screenY = 0;
    int screenW = 0, screenH = 0;
    int btnCx = 0;
    int btnY[3] = {0, 0, 0}; // UP, CENTER, DOWN
    int btnR = 18;
    int inspectorX = 0, inspectorY = 0, inspectorW = 0, inspectorH = 0;
    bool inspectorVisible = true;

    // Clickable "Open portal" hit target (window coords)
    SDL_Rect portalLinkRect = {0, 0, 0, 0};
    bool portalLinkHover = false;

    bool init();
    void shutdown();
    void handleEvents();
    void layout();
    void render(
        const uint16_t* fb,
        uint8_t ledR, uint8_t ledG, uint8_t ledB,
        const EmuDebugInfo& debug = {}
    );
    void setButton(int index, bool held);
    void openPortal();

    void drawText(TTF_Font* font, int x, int y, const char* text, SDL_Color color);
    int measureText(TTF_Font* font, const char* text);
};

void emuApplyButtonsToBounce(const bool held[3]);
