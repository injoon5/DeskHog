#ifndef LINE_GRAPH_RENDERER_H
#define LINE_GRAPH_RENDERER_H

#include "InsightRendererBase.h"
#include "../Style.h"

class LineGraphRenderer : public InsightRendererBase {
public:
    LineGraphRenderer();
    ~LineGraphRenderer() override;

    void createElements(lv_obj_t* parent_container) override;
    void updateDisplay(InsightParser& parser, const String& title, const char* prefix = nullptr, const char* suffix = nullptr) override;
    void clearElements() override;
    bool areElementsValid() const override;

private:
    lv_obj_t* _chart;
    lv_chart_series_t* _series;

    static constexpr int DEFAULT_GRAPH_WIDTH = 230;
    static constexpr int DEFAULT_GRAPH_HEIGHT = 90;
};

#endif // LINE_GRAPH_RENDERER_H
