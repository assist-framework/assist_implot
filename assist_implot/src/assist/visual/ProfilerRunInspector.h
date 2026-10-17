#pragma once
// Standalone read-only profiler viewer. Its only mutable data are GUI selectors.
// It never accesses AdvancedTimer, its producer buffers, or simulation state.
#include <assist/visual/ProfilerRunView.h>
#include <imgui.h>
#include <algorithm>
#include <string>
namespace assist::visual::profiling {
class RunInspector final {
public:
    void drawEmbedded(const RunCollection& data,std::string* status=nullptr) {
        ImGui::TextDisabled("Immutable saved runs; no simulation data is modified.");
        drawComparison(data,m_baseline,m_candidate,status);
    }
    void drawWindow(const char* title,bool* visible,const RunCollection& data,
                    std::string* status=nullptr) {
        if(visible && !*visible)return;
        ImGui::SetNextWindowSize(ImVec2(1000.0f,740.0f),ImGuiCond_FirstUseEver);
        const bool draw=ImGui::Begin(title,visible,ImGuiWindowFlags_HorizontalScrollbar);
        if(draw)drawEmbedded(data,status);
        ImGui::End();
    }
private:
    int m_baseline=0,m_candidate=1;
};
} // namespace assist::visual::profiling
