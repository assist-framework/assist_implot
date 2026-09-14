#include <assist/visual/ShowStats.h>
#include <assist/visual/custom_gui/CustomGUIFactory.h>

namespace assist::visual {

void ShowStats::collectHistory(const TimeStat & stat,std::map<std::string,double> & timers) const {
    if(stat.level>=0) timers[stat.label]+=stat.m_ell_total;
    for(const auto & child:stat.m_childs) collectHistory(*child,timers);
}

void ShowStats::captureHistory(const TimeStat & stat,double total) {
    HistorySample sample;
    sample.index=m_history_index++;
    sample.total=total;
    collectHistory(stat,sample.timers);
    m_history.push_back(std::move(sample));
    const unsigned capacity=std::max(1u,d_history_capacity.getValue());
    while(m_history.size()>capacity) m_history.pop_front();
}

void ShowStats::drawHistory() {
    const std::string & selected=d_selected_timer.getValue();
    if(selected.empty()) {
        ImGui::TextUnformatted("Select a timer row to display its history.");
        return;
    }
    std::vector<double> x;
    std::vector<double> y;
    x.reserve(m_history.size());
    y.reserve(m_history.size());
    for(const auto & sample:m_history) {
        auto found=sample.timers.find(selected);
        if(found==sample.timers.end()) continue;
        x.push_back(sample.index);
        y.push_back(found->second);
    }
    const std::string title="History: "+selected;
    if(ImPlot::BeginPlot(title.c_str(),ImVec2(-1,240))) {
        ImPlot::SetupAxes("Capture","Total time (ms)",ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
        if(!x.empty()) ImPlot::PlotLine(selected.c_str(),x.data(),y.data(),int(x.size()));
        ImPlot::EndPlot();
    }
}

void ShowStats::exportMarkdown(const TimeStat & stat,double total,double measured) {
    std::ofstream output(d_export_file.getValue());
    if(!output) {
        m_export_status="Export failed";
        return;
    }
    std::map<std::string,double> current;
    collectHistory(stat,current);
    output<<"# ASSIST profiler statistics\n\n";
    output<<"Total period: "<<total<<" ms  \nMeasured top-level work: "<<measured<<" ms  \nIdle: "<<(total-measured)<<" ms\n\n";
    output<<"## Current capture\n\n| Timer | Total (ms) | Percent |\n|---|---:|---:|\n";
    for(const auto & timer:current) output<<"| "<<timer.first<<" | "<<timer.second<<" | "<<(total>0.?100.*timer.second/total:0.)<<" |\n";
    output<<"\n## History\n\n| Capture | Period (ms) | Timer | Time (ms) |\n|---:|---:|---|---:|\n";
    for(const auto & sample:m_history) for(const auto & timer:sample.timers) output<<"| "<<sample.index<<" | "<<sample.total<<" | "<<timer.first<<" | "<<timer.second<<" |\n";
    m_export_status="Exported: "+d_export_file.getValue();
}

int ShowStatsInt = CustomGUIFactory::RegisterClass()
.add<ShowStats>("ShowStats dec");

}
