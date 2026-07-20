#pragma once

#include <cstdint>
#include <cstddef>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <chrono>
#include <functional>
#include <vector>
#include <memory>

typedef void* QueueHandle_t;
typedef void* SemaphoreHandle_t;
typedef void* TaskHandle_t;
typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef uint32_t UBaseType_t;

#define pdTRUE  1
#define pdFALSE 0
#define pdPASS  pdTRUE
#define pdFAIL  pdFALSE
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define tskIDLE_PRIORITY 0

inline TickType_t pdMS_TO_TICKS(uint32_t ms) { return ms; }

inline void vTaskDelay(TickType_t ticks) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ticks == portMAX_DELAY ? 1 : ticks));
}

inline void vTaskDelete(TaskHandle_t) {}

// ---- Mutex ----
struct SimMutex {
    std::mutex mtx;
};

inline SemaphoreHandle_t xSemaphoreCreateMutex() {
    return new SimMutex();
}

inline void vSemaphoreDelete(SemaphoreHandle_t h) {
    delete static_cast<SimMutex*>(h);
}

inline BaseType_t xSemaphoreTake(SemaphoreHandle_t h, TickType_t) {
    if (!h) return pdFALSE;
    static_cast<SimMutex*>(h)->mtx.lock();
    return pdTRUE;
}

inline BaseType_t xSemaphoreGive(SemaphoreHandle_t h) {
    if (!h) return pdFALSE;
    static_cast<SimMutex*>(h)->mtx.unlock();
    return pdTRUE;
}

// ---- Queue of opaque heap objects (used for Event) ----
// Item size is ignored; we store void* pointing to malloc'd copies via clone/free callbacks.
// For EventQueue specifically we use Event-aware helpers in freertos_event_queue.cpp.
// Generic: store copies of fixed-size POD via memcpy for small items; for Event we special-case.

struct SimQueue {
    size_t itemSize;
    size_t capacity;
    std::queue<void*> items;
    std::mutex mtx;
    std::condition_variable cv;
    std::function<void*(const void*)> clone;
    std::function<void(void*)> destroy;
};

// Default: byte-copy clone (works for POD; Event uses registered clone — see freertos_compat.cpp)
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize);
void vQueueDelete(QueueHandle_t h);
BaseType_t xQueueSend(QueueHandle_t h, const void* item, TickType_t ticksToWait);
BaseType_t xQueueSendToFront(QueueHandle_t h, const void* item, TickType_t ticksToWait);
BaseType_t xQueueReceive(QueueHandle_t h, void* buffer, TickType_t ticksToWait);

inline UBaseType_t xPortGetCoreID() { return 0; }

// Register Event-aware queue ops (called once from EventQueue shim init)
void simQueueSetEventMode(QueueHandle_t h);

// ---- Tasks ----
struct SimTask {
    std::thread thread;
    std::atomic<bool> running{true};
};

BaseType_t xTaskCreate(
    void (*fn)(void*),
    const char* name,
    uint32_t stackDepth,
    void* param,
    UBaseType_t priority,
    TaskHandle_t* outHandle
);

void simTaskJoinAll();
