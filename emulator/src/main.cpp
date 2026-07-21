/**
 * DeskHog firmware emulator — host bootstrap.
 * Runs the real CardController / LVGL / NeoPixelController path on macOS.
 */

#include <Arduino.h>
#include <lvgl.h>
#include <Bounce2.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <filesystem>
#include <chrono>

#include "ConfigManager.h"
#include "SystemController.h"
#include "EventQueue.h"
#include "Style.h"
#include "hardware/DisplayInterface.h"
#include "hardware/Input.h"
#include "hardware/WifiInterface.h"
#include "hardware/TimeService.h"
#include "hardware/NeoPixelController.h"
#include "posthog/PostHogClient.h"
#include "weather/WeatherClient.h"
#include "ui/CardController.h"
#include "config/CardConfig.h"
#include "EmuFramebuffer.h"
#include "EmuChrome.h"
#include "EmuPortal.h"
#include "posthog/parsers/InsightParser.h"

Bounce2::Button buttons[3];

#ifndef DESKHOG_ROOT
#define DESKHOG_ROOT ""
#endif

static std::string loadFile(const std::filesystem::path& p) {
    std::ifstream in(p);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static std::string findFixture(const char* name) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    if (DESKHOG_ROOT[0] != '\0') {
        candidates.push_back(fs::path(DESKHOG_ROOT) / "emulator" / "fixtures" / name);
    }
    if (char* base = SDL_GetBasePath()) {
        candidates.push_back(fs::path(base) / "emulator" / "fixtures" / name);
        SDL_free(base);
    }
    candidates.push_back(fs::path("emulator/fixtures") / name);
    candidates.push_back(fs::path("fixtures") / name);
    candidates.push_back(fs::path("../fixtures") / name);
    candidates.push_back(fs::path("../../emulator/fixtures") / name);

    for (auto& c : candidates) {
        auto s = loadFile(c);
        if (!s.empty()) return s;
    }
    return {};
}

static void seedDefaultCards(ConfigManager& config) {
    auto existing = config.getCardConfigs();
    if (!existing.empty()) return;

    // Keep seed light — same 32KB LVGL pool as device. Heavy stacks OOM on both.
    // Provisioning is always present; one Friend card so the screen isn't empty.
    std::vector<CardConfig> cards = {
        {CardType::FRIEND, "", 0, "Friend"},
    };
    config.saveCardConfigs(cards);
    Serial.println("Seeded default emulator card stack (Friend only — LV_MEM 32KB)");
}

static void injectNumericInsight(EventQueue& eq, const String& insightId) {
    auto json = findFixture("numeric_insight.json");
    if (json.empty()) {
        json = R"({"results":[{"name":"Daily active users","result":[[12847]],"query":{"display":"BoldNumber"},"filters":{}}]})";
    }
    auto parser = std::make_shared<InsightParser>(json.c_str());
    if (!parser->isValid()) {
        Serial.println("Fixture insight parse failed");
        return;
    }
    eq.publishEvent(EventType::INSIGHT_DATA_RECEIVED, insightId, parser);
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    Serial.begin(115200);
    Serial.println("=== DeskHog Firmware Emulator ===");

    SystemController::begin();
    Style::init();

    EventQueue eventQueue(32);
    eventQueue.begin();

    NeoPixelController neoPixel;
    neoPixel.begin();

    ConfigManager configManager(eventQueue);
    configManager.begin();
    // Ensure API looks configured so PostHog path can be exercised later
    if (configManager.getTeamId() == ConfigManager::NO_TEAM_ID)
        configManager.setTeamId(1);
    if (configManager.getApiKey().isEmpty())
        configManager.setApiKey("emu-key");

    seedDefaultCards(configManager);

    PostHogClient posthog(configManager, eventQueue);
    WeatherClient weather;

    DisplayInterface display(240, 135, 135, 0, 0, 0, 0);
    display.begin();

    WiFiInterface wifi(configManager, eventQueue);
    wifi.begin();

    TimeService timeService(eventQueue);
    timeService.begin();

    Input::configureButtons();

    CardController cards(
        lv_scr_act(),
        240, 135,
        configManager,
        wifi,
        posthog,
        weather,
        eventQueue,
        timeService
    );
    cards.initialize(&display);

    // Insight fixture injection on force-refresh (PostHog still stubbed — needs device creds).
    // Weather + Now Playing hit real APIs via emulator HTTPClient (libcurl).
    eventQueue.subscribe([&](const Event& e) {
        if (e.type == EventType::INSIGHT_FORCE_REFRESH) {
            injectNumericInsight(eventQueue, e.insightId);
        }
    });

    // If any insight cards exist, inject fixture data
    for (const auto& c : configManager.getCardConfigs()) {
        if (c.type == CardType::INSIGHT) {
            String id = c.config.length() ? c.config : String("emu");
            injectNumericInsight(eventQueue, id);
        }
    }

    EmuPortal portal(configManager, cards, 8080);
    portal.start();

    EmuChrome chrome;
    if (!chrome.init()) {
        Serial.println("Failed to init SDL chrome");
        portal.stop();
        eventQueue.end();
        return 1;
    }

    SystemController::setSystemState(SystemState::SYS_READY);
    configManager.checkWiFiCredentialsAndPublish();

    using clock = std::chrono::steady_clock;
    auto lastTick = clock::now();
    auto lastUi = clock::now();
    auto lastBtn = clock::now();
    auto lastLed = clock::now();
    auto comboStart = clock::now();
    auto fpsWindowStart = clock::now();
    auto bootTime = clock::now();
    auto lastFrame = clock::now();
    int fpsFrames = 0;
    float fps = 0.f;
    float frameMsAvg = 0.f;
    bool comboHeld = false;

    Serial.println("Controls: ↑/W Up · Space/Enter Center · ↓/S Down");
    Serial.println("          F focus · I info · O/P open portal · Esc quit (or exit focus)");
    Serial.println("Portal: http://127.0.0.1:8080");

    auto sysStateLabel = [](SystemState s) -> const char* {
        switch (s) {
            case SystemState::SYS_BOOTING: return "BOOTING";
            case SystemState::SYS_READY: return "READY";
            case SystemState::SYS_IDLE: return "IDLE";
            case SystemState::SYS_INSIGHTS_CHANGED: return "INSIGHTS_CHANGED";
        }
        return "?";
    };

    while (!chrome.quit) {
        auto now = clock::now();

        chrome.handleEvents();

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTick).count() >= 10) {
            lv_tick_inc(10);
            lastTick = now;
        }

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastUi).count() >= 5) {
            display.handleLVGLTasks();
            cards.processUIQueue();
            if (auto* stack = cards.getCardStack())
                stack->updateActiveCard();
            posthog.process();
            wifi.process();
            timeService.process();
            lastUi = now;
        }

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastBtn).count() >= 50) {
            for (int i = 0; i < 3; ++i) buttons[i].update();

            if (Input::isDownPressed() && cards.getCardStack())
                cards.getCardStack()->handleButtonPress(Input::BUTTON_DOWN);
            if (Input::isCenterPressed() && cards.getCardStack())
                cards.getCardStack()->handleButtonPress(Input::BUTTON_CENTER);
            if (Input::isUpPressed() && cards.getCardStack())
                cards.getCardStack()->handleButtonPress(Input::BUTTON_UP);

            // Power-off combo: CENTER + DOWN for 2s
            bool centerHeld = buttons[Input::BUTTON_CENTER].isPressed();
            bool downHeld = buttons[Input::BUTTON_DOWN].isPressed();
            if (centerHeld && downHeld) {
                if (!comboHeld) {
                    comboHeld = true;
                    comboStart = now;
                } else if (std::chrono::duration_cast<std::chrono::milliseconds>(now - comboStart).count() >= 2000) {
                    chrome.screenOff = true;
                    Serial.println("Emulated deep sleep (screen off). Esc to quit.");
                    comboHeld = false;
                }
            } else {
                comboHeld = false;
            }

            lastBtn = now;
        }

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastLed).count() >= 16) {
            neoPixel.update();
            lastLed = now;
        }

        uint16_t fbCopy[EMU_SCREEN_W * EMU_SCREEN_H];
        {
            std::lock_guard<std::mutex> lock(g_emuFramebuffer.mutex);
            memcpy(fbCopy, g_emuFramebuffer.pixels, sizeof(fbCopy));
        }
        lv_mem_monitor_t mem{};
        lv_mem_monitor(&mem);

        ++fpsFrames;
        auto fpsElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - fpsWindowStart).count();
        if (fpsElapsed >= 500) {
            fps = fpsFrames * 1000.f / (float)fpsElapsed;
            fpsFrames = 0;
            fpsWindowStart = now;
        }
        float frameMs = std::chrono::duration_cast<std::chrono::microseconds>(now - lastFrame).count() / 1000.f;
        lastFrame = now;
        frameMsAvg = frameMsAvg <= 0.f ? frameMs : frameMsAvg * 0.95f + frameMs * 0.05f;

        EmuDebugInfo debug{};
        debug.lvglTotal = mem.total_size;
        debug.lvglFree = mem.free_size;
        debug.lvglMaxUsed = mem.max_used;
        debug.lvglUsedPct = mem.used_pct;
        debug.lvglFragPct = mem.frag_pct;
        debug.sysState = sysStateLabel(SystemController::getSystemState());
        debug.version = CURRENT_FIRMWARE_VERSION;
        debug.fps = fps;
        debug.frameMs = frameMsAvg;
        debug.uptimeMs = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(now - bootTime).count();
        if (auto* stack = cards.getCardStack()) {
            debug.cardCount = stack->getCardCount();
            debug.cardIndex = stack->getCurrentIndex();
        }

        chrome.render(
            fbCopy,
            g_simNeoPixel.r, g_simNeoPixel.g, g_simNeoPixel.b,
            debug
        );
    }

    portal.stop();
    chrome.shutdown();
    eventQueue.end();
    return 0;
}
