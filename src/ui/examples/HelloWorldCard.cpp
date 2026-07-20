#include "ui/examples/HelloWorldCard.h"
#include "Style.h"
#include "hardware/Input.h"

HelloWorldCard::HelloWorldCard(lv_obj_t* parent) : _card(nullptr), _label(nullptr) {
    _card = lv_obj_create(parent);
    lv_obj_set_size(_card, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
    
    _label = lv_label_create(_card);
    lv_label_set_text(_label, "Hello, world!");
    lv_obj_set_style_text_color(_label, lv_color_white(), 0);
    lv_obj_set_style_text_font(_label, Style::largeValueFont(), 0);
    lv_obj_center(_label);
}

bool HelloWorldCard::handleButtonPress(uint8_t button_index) {
    if (button_index == Input::BUTTON_CENTER) {
        static bool isBlack = true;

        if (isBlack) {
            lv_obj_set_style_bg_color(_card, lv_color_white(), 0);
            lv_obj_set_style_text_color(_label, lv_color_black(), 0);
        } else {
            lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
            lv_obj_set_style_text_color(_label, lv_color_white(), 0);
        }

        isBlack = !isBlack;
        return true;
    }

    return false;
}

HelloWorldCard::~HelloWorldCard() {
    // Card deletion is normally managed by CardNavigationStack
    if (_card) {
        lv_obj_del_async(_card);
        _card = nullptr;
    }
}
