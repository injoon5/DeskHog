#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <string>
#include <algorithm>
#include <chrono>
#include <thread>
#include <iostream>
#include <sstream>
#include <vector>

// FreeRTOS types used throughout firmware headers; pull in before other code.
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <freertos/task.h>

/**
 * DeskHog emulator Arduino compatibility layer.
 * Provides String, Serial, millis/delay, GPIO stubs used by shared firmware.
 */

#ifndef PI
#define PI 3.14159265358979323846
#endif

#ifndef HIGH
#define HIGH 0x1
#define LOW  0x0
#endif

#ifndef INPUT
#define INPUT 0x01
#define OUTPUT 0x02
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#endif

#ifndef LED_BUILTIN
#define LED_BUILTIN 13
#endif

using std::min;
using std::max;

template<typename T, typename A, typename B>
inline T constrain(T x, A a, B b) {
    T lo = static_cast<T>(a);
    T hi = static_cast<T>(b);
    return (x < lo) ? lo : (x > hi) ? hi : x;
}

inline long map(long x, long in_min, long in_max, long out_min, long out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

inline unsigned long millis() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return (unsigned long)duration_cast<milliseconds>(steady_clock::now() - start).count();
}

inline unsigned long micros() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return (unsigned long)duration_cast<microseconds>(steady_clock::now() - start).count();
}

inline void delay(unsigned long ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

inline void delayMicroseconds(unsigned int us) {
    std::this_thread::sleep_for(std::chrono::microseconds(us));
}

inline void yield() {
    std::this_thread::yield();
}

// ESP32 Arduino time helper — on host just apply TZ offset via TZ env
inline void configTime(long gmtOffset_sec, long daylightOffset_sec, const char* = nullptr, const char* = nullptr) {
    long total = gmtOffset_sec + daylightOffset_sec;
    long hours = total / 3600;
    char buf[32];
    // POSIX TZ: UTC-offset means east of Greenwich is negative... use Etc/GMT style
    // Simpler: set TZ to UTC±N
    if (hours >= 0)
        snprintf(buf, sizeof(buf), "UTC-%ld", hours); // POSIX inverted
    else
        snprintf(buf, sizeof(buf), "UTC+%ld", -hours);
    setenv("TZ", buf, 1);
    tzset();
    (void)daylightOffset_sec;
}

inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return LOW; }
inline void ledcAttach(int, int, int) {}
inline void ledcWrite(int, int) {}

// ---- String (Arduino-compatible subset) ----
class String {
public:
    String() = default;
    String(const char* s) : _s(s ? s : "") {}
    String(const std::string& s) : _s(s) {}
    String(char c) : _s(1, c) {}
    String(int v, int = 10) { _s = std::to_string(v); }
    String(unsigned int v, int = 10) { _s = std::to_string(v); }
    String(long v, int = 10) { _s = std::to_string(v); }
    String(unsigned long v, int = 10) { _s = std::to_string(v); }
    String(float v, int decimals = 2) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.*f", decimals, v);
        _s = buf;
    }
    String(double v, int decimals = 2) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.*f", decimals, v);
        _s = buf;
    }

    const char* c_str() const { return _s.c_str(); }
    size_t length() const { return _s.size(); }
    bool isEmpty() const { return _s.empty(); }
    void clear() { _s.clear(); }
    void reserve(size_t n) { _s.reserve(n); }

    char charAt(unsigned int i) const { return i < _s.size() ? _s[i] : 0; }
    char operator[](unsigned int i) const { return charAt(i); }

    String substring(unsigned int from) const {
        if (from >= _s.size()) return String();
        return String(_s.substr(from));
    }
    String substring(unsigned int from, unsigned int to) const {
        if (from >= _s.size()) return String();
        if (to > _s.size()) to = (unsigned)_s.size();
        if (to < from) return String();
        return String(_s.substr(from, to - from));
    }

    int indexOf(char c) const {
        auto p = _s.find(c);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(char c, unsigned int from) const {
        auto p = _s.find(c, from);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(const String& s) const {
        auto p = _s.find(s._s);
        return p == std::string::npos ? -1 : (int)p;
    }
    int indexOf(const String& s, unsigned int from) const {
        auto p = _s.find(s._s, from);
        return p == std::string::npos ? -1 : (int)p;
    }
    int lastIndexOf(char c) const {
        auto p = _s.rfind(c);
        return p == std::string::npos ? -1 : (int)p;
    }

    String& operator=(const char* s) { _s = s ? s : ""; return *this; }
    String& operator=(const String& o) = default;
    String& operator+=(const String& o) { _s += o._s; return *this; }
    String& operator+=(const char* s) { if (s) _s += s; return *this; }
    String& operator+=(char c) { _s += c; return *this; }
    String& operator+=(int v) { _s += std::to_string(v); return *this; }

    unsigned char concat(const char* s) {
        if (s) _s += s;
        return 1;
    }
    unsigned char concat(const String& o) { _s += o._s; return 1; }
    unsigned char concat(char c) { _s += c; return 1; }

    friend String operator+(const String& a, const String& b) { return String(a._s + b._s); }
    friend String operator+(const String& a, const char* b) { return String(a._s + (b ? b : "")); }
    friend String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + b._s); }

    bool operator==(const String& o) const { return _s == o._s; }
    bool operator==(const char* s) const { return _s == (s ? s : ""); }
    bool operator!=(const String& o) const { return !(*this == o); }
    bool operator<(const String& o) const { return _s < o._s; }
    bool equalsIgnoreCase(const String& o) const {
        if (_s.size() != o._s.size()) return false;
        for (size_t i = 0; i < _s.size(); ++i)
            if (tolower((unsigned char)_s[i]) != tolower((unsigned char)o._s[i])) return false;
        return true;
    }

    int toInt() const {
        try { return std::stoi(_s); } catch (...) { return 0; }
    }
    float toFloat() const {
        try { return std::stof(_s); } catch (...) { return 0.f; }
    }

    void toCharArray(char* buf, unsigned int size) const {
        if (!buf || size == 0) return;
        strncpy(buf, _s.c_str(), size - 1);
        buf[size - 1] = 0;
    }

    String& replace(const String& from, const String& to) {
        size_t pos = 0;
        while ((pos = _s.find(from._s, pos)) != std::string::npos) {
            _s.replace(pos, from._s.size(), to._s);
            pos += to._s.size();
        }
        return *this;
    }

    void trim() {
        auto start = _s.find_first_not_of(" \t\n\r");
        if (start == std::string::npos) { _s.clear(); return; }
        auto end = _s.find_last_not_of(" \t\n\r");
        _s = _s.substr(start, end - start + 1);
    }

    const std::string& str() const { return _s; }

private:
    std::string _s;
};

inline bool operator==(const char* a, const String& b) { return b == a; }

// ---- Serial ----
class HardwareSerial {
public:
    void begin(unsigned long) {}
    void print(const String& s) { std::cout << s.c_str(); }
    void print(const char* s) { std::cout << (s ? s : ""); }
    void print(int v) { std::cout << v; }
    void print(unsigned int v) { std::cout << v; }
    void print(long v) { std::cout << v; }
    void print(unsigned long v) { std::cout << v; }
    void print(float v) { std::cout << v; }
    void print(double v) { std::cout << v; }
    void println(const String& s) { std::cout << s.c_str() << std::endl; }
    void println(const char* s) { std::cout << (s ? s : "") << std::endl; }
    void println(int v) { std::cout << v << std::endl; }
    void println(unsigned int v) { std::cout << v << std::endl; }
    void println(long v) { std::cout << v << std::endl; }
    void println(unsigned long v) { std::cout << v << std::endl; }
    void println(float v) { std::cout << v << std::endl; }
    void println() { std::cout << std::endl; }
    void printf(const char* fmt, ...) {
        char buf[1024];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        std::cout << buf;
    }
};

inline HardwareSerial Serial;

// ---- ESP fake ----
class EspClass {
public:
    uint32_t getFreeHeap() { return 8 * 1024 * 1024; }
    uint32_t getFreePsram() { return 4 * 1024 * 1024; }
    uint32_t getPsramSize() { return 4 * 1024 * 1024; }
    uint32_t getHeapSize() { return 8 * 1024 * 1024; }
    void restart() {}
};
inline EspClass ESP;

inline bool psramFound() { return true; }
inline bool psramInit() { return true; }

#ifndef F
#define F(x) (x)
#endif

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif
