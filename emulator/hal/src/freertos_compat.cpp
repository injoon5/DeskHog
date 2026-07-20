#include "freertos/FreeRTOS.h"
#include "EventQueue.h"
#include <cstring>
#include <vector>
#include <cstdlib>

static std::vector<SimTask*> g_tasks;

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize) {
    auto* q = new SimQueue();
    q->itemSize = itemSize;
    q->capacity = length;

    if (itemSize == sizeof(Event)) {
        q->clone = [](const void* item) -> void* {
            return new Event(*static_cast<const Event*>(item));
        };
        q->destroy = [](void* p) { delete static_cast<Event*>(p); };
    } else {
        // POD / pointer queues (e.g. UICallback*)
        q->clone = [itemSize](const void* item) -> void* {
            void* p = std::malloc(itemSize);
            if (p) std::memcpy(p, item, itemSize);
            return p;
        };
        q->destroy = [](void* p) { std::free(p); };
    }
    return q;
}

void vQueueDelete(QueueHandle_t h) {
    auto* q = static_cast<SimQueue*>(h);
    if (!q) return;
    std::lock_guard<std::mutex> lock(q->mtx);
    while (!q->items.empty()) {
        q->destroy(q->items.front());
        q->items.pop();
    }
    delete q;
}

BaseType_t xQueueSend(QueueHandle_t h, const void* item, TickType_t) {
    auto* q = static_cast<SimQueue*>(h);
    if (!q || !item) return pdFALSE;
    std::unique_lock<std::mutex> lock(q->mtx);
    if (q->items.size() >= q->capacity) return pdFALSE;
    void* cloned = q->clone(item);
    if (!cloned) return pdFALSE;
    q->items.push(cloned);
    lock.unlock();
    q->cv.notify_one();
    return pdTRUE;
}

BaseType_t xQueueSendToFront(QueueHandle_t h, const void* item, TickType_t) {
    auto* q = static_cast<SimQueue*>(h);
    if (!q || !item) return pdFALSE;
    std::unique_lock<std::mutex> lock(q->mtx);
    if (q->items.size() >= q->capacity) return pdFALSE;
    void* cloned = q->clone(item);
    if (!cloned) return pdFALSE;
    // std::queue has no push_front — use deque underneath via temporary
    // Rebuild: pop all, push new first... expensive but UI queue is tiny
    std::queue<void*> rest;
    while (!q->items.empty()) {
        rest.push(q->items.front());
        q->items.pop();
    }
    q->items.push(cloned);
    while (!rest.empty()) {
        q->items.push(rest.front());
        rest.pop();
    }
    lock.unlock();
    q->cv.notify_one();
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t h, void* buffer, TickType_t ticksToWait) {
    auto* q = static_cast<SimQueue*>(h);
    if (!q || !buffer) return pdFALSE;
    std::unique_lock<std::mutex> lock(q->mtx);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(
        ticksToWait == portMAX_DELAY ? 86400000ULL : (unsigned long long)ticksToWait);

    while (q->items.empty()) {
        if (ticksToWait == 0) return pdFALSE;
        if (q->cv.wait_until(lock, deadline) == std::cv_status::timeout)
            return pdFALSE;
    }
    void* ptr = q->items.front();
    q->items.pop();

    if (q->itemSize == sizeof(Event)) {
        *static_cast<Event*>(buffer) = *static_cast<Event*>(ptr);
    } else {
        std::memcpy(buffer, ptr, q->itemSize);
    }
    q->destroy(ptr);
    return pdTRUE;
}

BaseType_t xTaskCreate(
    void (*fn)(void*),
    const char*,
    uint32_t,
    void* param,
    UBaseType_t,
    TaskHandle_t* outHandle
) {
    auto* t = new SimTask();
    t->thread = std::thread([fn, param, t]() {
        fn(param);
        t->running = false;
    });
    t->thread.detach();
    g_tasks.push_back(t);
    if (outHandle) *outHandle = t;
    return pdPASS;
}

void simTaskJoinAll() {}
