#include "TimeService.h"
#include <WiFi.h>
#include "hardware/WiFiStatus.h"

TimeService::TimeService(EventQueue& eventQueue)
    : _eventQueue(eventQueue) {}

void TimeService::begin() {
    _eventQueue.subscribe([this](const Event& event) {
        this->onEvent(event);
    });

    // Catch the case where WiFi connected before we subscribed
    if (deskhogIsWiFiConnected()) {
        startSync();
    }
}

void TimeService::onEvent(const Event& event) {
    if (event.type == EventType::WIFI_CONNECTED) {
        startSync();
    }
}

void TimeService::startSync() {
    if (_syncInProgress) return;
    if (!deskhogIsWiFiConnected()) return;

    Serial.println("TimeService: Starting UTC NTP sync...");
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    _syncInProgress = true;
    _syncStartMs = millis();

#ifdef DESKHOG_SIM
    // Host clock is already valid; mark synced immediately after configTime
    if (hasValidSystemTime()) {
        finishSync(true);
    }
#endif
}

void TimeService::process() {
    if (_syncInProgress) {
        if (hasValidSystemTime()) {
            finishSync(true);
        } else if (millis() - _syncStartMs >= SYNC_TIMEOUT_MS) {
            Serial.println("TimeService: NTP sync timed out");
            finishSync(false);
        }
        return;
    }

    // Periodic re-sync while connected
    if (deskhogIsWiFiConnected()) {
        bool needsResync = !_synced
            || (millis() - _lastSuccessfulSyncMs >= RESYNC_INTERVAL_MS);
        if (needsResync) {
            startSync();
        }
    }
}

bool TimeService::ensureSynced(uint32_t timeoutMs) {
    if (_synced && hasValidSystemTime()) return true;

    if (!_syncInProgress) {
        startSync();
    }

    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        process();
        if (_synced && hasValidSystemTime()) return true;
        delay(200);
    }

    return _synced && hasValidSystemTime();
}

void TimeService::finishSync(bool success) {
    _syncInProgress = false;
    _synced = success;

    if (success) {
        _lastSuccessfulSyncMs = millis();
        time_t now = time(nullptr);
        struct tm timeinfo;
        gmtime_r(&now, &timeinfo);
        Serial.printf("TimeService: NTP synced (UTC): %s", asctime(&timeinfo));
    }

    Event response;
    response.type = EventType::TIME_SYNC_COMPLETE;
    response.cardId = "";
    response.success = success;
    response.data = "";
    _eventQueue.publishEvent(response);
}

bool TimeService::hasValidSystemTime() const {
    return time(nullptr) > MIN_VALID_EPOCH;
}
