#pragma once

#include <assist/core/model/Base.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/type/VectorGraph.h>

#include <imgui.h>
#include <implot.h>

namespace assist::visual {

class VectorGraphWidget : public TBaseWidgetData<core::VectorGraph> {
public:
    VectorGraphWidget(core::ConnectableData<core::VectorGraph>* d)
        : TBaseWidgetData<core::VectorGraph>(d) {}

    unsigned getMinimumHeight() override { return 80; }

    void draw(float /*w*/, float /*h*/) override {
        const core::VectorGraph* data = this->getValue();
        if (!data)
            return;

        drawControls(*data);
        drawPlot(*data);
    }

private:
    void drawControls(const core::VectorGraph& data) {
        int maxSize = static_cast<int>(data.maxSize());
        if (ImGui::InputInt("Max values", &maxSize)) {
            if (maxSize < 1) maxSize = 1;
            auto edit = this->beginEdit();
            edit->setMaxSize(static_cast<std::size_t>(maxSize));
            this->endEdit();
        }

        ImGui::SameLine();

        const char* modes[] = { "Clear periodic", "Circular", "Manual" };
        int mode = static_cast<int>(data.mode());
        if (ImGui::Combo("Mode", &mode, modes, IM_ARRAYSIZE(modes))) {
            auto edit = this->beginEdit();
            edit->setMode(static_cast<core::VectorGraph::Mode>(mode));
            this->endEdit();
        }

        ImGui::SameLine();
        if (ImGui::Button("Clear all")) {
            auto edit = this->beginEdit();
            edit->clearAll();
            this->endEdit();
        }
    }

    void drawPlot(const core::VectorGraph& data) {
        if (!ImPlot::BeginPlot("VectorGraph Timeline", ImVec2(-1, 0)))
            return;

        ImPlot::SetupAxes("Samples", "Value", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
        ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_NoButtons);

        int colorIndex = 0;
        for (const auto& [name, graph] : data.graphs()) {
            if (graph.data.empty())
                continue;

//            ImPlot:: Axes(
            ImPlotSpec spec;
            spec.LineColor = ImPlot::GetColormapColor(colorIndex++, ImPlotColormap_Deep);
//            ImPlot::PushStyleColor(ImPlotCol_Line,
//                ImPlot::GetColormapColor(colorIndex++, ImPlotColormap_Deep));

            ImPlot::PlotLine(
                name.c_str(),
                graph.data.data(),
                graph.data.size(),1,0,spec);

//            ImPlot::PopStyleColor();
        }

        ImPlot::EndPlot();
    }
};

} // namespace assist::visual
