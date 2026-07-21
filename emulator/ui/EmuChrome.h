#pragma once

#include <SDL.h>
#include <SDL_ttf.h>
#include <cstdint>

struct EmuDebugInfo {
    uint32_t lvglTotal = 0;
    uint32_t lvglFree = 0;
    uint32_t lvglMaxUsed = 0;
    uint8_t lvglUsedPct = 0;
    uint8_t lvglFragPct = 0;
    uint32_t cardCount = 0;
    uint8_t cardIndex = 0;
    const char* sysState = nullptr;
    const char* version = nullptr;
    float fps = 0.f;
    float frameMs = 0.f;
    uint32_t uptimeMs = 0;
};

struct EmuChrome {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* screenTex = nullptr;

    TTF_Font* fontTitle = nullptr;   // 16 medium — wordmark
    TTF_Font* fontLabel = nullptr;   // 10 medium — tracked uppercase section labels
    TTF_Font* fontBody = nullptr;    // 13 regular — row labels
    TTF_Font* fontValue = nullptr;   // 13 medium — row values
    TTF_Font* fontSmall = nullptr;   // 11 regular — footnotes
    int fontScale = 1;               // fonts opened at logical size × fontScale (HiDPI)

    bool buttonDown[3] = {false, false, false}; // logical: DOWN, CENTER, UP
    bool keyHeld[3] = {false, false, false};
    bool mouseHeld[3] = {false, false, false};
    bool quit = false;
    bool screenOff = false;
    bool focusMode = false;  // TFT only, black background

    // The window IS the device. The info drawer attaches below the shell and
    // extends the window downward when the mouse approaches the bottom edge.
    bool drawerOpen = false;          // target state
    bool drawerPinned = false;        // chevron / I key — keep it open
    bool proximitySuppressed = false; // after closing via chevron, don't reopen
                                      // until the pointer leaves the bottom zone
    float drawerAnim = 0.f;    // 0 closed … 1 open; window height follows this
    int baseShellH = 0;        // shell height (window height with drawer closed)
    int shellH = 0;            // device portion height this frame
    int expectedResizeH = -1;  // height we just requested; distinguishes our own
                               // resize events from the user dragging the window
    int mouseX = -1, mouseY = -1;
    bool mouseInWindow = false;

    int winW = 0, winH = 0;
    int scale = 3;
    SDL_Rect screenRect = {0, 0, 0, 0};
    int wellRadius = 7;
    int btnCx = 0;
    int btnY[3] = {0, 0, 0}; // draw order: UP, CENTER, DOWN (top to bottom)
    int btnR = 22;

    int hoverButton = -1; // draw-order index under mouse, -1 none
    SDL_Rect portalLinkRect = {0, 0, 0, 0};
    bool portalLinkHover = false;
    SDL_Rect chevronRect = {0, 0, 0, 0}; // constant show/hide toggle, bottom-right
    bool chevronHover = false;
    SDL_Cursor* cursorArrow = nullptr;
    SDL_Cursor* cursorHand = nullptr;
    bool handCursorActive = false;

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
    int drawTracked(TTF_Font* font, int x, int y, const char* text, SDL_Color color, int tracking);
    int measureText(TTF_Font* font, const char* text);
    int fontHeight(TTF_Font* font);

private:
    void loadFonts(int scale);
    void updateEffectiveButtons();
    void updateHover(int mx, int my);
    void setDrawer(bool open);
    void toggleDrawer();
    void updateDrawerFromMouse();
    void drawShell(const uint16_t* fb, uint8_t ledR, uint8_t ledG, uint8_t ledB);
    void drawPanel(uint8_t ledR, uint8_t ledG, uint8_t ledB, const EmuDebugInfo& debug);
};

void emuApplyButtonsToBounce(const bool held[3]);
