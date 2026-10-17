#pragma once
// Shared ImGui front-end: same interactive multi-run comparison in ShowStats
// during a simulation and Assist Test after isolated workers have exited.
#include <assist/visual/ProfilerRuns.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace assist::visual::profiling {

inline void drawComparison(const RunCollection& collection,
                           int& baseline,int& candidate,
                           std::string* status=nullptr) {
    const auto& runs=collection.runs();
    if(runs.empty()) {
        ImGui::TextDisabled("No saved profiler runs. Capture or import data to compare.");
        return;
    }
    baseline=std::clamp(baseline,0,static_cast<int>(runs.size())-1);
    candidate=std::clamp(candidate,0,static_cast<int>(runs.size())-1);
    const auto pick=[&](const char* name,int& selected) {
        ImGui::SetNextItemWidth(280.0f);
        if(ImGui::BeginCombo(name,runs[selected].label.c_str())) {
            for(int i=0;i<static_cast<int>(runs.size());++i) {
                if(ImGui::Selectable(runs[i].label.c_str(),selected==i))selected=i;
                if(selected==i)ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    };
    pick("Baseline run",baseline);
    ImGui::SameLine();
    pick("Comparison run",candidate);
    ImGui::SameLine();
    if(ImGui::SmallButton("Swap"))std::swap(baseline,candidate);
    const auto data=collection.compare(static_cast<std::size_t>(baseline),
                                       static_cast<std::size_t>(candidate));
    if(ImGui::Button("Export comparison CSV")) {
        const auto path="profiler_comparison.csv";
        const bool ok=collection.exportComparisonCsv(path,
            static_cast<std::size_t>(baseline),static_cast<std::size_t>(candidate));
        if(status)*status=ok?std::string("Wrote ")+path:"Unable to write profiler_comparison.csv";
    }
    ImGui::SameLine();
    if(ImGui::SmallButton("Export per-step CSV")) {
        const auto file="profiler_per_step_comparison.csv";
        const bool ok=collection.exportSeriesComparisonCsv(file,
            static_cast<std::size_t>(baseline),static_cast<std::size_t>(candidate));
        if(status)*status=ok?std::string("Wrote ")+file:
            "Unable to write profiler_per_step_comparison.csv";
    }
    ImGui::TextDisabled("Missing counters = N/A; delta is candidate minus baseline");
    if(ImGui::BeginTable("multi-run-metrics",5,
        ImGuiTableFlags_Borders|ImGuiTableFlags_RowBg|ImGuiTableFlags_Resizable|
        ImGuiTableFlags_ScrollY,ImVec2(0,260))) {
        for(const char* h:{"Metric","Baseline","Candidate","Delta","Delta %"})
            ImGui::TableSetupColumn(h);
        ImGui::TableHeadersRow();
        for(const auto& [key,d]:data) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();ImGui::TextUnformatted((key+
                (d.unit.empty()?"":" ("+d.unit+")")).c_str());
            const auto show=[&](const std::optional<double>& value) {
                ImGui::TableNextColumn();
                if(value)ImGui::Text("%.7g",*value);
                else ImGui::TextDisabled("N/A");
            };
            show(d.baseline);show(d.candidate);show(d.absolute);show(d.percent);
        }
        ImGui::EndTable();
    }
    // Both runs share the same scale; no invented zero for missing samples.
    const auto& left=runs[baseline].series;
    const auto& right=runs[candidate].series;
    std::set<std::string> keys;
    for(const auto& [key,v]:left)if(!v.empty())keys.insert(key);
    for(const auto& [key,v]:right)if(!v.empty())keys.insert(key);
    if(keys.empty()) {ImGui::TextDisabled("No per-step samples available.");return;}
    if(ImGui::CollapsingHeader("Per-step curves",ImGuiTreeNodeFlags_DefaultOpen)) {
        for(const auto& key:keys) {
            const auto a=left.find(key),b=right.find(key);
            const std::vector<Sample> empty;
            const auto& as=a==left.end()?empty:a->second;
            const auto& bs=b==right.end()?empty:b->second;
            double hi=-std::numeric_limits<double>::infinity();
            double lo=std::numeric_limits<double>::infinity();
            for(const auto* list:{&as,&bs})for(const auto& p:*list) {
                hi=std::max(hi,p.value);lo=std::min(lo,p.value);
            }
            if(!std::isfinite(lo))continue;
            if(hi<=lo){hi=lo+1.0;}
            ImGui::TextUnformatted(key.c_str());
            const auto plot=[&](const char* label,const std::vector<Sample>& values){
                if(values.empty()){ImGui::TextDisabled("%s: N/A",label);return;}
                std::vector<float> data;
                data.reserve(values.size());
                for(const auto& p:values)data.push_back(static_cast<float>(p.value));
                ImGui::PlotLines(label,data.data(),static_cast<int>(data.size()),0,
                    nullptr,static_cast<float>(lo),static_cast<float>(hi),ImVec2(-1,75));
                if(ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s: %zu observed steps; missing steps are not zeros",
                        label,values.size());
            };
            ImGui::PushID(key.c_str());
            plot("Baseline",as);plot("Candidate",bs);
            if(ImGui::TreeNode("Exact per-step comparison")) {
                if(ImGui::BeginTable("exact-series-rows",5,
                    ImGuiTableFlags_RowBg|ImGuiTableFlags_Borders|
                    ImGuiTableFlags_ScrollY,ImVec2(-1,150))) {
                    for(const char* title:{"Step","Baseline","Candidate","Delta","Delta %"})
                        ImGui::TableSetupColumn(title);
                    ImGui::TableHeadersRow();
                    const auto deltas=collection.compareSeries(
                        static_cast<std::size_t>(baseline),
                        static_cast<std::size_t>(candidate),key);
                    ImGuiListClipper clipper;
                    clipper.Begin(static_cast<int>(deltas.size()));
                    std::vector<std::pair<double,Delta>> ordered(deltas.begin(),deltas.end());
                    while(clipper.Step())for(int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i) {
                        const auto& item=ordered[static_cast<std::size_t>(i)];
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();ImGui::Text("%.4g",item.first);
                        const auto field=[&](const std::optional<double>& val) {
                            ImGui::TableNextColumn();
                            if(val)ImGui::Text("%.6g",*val);
                            else ImGui::TextDisabled("N/A");
                        };
                        field(item.second.baseline);field(item.second.candidate);
                        field(item.second.absolute);field(item.second.percent);
                    }
                    ImGui::EndTable();
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
}
} // namespace assist::visual::profiling
