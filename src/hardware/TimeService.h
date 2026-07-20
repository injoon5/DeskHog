#pragma once

#include <Arduino.h>
#include <time.h>
#include "EventQueue.h"

/**
 * @brief Device-wide NTP sync (UTC). Cards apply timezone for display only.
 */
class TimeService {
public:
    explicit TimeService(EventQueue& eventQueue);

    void begin();
    void process();

    bool isSynced() const { return _synced; }
    time_t now() const { return time(nullptr); }

    /** Blocking wait used by OTA / TLS. Triggers sync if needed. */
    bool ensureSynced(uint32_t timeoutMs = 10000);

private:
    void onEvent(const Event& event);
    void startSync();
    void finishSync(bool success);
    bool hasValidSystemTime() const;

    EventQueue& _eventQueue;
    bool _synced = false;
    bool _syncInProgress = false;
    uint32_t _syncStartMs = 0;
    uint32_t _lastSuccessfulSyncMs = 0;

    static constexpr uint32_t SYNC_TIMEOUT_MS = 10000;
    static constexpr uint32_t RESYNC_INTERVAL_MS = 3600000; // 1 hour
    static constexpr time_t MIN_VALID_EPOCH = 8 * 3600 * 2; // same threshold as prior OTA NTP
};
