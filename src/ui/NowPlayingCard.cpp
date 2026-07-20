#include "NowPlayingCard.h"
#include "Style.h"
#include "../hardware/Input.h"
#include <Arduino.h>
#include <WiFi.h>
#include "hardware/WiFiStatus.h"

namespace {

constexpr uint32_t kMarqueeHoldMs = 2600;
constexpr uint32_t kMarqueeSpeedPxS = 28;
constexpr int32_t kMarqueeFadeWidth = 18;
constexpr int32_t kViewportWidth = 230;

lv_obj_t* createEdgeFade(lv_obj_t* parent, bool leftEdge, int32_t fadeWidth) {
    lv_obj_t* fade = lv_obj_create(parent);
    lv_obj_set_size(fade, fadeWidth, LV_PCT(100));
    lv_obj_align(fade, leftEdge ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_border_width(fade, 0, 0);
    lv_obj_set_style_pad_all(fade, 0, 0);
    lv_obj_set_style_radius(fade, 0, 0);
    lv_obj_clear_flag(fade, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(fade, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(fade, LV_OBJ_FLAG_FLOATING);

    lv_obj_set_style_bg_color(fade, lv_color_black(), 0);
    lv_obj_set_style_bg_grad_color(fade, lv_color_black(), 0);
    lv_obj_set_style_bg_grad_dir(fade, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_bg_opa(fade, LV_OPA_COVER, 0);

    if (leftEdge) {
        lv_obj_set_style_bg_main_opa(fade, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_grad_opa(fade, LV_OPA_TRANSP, 0);
    } else {
        lv_obj_set_style_bg_main_opa(fade, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_grad_opa(fade, LV_OPA_COVER, 0);
    }

    lv_obj_add_flag(fade, LV_OBJ_FLAG_HIDDEN);
    return fade;
}

lv_obj_t* createTrackLabel(lv_obj_t* track, const lv_font_t* font, lv_color_t color) {
    lv_obj_t* label = lv_label_create(track);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_label_set_text(label, "");
    return label;
}

} // namespace

NowPlayingCard::MarqueeLine NowPlayingCard::createMarqueeLine(lv_obj_t* parent, int32_t y, int32_t height,
                                                              const lv_font_t* font, lv_color_t color) {
    MarqueeLine line{};
    line.viewportWidth = kViewportWidth;

    line.viewport = lv_obj_create(parent);
    lv_obj_set_size(line.viewport, 240, height);
    lv_obj_set_pos(line.viewport, 0, y);
    lv_obj_set_style_bg_opa(line.viewport, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(line.viewport, 0, 0);
    lv_obj_set_style_pad_all(line.viewport, 0, 0);
    lv_obj_set_style_radius(line.viewport, 0, 0);
    lv_obj_clear_flag(line.viewport, LV_OBJ_FLAG_SCROLLABLE);
    // Default clips children — keep that so the track scrolls inside the viewport

    line.track = lv_obj_create(line.viewport);
    lv_obj_set_size(line.track, LV_SIZE_CONTENT, LV_PCT(100));
    lv_obj_set_pos(line.track, (240 - kViewportWidth) / 2, 0);
    lv_obj_set_style_bg_opa(line.track, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(line.track, 0, 0);
    lv_obj_set_style_pad_all(line.track, 0, 0);
    lv_obj_clear_flag(line.track, LV_OBJ_FLAG_SCROLLABLE);

    line.labelA = createTrackLabel(line.track, font, color);
    line.labelB = createTrackLabel(line.track, font, color);
    lv_obj_add_flag(line.labelB, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(line.labelA, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(line.labelB, LV_ALIGN_LEFT_MID, 0, 0);

    line.leftFade = createEdgeFade(line.viewport, true, kMarqueeFadeWidth);
    line.rightFade = createEdgeFade(line.viewport, false, kMarqueeFadeWidth);
    const int32_t inset = (240 - kViewportWidth) / 2;
    lv_obj_align(line.leftFade, LV_ALIGN_LEFT_MID, inset, 0);
    lv_obj_align(line.rightFade, LV_ALIGN_RIGHT_MID, -inset, 0);

    return line;
}

void NowPlayingCard::setMarqueeText(MarqueeLine& line, const char* text) {
    if (!text) text = "";

    lv_label_set_text(line.labelA, text);
    lv_label_set_text(line.labelB, text);
    lv_obj_update_layout(line.labelA);

    line.textWidth = lv_obj_get_width(line.labelA);
    const int32_t gap = LV_MAX(40, (line.viewportWidth * 18) / 100);
    line.tileWidth = line.textWidth + gap;
    line.scrolling = line.textWidth > line.viewportWidth;
    line.cycleStartMs = lv_tick_get();

    const int32_t inset = (240 - line.viewportWidth) / 2;

    if (!line.scrolling) {
        lv_obj_add_flag(line.labelB, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(line.leftFade, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(line.rightFade, LV_OBJ_FLAG_HIDDEN);
        // Center short text in the viewport
        const int32_t centered = inset + (line.viewportWidth - line.textWidth) / 2;
        lv_obj_set_pos(line.track, centered, 0);
        lv_obj_align(line.labelA, LV_ALIGN_LEFT_MID, 0, 0);
        return;
    }

    lv_obj_clear_flag(line.labelB, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(line.leftFade, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(line.rightFade, LV_OBJ_FLAG_HIDDEN);

    // At rest: flush-left in the viewport, second copy one tile ahead
    lv_obj_set_pos(line.track, inset, 0);
    lv_obj_align(line.labelA, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(line.labelB, LV_ALIGN_LEFT_MID, line.tileWidth, 0);

    // Resting: only right-edge fade (nothing has scrolled past the left yet)
    lv_obj_set_style_opa(line.leftFade, LV_OPA_TRANSP, 0);
    lv_obj_set_style_opa(line.rightFade, LV_OPA_COVER, 0);
}

void NowPlayingCard::tickMarquee(MarqueeLine& line, uint32_t nowMs) {
    if (!line.scrolling || line.tileWidth <= 0) return;

    const uint32_t slideMs = LV_MAX(600u, (uint32_t)(line.tileWidth * 1000 / kMarqueeSpeedPxS));
    const uint32_t period = kMarqueeHoldMs + slideMs;
    const uint32_t phase = (nowMs - line.cycleStartMs) % period;

    const int32_t inset = (240 - line.viewportWidth) / 2;
    int32_t scrollX = 0;
    bool sliding = false;

    if (phase >= kMarqueeHoldMs) {
        sliding = true;
        const uint32_t slideElapsed = phase - kMarqueeHoldMs;
        scrollX = (int32_t)((slideElapsed * kMarqueeSpeedPxS) / 1000);
        if (scrollX > line.tileWidth) scrollX = line.tileWidth;
    }

    lv_obj_set_x(line.track, inset - scrollX);

    // Left fade eases in while sliding, out near arrival — right fade always on
    if (sliding) {
        constexpr uint32_t kFadeInMs = 350;
        constexpr uint32_t kFadeOutMs = 500;
        const uint32_t slideElapsed = phase - kMarqueeHoldMs;
        const uint32_t slideRemaining = slideMs - slideElapsed;

        uint32_t fadeIn = slideElapsed >= kFadeInMs ? 255 : (slideElapsed * 255) / kFadeInMs;
        uint32_t fadeOut = slideRemaining >= kFadeOutMs ? 255 : (slideRemaining * 255) / kFadeOutMs;
        lv_opa_t leftOpa = (lv_opa_t)LV_MIN(fadeIn, fadeOut);
        lv_obj_set_style_opa(line.leftFade, leftOpa, 0);
        lv_obj_set_style_opa(line.rightFade, LV_OPA_COVER, 0);
    } else {
        lv_obj_set_style_opa(line.leftFade, LV_OPA_TRANSP, 0);
        lv_obj_set_style_opa(line.rightFade, LV_OPA_COVER, 0);
    }
}

void NowPlayingCard::tickAllMarquees() {
    const uint32_t now = lv_tick_get();
    tickMarquee(_title, now);
    tickMarquee(_album, now);
    tickMarquee(_artist, now);
}

NowPlayingCard::NowPlayingCard(lv_obj_t* parent, EventQueue& eventQueue, const String& username_config) 
    : _event_queue(eventQueue), _username_config(username_config), _nowPlayingClient(nullptr), _last_update(0), 
      _error_shown(false), _has_data(false), _retry_count(0), _pending_update(false), _pending_error_hide(false), _pending_error_show(false) {
    
    _card = lv_obj_create(parent);
    lv_obj_set_size(_card, 240, 135);
    lv_obj_set_pos(_card, 0, 0);
    lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
    lv_obj_set_style_border_width(_card, 0, 0);
    lv_obj_set_style_pad_all(_card, 0, 0);
    
    _title = createMarqueeLine(_card, 10, 30, Style::mediumValueFont(), lv_color_white());
    setMarqueeText(_title, "Loading...");

    _album = createMarqueeLine(_card, 40, 25, Style::valueFont(), lv_color_hex(0xD8D8D8));
    _artist = createMarqueeLine(_card, 70, 25, Style::valueFont(), lv_color_white());
    
    _status_container = lv_obj_create(_card);
    lv_obj_set_size(_status_container, 240, 20);
    lv_obj_set_pos(_status_container, 0, 110);
    lv_obj_set_style_bg_opa(_status_container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(_status_container, 0, 0);
    lv_obj_set_style_pad_all(_status_container, 0, 0);
    
    _status_label = lv_label_create(_status_container);
    lv_obj_set_style_text_font(_status_label, Style::labelFont(), 0);
    lv_obj_set_style_text_color(_status_label, lv_color_hex(0x90EE90), 0);
    lv_obj_set_style_text_align(_status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(_status_label, 230);
    lv_obj_align(_status_label, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(_status_label, "");
    
    _error_label = lv_label_create(_card);
    lv_obj_set_style_text_font(_error_label, Style::valueFont(), 0);
    lv_obj_set_style_text_color(_error_label, lv_color_hex(0xFF6B6B), 0);
    lv_obj_set_style_text_align(_error_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(_error_label, 220);
    lv_obj_align(_error_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
    
    _event_queue.subscribe([this](const Event& event) {
        if (event.type == EventType::NOW_PLAYING_DATA_RECEIVED && event.cardId == "nowplaying") {
            this->onEvent(event);
        }
    });
    
    _nowPlayingClient = new NowPlayingClient(_username_config);
    requestNowPlayingUpdate();
}

NowPlayingCard::~NowPlayingCard() {
    if (_nowPlayingClient) {
        delete _nowPlayingClient;
    }
}

bool NowPlayingCard::handleButtonPress(uint8_t button_index) {
    if (button_index == Input::BUTTON_CENTER) {
        Serial.println("NowPlayingCard: Center button pressed, refreshing data");
        _retry_count = 0;
        requestNowPlayingUpdate();
        return true;
    }
    
    return false;
}

bool NowPlayingCard::update() {
    if (_pending_update) {
        updateNowPlayingDisplay(_pending_data);
        _pending_update = false;
    }
    
    if (_pending_error_hide) {
        hideError();
        _pending_error_hide = false;
    }
    
    if (_pending_error_show) {
        showError(_pending_error_message);
        _pending_error_show = false;
    }

    tickAllMarquees();
    
    uint32_t now = millis();
    if (now - _last_update >= UPDATE_INTERVAL) {
        requestNowPlayingUpdate();
    }
    
    return true; // keep ticking marquees
}

void NowPlayingCard::onEvent(const Event& event) {
    if (event.type == EventType::NOW_PLAYING_DATA_RECEIVED) {
        if (event.success && !event.data.isEmpty()) {
            NowPlayingData data;
            int pipes[4];
            int pipeCount = 0;
            
            for (int i = 0; i < event.data.length() && pipeCount < 4; i++) {
                if (event.data.charAt(i) == '|') {
                    pipes[pipeCount++] = i;
                }
            }
            
            if (pipeCount >= 4) {
                data.title = event.data.substring(0, pipes[0]);
                data.artist = event.data.substring(pipes[0] + 1, pipes[1]);
                data.album = event.data.substring(pipes[1] + 1, pipes[2]);
                data.playedAt = event.data.substring(pipes[2] + 1, pipes[3]);
                data.isPlaying = event.data.substring(pipes[3] + 1) == "1";
                
                Serial.printf("NowPlayingCard: Data received: %s by %s (Playing: %s)\n", 
                              data.title.c_str(), data.artist.c_str(), data.isPlaying ? "Yes" : "No");
                
                _pending_data = data;
                _pending_update = true;
                _pending_error_hide = true;
                _has_data = true;
            } else {
                Serial.printf("NowPlayingCard: Invalid data format received (expected 5 fields, got %d)\n", pipeCount + 1);
                if (!_has_data) {
                    _pending_error_message = "Invalid data";
                    _pending_error_show = true;
                }
            }
        } else {
            Serial.println("NowPlayingCard: Failed to receive data");
            if (!_has_data) {
                _pending_error_message = "Failed to fetch data";
                _pending_error_show = true;
            }
        }
    }
}

void NowPlayingCard::requestNowPlayingUpdate() {
    if (!isWiFiConnected()) {
        if (_retry_count < MAX_RETRIES) {
            _retry_count++;
            Serial.printf("NowPlayingCard: WiFi not connected, retry %d/%d\n", _retry_count, MAX_RETRIES);
            
            if (!_has_data) {
                if (_retry_count == 1) {
                    setMarqueeText(_title, "Connecting...");
                } else {
                    String retryMsg = "Retry " + String(_retry_count) + "/" + String(MAX_RETRIES);
                    setMarqueeText(_title, retryMsg.c_str());
                }
                setMarqueeText(_album, "");
                setMarqueeText(_artist, "");
                lv_label_set_text(_status_label, "");
            }
            
            _last_update = millis() - UPDATE_INTERVAL + 2000;
            return;
        } else {
            if (!_error_shown) {
                showError("No Connection");
            }
            return;
        }
    }
    
    _retry_count = 0;
    
    Serial.printf("NowPlayingCard: Requesting now playing for %s\n", _username_config.c_str());
    
    if (!_has_data) {
        setMarqueeText(_title, "Loading...");
        setMarqueeText(_album, "");
        setMarqueeText(_artist, "");
        lv_label_set_text(_status_label, "");
    }
    
    Event nowPlayingEvent = Event::createCardEvent(EventType::NOW_PLAYING_REQUEST, "nowplaying", _username_config);
    _event_queue.publishEvent(nowPlayingEvent);
    
    _last_update = millis();
}

void NowPlayingCard::updateNowPlayingDisplay(const NowPlayingData& data) {
    setMarqueeText(_title, data.title.c_str());
    setMarqueeText(_album, data.album.c_str());
    setMarqueeText(_artist, data.artist.c_str());
    
    if (data.isPlaying) {
        lv_label_set_text(_status_label, "Now Playing");
        lv_obj_set_style_text_color(_status_label, lv_color_hex(0x90EE90), 0);
    } else {
        lv_label_set_text(_status_label, data.playedAt.c_str());
        lv_obj_set_style_text_color(_status_label, lv_color_hex(0xD8D8D8), 0);
    }
}

void NowPlayingCard::showError(const String& message) {
    if (_has_data) {
        return;
    }
    
    lv_label_set_text(_error_label, message.c_str());
    lv_obj_clear_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
    
    lv_obj_add_flag(_title.viewport, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_album.viewport, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_artist.viewport, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_status_label, LV_OBJ_FLAG_HIDDEN);
    
    _error_shown = true;
}

void NowPlayingCard::hideError() {
    if (_error_shown) {
        lv_obj_add_flag(_error_label, LV_OBJ_FLAG_HIDDEN);
        
        lv_obj_clear_flag(_title.viewport, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_album.viewport, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_artist.viewport, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_status_label, LV_OBJ_FLAG_HIDDEN);
        
        _error_shown = false;
    }
}

bool NowPlayingCard::isWiFiConnected() {
    return deskhogIsWiFiConnected();
}
