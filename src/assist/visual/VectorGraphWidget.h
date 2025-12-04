#pragma once
#include <memory>

#include <assist/core/model/Base.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/type/VectorGraph.h>
#include <implot.h>

namespace assist::visual {

template<class T>
class VectorGraphWidget : public TBaseWidgetData<core::VectorGraph<T>> {
public:

    VectorGraphWidget(core::ConnectableData<core::VectorGraph<T>> *  d)
    : TBaseWidgetData<core::VectorGraph<T>>(d) {}

    unsigned getMinimumHeight() override { return 45; }

    void draw(float /*w*/, float /*h*/) override {
        const core::VectorGraph<T> * data = this->getValue();
        if (!data) return;

        int max_val = data->getMaxValues();
        if (ImGui::InputInt("Max value",&max_val)) {
            if (max_val<1) max_val = 1;
            this->beginEdit()->setMaxVal(max_val);
            this->endEdit();
        }

        ImGui::SameLine();
        bool b = data->getType() == core::VectorGraph<T>::GRAPH_CONTINUE;
        if (ImGui::Checkbox("Continue",&b)) {
            if (b) this->beginEdit()->setType(core::VectorGraph<T>::GRAPH_CONTINUE);
            else this->beginEdit()->setType(core::VectorGraph<T>::GRAPH_CLEAR);
            this->endEdit();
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
