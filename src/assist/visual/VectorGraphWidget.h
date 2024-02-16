#pragma once
#include <memory>

#include <assist/core/model/Base.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/type/VectorGraph.h>
#include <implot.h>

namespace assist::visual {

template<class T>
class VectorGraphWidget : public WidgetData {
public:

    VectorGraphWidget(core::BaseDataContainer::WPtr d)
    : WidgetData(d) {}

    unsigned getMinimumHeight() override { return 45; }

    void draw(float /*w*/, float /*h*/) override {
        const core::VectorGraph<T> * data = getValue<core::VectorGraph<T>>();
        if (!data) return;

        int max_val = data->getMaxValues();
        if (ImGui::InputInt("Max value",&max_val)) {
            if (max_val<1) max_val = 1;
            beginEdit<core::VectorGraph<T>>()->setMaxVal(max_val);
            endEdit();
        }

        if (ImPlot::BeginPlot("Timeline")) {
//            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;

//            ImPlot::SetupAxes("X","Y",xflags,ImPlotAxisFlags_AutoFit|ImPlotAxisFlags_NoTickMarks|ImPlotAxisFlags_NoGridLines|ImPlotAxisFlags_NoLabel|ImPlotAxisFlags_NoTickLabels);
//            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);
//            ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_NoButtons);

            ImPlot::PlotLine("data",data->values(),data->count());

            ImPlot::EndPlot();
        }
    }


};

}
