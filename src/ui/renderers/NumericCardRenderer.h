#ifndef NUMERIC_CARD_RENDERER_H
#define NUMERIC_CARD_RENDERER_H

#include "InsightRendererBase.h"
#include "../Style.h"
#include "NumberFormat.h"

class NumericCardRenderer : public InsightRendererBase {
public:
    NumericCardRenderer();
    ~NumericCardRenderer() override;

    void createElements(lv_obj_t* parent_container) override;
    void updateDisplay(InsightParser& parser, const String& title, const char* prefix = nullptr, const char* suffix = nullptr) override;
    void clearElements() override;
    bool areElementsValid() const override;

private:
    lv_obj_t* _value_label;

    void formatNumericValue(double value, char* buffer, size_t buffer_size);
};

#endif // NUMERIC_CARD_RENDERER_H
