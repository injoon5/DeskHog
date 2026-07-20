#include "YearProgressCard.h"
#include "Style.h"
#include <time.h>
#include <sys/time.h>
#include <cstdlib>

YearProgressCard::YearProgressCard(lv_obj_t* parent, EventQueue& eventQueue, TimeService& timeService,
                                   const String& timezone_config) 
    : _event_queue(eventQueue), _time_service(timeService), _card(nullptr),
      _year_label(nullptr), _progress_bar(nullptr), 
      _last_update(0), _current_year(0) {
    
    _timezone_config = getTimezoneConfig(timezone_config);
    applyTimezone();
    
    for (int i = 0; i < 12; i++) {
        _top_rectangles[i] = nullptr;
        _bottom_rectangles[i] = nullptr;
    }
    
    _card = lv_obj_create(parent);
    lv_obj_set_size(_card, 240, 135);
    lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
    lv_obj_set_style_border_width(_card, 0, 0);
    lv_obj_set_style_pad_all(_card, 0, 0);
    lv_obj_set_style_radius(_card, 0, 0);
    
    for (int i = 0; i < 12; i++) {
        _top_rectangles[i] = lv_obj_create(_card);
        lv_obj_set_size(_top_rectangles[i], 2, 15);
        lv_obj_set_pos(_top_rectangles[i], 21 + (i * 19), 0);
        lv_obj_set_style_bg_color(_top_rectangles[i], lv_color_hex(0xD9D9D9), 0);
        lv_obj_set_style_border_width(_top_rectangles[i], 0, 0);
        lv_obj_set_style_pad_all(_top_rectangles[i], 0, 0);
        lv_obj_set_style_radius(_top_rectangles[i], 0, 0);
    }
    
    for (int i = 0; i < 12; i++) {
        _bottom_rectangles[i] = lv_obj_create(_card);
        lv_obj_set_size(_bottom_rectangles[i], 2, 15);
        lv_obj_set_pos(_bottom_rectangles[i], 21 + (i * 19), 120);
        lv_obj_set_style_bg_color(_bottom_rectangles[i], lv_color_hex(0xD9D9D9), 0);
        lv_obj_set_style_border_width(_bottom_rectangles[i], 0, 0);
        lv_obj_set_style_pad_all(_bottom_rectangles[i], 0, 0);
        lv_obj_set_style_radius(_bottom_rectangles[i], 0, 0);
    }
    
    _year_label = lv_label_create(_card);
    lv_obj_set_style_text_color(_year_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_year_label, Style::largestValueFont(), 0);
    lv_obj_set_style_text_align(_year_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(_year_label, LV_ALIGN_CENTER, 0, 0);
    
    _progress_bar = lv_obj_create(_card);
    lv_obj_set_size(_progress_bar, 3, 135);
    lv_obj_set_style_bg_color(_progress_bar, lv_color_make(255, 0, 0), 0);
    lv_obj_set_style_border_width(_progress_bar, 0, 0);
    lv_obj_set_style_pad_all(_progress_bar, 0, 0);
    lv_obj_set_style_radius(_progress_bar, 0, 0);
    
    _event_queue.subscribe([this](const Event& event) {
        if (event.type == EventType::TIME_SYNC_COMPLETE) {
            this->onEvent(event);
        }
    });
    
    updateYearProgress();
}

YearProgressCard::~YearProgressCard() {
}

bool YearProgressCard::handleButtonPress(uint8_t button_index) {
    return false;
}

bool YearProgressCard::update() {
    uint32_t current_time = lv_tick_get();
    
    if (current_time - _last_update >= 1000) {
        updateYearProgress();
        _last_update = current_time;
    }
    
    return true;
}

void YearProgressCard::applyTimezone() {
    setenv("TZ", _timezone_config.timezone.c_str(), 1);
    tzset();
}

void YearProgressCard::updateYearProgress() {
    if (!_time_service.isSynced()) {
        return;
    }

    applyTimezone();

    time_t now = _time_service.now();
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    
    _current_year = timeinfo.tm_year + 1900;
    char year_str[8];
    snprintf(year_str, sizeof(year_str), "%d", _current_year);
    lv_label_set_text(_year_label, year_str);
    
    float progress = calculateYearProgress();
    int progress_x = (int)(progress * 237);
    lv_obj_set_pos(_progress_bar, progress_x, 0);
}

float YearProgressCard::calculateYearProgress() {
    time_t now = _time_service.now();
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    
    int day_of_year = timeinfo.tm_yday;
    
    int year = timeinfo.tm_year + 1900;
    bool is_leap_year = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    int total_days = is_leap_year ? 366 : 365;
    
    float day_progress = (timeinfo.tm_hour * 3600 + timeinfo.tm_min * 60 + timeinfo.tm_sec) / 86400.0f;
    float total_progress = (day_of_year + day_progress) / total_days;
    
    return total_progress;
}

void YearProgressCard::onEvent(const Event& event) {
    if (event.type == EventType::TIME_SYNC_COMPLETE) {
        if (event.success) {
            Serial.println("YearProgressCard: Device time sync complete");
        } else {
            Serial.println("YearProgressCard: Device time sync failed");
        }
        updateYearProgress();
    }
}
