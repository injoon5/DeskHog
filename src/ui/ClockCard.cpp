#include "ClockCard.h"
#include "Style.h"
#include "../fonts/fonts.h"
#include <time.h>
#include <sys/time.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <WiFi.h>
#include "hardware/WiFiStatus.h"

ClockCard::ClockCard(lv_obj_t* parent, EventQueue& eventQueue, TimeService& timeService,
                     const String& timezone_config) 
    : _event_queue(eventQueue), _time_service(timeService), _card(nullptr),
      _time_label(nullptr), _date_label(nullptr), 
      _ampm_label(nullptr), _weekday_label(nullptr), _left_container(nullptr),
      _error_label(nullptr), _progress_bar(nullptr), _last_update(0), _error_shown(false) {
    
    _timezone_config = getTimezoneConfig(timezone_config);
    applyTimezone();
    
    strcpy(_time_str, "--:--");
    strcpy(_date_str, "---");
    strcpy(_ampm_str, "--");
    strcpy(_weekday_str, "---");
    
    _card = lv_obj_create(parent);
    lv_obj_set_size(_card, 240, 135);
    lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
    lv_obj_set_style_border_width(_card, 0, 0);
    lv_obj_set_style_pad_all(_card, 0, 0);
    lv_obj_set_style_radius(_card, 0, 0);
    
    _left_container = lv_obj_create(_card);
    lv_obj_set_size(_left_container, 90, 135);
    lv_obj_set_pos(_left_container, 0, 0);
    lv_obj_set_style_bg_opa(_left_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_left_container, 0, 0);
    lv_obj_set_style_pad_all(_left_container, 0, 0);
    lv_obj_set_style_radius(_left_container, 0, 0);
    lv_obj_set_flex_flow(_left_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(_left_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(_left_container, 0, 0);

    _weekday_label = lv_label_create(_left_container);
    if (!_card || !_left_container || !_weekday_label) {
        Serial.println("ClockCard: LVGL alloc failed (out of memory?)");
        return;
    }
    lv_label_set_text(_weekday_label, _weekday_str);
    lv_obj_set_style_text_color(_weekday_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_weekday_label, Style::mediumValueFont(), 0);
    lv_obj_set_style_text_align(_weekday_label, LV_TEXT_ALIGN_CENTER, 0);
    
    _date_label = lv_label_create(_left_container);
    lv_label_set_text(_date_label, _date_str);
    lv_obj_set_style_text_color(_date_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_date_label, Style::mediumValueFont(), 0);
    lv_obj_set_style_text_align(_date_label, LV_TEXT_ALIGN_CENTER, 0);
    
    lv_obj_t* right_container = lv_obj_create(_card);
    lv_obj_set_size(right_container, 150, 135);
    lv_obj_set_pos(right_container, 90, 0);
    lv_obj_set_style_bg_opa(right_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(right_container, 0, 0);
    lv_obj_set_style_pad_all(right_container, 0, 0);
    lv_obj_set_style_radius(right_container, 0, 0);
    lv_obj_set_flex_flow(right_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(right_container, -3, 0);

    _ampm_label = lv_label_create(right_container);
    lv_label_set_text(_ampm_label, _ampm_str);
    lv_obj_set_style_text_color(_ampm_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_ampm_label, Style::mediumValueFont(), 0);
    lv_obj_set_style_text_align(_ampm_label, LV_TEXT_ALIGN_CENTER, 0);
    
    _time_label = lv_label_create(right_container);
    lv_label_set_text(_time_label, _time_str);
    lv_obj_set_style_text_color(_time_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_time_label, Style::largestValueFont(), 0);
    lv_obj_set_style_text_align(_time_label, LV_TEXT_ALIGN_CENTER, 0);
    
    _error_label = lv_label_create(_card);
    lv_label_set_text(_error_label, "Cannot sync time");
    lv_obj_set_style_text_color(_error_label, lv_color_make(255, 100, 100), 0);
    lv_obj_set_style_text_font(_error_label, &font_label, 0);
    lv_obj_set_style_text_align(_error_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(_error_label, LV_ALIGN_TOP_MID, 0, 5);
    lv_obj_add_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
    
    _progress_bar = lv_obj_create(_card);
    lv_obj_set_size(_progress_bar, 0, 2);
    lv_obj_set_pos(_progress_bar, 0, 133);
    lv_obj_set_style_bg_color(_progress_bar, lv_color_white(), 0);
    lv_obj_set_style_border_width(_progress_bar, 0, 0);
    lv_obj_set_style_pad_all(_progress_bar, 0, 0);
    lv_obj_set_style_radius(_progress_bar, 0, 0);
    
    _event_queue.subscribe([this](const Event& event) {
        if (event.type == EventType::TIME_SYNC_COMPLETE) {
            this->onEvent(event);
        }
    });
    
    updateTime();
}

ClockCard::~ClockCard() {
}

bool ClockCard::handleButtonPress(uint8_t button_index) {
    return false;
}

bool ClockCard::update() {
    uint32_t current_time = lv_tick_get();
    
    if (current_time - _last_update >= 1000) {
        updateTime();
        _last_update = current_time;
    }
    
    return true;
}

void ClockCard::updateTime() {
    if (!_time_label || !_date_label || !_ampm_label || !_weekday_label) return;

    if (!isWiFiConnected()) {
        if (!_error_shown) {
            showError("No Connection");
        }
        return;
    }

    if (!_time_service.isSynced()) {
        showError("Syncing time");
        return;
    }

    if (_error_shown) {
        hideError();
    }
    
    applyTimezone();
    formatTime();
    formatDate();
    formatWeekday();
    updateProgressBar();
    
    lv_label_set_text(_time_label, _time_str);
    lv_label_set_text(_date_label, _date_str);
    lv_label_set_text(_ampm_label, _ampm_str);
    lv_label_set_text(_weekday_label, _weekday_str);
}

void ClockCard::applyTimezone() {
    setenv("TZ", _timezone_config.timezone.c_str(), 1);
    tzset();
}

void ClockCard::formatTime() {
    struct tm timeinfo;
    time_t now = _time_service.now();
    localtime_r(&now, &timeinfo);
    
    int hour = timeinfo.tm_hour;
    int minute = timeinfo.tm_min;
    
    bool is_pm = hour >= 12;
    if (hour == 0) {
        hour = 12;
    } else if (hour > 12) {
        hour -= 12;
    }
    
    snprintf(_time_str, sizeof(_time_str), "%d:%02d", hour, minute);
    strcpy(_ampm_str, is_pm ? "PM" : "AM");
}

void ClockCard::formatDate() {
    struct tm timeinfo;
    time_t now = _time_service.now();
    localtime_r(&now, &timeinfo);
    
    const char* months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    
    snprintf(_date_str, sizeof(_date_str), "%s %d", 
             months[timeinfo.tm_mon], timeinfo.tm_mday);
}

void ClockCard::formatWeekday() {
    struct tm timeinfo;
    time_t now = _time_service.now();
    localtime_r(&now, &timeinfo);
    
    const char* weekdays[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    
    strcpy(_weekday_str, weekdays[timeinfo.tm_wday]);
}

void ClockCard::onEvent(const Event& event) {
    if (event.type == EventType::TIME_SYNC_COMPLETE) {
        if (event.success) {
            Serial.println("ClockCard: Device time sync complete");
        } else {
            Serial.println("ClockCard: Device time sync failed");
        }
        updateTime();
    }
}

bool ClockCard::isWiFiConnected() {
    return deskhogIsWiFiConnected();
}

void ClockCard::showError(const String& message) {
    if (_error_label) {
        lv_label_set_text(_error_label, message.c_str());
        lv_obj_clear_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
        _error_shown = true;
    }
}

void ClockCard::hideError() {
    if (_error_label) {
        lv_obj_add_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
        _error_shown = false;
    }
}

void ClockCard::updateProgressBar() {
    struct tm timeinfo;
    time_t now = _time_service.now();
    localtime_r(&now, &timeinfo);
    
    int seconds_since_midnight = timeinfo.tm_hour * 3600 + timeinfo.tm_min * 60 + timeinfo.tm_sec;
    int total_seconds_in_day = 24 * 3600;
    
    float day_progress = (float)seconds_since_midnight / total_seconds_in_day;
    int progress_width = (int)(day_progress * 240);
    lv_obj_set_width(_progress_bar, progress_width);
}
