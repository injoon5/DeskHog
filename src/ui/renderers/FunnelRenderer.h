#ifndef FUNNEL_RENDERER_H
#define FUNNEL_RENDERER_H

#include "InsightRendererBase.h"
#include "../Style.h"
#include <vector>

class FunnelRenderer : public InsightRendererBase {
public:
    FunnelRenderer();
    ~FunnelRenderer() override;

    void createElements(lv_obj_t* parent_container) override;
    void updateDisplay(InsightParser& parser, const String& title, const char* prefix = nullptr, const char* suffix = nullptr) override;
    void clearElements() override;
    bool areElementsValid() const override;

private:
    static constexpr int MAX_FUNNEL_STEPS = 5;
    static constexpr int MAX_BREAKDOWNS = 5;
    static constexpr int FUNNEL_BAR_HEIGHT = 5;
    static constexpr int FUNNEL_BAR_GAP = 24;
    static constexpr int FUNNEL_LABEL_HEIGHT = 20;

    lv_obj_t* _funnel_main_container;
    
    lv_obj_t* _funnel_step_bars[MAX_FUNNEL_STEPS];
    lv_obj_t* _funnel_step_labels[MAX_FUNNEL_STEPS];
    lv_obj_t* _funnel_bar_segments[MAX_FUNNEL_STEPS][MAX_BREAKDOWNS];
    lv_color_t _breakdown_colors[MAX_BREAKDOWNS];

    void initBreakdownColors();
    void resetElementPointers();
};

#endif // FUNNEL_RENDERER_H
