#pragma once

#include <lvgl.h>
#include "InputHandler.h"
#include "../nowplaying/NowPlayingClient.h"
#include "EventQueue.h"

class NowPlayingCard : public InputHandler {
public:
    NowPlayingCard(lv_obj_t* parent, EventQueue& eventQueue, const String& username_config);
    ~NowPlayingCard();
    
    lv_obj_t* getCard() const { return _card; }
    
    bool handleButtonPress(uint8_t button_index) override;
    bool update() override;
    void prepareForRemoval() override { _card = nullptr; }
    
    void setNowPlayingClient(NowPlayingClient* client) { _nowPlayingClient = client; }

private:
    struct MarqueeLine {
        lv_obj_t* viewport = nullptr;
        lv_obj_t* track = nullptr;
        lv_obj_t* labelA = nullptr;
        lv_obj_t* labelB = nullptr;
        lv_obj_t* leftFade = nullptr;
        lv_obj_t* rightFade = nullptr;
        int32_t textWidth = 0;
        int32_t tileWidth = 0;
        int32_t viewportWidth = 0;
        bool scrolling = false;
        uint32_t cycleStartMs = 0;
    };

    void onEvent(const Event& event);
    void updateNowPlayingDisplay(const NowPlayingData& data);
    void showError(const String& message);
    void hideError();
    void requestNowPlayingUpdate();
    bool isWiFiConnected();

    MarqueeLine createMarqueeLine(lv_obj_t* parent, int32_t y, int32_t height,
                                  const lv_font_t* font, lv_color_t color);
    void setMarqueeText(MarqueeLine& line, const char* text);
    void tickMarquee(MarqueeLine& line, uint32_t nowMs);
    void tickAllMarquees();
    
    EventQueue& _event_queue;
    
    lv_obj_t* _card;
    MarqueeLine _title;
    MarqueeLine _album;
    MarqueeLine _artist;
    lv_obj_t* _status_container;
    lv_obj_t* _status_label;
    lv_obj_t* _error_label;
    
    String _username_config;
    NowPlayingClient* _nowPlayingClient;
    
    uint32_t _last_update;
    bool _error_shown;
    bool _has_data;
    uint8_t _retry_count;
    
    // Cross-core UI update handling
    NowPlayingData _pending_data;
    bool _pending_update;
    bool _pending_error_hide;
    bool _pending_error_show;
    String _pending_error_message;
    
    static const uint32_t UPDATE_INTERVAL = 30000; // 30 sec in ms
    static const uint8_t MAX_RETRIES = 5;
};
