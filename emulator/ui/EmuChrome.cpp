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
static constexpr int kPanelH = 158;      // attached info drawer height
static constexpr int kPanelInset = 32;   // drawer edge padding
static constexpr int kMinShellH = 220;

// ---- Palette ---------------------------------------------------------------
static const SDL_Color kInk{240, 240, 243, 255};
static const SDL_Color kMute{158, 158, 167, 255};
static const SDL_Color kFaint{109, 109, 118, 255};
static const SDL_Color kLabel{92, 92, 101, 255};
static const SDL_Color kBlue{122, 162, 247, 255};
static const SDL_Color kBlueHover{158, 189, 255, 255};
static const SDL_Color kGreen{74, 200, 132, 255};
static const SDL_Color kAmber{242, 170, 76, 255};
static const SDL_Color kRed{240, 96, 96, 255};

// Shell — the window is the device: a neutral gray enclosure, edge to edge.
static const SDL_Color kShell{58, 60, 65, 255};
static const SDL_Color kShellEdge{40, 41, 46, 255};
// Drawer background beneath the shell.
static const SDL_Color kBg{10, 10, 12, 255};
// Buttons — white printed shapes raised straight off the shell.
static const SDL_Color kBtnFace{233, 233, 236, 255};
static const SDL_Color kBtnFaceHover{248, 248, 250, 255};
static const SDL_Color kBtnFacePressed{198, 199, 205, 255};
static const SDL_Color kBtnSide{118, 122, 130, 255};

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
    // The directory of the executable, so a packaged app resolves its assets
    // even when launched by double-click (cwd is then "/", not the app folder).
    if (char* base = SDL_GetBasePath()) {
        roots.emplace_back(base);
        SDL_free(base);
    }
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

    // Sized so the shell holds the TFT at 3× with generous device padding.
    const int defaultW = 960;
    const int defaultH = 540;
    window = SDL_CreateWindow(
        "DeskHog",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        defaultW, defaultH,
        SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE
    );
    if (!window) return false;
    SDL_SetWindowMinimumSize(window, 420, kMinShellH);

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

    chevronHover =
        chevronRect.w > 0 &&
        mx >= chevronRect.x - 8 && mx < chevronRect.x + chevronRect.w + 8 &&
        my >= chevronRect.y - 8 && my < chevronRect.y + chevronRect.h + 8;

    hoverButton = -1;
    if (!focusMode && !chevronHover) {
        int hitR = std::max(btnR + 8, 20); // ≥40px hit target
        for (int i = 0; i < 3; ++i) {
            int dx = mx - btnCx, dy = my - btnY[i];
            if (dx * dx + dy * dy <= hitR * hitR) hoverButton = i;
        }
    }

    bool wantHand = portalLinkHover || chevronHover || hoverButton >= 0;
    if (wantHand != handCursorActive) {
        handCursorActive = wantHand;
        SDL_Cursor* c = wantHand ? cursorHand : cursorArrow;
        if (c) SDL_SetCursor(c);
    }
}

void EmuChrome::setDrawer(bool open) {
    // Only sets the target; render() eases the window height toward it.
    drawerOpen = open;
}

void EmuChrome::toggleDrawer() {
    if (drawerOpen) {
        drawerPinned = false;
        proximitySuppressed = true; // pointer sits near the edge; don't reopen
        setDrawer(false);
    } else {
        drawerPinned = true;
        setDrawer(true);
    }
}

void EmuChrome::updateDrawerFromMouse() {
    if (focusMode) {
        setDrawer(false);
        return;
    }
    if (drawerPinned) {
        setDrawer(true);
        return;
    }
    if (!mouseInWindow) {
        setDrawer(false);
        return;
    }
    if (proximitySuppressed) {
        if (mouseY < shellH - 80) proximitySuppressed = false;
        return;
    }
    // Hysteresis: approaching the bottom edge opens it; it stays open while the
    // pointer remains in the drawer or near the shell's lower edge.
    if (!drawerOpen) {
        if (mouseY >= winH - 26) setDrawer(true);
    } else {
        if (mouseY < shellH - 48) setDrawer(false);
    }
}

void EmuChrome::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit = true;
        if (e.type == SDL_WINDOWEVENT) {
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                e.window.event == SDL_WINDOWEVENT_RESIZED) {
                bool ours = expectedResizeH >= 0 &&
                            std::abs(e.window.data2 - expectedResizeH) <= 1;
                if (ours) {
                    expectedResizeH = -1;
                } else if (drawerAnim == 0.f || drawerAnim == 1.f) {
                    // Settled: a genuine user drag. Keep the shell the size the
                    // user chose; the drawer stays a fixed height below it.
                    int panelPx = (int)(kPanelH * drawerAnim + 0.5f);
                    baseShellH = std::max(kMinShellH, e.window.data2 - panelPx);
                }
                layout();
            }
            if (e.window.event == SDL_WINDOWEVENT_LEAVE) mouseInWindow = false;
            if (e.window.event == SDL_WINDOWEVENT_ENTER) mouseInWindow = true;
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
                        if (focusMode) setDrawer(false);
                        layout();
                    }
                    break;
                case SDLK_i:
                    if (down) toggleDrawer();
                    break;
                case SDLK_o:
                case SDLK_p:
                    if (down) openPortal();
                    break;
                default: break;
            }
        }
        if (e.type == SDL_MOUSEMOTION) {
            mouseX = e.motion.x;
            mouseY = e.motion.y;
            mouseInWindow = true;
            updateHover(mouseX, mouseY);
        }
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            updateHover(e.button.x, e.button.y);
            if (portalLinkHover) openPortal();
            if (chevronHover) toggleDrawer();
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
    updateDrawerFromMouse();
    emuApplyButtonsToBounce(buttonDown);
}

// ---- Layout ----------------------------------------------------------------

void EmuChrome::layout() {
    SDL_GetWindowSize(window, &winW, &winH);
    if (winW < 1) winW = 1;
    if (winH < 1) winH = 1;
    if (baseShellH == 0) baseShellH = winH;

    int panelPx = (int)(kPanelH * drawerAnim + 0.5f);
    shellH = focusMode ? winH : std::max(kMinShellH, winH - panelPx);

    if (focusMode) {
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
        return;
    }

    // The shell is the window: fit screen + buttons with generous padding,
    // then center the group.
    int btnGap = 0, groupW = 0, groupH = 0;
    for (scale = 8; scale >= 1; --scale) {
        int pad = std::clamp(20 + scale * 12, 32, 96);
        btnR = std::clamp((int)(EMU_SCREEN_H * scale * 0.115f), 14, 42);
        btnGap = 22 + scale * 2;
        groupW = EMU_SCREEN_W * scale + btnGap + btnR * 2;
        groupH = EMU_SCREEN_H * scale;
        bool fits = groupW + pad * 2 <= winW && groupH + pad * 2 <= shellH;
        if (fits || scale == 1) break;
    }

    screenRect = {
        (winW - groupW) / 2,
        (shellH - groupH) / 2,
        EMU_SCREEN_W * scale,
        EMU_SCREEN_H * scale
    };

    wellRadius = std::clamp(2 + scale, 4, 9);

    btnCx = screenRect.x + screenRect.w + btnGap + btnR;
    btnY[0] = screenRect.y + (int)(screenRect.h * 0.20f);
    btnY[1] = screenRect.y + (int)(screenRect.h * 0.50f);
    btnY[2] = screenRect.y + (int)(screenRect.h * 0.80f);
}

// ---- Drawing ---------------------------------------------------------------

void EmuChrome::drawShell(const uint16_t* fb, uint8_t ledR, uint8_t ledG, uint8_t ledB) {
    // Full-bleed enclosure with a lit top edge and shaded bottom edge.
    SDL_Rect shell = {0, 0, winW, shellH};
    setColor(renderer, kShell);
    SDL_RenderFillRect(renderer, &shell);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 18);
    SDL_RenderDrawLine(renderer, 0, 0, winW, 0);
    setColor(renderer, kShellEdge);
    SDL_RenderDrawLine(renderer, 0, shellH - 1, winW, shellH - 1);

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

    // NeoPixel on the shell above the screen's right edge.
    int ledX = screenRect.x + screenRect.w - 4;
    int wellTop = screenRect.y - std::clamp(3 + scale, 4, 8);
    int ledY = std::max(10, wellTop - std::clamp(8 + scale * 2, 12, 26));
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
        ledLit ? ledR : 24, ledLit ? ledG : 24, ledLit ? ledB : 27, 255
    );
    fillCircle(renderer, ledX, ledY, std::max(2, scale - 1) + 1);

    // Buttons — the white shapes ARE the buttons: raised printed glyphs on the
    // shell, no caps. Pressing pushes them flush.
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

    // Constant drawer toggle — a macOS-style ghost chevron in the bottom-right
    // corner of the shell (top-left stays clear for the traffic lights).
    {
        int ccx = winW - 28, ccy = shellH - 26;
        chevronRect = {ccx - 14, ccy - 14, 28, 28};

        // Recessed round button so the control reads at a glance.
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, chevronHover ? 66 : 42);
        fillCircle(renderer, ccx, ccy, 14);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 14);
        fillCircle(renderer, ccx, ccy + 1, 14);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, chevronHover ? 66 : 42);
        fillCircle(renderer, ccx, ccy, 13);

        int dir = drawerOpen ? -1 : 1; // points toward the action
        SDL_Color g = chevronHover ? kBtnFaceHover : kBtnFace;
        SDL_SetRenderDrawColor(renderer, g.r, g.g, g.b, chevronHover ? 255 : 215);
        int yOff = drawerOpen ? 1 : -1; // optical center per direction
        for (int t = 0; t < 2; ++t) {
            SDL_RenderDrawLine(renderer, ccx - 6, ccy + yOff - 3 * dir + t, ccx, ccy + yOff + 3 * dir + t);
            SDL_RenderDrawLine(renderer, ccx, ccy + yOff + 3 * dir + t, ccx + 6, ccy + yOff - 3 * dir + t);
        }
    }
}

void EmuChrome::drawPanel(uint8_t ledR, uint8_t ledG, uint8_t ledB, const EmuDebugInfo& debug) {
    int top = shellH;

    SDL_Rect strip = {0, top, winW, winH - top};
    setColor(renderer, kBg);
    SDL_RenderFillRect(renderer, &strip);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 16);
    SDL_RenderDrawLine(renderer, 0, top, winW, top);

    char line[96];
    const int rowH = 21;
    const int colGap = 36;
    const int rightBlockW = 168; // wordmark + portal link + shortcuts
    int colX = kPanelInset;
    int y0 = top + 18;

    // The right block is reserved first; stat columns fill what remains and
    // drop right-to-left when the window is narrow.
    int colLimit = winW - kPanelInset - rightBlockW - colGap;
    auto column = [&](const char* label, int width, auto rows) {
        if (colX + width > colLimit) return; // drop columns that don't fit
        int y = y0;
        drawTracked(fontLabel, colX, y, label, kLabel, 2);
        y += 22;
        rows(colX, colX + width, y);
        colX += width + colGap;
    };
    auto row = [&](int x, int xr, int& y, const char* label, const char* value, SDL_Color vc) {
        drawText(fontBody, x, y, label, kMute);
        int vw = measureText(fontValue, value);
        drawText(fontValue, xr - vw, y, value, vc);
        y += rowH;
    };

    column("DISPLAY", 180, [&](int x, int xr, int y) {
        std::snprintf(line, sizeof(line), "240 × 135 · %d×", scale);
        row(x, xr, y, "Resolution", line, kInk);
        if (debug.fps > 0.f) {
            std::snprintf(line, sizeof(line), "%.0f fps", (double)debug.fps);
            row(x, xr, y, "Refresh", line, kInk);
        }
        if (debug.frameMs > 0.f) {
            std::snprintf(line, sizeof(line), "%.1f ms", (double)debug.frameMs);
            row(x, xr, y, "Frame", line, kInk);
        }
        if (debug.uptimeMs > 0) {
            uint32_t s = debug.uptimeMs / 1000;
            if (s >= 3600)
                std::snprintf(line, sizeof(line), "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
            else
                std::snprintf(line, sizeof(line), "%u:%02u", s / 60, s % 60);
            row(x, xr, y, "Uptime", line, kInk);
        }
    });

    if (debug.lvglTotal > 0) {
        column("LVGL MEMORY", 200, [&](int x, int xr, int y) {
            SDL_Color memColor = debug.lvglUsedPct > 85 ? kRed
                               : debug.lvglUsedPct > 70 ? kAmber
                               : kInk;
            int w = xr - x;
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
            row(x, xr, y, "Used", line, memColor);
            if (debug.lvglMaxUsed > 0) {
                std::snprintf(line, sizeof(line), "%u%%",
                              (unsigned)(debug.lvglMaxUsed * 100ull / debug.lvglTotal));
                row(x, xr, y, "Peak", line, kInk);
            }
            std::snprintf(line, sizeof(line), "%u%%", (unsigned)debug.lvglFragPct);
            row(x, xr, y, "Fragmentation", line, kInk);
        });
    }

    column("SYSTEM", 160, [&](int x, int xr, int y) {
        if (screenOff) {
            row(x, xr, y, "State", "SLEEP", kAmber);
        } else if (debug.sysState) {
            bool ready = std::strcmp(debug.sysState, "READY") == 0;
            int vw = measureText(fontValue, debug.sysState);
            setColor(renderer, ready ? kGreen : kAmber);
            fillCircle(renderer, xr - vw - 12, y + 9, 3);
            row(x, xr, y, "State", debug.sysState, kInk);
        }
        if (debug.cardCount > 0) {
            std::snprintf(line, sizeof(line), "%u of %u",
                          (unsigned)(debug.cardIndex + 1), (unsigned)debug.cardCount);
            row(x, xr, y, "Card", line, kInk);
        }
        if (debug.version && *debug.version)
            row(x, xr, y, "Firmware", debug.version, kMute);
    });

    column("HARDWARE", 160, [&](int x, int xr, int y) {
        // NeoPixel swatch + hex, value-aligned right.
        std::snprintf(line, sizeof(line), "#%02X%02X%02X", ledR, ledG, ledB);
        int vw = measureText(fontValue, line);
        SDL_Rect swOutline = {xr - vw - 21, y + 2, 13, 13};
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 30);
        fillRoundRect(renderer, swOutline, 4);
        SDL_Rect sw = {swOutline.x + 1, swOutline.y + 1, 11, 11};
        SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, 255);
        fillRoundRect(renderer, sw, 3);
        row(x, xr, y, "NeoPixel", line, kInk);

        // Button states as three mini caps, lit while held.
        drawText(fontBody, x, y, "Buttons", kMute);
        const int capW = 20, capGap = 6;
        int bx = xr - (capW * 3 + capGap * 2);
        const int logical[3] = {2, 1, 0}; // ▲ ● ▼
        for (int i = 0; i < 3; ++i) {
            bool on = buttonDown[logical[i]];
            SDL_Rect cap = {bx + i * (capW + capGap), y + 1, capW, 16};
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, on ? 46 : 14);
            fillRoundRect(renderer, cap, 4);
            setColor(renderer, on ? kInk : kFaint);
            int gcx = cap.x + capW / 2, gcy = cap.y + 8;
            if (i == 1) fillCircle(renderer, gcx, gcy, 3);
            else fillEquilateral(renderer, gcx, gcy + (i == 0 ? -1 : 1), 4, i == 0 ? -1 : 1);
        }
        y += rowH;
    });

    // Right block: wordmark, portal link, shortcuts.
    {
        int xr = winW - kPanelInset;
        int x = xr - rightBlockW;
        if (x >= colX - colGap / 2) {
            int y = y0;
            int tw = measureText(fontTitle, "DeskHog");
            drawText(fontTitle, xr - tw, y - 4, "DeskHog", kInk);
            y += 26;

            const char* linkLabel = "Open web portal";
            SDL_Color linkColor = portalLinkHover ? kBlueHover : kBlue;
            int linkW = measureText(fontValue, linkLabel);
            drawText(fontValue, xr - linkW, y, linkLabel, linkColor);
            if (portalLinkHover) {
                SDL_SetRenderDrawColor(renderer, linkColor.r, linkColor.g, linkColor.b, 150);
                SDL_RenderDrawLine(renderer, xr - linkW, y + 17, xr, y + 17);
            }
            portalLinkRect = {xr - linkW - 4, y - 6, linkW + 8, 28};
            y += 24;

            const char* host = "127.0.0.1:8080 · O";
            int hw = measureText(fontSmall, host);
            drawText(fontSmall, xr - hw, y, host, kFaint);
            y += 24;

            // Keyboard hints, right-aligned: cap then label.
            struct Hint { const char* key; const char* label; } hints[] = {
                {"F", "Focus"}, {"I", "Pin"}, {"Esc", "Quit"},
            };
            int totalW = 0;
            for (const auto& h : hints)
                totalW += measureText(fontSmall, h.key) + 12 + 6 +
                          measureText(fontSmall, h.label) + 14;
            totalW -= 14;
            int hx = xr - totalW;
            for (const auto& h : hints) {
                int kw = measureText(fontSmall, h.key);
                SDL_Rect cap = {hx, y, kw + 12, 18};
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 26);
                fillRoundRect(renderer, cap, 5);
                setColor(renderer, kBg);
                SDL_Rect capIn = {cap.x + 1, cap.y + 1, cap.w - 2, cap.h - 2};
                fillRoundRect(renderer, capIn, 4);
                drawText(fontSmall, hx + 6, y + 2, h.key, kMute);
                hx += cap.w + 6;
                drawText(fontSmall, hx, y + 2, h.label, kFaint);
                hx += measureText(fontSmall, h.label) + 14;
            }
        }
    }
}

void EmuChrome::render(
    const uint16_t* fb,
    uint8_t ledR, uint8_t ledG, uint8_t ledB,
    const EmuDebugInfo& debug
) {
    // Ease the attached drawer open/closed by growing the window height toward
    // its target — interruptible any frame, so open↔close reversals feel fluid.
    if (!focusMode) {
        float target = drawerOpen ? 1.f : 0.f;
        drawerAnim += (target - drawerAnim) * 0.28f;
        if (std::fabs(target - drawerAnim) < 0.004f) drawerAnim = target;

        int panelPx = (int)(kPanelH * drawerAnim + 0.5f);
        int desiredH = baseShellH + panelPx;
        int curW = 0, curH = 0;
        SDL_GetWindowSize(window, &curW, &curH);
        if (desiredH != curH) {
            expectedResizeH = desiredH;
            SDL_SetWindowMinimumSize(window, 420, kMinShellH + panelPx);
            SDL_SetWindowSize(window, curW, desiredH);
        }
    }

    layout();
    portalLinkRect = {0, 0, 0, 0};
    if (focusMode) chevronRect = {0, 0, 0, 0};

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

    drawShell(fb, ledR, ledG, ledB);
    if (winH > shellH) // panel strip is visible (open, or mid-close)
        drawPanel(ledR, ledG, ledB, debug);

    SDL_RenderPresent(renderer);
}
