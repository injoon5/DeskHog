#include "NumericCardRenderer.h"
#include "NumberFormat.h"

NumericCardRenderer::NumericCardRenderer()
    : _value_label(nullptr) {
}

NumericCardRenderer::~NumericCardRenderer() {
}

void NumericCardRenderer::createElements(lv_obj_t* parent_container) {
    if (!isValidLVGLObject(parent_container)) {
        Serial.println("[NumericRenderer-ERROR] Parent container is invalid in createElements.");
        return;
    }

    _value_label = lv_label_create(parent_container);
    if (!_value_label) {
        Serial.println("[NumericRenderer-ERROR] Failed to create value label.");
        return;
    }
    lv_obj_center(_value_label);
    lv_obj_set_style_text_font(_value_label, Style::largeValueFont(), 0);
    lv_obj_set_style_text_color(_value_label, Style::valueColor(), 0);
    lv_label_set_text(_value_label, "...");
}

void NumericCardRenderer::updateDisplay(InsightParser& parser, const String& title, const char* prefix, const char* suffix) {
    double value = parser.getNumericCardValue();

    dispatchToUI([this, value, p = String(prefix ? prefix : ""), s = String(suffix ? suffix : "")]() {
        if (isValidLVGLObject(_value_label)) {
            char numeric_buffer[32];
            formatNumericValue(value, numeric_buffer, sizeof(numeric_buffer));

            String final_value_str = p;
            final_value_str += numeric_buffer;
            final_value_str += s;

            lv_label_set_text(_value_label, final_value_str.c_str());
        } else {
            Serial.println("[NumericRenderer-WARN] _value_label invalid in updateDisplay lambda.");
        }
    });
}

void NumericCardRenderer::clearElements() {
    if (isValidLVGLObject(_value_label)) {
        lv_obj_del(_value_label);
    }
    _value_label = nullptr;
}

bool NumericCardRenderer::areElementsValid() const {
    return isValidLVGLObject(_value_label);
}

void NumericCardRenderer::formatNumericValue(double value, char* buffer, size_t buffer_size) {
    if (buffer_size == 0) return;
    buffer[0] = '\0';

    if (value >= 1000000.0) {
        snprintf(buffer, buffer_size, "%.1fM", value / 1000000.0);
    } else if (value >= 0 && value < 1000000.0 && value == static_cast<uint32_t>(value)) {
        NumberFormat::addThousandsSeparators(buffer, buffer_size, static_cast<uint32_t>(value));
    } else if (value >= 1000.0 && value < 1000000.0) {
        snprintf(buffer, buffer_size, "%.1fK", value / 1000.0);
    } else if (value < 1000.0 && value >= 0) {
         snprintf(buffer, buffer_size, "%.1f", value);
    } else if (value < 0 && value > -1000.0) {
        snprintf(buffer, buffer_size, "%.1f", value);
    } else if (value <= -1000.0 && value > -1000000.0) {
        snprintf(buffer, buffer_size, "%.1fK", value / 1000.0);
    } else {
        snprintf(buffer, buffer_size, "%.1f", value);
    }
    buffer[buffer_size - 1] = '\0';
}
