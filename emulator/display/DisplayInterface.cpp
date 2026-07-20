#include "hardware/DisplayInterface.h"
#include "EmuFramebuffer.h"
#include <new>

static DisplayInterface* instance = nullptr;

DisplayInterface::DisplayInterface(
    uint16_t screen_width,
    uint16_t screen_height,
    uint16_t buffer_rows,
    int8_t cs_pin,
    int8_t dc_pin,
    int8_t rst_pin,
    int8_t backlight_pin
) : _screen_width(screen_width),
    _screen_height(screen_height),
    _buffer_rows(buffer_rows),
    _cs_pin(cs_pin),
    _dc_pin(dc_pin),
    _rst_pin(rst_pin),
    _backlight_pin(backlight_pin),
    _tft(nullptr),
    _display(nullptr),
    _buf1(nullptr),
    _buf2(nullptr),
    _lvgl_mutex(nullptr) {

    instance = this;
    _tft = new Adafruit_ST7789(&SPI, _cs_pin, _dc_pin, _rst_pin);

    try {
        _buf1 = new lv_color_t[_screen_width * _buffer_rows];
        _buf2 = new lv_color_t[_screen_width * _buffer_rows];
    } catch (std::bad_alloc&) {
        Serial.println("Failed to allocate display buffers");
        return;
    }

    _lvgl_mutex = xSemaphoreCreateMutex();
}

DisplayInterface::~DisplayInterface() {
    if (_lvgl_mutex) {
        vSemaphoreDelete(_lvgl_mutex);
        _lvgl_mutex = nullptr;
    }
    delete[] _buf2; _buf2 = nullptr;
    delete[] _buf1; _buf1 = nullptr;
    delete _tft; _tft = nullptr;
    if (instance == this) instance = nullptr;
}

void DisplayInterface::begin() {
    if (!_buf1 || !_buf2 || !_lvgl_mutex) return;
    (void)_backlight_pin; // hardware pin — unused in emulator flush path
    (void)_cs_pin;
    (void)_dc_pin;
    (void)_rst_pin;

    lv_init();
    _display = lv_display_create(_screen_width, _screen_height);
    if (!_display) {
        Serial.println("Failed to create LVGL display");
        return;
    }

    lv_display_set_flush_cb(_display, _disp_flush);
    lv_display_set_buffers(
        _display,
        _buf1,
        _buf2,
        _screen_width * _buffer_rows * sizeof(lv_color_t),
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_black(), 0);
    lv_obj_set_style_bg_opa(lv_scr_act(), LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(lv_scr_act(), 0, 0);
    Serial.println("Emu display ready (240x135 RGB565)");
}

Adafruit_ST7789* DisplayInterface::getDisplay() { return _tft; }

void DisplayInterface::handleLVGLTasks() {
    if (takeMutex()) {
        lv_timer_handler();
        giveMutex();
    }
}

void DisplayInterface::tickTask(void* arg) {
    (void)arg;
    while (1) {
        lv_tick_inc(10);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

bool DisplayInterface::takeMutex(TickType_t timeout) {
    if (!_lvgl_mutex) return false;
    return xSemaphoreTake(_lvgl_mutex, timeout) == pdTRUE;
}

void DisplayInterface::giveMutex() {
    if (_lvgl_mutex) xSemaphoreGive(_lvgl_mutex);
}

SemaphoreHandle_t* DisplayInterface::getMutexPtr() { return &_lvgl_mutex; }

void DisplayInterface::_disp_flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
    if (area && px_map) {
        emuFbWriteRect(area->x1, area->y1, area->x2, area->y2, reinterpret_cast<const uint16_t*>(px_map));
    }
    lv_display_flush_ready(disp);
}

void DisplayInterface::setBrightness(uint8_t) {}
