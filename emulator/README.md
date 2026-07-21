# DeskHog Firmware Emulator

Host-side hardware emulator that **runs the real firmware UI path** — same `CardController`, cards, LVGL, EventQueue, and `NeoPixelController` as the ESP32 build.

New cards registered in `CardController::initializeCardTypes()` appear after rebuild. LED breath math in `NeoPixelController::update()` drives the on-bezel NeoPixel automatically.

## Download a prebuilt simulator

Every push (and every release) builds the simulator in CI — see the **Build**
workflow under the repo's **Actions** tab, or a tagged **Release**:

- **macOS (Apple Silicon)** — `DeskHog-Simulator-macos-arm64.zip`, self-contained
  (SDL2 bundled; unquarantine per the included `RUN.txt` on first launch).
- **Linux (x64)** — `DeskHog-Simulator-linux-x64.tar.gz` (needs `libsdl2`,
  `libsdl2-ttf`, `libcurl`).

Unzip and run `deskhog-emu` — it finds its fonts, fixtures, and web portal next
to the binary, so the folder can live anywhere.

## Requirements (Apple Silicon)

```bash
brew install cmake sdl2 sdl2_ttf curl
```

Fonts: `emulator/assets/fonts/Pretendard-{Regular,Medium}.otf` (bundled).

## Build & run

```bash
cd emulator
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/deskhog-emu
```

Run from the repo root or `emulator/` so fixtures / `html/portal.html` resolve.

## Controls

| Input | Action |
| --- | --- |
| `↑` / `W` | Up |
| `Space` / `Enter` | Center |
| `↓` / `S` | Down |
| Click device buttons | Same (▲ ● ▼ shapes on the shell, like the real device) |
| `O` / `P` or click **Open web portal** | Open http://127.0.0.1:8080 in browser |
| `F` | Focus mode — TFT only, black background |
| `I` or chevron button | Toggle the debug drawer |
| Move mouse to bottom edge | Peek the debug drawer |
| Resize window | Integer-scales TFT; layout reflows |
| Center + Down 2s | Emulated sleep (screen off) |
| `Esc` | Exit focus mode, or quit |

The window is the device: a gray shell filling the frame, with the TFT and the raised white ▲ ● ▼ buttons on it (plus the NeoPixel glow). A debug drawer attaches below the device — the window extends downward when it opens — showing resolution/scale, FPS, frame time, uptime, LVGL memory (used/peak/fragmentation with a bar), system state, card position, firmware version, NeoPixel color, live button states, the portal link, and shortcuts. Open it with the chevron in the shell's bottom-right corner, the `I` key, or by moving the mouse to the bottom edge; narrow windows drop drawer columns right-to-left.

## Portal

Card config API (same shape as device):

- http://127.0.0.1:8080/
- `GET /api/cards/definitions`
- `GET|POST /api/cards/configured`

Config persists under `~/.deskhog-emu/`.

## Constraints (match device)

Same as firmware unless noted:

| Constraint | Device | Emulator |
| --- | --- | --- |
| LVGL heap | 32KB builtin pool | **256KB** (QoL — device still 32KB; watch the mem bar) |
| Screen | 240×135 RGB565 | Same pixels; window is integer-scaled |
| Cards | All configured cards live in LVGL mem | Same |
| LED | NeoPixelController breath | Same code → bezel glow |
| Timing | tick 10ms / UI ~5ms / buttons 50ms / LED ~16ms | Same |

**QoL only:** scaled window, bezel chrome, inspector (incl. LVGL mem %), localhost portal, real weather/Last.fm via libcurl, insight fixtures, host NTP.

If you previously seeded a fat stack and the emu crashes on boot:

```bash
rm -rf ~/.deskhog-emu
```

Add cards via http://127.0.0.1:8080 — watch the LVGL mem bar; past ~85% you're in device-danger territory.

## Network

Weather (OpenWeatherMap) and Now Playing (Last.fm) use the real firmware clients over host libcurl (`brew install curl` if needed).

Insights still use fixtures — PostHog needs device credentials:

- `fixtures/numeric_insight.json` on insight refresh
- Also available: `funnel_insight.json`, `line_insight.json`

## Architecture

```
emulator/
  hal/          Arduino, FreeRTOS, Bounce2, Preferences, FastLED, WiFi shims
  display/      RGB565 framebuffer + LVGL flush (replaces ST7789)
  portal/       Local HTTP for card CRUD
  ui/           Device chrome + NeoPixel glow
  fixtures/     Sample insight JSON
  src/main.cpp  Host loop (tick / UI / buttons / LED)
```

Shared sources are compiled from `../src/ui/**`, parsers, games, `NeoPixelController`, `TimeService`, etc. ESP-only bodies (real WiFi, ST7789, CaptivePortal, OTA) are replaced by emulator implementations.

## Adding a card

1. Register in `CardController::initializeCardTypes()` as usual
2. Avoid raw ESP headers — use HAL (`WiFi`, `Preferences`, events)
3. Rebuild the emulator

No emulator-specific registration step. LED breath changes in `NeoPixelController::update()` show on the bezel automatically after rebuild.
