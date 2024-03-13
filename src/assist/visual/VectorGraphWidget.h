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

        ImGui::SameLine();
        bool b = data->getType() == core::VectorGraph<T>::GRAPH_CONTINUE;
        if (ImGui::Checkbox("Continue",&b)) {
            if (b) beginEdit<core::VectorGraph<T>>()->setType(core::VectorGraph<T>::GRAPH_CONTINUE);
            else beginEdit<core::VectorGraph<T>>()->setType(core::VectorGraph<T>::GRAPH_CLEAR);
            endEdit();
        }

        ImGui::SameLine();
        if (ImGui::Button("dump")) {
            for (unsigned i=0;i<data->getMaxValues();i++) {
                std::cout << i << "=" << data->values()[i] << std::endl;
            }
        }


        if (ImPlot::BeginPlot("Timeline")) {
//            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;

            ImPlot::SetupAxes("X","Y",0,ImPlotAxisFlags_AutoFit);
//            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);
//            ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_NoButtons);

            ImPlot::PlotLine("data",data->values(),data->count());

            ImPlot::EndPlot();
        }

    }


};

}
