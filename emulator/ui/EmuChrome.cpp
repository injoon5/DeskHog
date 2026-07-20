#include "EmuChrome.h"
#include "EmuFramebuffer.h"
#include <Bounce2.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <filesystem>

#ifndef DESKHOG_ROOT
#define DESKHOG_ROOT ""
#endif

static constexpr const char* kPortalUrl = "http://127.0.0.1:8080";
static constexpr int kSidebarWidth = 280;
static constexpr int kSidebarInset = 32;

// ---- Palette ---------------------------------------------------------------
// Neutral near-black desk; hierarchy through ink value, not boxes.
static const SDL_Color kInk{240, 240, 243, 255};
static const SDL_Color kMute{158, 158, 167, 255};
static const SDL_Color kFaint{109, 109, 118, 255};
static const SDL_Color kLabel{92, 92, 101, 255};
static const SDL_Color kBlue{122, 162, 247, 255};
static const SDL_Color kBlueHover{158, 189, 255, 255};
static const SDL_Color kGreen{74, 200, 132, 255};
static const SDL_Color kAmber{242, 170, 76, 255};
static const SDL_Color kRed{240, 96, 96, 255};

static const SDL_Color kBg{10, 10, 12, 255};
// Enclosure — muted take on the 3D-printed teal shell.
static const SDL_Color kBezel{33, 94, 83, 255};
static const SDL_Color kBezelEdge{22, 64, 56, 255};
// Buttons — white printed shapes raised straight off the shell.
static const SDL_Color kBtnFace{233, 233, 236, 255};
static const SDL_Color kBtnFaceHover{248, 248, 250, 255};
static const SDL_Color kBtnFacePressed{198, 199, 205, 255};
static const SDL_Color kBtnSide{124, 129, 137, 255};

extern Bounce2::Button buttons[];

void emuApplyButtonsToBounce(const bool held[3]) {
    buttons[0].simSetHeld(held[0]);
    buttons[1].simSetHeld(held[1]);
    buttons[2].simSetHeld(held[2]);
}

static std::filesystem::path findFontFile(const char* name) {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots;
    if (DESKHOG_ROOT[0] != '\0')
        roots.emplace_back(DESKHOG_ROOT);
    roots.push_back(fs::current_path());
    fs::path walk = fs::current_path();
    for (int i = 0; i < 5; ++i) {
        roots.push_back(walk);
        if (!walk.has_parent_path() || walk == walk.parent_path()) break;
        walk = walk.parent_path();
    }
    if (const char* home = getenv("HOME"))
        roots.push_back(fs::path(home) / "Library" / "Fonts");

    for (const auto& root : roots) {
        for (const auto& rel : {
            fs::path("emulator/assets/fonts") / name,
            fs::path("assets/fonts") / name,
            fs::path(name),
        }) {
            fs::path p = (root.filename() == "Fonts") ? (root / name) : (root / rel);
            std::error_code ec;
            if (fs::exists(p, ec)) return p;
        }
    }
    return {};
}

// ---- Shape helpers ---------------------------------------------------------

static void fillCircle(SDL_Renderer* r, int cx, int cy, int rad) {
    for (int y = -rad; y <= rad; ++y) {
        int half = (int)std::sqrt((float)std::max(0, rad * rad - y * y));
        SDL_RenderDrawLine(r, cx - half, cy + y, cx + half, cy + y);
    }
}

static void fillRoundRect(SDL_Renderer* r, SDL_Rect rc, int rad) {
    rad = std::min({rad, rc.w / 2, rc.h / 2});
    if (rad <= 0) {
        SDL_RenderFillRect(r, &rc);
        return;
    }
    for (int y = 0; y < rc.h; ++y) {
        int inset = 0;
        int dy = -1;
        if (y < rad) dy = rad - y - 1;
        else if (y >= rc.h - rad) dy = y - (rc.h - rad);
        if (dy >= 0) {
            float f = std::sqrt(std::max(0.f, (float)(rad * rad) - (dy + 0.5f) * (dy + 0.5f)));
            inset = rad - (int)(f + 0.5f);
        }
        SDL_RenderDrawLine(r, rc.x + inset, rc.y + y, rc.x + rc.w - 1 - inset, rc.y + y);
    }
}

static void fillEquilateral(SDL_Renderer* r, int cx, int cy, int R, int tipDir) {
    const float k = 0.86602540378f;
    int tipY = cy + tipDir * R;
    int baseY = cy - tipDir * (R / 2);
    int halfBase = (int)(R * k + 0.5f);
    int y0 = std::min(tipY, baseY);
    int y1 = std::max(tipY, baseY);
    for (int y = y0; y <= y1; ++y) {
        float t = (y1 == y0) ? 0.f : (float)(y - tipY) / (float)(baseY - tipY);
        t = std::clamp(t, 0.f, 1.f);
        int half = (int)(halfBase * t + 0.5f);
        SDL_RenderDrawLine(r, cx - half, y, cx + half, y);
    }
}

static void setColor(SDL_Renderer* r, SDL_Color c, Uint8 alpha = 255) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, alpha);
}

static void hairline(SDL_Renderer* r, int x0, int x1, int y, Uint8 alpha = 26) {
    SDL_SetRenderDrawColor(r, 255, 255, 255, alpha);
    SDL_RenderDrawLine(r, x0, y, x1, y);
}

// ---- Text ------------------------------------------------------------------

void EmuChrome::drawText(TTF_Font* font, int x, int y, const char* text, SDL_Color color) {
    if (!font || !text || !*text) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        // Fonts are opened at fontScale× the logical size; drawing them into a
        // logical-size rect keeps text crisp under HiDPI render scaling.
        SDL_Rect dst{x, y, surf->w / fontScale, surf->h / fontScale};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

int EmuChrome::drawTracked(TTF_Font* font, int x, int y, const char* text, SDL_Color color, int tracking) {
    // Per-character letterspacing for short ASCII micro-labels.
    if (!font || !text) return 0;
    int cx = x;
    char ch[2] = {0, 0};
    for (const char* p = text; *p; ++p) {
        ch[0] = *p;
        drawText(font, cx, y, ch, color);
        cx += measureText(font, ch) + tracking;
    }
    return cx - tracking - x;
}

int EmuChrome::measureText(TTF_Font* font, const char* text) {
    if (!font || !text) return 0;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(font, text, &w, &h) != 0) return 0;
    return w / fontScale;
}

int EmuChrome::fontHeight(TTF_Font* font) {
    return font ? TTF_FontHeight(font) / fontScale : 0;
}

void EmuChrome::loadFonts(int scaleFactor) {
    TTF_Font* fonts[] = {fontTitle, fontLabel, fontBody, fontValue, fontSmall};
    for (auto* f : fonts)
        if (f) TTF_CloseFont(f);

    auto regularPath = findFontFile("Pretendard-Regular.otf");
    auto mediumPath = findFontFile("Pretendard-Medium.otf");
    if (mediumPath.empty()) mediumPath = regularPath;

    fontScale = std::max(1, scaleFactor);
    fontTitle = TTF_OpenFont(mediumPath.c_str(), 16 * fontScale);
    fontLabel = TTF_OpenFont(mediumPath.c_str(), 10 * fontScale);
    fontBody = TTF_OpenFont(regularPath.c_str(), 13 * fontScale);
    fontValue = TTF_OpenFont(mediumPath.c_str(), 13 * fontScale);
    fontSmall = TTF_OpenFont(regularPath.c_str(), 11 * fontScale);

    for (auto* f : {fontTitle, fontLabel, fontBody, fontValue, fontSmall})
        if (f) TTF_SetFontHinting(f, TTF_HINTING_LIGHT);
}

// ---- Lifecycle -------------------------------------------------------------

void EmuChrome::openPortal() {
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (SDL_OpenURL(kPortalUrl) != 0)
        std::fprintf(stderr, "SDL_OpenURL: %s\n", SDL_GetError());
#else
    std::system("open 'http://127.0.0.1:8080'");
#endif
}

bool EmuChrome::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }
    if (TTF_Init() != 0) {
        std::fprintf(stderr, "TTF_Init: %s\n", TTF_GetError());
        return false;
    }

    if (findFontFile("Pretendard-Regular.otf").empty()) {
        std::fprintf(stderr, "Pretendard-Regular.otf not found (emulator/assets/fonts/)\n");
        return false;
    }

    const int defaultW = 1180;
    const int defaultH = 620;
    window = SDL_CreateWindow(
        "DeskHog",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        defaultW, defaultH,
        SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE
    );
    if (!window) return false;
    SDL_SetWindowMinimumSize(window, 420, 300);

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
    if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer) return false;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Open fonts at the backing-store scale so glyphs stay crisp on HiDPI.
    int drawW = 0, logicalW = 0, tmp = 0;
    SDL_GetRendererOutputSize(renderer, &drawW, &tmp);
    SDL_GetWindowSize(window, &logicalW, &tmp);
    int dpi = (logicalW > 0) ? (int)std::lround((double)drawW / logicalW) : 1;
    loadFonts(std::clamp(dpi, 1, 3));
    if (!fontTitle || !fontBody || !fontSmall) {
        std::fprintf(stderr, "TTF_OpenFont: %s\n", TTF_GetError());
        return false;
    }

    screenTex = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
        EMU_SCREEN_W, EMU_SCREEN_H
    );
    if (!screenTex) return false;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(screenTex, SDL_ScaleModeNearest);
#endif

    cursorArrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    cursorHand = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);

    layout();
    return true;
}

void EmuChrome::shutdown() {
    for (auto* f : {fontTitle, fontLabel, fontBody, fontValue, fontSmall})
        if (f) TTF_CloseFont(f);
    if (cursorHand) SDL_FreeCursor(cursorHand);
    if (cursorArrow) SDL_FreeCursor(cursorArrow);
    if (screenTex) SDL_DestroyTexture(screenTex);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
}

// ---- Input -----------------------------------------------------------------

void EmuChrome::updateEffectiveButtons() {
    for (int i = 0; i < 3; ++i)
        buttonDown[i] = keyHeld[i] || mouseHeld[i];
}

void EmuChrome::setButton(int index, bool held) {
    if (index >= 0 && index < 3) {
        keyHeld[index] = held;
        updateEffectiveButtons();
    }
}

void EmuChrome::updateHover(int mx, int my) {
    portalLinkHover =
        portalLinkRect.w > 0 &&
        mx >= portalLinkRect.x && mx < portalLinkRect.x + portalLinkRect.w &&
        my >= portalLinkRect.y && my < portalLinkRect.y + portalLinkRect.h;

    hoverButton = -1;
    if (!focusMode) {
        int hitR = std::max(btnR + 8, 20); // ≥40px hit target
        for (int i = 0; i < 3; ++i) {
            int dx = mx - btnCx, dy = my - btnY[i];
            if (dx * dx + dy * dy <= hitR * hitR) hoverButton = i;
        }
    }

    bool wantHand = portalLinkHover || hoverButton >= 0;
    if (wantHand != handCursorActive) {
        handCursorActive = wantHand;
        SDL_Cursor* c = wantHand ? cursorHand : cursorArrow;
        if (c) SDL_SetCursor(c);
    }
}

void EmuChrome::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit = true;
        if (e.type == SDL_WINDOWEVENT &&
            (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
             e.window.event == SDL_WINDOWEVENT_RESIZED)) {
            layout();
        }
        if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
            bool down = (e.type == SDL_KEYDOWN);
            if (e.key.repeat) continue;
            switch (e.key.keysym.sym) {
                case SDLK_DOWN:
                case SDLK_s: setButton(0, down); break;
                case SDLK_SPACE:
                case SDLK_RETURN:
                case SDLK_KP_ENTER: setButton(1, down); break;
                case SDLK_UP:
                case SDLK_w: setButton(2, down); break;
                case SDLK_ESCAPE:
                    if (down) {
                        if (focusMode) {
                            focusMode = false;
                            layout();
                        } else {
                            quit = true;
                        }
                    }
                    break;
                case SDLK_f:
                    if (down) {
                        focusMode = !focusMode;
                        layout();
                    }
                    break;
                case SDLK_i:
                    if (down) {
                        sidebarEnabled = !sidebarEnabled;
                        layout();
                    }
                    break;
                case SDLK_o:
                case SDLK_p:
                    if (down) openPortal();
                    break;
                default: break;
            }
        }
        if (e.type == SDL_MOUSEMOTION) {
            updateHover(e.motion.x, e.motion.y);
        }
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            updateHover(e.button.x, e.button.y);
            if (portalLinkHover) openPortal();
            if (hoverButton >= 0) {
                const int idxMap[3] = {2, 1, 0}; // draw order (top→bottom) → logical
                mouseHeld[idxMap[hoverButton]] = true;
                updateEffectiveButtons();
            }
        }
        if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
            // Release everywhere — dragging off a button must not leave it stuck.
            mouseHeld[0] = mouseHeld[1] = mouseHeld[2] = false;
            updateEffectiveButtons();
            updateHover(e.button.x, e.button.y);
        }
    }
    emuApplyButtonsToBounce(buttonDown);
}

// ---- Layout ----------------------------------------------------------------

void EmuChrome::layout() {
    SDL_GetWindowSize(window, &winW, &winH);
    if (winW < 1) winW = 1;
    if (winH < 1) winH = 1;

    if (focusMode) {
        sidebarVisible = false;
        statusLineVisible = false;
        sidebarX = winW;
        sidebarW = 0;
        btnR = 0;
        btnCx = -9999;
        btnY[0] = btnY[1] = btnY[2] = -9999;

        int pad = 8;
        int scaleW = std::max(1, (winW - pad * 2) / EMU_SCREEN_W);
        int scaleH = std::max(1, (winH - pad * 2) / EMU_SCREEN_H);
        scale = std::clamp(std::min(scaleW, scaleH), 1, 8);
        screenRect = {
            (winW - EMU_SCREEN_W * scale) / 2,
            (winH - EMU_SCREEN_H * scale) / 2,
            EMU_SCREEN_W * scale,
            EMU_SCREEN_H * scale
        };
        bezelRect = screenRect;
        return;
    }

    sidebarVisible = sidebarEnabled && winW >= 760 && winH >= 400;
    sidebarW = sidebarVisible ? kSidebarWidth : 0;
    sidebarX = winW - sidebarW;
    statusLineVisible = !sidebarVisible;

    int stageW = winW - sidebarW;
    int stageH = winH - (statusLineVisible ? 34 : 0);
    const int margin = std::clamp(std::min(stageW, stageH) / 14, 24, 56);

    // Bezel proportions depend on scale, so pick the largest scale that fits.
    int bezelPad = 0, btnColW = 0, deviceW = 0, deviceH = 0;
    for (scale = 8; scale >= 1; --scale) {
        bezelPad = std::clamp(10 + scale * 4, 16, 36);
        btnR = std::clamp((int)(EMU_SCREEN_H * scale * 0.075f), 11, 24);
        btnColW = 16 + btnR * 2;
        deviceW = bezelPad + EMU_SCREEN_W * scale + btnColW + bezelPad;
        deviceH = bezelPad + EMU_SCREEN_H * scale + bezelPad;
        bool fits = deviceW <= stageW - margin && deviceH <= stageH - margin;
        if (fits || scale == 1) break;
    }

    bezelRect = {
        (stageW - deviceW) / 2,
        (stageH - deviceH) / 2,
        deviceW,
        deviceH
    };
    screenRect = {
        bezelRect.x + bezelPad,
        bezelRect.y + bezelPad,
        EMU_SCREEN_W * scale,
        EMU_SCREEN_H * scale
    };

    // Concentric: bezel radius = screen-well radius + padding between them.
    wellRadius = std::clamp(2 + scale, 4, 9);
    bezelRadius = std::min(wellRadius + bezelPad - 4, 26);

    btnCx = screenRect.x + screenRect.w + 16 + btnR;
    btnY[0] = screenRect.y + (int)(screenRect.h * 0.18f);
    btnY[1] = screenRect.y + (int)(screenRect.h * 0.50f);
    btnY[2] = screenRect.y + (int)(screenRect.h * 0.82f);
}

// ---- Drawing ---------------------------------------------------------------

void EmuChrome::drawDevice(const uint16_t* fb, uint8_t ledR, uint8_t ledG, uint8_t ledB) {
    // Layered soft shadow — two offset passes read as depth without hard edges.
    SDL_Rect s1 = {bezelRect.x - 4, bezelRect.y + 2, bezelRect.w + 8, bezelRect.h + 10};
    setColor(renderer, {0, 0, 0, 255}, 60);
    fillRoundRect(renderer, s1, bezelRadius + 4);
    SDL_Rect s2 = {bezelRect.x - 1, bezelRect.y + 1, bezelRect.w + 2, bezelRect.h + 4};
    setColor(renderer, {0, 0, 0, 255}, 90);
    fillRoundRect(renderer, s2, bezelRadius + 1);

    setColor(renderer, kBezel);
    fillRoundRect(renderer, bezelRect, bezelRadius);

    // Top edge catches the light; bottom edge falls into shade.
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 26);
    SDL_RenderDrawLine(
        renderer,
        bezelRect.x + bezelRadius, bezelRect.y + 1,
        bezelRect.x + bezelRect.w - 1 - bezelRadius, bezelRect.y + 1
    );
    setColor(renderer, kBezelEdge);
    SDL_RenderDrawLine(
        renderer,
        bezelRect.x + bezelRadius, bezelRect.y + bezelRect.h - 2,
        bezelRect.x + bezelRect.w - 1 - bezelRadius, bezelRect.y + bezelRect.h - 2
    );

    // Screen well, slightly recessed.
    int wellPad = std::clamp(3 + scale, 4, 8);
    SDL_Rect well = {
        screenRect.x - wellPad, screenRect.y - wellPad,
        screenRect.w + wellPad * 2, screenRect.h + wellPad * 2
    };
    setColor(renderer, {5, 5, 7, 255});
    fillRoundRect(renderer, well, wellRadius);

    if (fb && !screenOff) {
        void* pixels;
        int pitch;
        if (SDL_LockTexture(screenTex, nullptr, &pixels, &pitch) == 0) {
            for (int y = 0; y < EMU_SCREEN_H; ++y) {
                memcpy(
                    static_cast<uint8_t*>(pixels) + y * pitch,
                    fb + y * EMU_SCREEN_W,
                    EMU_SCREEN_W * sizeof(uint16_t)
                );
            }
            SDL_UnlockTexture(screenTex);
        }
        SDL_RenderCopy(renderer, screenTex, nullptr, &screenRect);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 20);
        SDL_RenderDrawRect(renderer, &screenRect);
    } else {
        setColor(renderer, {0, 0, 0, 255});
        SDL_RenderFillRect(renderer, &screenRect);
        if (screenOff) {
            const char* z = "sleeping";
            int tw = measureText(fontSmall, z);
            drawText(fontSmall, screenRect.x + (screenRect.w - tw) / 2,
                     screenRect.y + screenRect.h / 2 - 7, z, kFaint);
        }
    }

    // NeoPixel on the bezel above the screen's right edge.
    int ledX = screenRect.x + screenRect.w - 4;
    int ledY = (bezelRect.y + screenRect.y - std::clamp(3 + scale, 4, 8)) / 2;
    bool ledLit = (ledR | ledG | ledB) != 0;
    if (ledLit) {
        int glowMax = std::clamp(8 + scale * 2, 10, 22);
        for (int i = glowMax; i >= 3; i -= 2) {
            float falloff = 1.f - (float)i / (float)(glowMax + 2);
            Uint8 a = (Uint8)std::clamp((int)(falloff * falloff * 60), 5, 60);
            SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, a);
            fillCircle(renderer, ledX, ledY, i);
        }
    }
    SDL_SetRenderDrawColor(
        renderer,
        ledLit ? ledR : 16, ledLit ? ledG : 16, ledLit ? ledB : 18, 255
    );
    fillCircle(renderer, ledX, ledY, std::max(2, scale - 1) + 1);

    // Buttons — like the device, the white shapes ARE the buttons: raised
    // printed glyphs on the shell, no caps. Pressing pushes them flush.
    const int idxMap[3] = {2, 1, 0};
    int lift = std::clamp(2 + scale / 2, 3, 5); // extrusion height
    for (int i = 0; i < 3; ++i) {
        bool pressed = buttonDown[idxMap[i]];
        bool hovered = hoverButton == i && !pressed;
        int g = (i == 1) ? (int)(btnR * 0.72f) : btnR; // circle optically smaller
        int cy = btnY[i] + (pressed ? lift - 1 : 0);
        int tipDir = (i == 0) ? -1 : 1;

        auto glyph = [&](int gx, int gy, int gr) {
            if (i == 1) fillCircle(renderer, gx, gy, gr);
            else fillEquilateral(renderer, gx, gy, gr, tipDir);
        };

        // Contact shadow on the shell.
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, pressed ? 36 : 60);
        glyph(btnCx + 1, cy + (pressed ? 1 : lift + 2), g);

        if (!pressed) {
            // Extruded side wall, then the lit top face.
            setColor(renderer, kBtnSide);
            for (int d = lift; d >= 1; --d) glyph(btnCx, cy + d, g);
        }
        setColor(renderer, pressed ? kBtnFacePressed : (hovered ? kBtnFaceHover : kBtnFace));
        glyph(btnCx, cy, g);

        // Soft highlight along the top of the face.
        if (!pressed) {
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 90);
            glyph(btnCx, cy - 1, std::max(2, g - 2));
            setColor(renderer, hovered ? kBtnFaceHover : kBtnFace);
            glyph(btnCx, cy, std::max(2, g - 2));
        }
    }
}

void EmuChrome::drawSidebar(uint8_t ledR, uint8_t ledG, uint8_t ledB, const EmuDebugInfo& debug) {
    const int x = sidebarX + kSidebarInset;
    const int xR = winW - kSidebarInset;
    const int w = xR - x;
    char line[96];

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 10);
    SDL_RenderDrawLine(renderer, sidebarX, 0, sidebarX, winH);

    // Footer occupies fixed space at the bottom; content sections fill the rest
    // and drop, lowest priority first, when the window is short.
    const int footerH = 90;
    const int footTop = winH - footerH;
    int y = 26;
    bool roomLeft = true;
    // Sections render top-down until one no longer fits; nothing renders below
    // a dropped section, so the column always reads as one deliberate list.
    auto hasRoom = [&](int need) {
        if (!roomLeft) return false;
        roomLeft = y + need <= footTop - 6;
        return roomLeft;
    };

    // Header
    drawText(fontTitle, x, y, "DeskHog", kInk);
    if (debug.version && *debug.version) {
        int vw = measureText(fontSmall, debug.version);
        drawText(fontSmall, xR - vw, y + 4, debug.version, kFaint);
    }
    y += 25;
    drawText(fontSmall, x, y, "Hardware simulator", kFaint);
    y += 30;

    const int rowH = 21;
    auto section = [&](const char* label) {
        drawTracked(fontLabel, x, y, label, kLabel, 2);
        y += 20;
    };
    auto row = [&](const char* label, const char* value, SDL_Color vc) {
        drawText(fontBody, x, y, label, kMute);
        int vw = measureText(fontValue, value);
        drawText(fontValue, xR - vw, y, value, vc);
        y += rowH;
    };

    // DISPLAY
    if (hasRoom(20 + rowH * 4 + 12)) {
        section("DISPLAY");
        std::snprintf(line, sizeof(line), "240 × 135 · %d×", scale);
        row("Resolution", line, kInk);
        if (debug.fps > 0.f) {
            std::snprintf(line, sizeof(line), "%.0f fps", (double)debug.fps);
            row("Refresh", line, kInk);
        }
        if (debug.frameMs > 0.f) {
            std::snprintf(line, sizeof(line), "%.1f ms", (double)debug.frameMs);
            row("Frame", line, kInk);
        }
        if (debug.uptimeMs > 0) {
            uint32_t s = debug.uptimeMs / 1000;
            if (s >= 3600)
                std::snprintf(line, sizeof(line), "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
            else
                std::snprintf(line, sizeof(line), "%u:%02u", s / 60, s % 60);
            row("Uptime", line, kInk);
        }
        y += 12;
    }

    // MEMORY (LVGL)
    if (debug.lvglTotal > 0 && hasRoom(20 + 16 + rowH * 3 + 12)) {
        section("LVGL MEMORY");

        SDL_Color memColor = debug.lvglUsedPct > 85 ? kRed
                           : debug.lvglUsedPct > 70 ? kAmber
                           : kInk;
        SDL_Rect track = {x, y + 4, w, 4};
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 22);
        fillRoundRect(renderer, track, 2);
        int fill = (int)((float)w * (debug.lvglUsedPct / 100.f) + 0.5f);
        if (fill > 2) {
            SDL_Rect bar = {x, y + 4, fill, 4};
            setColor(renderer, memColor);
            fillRoundRect(renderer, bar, 2);
        }
        y += 16;

        uint32_t used = debug.lvglTotal - debug.lvglFree;
        std::snprintf(line, sizeof(line), "%u%% · %.1f of %.0f KB",
                      (unsigned)debug.lvglUsedPct, used / 1024.0, debug.lvglTotal / 1024.0);
        row("Used", line, memColor);
        if (debug.lvglMaxUsed > 0) {
            std::snprintf(line, sizeof(line), "%u%%",
                          (unsigned)(debug.lvglMaxUsed * 100ull / debug.lvglTotal));
            row("Peak", line, kInk);
        }
        std::snprintf(line, sizeof(line), "%u%%", (unsigned)debug.lvglFragPct);
        row("Fragmentation", line, kInk);
        y += 12;
    }

    // SYSTEM
    if (hasRoom(20 + rowH * 2 + 12)) {
        section("SYSTEM");
        if (screenOff) {
            row("State", "SLEEP", kAmber);
        } else if (debug.sysState) {
            bool ready = std::strcmp(debug.sysState, "READY") == 0;
            int dotR = 3;
            int vw = measureText(fontValue, debug.sysState);
            setColor(renderer, ready ? kGreen : kAmber);
            fillCircle(renderer, xR - vw - 12, y + 9, dotR);
            row("State", debug.sysState, kInk);
        }
        if (debug.cardCount > 0) {
            std::snprintf(line, sizeof(line), "%u of %u",
                          (unsigned)(debug.cardIndex + 1), (unsigned)debug.cardCount);
            row("Card", line, kInk);
        }
        y += 12;
    }

    // HARDWARE
    if (hasRoom(20 + rowH * 2)) {
        section("HARDWARE");

        // NeoPixel swatch + hex, value-aligned right.
        std::snprintf(line, sizeof(line), "#%02X%02X%02X", ledR, ledG, ledB);
        int vw = measureText(fontValue, line);
        SDL_Rect swOutline = {xR - vw - 21, y + 2, 13, 13};
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 30);
        fillRoundRect(renderer, swOutline, 4);
        SDL_Rect sw = {swOutline.x + 1, swOutline.y + 1, 11, 11};
        SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, 255);
        fillRoundRect(renderer, sw, 3);
        row("NeoPixel", line, kInk);

        // Button states as three mini caps, lit while held.
        drawText(fontBody, x, y, "Buttons", kMute);
        const int capW = 20, capGap = 6;
        int bx = xR - (capW * 3 + capGap * 2);
        const int logical[3] = {2, 1, 0}; // ▲ ● ▼
        for (int i = 0; i < 3; ++i) {
            bool on = buttonDown[logical[i]];
            SDL_Rect cap = {bx + i * (capW + capGap), y + 1, capW, 16};
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, on ? 46 : 14);
            fillRoundRect(renderer, cap, 4);
            SDL_Color gc = on ? kInk : kFaint;
            setColor(renderer, gc);
            int gcx = cap.x + capW / 2, gcy = cap.y + 8;
            if (i == 1) fillCircle(renderer, gcx, gcy, 3);
            else fillEquilateral(renderer, gcx, gcy + (i == 0 ? -1 : 1), 4, i == 0 ? -1 : 1);
        }
        y += rowH;
    }

    // Footer — portal link + shortcuts, pinned to the bottom.
    y = footTop;
    hairline(renderer, x, xR, y, 22);
    y += 16;

    const char* linkLabel = "Open web portal";
    SDL_Color linkColor = portalLinkHover ? kBlueHover : kBlue;
    int linkW = measureText(fontValue, linkLabel);
    drawText(fontValue, x, y, linkLabel, linkColor);
    if (portalLinkHover) {
        SDL_SetRenderDrawColor(renderer, linkColor.r, linkColor.g, linkColor.b, 150);
        SDL_RenderDrawLine(renderer, x, y + 17, x + linkW, y + 17);
    }
    portalLinkRect = {x - 4, y - 6, linkW + 8, 28}; // padded hit target
    {
        const char* host = "127.0.0.1:8080";
        int hw = measureText(fontSmall, host);
        drawText(fontSmall, xR - hw, y + 2, host, kFaint);
    }
    y += 32;

    // Keyboard hints: KEY action · KEY action …
    struct Hint { const char* key; const char* label; } hints[] = {
        {"F", "Focus"}, {"I", "Info"}, {"Esc", "Quit"},
    };
    int hx = x;
    for (const auto& h : hints) {
        int kw = measureText(fontSmall, h.key);
        SDL_Rect cap = {hx, y, kw + 12, 18};
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 26);
        fillRoundRect(renderer, cap, 5);
        SDL_SetRenderDrawColor(renderer, 10, 10, 12, 255);
        SDL_Rect capIn = {cap.x + 1, cap.y + 1, cap.w - 2, cap.h - 2};
        fillRoundRect(renderer, capIn, 4);
        drawText(fontSmall, hx + 6, y + 2, h.key, kMute);
        hx += cap.w + 6;
        drawText(fontSmall, hx, y + 2, h.label, kFaint);
        hx += measureText(fontSmall, h.label) + 14;
    }
}

void EmuChrome::drawStatusLine(const EmuDebugInfo& debug) {
    char line[128];
    int n = std::snprintf(line, sizeof(line), "240×135 · %d×", scale);
    if (debug.fps > 0.f && n < (int)sizeof(line))
        n += std::snprintf(line + n, sizeof(line) - n, " · %.0f fps", (double)debug.fps);
    if (debug.lvglTotal > 0 && n < (int)sizeof(line))
        n += std::snprintf(line + n, sizeof(line) - n, " · mem %u%%", (unsigned)debug.lvglUsedPct);
    if (screenOff && n < (int)sizeof(line))
        n += std::snprintf(line + n, sizeof(line) - n, " · sleep");
    else if (debug.sysState && n < (int)sizeof(line))
        n += std::snprintf(line + n, sizeof(line) - n, " · %s", debug.sysState);

    int tw = measureText(fontSmall, line);
    drawText(fontSmall, (winW - sidebarW - tw) / 2, winH - 26, line, kFaint);
}

void EmuChrome::render(
    const uint16_t* fb,
    uint8_t ledR, uint8_t ledG, uint8_t ledB,
    const EmuDebugInfo& debug
) {
    layout();
    portalLinkRect = {0, 0, 0, 0};

    int drawW = 0, drawH = 0;
    SDL_GetRendererOutputSize(renderer, &drawW, &drawH);
    float sx = drawW > 0 ? (float)drawW / (float)winW : 1.f;
    float sy = drawH > 0 ? (float)drawH / (float)winH : 1.f;
    SDL_RenderSetScale(renderer, sx, sy);

    if (focusMode) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (fb && !screenOff) {
            void* pixels;
            int pitch;
            if (SDL_LockTexture(screenTex, nullptr, &pixels, &pitch) == 0) {
                for (int y = 0; y < EMU_SCREEN_H; ++y) {
                    memcpy(
                        static_cast<uint8_t*>(pixels) + y * pitch,
                        fb + y * EMU_SCREEN_W,
                        EMU_SCREEN_W * sizeof(uint16_t)
                    );
                }
                SDL_UnlockTexture(screenTex);
            }
            SDL_RenderCopy(renderer, screenTex, nullptr, &screenRect);
        }
        SDL_RenderPresent(renderer);
        return;
    }

    setColor(renderer, kBg);
    SDL_RenderClear(renderer);

    drawDevice(fb, ledR, ledG, ledB);

    if (sidebarVisible)
        drawSidebar(ledR, ledG, ledB, debug);
    if (statusLineVisible)
        drawStatusLine(debug);

    SDL_RenderPresent(renderer);
}
