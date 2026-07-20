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

static void fillCircle(SDL_Renderer* r, int cx, int cy, int rad) {
    for (int y = -rad; y <= rad; ++y) {
        int half = (int)std::sqrt((float)std::max(0, rad * rad - y * y));
        SDL_RenderDrawLine(r, cx - half, cy + y, cx + half, cy + y);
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

static void drawButtonGlyph(SDL_Renderer* r, int kind, int cx, int cy, int R, bool pressed) {
    int size = pressed ? (int)(R * 0.96f) : R;
    cy += pressed ? 1 : 0;

    SDL_SetRenderDrawColor(r, 0, 0, 0, 40);
    if (kind == 1) fillCircle(r, cx, cy + 2, size);
    else fillEquilateral(r, cx, cy + 2, size, kind == 0 ? -1 : 1);

    Uint8 v = pressed ? 72 : 52;
    SDL_SetRenderDrawColor(r, v, v, v + 4, 255);
    if (kind == 1) fillCircle(r, cx, cy, size);
    else fillEquilateral(r, cx, cy, size, kind == 0 ? -1 : 1);
}

static Uint8 lerpU8(Uint8 a, Uint8 b, float t) {
    return (Uint8)std::clamp((int)(a + (b - a) * t + 0.5f), 0, 255);
}

void EmuChrome::drawText(TTF_Font* font, int x, int y, const char* text, SDL_Color color) {
    if (!font || !text || !*text) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

int EmuChrome::measureText(TTF_Font* font, const char* text) {
    if (!font || !text) return 0;
    int w = 0, h = 0;
    if (TTF_SizeUTF8(font, text, &w, &h) != 0) return 0;
    return w;
}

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

    auto regularPath = findFontFile("Pretendard-Regular.otf");
    auto mediumPath = findFontFile("Pretendard-Medium.otf");
    if (regularPath.empty()) {
        std::fprintf(stderr, "Pretendard-Regular.otf not found (emulator/assets/fonts/)\n");
        return false;
    }

    fontRegular = TTF_OpenFont(regularPath.c_str(), 14);
    fontMedium = TTF_OpenFont((mediumPath.empty() ? regularPath : mediumPath).c_str(), 14);
    fontSmall = TTF_OpenFont(regularPath.c_str(), 12);
    fontTitle = TTF_OpenFont((mediumPath.empty() ? regularPath : mediumPath).c_str(), 18);
    if (!fontRegular || !fontSmall || !fontTitle) {
        std::fprintf(stderr, "TTF_OpenFont: %s\n", TTF_GetError());
        return false;
    }
    TTF_SetFontHinting(fontRegular, TTF_HINTING_LIGHT);
    TTF_SetFontHinting(fontSmall, TTF_HINTING_LIGHT);

    const int defaultW = 960;
    const int defaultH = 560;
    window = SDL_CreateWindow(
        "DeskHog Emulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        defaultW, defaultH,
        SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE
    );
    if (!window) return false;
    SDL_SetWindowMinimumSize(window, 480, 320);

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) return false;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    screenTex = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
        EMU_SCREEN_W, EMU_SCREEN_H
    );
    if (!screenTex) return false;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(screenTex, SDL_ScaleModeNearest);
#endif
    layout();
    return true;
}

void EmuChrome::shutdown() {
    if (fontTitle) TTF_CloseFont(fontTitle);
    if (fontMedium) TTF_CloseFont(fontMedium);
    if (fontSmall) TTF_CloseFont(fontSmall);
    if (fontRegular) TTF_CloseFont(fontRegular);
    if (screenTex) SDL_DestroyTexture(screenTex);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
}

void EmuChrome::setButton(int index, bool held) {
    if (index >= 0 && index < 3) buttonDown[index] = held;
}

void EmuChrome::layout() {
    SDL_GetWindowSize(window, &winW, &winH);
    if (winW < 1) winW = 1;
    if (winH < 1) winH = 1;

    if (focusMode) {
        // Maximize TFT; hide bezel chrome + inspector
        inspectorVisible = false;
        inspectorW = inspectorH = 0;
        btnR = 0;
        btnCx = -999;
        btnY[0] = btnY[1] = btnY[2] = -999;

        int pad = 8;
        int scaleW = std::max(1, (winW - pad * 2) / EMU_SCREEN_W);
        int scaleH = std::max(1, (winH - pad * 2) / EMU_SCREEN_H);
        scale = std::clamp(std::min(scaleW, scaleH), 1, 8);
        screenW = EMU_SCREEN_W * scale;
        screenH = EMU_SCREEN_H * scale;
        screenX = (winW - screenW) / 2;
        screenY = (winH - screenH) / 2;
        return;
    }

    const int pad = std::clamp(std::min(winW, winH) / 24, 20, 48);
    const int btnColMin = 56;
    const int inspectorMin = 240;
    const int gap = 28;

    bool wide = winW >= 700;
    inspectorVisible = wide || winH >= 440;

    int deviceBudgetW = winW - pad * 2;
    int deviceBudgetH = winH - pad * 2;
    if (wide && inspectorVisible)
        deviceBudgetW -= (inspectorMin + gap);
    else if (!wide && inspectorVisible)
        deviceBudgetH = (winH - pad * 3) * 2 / 3;
    deviceBudgetW -= btnColMin;

    int scaleW = std::max(1, deviceBudgetW / EMU_SCREEN_W);
    int scaleH = std::max(1, deviceBudgetH / EMU_SCREEN_H);
    scale = std::clamp(std::min(scaleW, scaleH), 1, 8);

    screenW = EMU_SCREEN_W * scale;
    screenH = EMU_SCREEN_H * scale;

    const float btnColScale = 1.12f;
    int btnColH = std::max(screenH + 8, (int)(screenH * btnColScale));
    int slot = btnColH / 3;
    btnR = std::clamp(slot * 38 / 100, 10, 36);
    int btnColW = btnR * 2 + 24;

    int deviceW = screenW + 40 + btnColW;
    int deviceH = std::max(screenH + 48, btnColH + 48);

    int contentW = deviceW;
    int contentH = deviceH;
    if (wide && inspectorVisible) {
        inspectorW = std::clamp(winW - pad * 2 - deviceW - gap, inspectorMin, 340);
        inspectorH = std::max(deviceH, 320);
        contentW = deviceW + gap + inspectorW;
        contentH = std::max(deviceH, inspectorH);
    } else if (inspectorVisible) {
        inspectorW = winW - pad * 2;
        inspectorH = std::clamp(winH - pad * 3 - deviceH, 160, 280);
        contentW = std::max(deviceW, inspectorW);
        contentH = deviceH + gap + inspectorH;
    } else {
        inspectorW = inspectorH = 0;
    }

    int originX = std::max(pad / 2, (winW - contentW) / 2);
    int originY = std::max(pad / 2, (winH - contentH) / 2);

    screenX = originX + 20;
    screenY = originY + 24;

    btnCx = screenX + screenW + 20 + btnR;
    int colTop = screenY + screenH / 2 - btnColH / 2;
    btnY[0] = colTop + slot / 2;
    btnY[1] = colTop + slot + slot / 2;
    btnY[2] = colTop + 2 * slot + slot / 2;

    if (wide && inspectorVisible) {
        inspectorX = originX + deviceW + gap;
        inspectorY = originY;
        inspectorH = contentH;
    } else if (inspectorVisible) {
        inspectorX = originX;
        inspectorY = originY + deviceH + gap;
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
                case SDLK_o:
                case SDLK_p:
                    if (down) openPortal();
                    break;
                default: break;
            }
        }
        if (e.type == SDL_MOUSEMOTION) {
            int mx = e.motion.x, my = e.motion.y;
            portalLinkHover =
                portalLinkRect.w > 0 &&
                mx >= portalLinkRect.x && mx < portalLinkRect.x + portalLinkRect.w &&
                my >= portalLinkRect.y && my < portalLinkRect.y + portalLinkRect.h;
        }
        if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
            bool down = (e.type == SDL_MOUSEBUTTONDOWN);
            int mx = e.button.x, my = e.button.y;

            if (down && e.button.button == SDL_BUTTON_LEFT &&
                portalLinkRect.w > 0 &&
                mx >= portalLinkRect.x && mx < portalLinkRect.x + portalLinkRect.w &&
                my >= portalLinkRect.y && my < portalLinkRect.y + portalLinkRect.h) {
                openPortal();
            }

            if (!focusMode) {
                const int idxMap[3] = {2, 1, 0};
                int hitR = btnR + 10;
                for (int i = 0; i < 3; ++i) {
                    int dx = mx - btnCx, dy = my - btnY[i];
                    if (dx * dx + dy * dy <= hitR * hitR)
                        setButton(idxMap[i], down);
                }
            }
        }
    }
    emuApplyButtonsToBounce(buttonDown);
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

        SDL_Rect dst = {screenX, screenY, screenW, screenH};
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
            SDL_RenderCopy(renderer, screenTex, nullptr, &dst);
        } else {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderFillRect(renderer, &dst);
        }
        SDL_RenderPresent(renderer);
        return;
    }

    // Dark neutral desk, subtly tinted by NeoPixel
    const float tint = 0.14f;
    Uint8 bgR = (Uint8)std::clamp((int)(18 + ledR * tint), 14, 56);
    Uint8 bgG = (Uint8)std::clamp((int)(18 + ledG * tint), 14, 56);
    Uint8 bgB = (Uint8)std::clamp((int)(20 + ledB * tint), 16, 60);
    SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, 255);
    SDL_RenderClear(renderer);

    int bodyPadL = 20, bodyPadT = 24, bodyPadR = btnR * 2 + 32, bodyPadB = 24;
    SDL_Rect shadow = {
        screenX - bodyPadL + 3, screenY - bodyPadT + 5,
        screenW + bodyPadL + bodyPadR, screenH + bodyPadT + bodyPadB
    };
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 48);
    SDL_RenderFillRect(renderer, &shadow);

    SDL_Rect body = {
        screenX - bodyPadL, screenY - bodyPadT,
        screenW + bodyPadL + bodyPadR, screenH + bodyPadT + bodyPadB
    };
    SDL_SetRenderDrawColor(renderer, 28, 28, 32, 255);
    SDL_RenderFillRect(renderer, &body);

    SDL_Rect well = {screenX - 3, screenY - 3, screenW + 6, screenH + 6};
    SDL_SetRenderDrawColor(renderer, 9, 9, 11, 255);
    SDL_RenderFillRect(renderer, &well);

    SDL_Rect dst = {screenX, screenY, screenW, screenH};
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
        SDL_RenderCopy(renderer, screenTex, nullptr, &dst);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 18);
        SDL_RenderDrawRect(renderer, &dst);
    } else {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderFillRect(renderer, &dst);
    }

    // NeoPixel
    int ledX = screenX + screenW - std::max(6, scale);
    int ledY = screenY - std::max(10, 8 + scale);
    int glowMax = std::clamp(10 + scale * 2, 12, 26);
    for (int i = glowMax; i >= 4; i -= 2) {
        float falloff = 1.f - (float)i / (float)(glowMax + 2);
        Uint8 a = (Uint8)std::clamp((int)(falloff * falloff * 55), 6, 55);
        SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, a);
        fillCircle(renderer, ledX, ledY, i);
    }
    SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, 255);
    fillCircle(renderer, ledX, ledY, std::max(3, scale));

    const int idxMap[3] = {2, 1, 0};
    for (int i = 0; i < 3; ++i)
        drawButtonGlyph(renderer, i, btnCx, btnY[i], btnR, buttonDown[idxMap[i]]);

    if (inspectorVisible && inspectorW > 0) {
        // Panel slightly lifted from desk, inherits a whisper of LED tint
        Uint8 panelR = lerpU8(bgR, 36, 0.55f);
        Uint8 panelG = lerpU8(bgG, 36, 0.55f);
        Uint8 panelB = lerpU8(bgB, 40, 0.55f);
        SDL_Rect panel = {inspectorX, inspectorY, inspectorW, inspectorH};
        SDL_SetRenderDrawColor(renderer, panelR, panelG, panelB, 255);
        SDL_RenderFillRect(renderer, &panel);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 14);
        SDL_RenderDrawRect(renderer, &panel);

        const SDL_Color ink{244, 244, 245, 255};
        const SDL_Color mute{161, 161, 170, 255};
        const SDL_Color faint{113, 113, 122, 255};
        const SDL_Color link = portalLinkHover
            ? SDL_Color{147, 197, 253, 255}
            : SDL_Color{96, 165, 250, 255};
        const SDL_Color danger{248, 113, 113, 255};

        int x = inspectorX + 20;
        int y = inspectorY + 18;
        int w = inspectorW - 40;
        int bottom = inspectorY + inspectorH - 16;
        char line[96];

        auto hasRoom = [&](int need) { return y + need <= bottom; };
        auto divider = [&]() {
            if (!hasRoom(20)) return;
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 10);
            SDL_RenderDrawLine(renderer, x, y, x + w, y);
            y += 14;
        };

        drawText(fontTitle, x, y, "DeskHog", ink);
        y += 26;
        drawText(fontSmall, x, y, "Emulator", mute);
        y += 24;
        divider();

        std::snprintf(line, sizeof(line), "240×135 · %dx", scale);
        drawText(fontRegular, x, y, line, mute);
        y += 22;

        if (debug.fps > 0.f && hasRoom(22)) {
            std::snprintf(line, sizeof(line), "%.0f fps", (double)debug.fps);
            drawText(fontSmall, x, y, line, faint);
            y += 20;
        }

        if (hasRoom(70)) {
            drawText(fontSmall, x, y, "LED", faint);
            y += 16;
            SDL_Rect ledBar = {x, y, w, 5};
            SDL_SetRenderDrawColor(renderer, ledR, ledG, ledB, 255);
            SDL_RenderFillRect(renderer, &ledBar);
            y += 12;
            std::snprintf(line, sizeof(line), "#%02X%02X%02X", ledR, ledG, ledB);
            drawText(fontRegular, x, y, line, ink);
            y += 26;
        }

        if (hasRoom(56)) {
            drawText(fontSmall, x, y, "PORTAL", faint);
            y += 16;
            const char* openLabel = "Open web portal";
            int linkW = measureText(fontRegular, openLabel);
            int linkH = 16;
            portalLinkRect = {x, y - 1, linkW + 4, linkH + 4};
            drawText(fontRegular, x, y, openLabel, link);
            // Underline
            SDL_SetRenderDrawColor(renderer, link.r, link.g, link.b, portalLinkHover ? 200 : 120);
            SDL_RenderDrawLine(renderer, x, y + linkH, x + linkW, y + linkH);
            y += 22;
            drawText(fontSmall, x, y, "127.0.0.1:8080 · O", faint);
            y += 24;
        }

        if (debug.lvglTotal > 0 && hasRoom(56)) {
            drawText(fontSmall, x, y, "LVGL MEMORY", faint);
            y += 16;
            std::snprintf(line, sizeof(line), "%u%% used · %u free",
                          (unsigned)debug.lvglUsedPct, (unsigned)debug.lvglFree);
            SDL_Color memColor = debug.lvglUsedPct > 85 ? danger : ink;
            drawText(fontRegular, x, y, line, memColor);
            y += 20;
            SDL_Rect track = {x, y, w, 3};
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 18);
            SDL_RenderFillRect(renderer, &track);
            int fill = (int)(w * (debug.lvglUsedPct / 100.f));
            if (fill > 0) {
                SDL_Rect bar = {x, y, fill, 3};
                SDL_SetRenderDrawColor(renderer, memColor.r, memColor.g, memColor.b, 255);
                SDL_RenderFillRect(renderer, &bar);
            }
            y += 22;
        }

        if (hasRoom(44) && (debug.sysState || debug.cardCount > 0)) {
            drawText(fontSmall, x, y, "STATE", faint);
            y += 16;
            if (debug.sysState) {
                drawText(fontRegular, x, y, debug.sysState, ink);
                y += 20;
            }
            if (debug.cardCount > 0 && hasRoom(20)) {
                std::snprintf(line, sizeof(line), "Card %u / %u",
                              (unsigned)(debug.cardIndex + 1),
                              (unsigned)debug.cardCount);
                drawText(fontRegular, x, y, line, mute);
                y += 22;
            }
        }

        if (hasRoom(40)) {
            bool up = buttonDown[2], cen = buttonDown[1], dn = buttonDown[0];
            char btnLine[48];
            std::snprintf(btnLine, sizeof(btnLine), "%s  %s  %s",
                          up ? "▲" : "·",
                          cen ? "●" : "·",
                          dn ? "▼" : "·");
            drawText(fontSmall, x, y, "INPUT", faint);
            y += 16;
            drawText(fontRegular, x, y, btnLine, mute);
            y += 22;
        }

        if (screenOff && hasRoom(22)) {
            drawText(fontRegular, x, y, "Sleep", danger);
            y += 22;
        }

        // Shortcuts footer when there's leftover room
        if (hasRoom(72)) {
            y = std::max(y + 4, bottom - 68);
            divider();
            drawText(fontSmall, x, y, "F focus · O portal", faint);
            y += 16;
            drawText(fontSmall, x, y, "Esc quit", faint);
        } else if (hasRoom(36)) {
            y = std::max(y + 4, bottom - 32);
            divider();
            drawText(fontSmall, x, y, "F focus · O portal", faint);
        }
    }

    SDL_RenderPresent(renderer);
}
