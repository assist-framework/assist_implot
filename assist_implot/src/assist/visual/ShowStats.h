#pragma once
#include <memory>

#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <utility>
#include <cmath>

#include <assist/core/model/Base.h>
#include <assist/visual/custom_gui/BaseCustomGUI.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/helper/BackTrace.h>
#include <assist/core/helper/AdvancedTimer.h>
#include <assist/core/helper/Scheduler.h>
#include <implot.h>
#include <assist/core/type/vector.h>
#include <fstream>
#include <deque>
#include <sstream>
#include <cstring>
#include <cstdint>
#include <limits>

namespace assist::visual {

struct TimeStat {
    typedef std::shared_ptr<TimeStat> SPtr;

    std::vector<TimeStat::SPtr> m_childs;

    double m_ell_total;
    float m_max;
    float m_min;
    unsigned nb_call;
    int level;
    std::string label;
    std::string path;
    std::vector<double> m_duration;
    TimeStat * parent;
};



//class ValStat {
//public:

//    ValStat()
//    : m_min(0), m_max(0), m_vtotalIt(0), m_vtotal(0), m_vtotal2(0),  m_num(0), m_numIt(0)
//    {}



//    void clear() {
//        m_num = 0.0;
//        m_min = 0.0;
//        m_max = 0.0;
//        m_vtotalIt = 0.0;
//        m_vtotal = 0.0;
//        m_vtotal2 = 0.0;
//        m_numIt = 0.0;
//    }

//    ValStat& operator=(const ValStat& input)
//    {
//        m_min = input.m_min;
//        m_max = input.m_max;
//        m_vtotalIt = input.m_vtotalIt;
//        m_vtotal = input.m_vtotal;
//        m_vtotal2 = input.m_vtotal2;
//        m_num = input.m_num;
//        m_numIt = input.m_numIt;

//        return *this;
//    }

//    ValStat * processSetVal(double val)
//    {
//        if (m_num == 1 || m_vtotalIt < m_min) m_min = m_vtotalIt;
//        if (m_num == 1 || m_vtotalIt > m_max) m_max = m_vtotalIt;

//        m_vtotalIt = val;
//        m_vtotal += val;
//        m_vtotal2 += val*val;
//        ++m_num;

//        return this;
//    }

////        ValStat * processAddVal(double val)
////        {
////            if (m_num == 1 || m_vtotalIt < m_min) m_min = m_vtotalIt;
////            if (m_num == 1 || m_vtotalIt > m_max) m_max = m_vtotalIt;

////            m_vtotalIt += val;
////            m_vtotal += val;
////            m_vtotal2 += val*val;

////            return this;
////        }

////        void printHeader(unsigned maxLevel,int additionalTabs) const;

////        void print(unsigned level, double total,unsigned maxLevel, double& elapsed, int additionalTabs) const;


//    float max() const {
//        return m_max;
//    }

//    float min() const {
//        return m_min;
//    }


//    typedef std::shared_ptr<ValStat> SPtr;

//    double m_min, m_max, m_vtotalIt;
//    double m_vtotal, m_vtotal2;
//    int m_num, m_numIt;
//};


class ShowStats: public BaseCustomGUI {

public:

    Params<std::set<std::string> > d_filer;
    Params<double> d_ellapsed;
    Params<unsigned> d_history_capacity;
    Params<bool> d_autofit;
    Params<bool> d_timeline;
    Params<bool> d_draw_graph;
    Params<bool> d_update;
    Params<bool> d_show_previous;
    Params<int> d_min_level;
    Params<int> d_max_level;
    Params<std::string> d_selected_timer;
    Params<std::string> d_export_file;

    ShowStats()
        : d_filer(_init("filer","List of filter"))
        , d_ellapsed(_init((double) 1000, "ellapsed","List of filter"))
        , d_history_capacity(_init((unsigned) 120,"history_size","Maximum number of profiler periods retained"))
        , d_autofit(_init(true,"autofit","Automatically fit profiler plots"))
        , d_timeline(_init(true,"timeline","Draw the current position in the capture period"))
        , d_draw_graph(_init(true,"show_graphs","Show profiler plots"))
        , d_update(_init(true,"update","Continuously capture profiler periods"))
        , d_show_previous(_init(false,"show_previous","Display the last completed capture"))
        , d_min_level(_init(0,"min_level","Minimum timer nesting level displayed"))
        , d_max_level(_init(5,"max_level","Maximum timer nesting level displayed"))
        , d_selected_timer(_init(std::string(),"selected_timer","Timer selected for history plotting"))
        , d_export_file(_init(std::string("assist_stats.md"),"export_file","Markdown profiler export path"))
        , m_autofit(true)
        , m_timeline(true)
        , m_show_prev(false)
        , m_draw_graph(true)
        , m_draw_filter(false)
        , m_show_timeline_window(false)
        , m_show_timing_window(false)
        , m_show_history_window(false)
        , m_graph_level(0)
        , m_timing_legend_location(1)
        , m_history_legend_location(1)
        , m_last_history_signature(0)
        , m_have_history_signature(false) {
        m_min_level = 0;
        m_max_level = 5;
        m_selected_id = std::thread::id();
    }

    ~ShowStats() override {
        assist::core::helper::Scheduler::removeScheduler(this);
    }

    void stopRecordingTimer(const assist::core::helper::AdvancedTimer::TimerRecord * record) {
        record->desactivate();
        assist::core::helper::Scheduler::removeScheduler(record);
    }

    void collect_level_stats(
        TimeStat* stat,
        int target_level,
        std::vector<TimeStat*>& out)
    {
        if (!stat)
            return;

        if (stat->level == target_level) {
            if (isStatSelected(stat))
                out.push_back(stat);
            return;
        }

        for (auto& child : stat->m_childs) {
            collect_level_stats(child.get(), target_level, out);
        }
    }

    ImPlotLocation getLegendLocation(int location) const {
        switch (location) {
        case 0: return ImPlotLocation_NorthWest;
        case 1: return ImPlotLocation_NorthEast;
        case 2: return ImPlotLocation_SouthWest;
        case 3: return ImPlotLocation_SouthEast;
        case 4: return ImPlotLocation_North;
        case 5: return ImPlotLocation_South;
        case 6: return ImPlotLocation_West;
        case 7: return ImPlotLocation_East;
        default: return ImPlotLocation_NorthEast;
        }
    }

    void drawLegendLocationCombo(const char * id, int & location) {
        static const char * names[] = {
            "North West", "North East", "South West", "South East",
            "North", "South", "West", "East"
        };

        ImGui::PushItemWidth(130.0f);
        ImGui::Combo(id, &location, names, IM_ARRAYSIZE(names));
        ImGui::PopItemWidth();
    }

    void draw_pie_chart(TimeStat * root, int level) {
        std::vector<TimeStat*> stats;
        collect_level_stats(root, level, stats);

        stats.erase(
            std::remove_if(
                stats.begin(), stats.end(),
                [](const TimeStat * stat) {
                    return !stat || stat->m_ell_total <= 0.0;
                }),
            stats.end());

        // Largest cost first. ImPlot keeps the legend in plot order.
        std::sort(
            stats.begin(), stats.end(),
            [](const TimeStat * a, const TimeStat * b) {
                return a->m_ell_total > b->m_ell_total;
            });

        if (stats.empty()) {
            ImGui::TextUnformatted("No selected timer at this level.");
            return;
        }

        std::vector<const char*> labels;
        std::vector<double> values;
        labels.reserve(stats.size());
        values.reserve(stats.size());

        for (auto * stat : stats) {
            labels.push_back(stat->label.c_str());
            values.push_back(stat->m_ell_total);
        }

        ImVec2 avail = ImGui::GetContentRegionAvail();
        const float height = std::max(320.0f, avail.y);
        const ImVec2 plot_size(std::max(420.0f, avail.x), height);

        if (ImPlot::BeginPlot(
                "Profiler Timing",
                plot_size,
                ImPlotFlags_Equal)) {

            ImPlot::SetupLegend(
                getLegendLocation(m_timing_legend_location),
                ImPlotLegendFlags_None);

            ImPlot::PlotPieChart(
                labels.data(),
                values.data(),
                (int)values.size(),
                0.5,
                0.5,
                0.46,
                "%.1f ms",
                90.0);

            ImPlot::EndPlot();
        }
    }

    void draw(MainWindow *) override {
        m_autofit=d_autofit.getValue();
        m_timeline=d_timeline.getValue();
        m_draw_graph=d_draw_graph.getValue();
        m_show_prev=d_show_previous.getValue();
        m_min_level=d_min_level.getValue();
        m_max_level=d_max_level.getValue();
        ImGui::Text("Scheduler FPS = %d",core::helper::Scheduler::getFPS());

        bool main_activated = assist::core::helper::AdvancedTimer::isActivatedTimer();
        if (ImGui::Checkbox("Activate",&main_activated)) {
            if (main_activated) assist::core::helper::AdvancedTimer::activateTimer();
            else assist::core::helper::AdvancedTimer::desactivateTimer();
        }

        if (!main_activated) return;

        auto & recordsMap = assist::core::helper::AdvancedTimer::getRecordsMap();
        unsigned item_current_idx = 0;
        std::vector<std::string> m_record_thread_id;
        for (auto it=recordsMap.cbegin();it!=recordsMap.cend();it++) {
            if (it->first == m_selected_id) {
                item_current_idx = m_record_thread_id.size();
            } else {
                it->second.desactivate();
            }
            m_record_thread_id.push_back(it->second.getName());
        }

        ImGui::PushItemWidth(200.0);
        visual::comboSelection(m_record_thread_id,item_current_idx,std::string("##Thread Id"));
        ImGui::PopItemWidth();


        unsigned i=0;
        for (auto it=recordsMap.cbegin();it!=recordsMap.cend();it++) {
            if (i==item_current_idx) m_selected_id = it->first;
            i++;
        }

        auto it = assist::core::helper::AdvancedTimer::getRecordsMap().find(m_selected_id);
        if (it == assist::core::helper::AdvancedTimer::getRecordsMap().end()) return;

        assist::core::helper::AdvancedTimer::TimerRecord & records = assist::core::helper::AdvancedTimer::getRecords(m_selected_id);

        ImGui::SameLine();
        bool b = d_update.getValue();
        if(b!=records.isActivated()) {if(b) records.activate();else records.desactivate();}
        if (ImGui::Checkbox("Update",&b)) {
            d_update.setValue(b);
            if (b) {
                records.activate();
                m_dataToExport.clear();
                m_timeStepsToExport.clear();
            } else records.desactivate();
        }

        bool captured = false;
        auto t = core::helper::AdvancedTimer::getTime();
        if (b && std::chrono::duration_cast<std::chrono::milliseconds>(t - m_last_draw).count() > d_ellapsed.getValue()) {
            records.swap();
            records.compress();
            m_last_draw = t;
            captured = true;
        }

        // if (!b) {
        //     if (m_exportData && m_dataToExport.size()>0) {
        //         exportStats();
        //         m_dataToExport.clear();
        //         m_exportData = false;
        //     }
        // }

        ImGui::SameLine();
        if(ImGui::Checkbox("Show Previous",&m_show_prev)) d_show_previous.setValue(m_show_prev);

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextUnformatted("Views:");
        ImGui::SameLine();
        if (ImGui::Button("Timeline"))
            m_show_timeline_window = true;
        ImGui::SameLine();
        if (ImGui::Button("Timing"))
            m_show_timing_window = true;
        ImGui::SameLine();
        if (ImGui::Button("History"))
            m_show_history_window = true;
        ImGui::SameLine();
        if (ImGui::Button("Filter"))
            m_draw_filter = !m_draw_filter;

        double freq = d_ellapsed.getValue();
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::PushItemWidth(90);
        if (ImGui::InputDouble("Period (ms)",&freq))
            d_ellapsed.setValue(freq);
        ImGui::PopItemWidth();

        if (freq == 0) return;

        // ImGui::SameLine();
        // ImGui::Checkbox("Export data",&m_exportData);
        // m_exportData = false;

        unsigned id = (m_show_prev || !b || captured) ? records.getNotIdWork() : records.getIdWork();

        const std::vector<core::helper::AdvancedTimer::Record> & show_records = records.getRecords(id);
        const core::helper::AdvancedTimer::Time_t & start = records.getStartPeriod(id);

        if (m_show_prev) {
            long ell = d_ellapsed.getValue();
            m_end_prof = records.getStartPeriod(id) + std::chrono::milliseconds(ell);
        } else {
            if (b) m_end_prof = assist::core::helper::AdvancedTimer::getTime();
        }

        //        const core::helper::AdvancedTimer::TimeStat * stat;
        //        if (m_show_prev) stat = &assist::core::helper::AdvancedTimer::getLast();
        //        else stat = &assist::core::helper::AdvancedTimer::getStat();


        //        std::cout << "======================================================" << std::endl;
        //        for (unsigned i=0;i<show_records.size();i++) {
        //            long time = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::time_point_cast<std::chrono::milliseconds>(show_records[i].start).time_since_epoch()).count();
        //            if (show_records[i].type == core::helper::AdvancedTimer::BEGIN) {
        //                std::cout << ">(" << time << ")" << show_records[i].label << std::endl;
        //            } else if (show_records[i].type == core::helper::AdvancedTimer::END)  {
        //                std::cout << "<(" <<  time << ")" << show_records[i].label << std::endl;
        //            }
        //        }

        if (m_draw_filter) {
            if (!ImGui::Begin("Filter", &m_draw_filter)) {
                ImGui::End();
                return;
            }

            ImGui::BeginTable(" ",2,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
            ImGui::TableHeadersRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::Text("Timer");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("Filter");

            ImGui::TableNextColumn();

            ImGui::TableSetColumnIndex(0);
            draw_filter(show_records);

            ImGui::TableSetColumnIndex(1);
            std::set<std::string> toerase;


            for (auto it = d_filer.getValue().cbegin();it != d_filer.getValue().cend();it++) {
                if (ImGui::Button((*it).c_str())) {
                    toerase.insert(*it);
                }
            }

            for (auto it = toerase.cbegin();it != toerase.cend();it++) {
                d_filer.beginEdit().erase(*it);
                d_filer.endEdit();
            }

            ImGui::EndTable();

            ImGui::End();
        }



        double ell_total = std::chrono::duration_cast<std::chrono::microseconds>(m_end_prof - start).count();
        ell_total *= 1.0 / 1000.0;
        //        stat.m_ell_total = duration;
        //        if (! records.empty()) {
        //            stat.m_ell_total = std::chrono::duration_cast<std::chrono::microseconds>(records[records.size()-1].start_time - start).count()/ 1000.0;
        //        }

        double ell_in_ms = 0.0;
        for (unsigned i=0;i<show_records.size();i++) {
            if (show_records[i].type != core::helper::AdvancedTimer::TIMER) continue;
            if (show_records[i].level != 0) continue;
            if (! show_records[i].valid) continue;
            ell_in_ms += std::chrono::duration_cast<std::chrono::microseconds>(show_records[i].end_time - show_records[i].start_time).count();
        }
        ell_in_ms *= 1.0 / 1000.0;

        TimeStat m_stat;
        build_time_stat(show_records,ell_total, m_stat);

        const int detected_max_level = std::max(0, getMaxLevel(&m_stat));
        if (m_graph_level > detected_max_level)
            m_graph_level = detected_max_level;
        if (m_graph_level < 0)
            m_graph_level = 0;


        const std::uint64_t history_signature = computeRecordsSignature(show_records);
        if (!m_have_history_signature || history_signature != m_last_history_signature) {
            capturePlotHistory(m_stat, ell_total);
            m_last_history_signature = history_signature;
            m_have_history_signature = true;
        }

        char exportPath[512];
        std::snprintf(exportPath,sizeof(exportPath),"%s",d_export_file.getValue().c_str());
        ImGui::PushItemWidth(300);
        if(ImGui::InputText("Export file",exportPath,sizeof(exportPath))) d_export_file.setValue(exportPath);
        ImGui::PopItemWidth();ImGui::SameLine();
        if(ImGui::Button("Export Markdown")) exportMarkdown(m_stat,ell_total,ell_in_ms);
        if(!m_export_status.empty()) {ImGui::SameLine();ImGui::TextUnformatted(m_export_status.c_str());}

        ImGui::PushItemWidth(80);
        if (ImGui::InputInt("min Level",&m_min_level)) {
            if (m_min_level<0) m_min_level=0;
            d_min_level.setValue(m_min_level);
        }
        ImGui::PopItemWidth();
        ImGui::SameLine();
        ImGui::PushItemWidth(80);
        if(ImGui::InputInt("max Level",&m_max_level)) {
            if (m_max_level<=m_min_level) m_max_level=m_min_level+1;
            d_max_level.setValue(m_max_level);
        }
        ImGui::PopItemWidth();


        draw_table(ell_total,ell_in_ms,m_stat);

        drawGraphWindows(show_records, start, m_end_prof, m_stat);


        //        ImGui::Separator();

        //        const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val;
        //        if (m_show_prev) val = &assist::core::helper::AdvancedTimer::getLastValStat();
        //        else val = &assist::core::helper::AdvancedTimer::getValStat();

        //        draw_table_Val(val);

    }

    void print_plot(const core::helper::AdvancedTimer::Record & record,
                    const core::helper::AdvancedTimer::Time_t & start_period,
                    const std::string & plot_id) {
        float level = record.level;
        float level_up[2] = { level+1, level+1};
        float level_down[2] = { level, level};
        float data[2];
        double start = std::chrono::duration_cast<std::chrono::microseconds>(record.start_time - start_period).count();
        double end = std::chrono::duration_cast<std::chrono::microseconds>(record.end_time - start_period).count();
        data[0] = start / 1000.0;
        data[1] = end / 1000.0;

        ImPlot::PlotShaded(plot_id.c_str(),data,level_down,level_up,2);
    }

    //    void inline print_plot(const std::vector<core::helper::AdvancedTimer::Record> & records,unsigned i, const core::helper::AdvancedTimer::Time_t & start ) {
    //        std::string label(records[i].label);
    ////        std::cout << label << std::endl;
    ////        if (label == "Timer Clear")
    ////        std::cout << std::chrono::duration_cast<std::chrono::microseconds>(records[i].start - start).count() / 1000 << std::endl;
    //        for (unsigned j=i+1;j<records.size();j++) {
    //            if (records[j].type==core::helper::AdvancedTimer::END &&
    //                std::string(records[j].label) == label) {
    //                print_plot(records[i],records[j],start);
    //                return;
    //            }
    //        }
    ////        std::cerr << "No end step found for " << records[i].label << std::endl;
    //    }


    void inline draw_filter(const std::vector<core::helper::AdvancedTimer::Record> & stat) {

        for (unsigned i=0;i<stat.size();i++) {
            std::string label(stat[i].label);
            if (! label.empty()) m_keys_filter.insert(label);
        }

        for (auto it=m_keys_filter.cbegin();it!=m_keys_filter.cend();it++) {
            auto it_filter = d_filer.getValue().find(*it);
            if (it_filter==d_filer.getValue().cend()) {
                if (ImGui::Button((*it).c_str())) {
                    d_filer.beginEdit().insert(*it);
                    d_filer.endEdit();
                }
            }
        }
    }

    void inline draw_timeline(const std::vector<core::helper::AdvancedTimer::Record> & records,
                              const core::helper::AdvancedTimer::Time_t & start,
                              const core::helper::AdvancedTimer::Time_t & end) {
        double freq = d_ellapsed.getValue();

        ImVec2 avail = ImGui::GetContentRegionAvail();
        if (ImPlot::BeginPlot(
                "Timeline",
                ImVec2(std::max(420.0f, avail.x), std::max(300.0f, avail.y)),
                ImPlotFlags_NoInputs)) {
            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;
            float y[2] = { 0.0f, 0.0f };

            if (m_autofit)
                xflags |= ImPlotAxisFlags_AutoFit;

            ImPlot::SetupAxes("X","Y",xflags,
                              ImPlotAxisFlags_AutoFit |
                                  ImPlotAxisFlags_NoTickMarks |
                                  ImPlotAxisFlags_NoGridLines |
                                  ImPlotAxisFlags_NoLabel |
                                  ImPlotAxisFlags_NoTickLabels);
            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);

            if (m_autofit) {
                float autofit[2] = { 0.0f, (float) freq };
                ImPlot::PlotLine("##autofit",autofit,y,2);
            }

            if (m_timeline) {
                double ell = (m_show_prev) ?
                                 std::chrono::duration_cast<std::chrono::microseconds>(end - start).count() :
                                 std::chrono::duration_cast<std::chrono::microseconds>(core::helper::AdvancedTimer::getTime() - start).count();

                ell *= 1.0 / 1000.0;
                float timeline[2] = { 0.0f, (float) ell };
                ImPlot::PlotLine("Current time",timeline,y,2);
            }

            std::vector<std::string> paths_by_level;

            for (unsigned i=0;i<records.size();i++) {
                if (records[i].type != core::helper::AdvancedTimer::TIMER) continue;
                if (!records[i].valid) continue;

                auto it_filter = d_filer.getValue().find(records[i].label);
                if (it_filter!=d_filer.getValue().cend()) continue;

                const int level = std::max(0, (int)records[i].level);
                if ((int)paths_by_level.size() <= level)
                    paths_by_level.resize(level + 1);

                std::string path;
                if (level == 0) {
                    path = std::string("Main/") + records[i].label;
                } else {
                    const std::string & parent_path = paths_by_level[level - 1];
                    path = parent_path.empty()
                               ? std::string("Main/") + records[i].label
                               : parent_path + "/" + records[i].label;
                }

                paths_by_level[level] = path;
                for (std::size_t j=(std::size_t)level+1;j<paths_by_level.size();++j)
                    paths_by_level[j].clear();

                if (!isPathSelected(path))
                    continue;

                const std::string plot_id = std::string(records[i].label) + "###" + path;
                print_plot(records[i],start,plot_id);
            }

            ImPlot::EndPlot();
        }
    }

    bool isBranchExpanded(const TimeStat * stat) const {
        if (!stat)
            return true;

        auto it = m_branch_expanded.find(stat->path);
        if (it == m_branch_expanded.end())
            return true;

        return it->second;
    }

    void setBranchExpanded(const TimeStat * stat, bool expanded) {
        if (!stat)
            return;
        m_branch_expanded[stat->path] = expanded;
    }

    void drawHierarchyGuides(int level, float start_x, float step) const {
        if (level <= 0)
            return;

        ImDrawList * draw_list = ImGui::GetWindowDrawList();
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const ImU32 col = ImGui::GetColorU32(ImGuiCol_Border, 0.55f);

        for (int i = 0; i < level; ++i) {
            const float x = start_x + step * (float)i + step * 0.5f;
            draw_list->AddLine(
                ImVec2(x, min.y - 2.0f),
                ImVec2(x, max.y + 2.0f),
                col,
                1.0f);
        }
    }

    void printTableLineStat(const TimeStat * stat, double total) {
        auto it_filter = d_filer.getValue().find(stat->label);
        if (it_filter != d_filer.getValue().cend())
            return;

        const bool row_visible =
            (int)stat->level >= m_min_level &&
            (int)stat->level <= m_max_level;

        if (row_visible) {
            const unsigned nbcall = stat->nb_call;
            const double ell_in_ms = stat->m_ell_total;
            const double ell = nbcall ? ell_in_ms / (double)nbcall : 0.0;
            const double max = stat->m_max;

            ImGui::TableNextRow();

            // Full-row selectable first: keeps the hover/selected feedback that the
            // original GUI had, without changing graph visibility.
            ImGui::TableSetColumnIndex(0);

            const bool row_selected = (m_selected_row_path == stat->path);
            const std::string row_id = "##row_" + stat->path;

            ImGuiSelectableFlags row_flags =
                ImGuiSelectableFlags_SpanAllColumns |
                ImGuiSelectableFlags_AllowOverlap;

            // The full-row Selectable is used as an interaction/background layer.
            // It normally advances the cursor to the next line, so remember the
            // row position and restore it immediately afterwards. This keeps the
            // disclosure triangle and checkbox on the SAME physical table row.
            const ImVec2 row_cursor = ImGui::GetCursorPos();

            if (ImGui::Selectable(
                    row_id.c_str(),
                    row_selected,
                    row_flags,
                    ImVec2(0.0f, ImGui::GetFrameHeight()))) {
                m_selected_row_path = stat->path;
                d_selected_timer.setValue(stat->label);
            }

            const bool row_hovered = ImGui::IsItemHovered();

            if (row_selected) {
                ImGui::TableSetBgColor(
                    ImGuiTableBgTarget_RowBg0,
                    ImGui::GetColorU32(ImGuiCol_HeaderActive, 0.45f));
            }
            else if (row_hovered) {
                ImGui::TableSetBgColor(
                    ImGuiTableBgTarget_RowBg0,
                    ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f));
            }

            // Restore the cursor after the Selectable overlay so all real widgets
            // are drawn on the same row, not one line below it.
            ImGui::SetCursorPos(row_cursor);

            // Column 0: hierarchy triangle + graph checkbox, both indented.
            ImGui::TableSetColumnIndex(0);
            const float indent_step = 14.0f;
            const float base_x = ImGui::GetCursorScreenPos().x;
            const float indent = std::max(0, stat->level) * indent_step;

            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);

            const bool has_children = !stat->m_childs.empty();
            bool expanded = isBranchExpanded(stat);

            ImGui::PushID(stat->path.c_str());
            if (has_children) {
                ImGuiDir dir = expanded ? ImGuiDir_Down : ImGuiDir_Right;
                if (ImGui::ArrowButton("##branch", dir)) {
                    expanded = !expanded;
                    setBranchExpanded(stat, expanded);
                }
            }
            else {
                // Reserve exactly the same horizontal space as the disclosure arrow.
                ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
            }

            drawHierarchyGuides(
                std::max(0, stat->level),
                base_x,
                indent_step);

            ImGui::SameLine(0.0f, 3.0f);

            bool any_selected = false;
            bool any_unselected = false;
            getSubtreeSelectionState(stat, any_selected, any_unselected);

            bool selected = isStatSelected(stat);
            const bool mixed = any_selected && any_unselected;

            if (mixed)
                ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);

            if (ImGui::Checkbox("##show", &selected))
                setSubtreeSelection(stat, selected);

            if (mixed)
                ImGui::PopItemFlag();

            ImGui::PopID();

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", stat->level);

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%u", nbcall);

            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%0.2f", ell_in_ms);

            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%0.2f", ell);

            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%0.2f", max);

            ImGui::TableSetColumnIndex(6);
            const double parent_total =
                (stat->parent && stat->parent->m_ell_total > 0.0)
                    ? stat->parent->m_ell_total
                    : total;
            ImGui::Text("%0.2f",
                        parent_total > 0.0 ? (ell_in_ms / parent_total) * 100.0 : 0.0);

            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%0.2f",
                        total > 0.0 ? (ell_in_ms / total) * 100.0 : 0.0);

            ImGui::TableSetColumnIndex(8);
            ImGui::TextUnformatted(stat->label.c_str());
        }

        // Collapsing a branch only affects the table. The graph checkbox remains
        // the sole source of truth for Timeline / Timing / History visibility.
        if (isBranchExpanded(stat)) {
            for (auto & child : stat->m_childs)
                printTableLineStat(child.get(), total);
        }
    }

    inline TimeStat * getChild(const std::string & label,TimeStat * stat) {
        for (auto it=stat->m_childs.cbegin();it!=stat->m_childs.cend();it++) {
            if ((*it)->label == label) {
                return (*it).get();
            }
        }

        TimeStat::SPtr child = TimeStat::SPtr(new TimeStat());
        child->m_ell_total = 0;
        child->m_max = std::numeric_limits<double>::lowest();
        child->m_min = std::numeric_limits<double>::max();
        child->nb_call = 0;
        child->level = stat->level+1;
        child->label = label;
        child->path = stat->path.empty() ? label : stat->path + "/" + label;
        child->parent = stat;
        stat->m_childs.push_back(child);

        //        std::cout << "CHILD : " << child->label << " : " << child->level << " : " << stat->label << std::endl;
        return child.get();
    }

    inline TimeStat * addChildLevel(const core::helper::AdvancedTimer::Record & record,TimeStat * parent) {

        double duration = std::chrono::duration_cast<std::chrono::microseconds>(record.end_time - record.start_time).count() / 1000.0;

        TimeStat * child = getChild(record.label,parent);

        child->m_ell_total += duration;
        child->m_duration.push_back(duration);
        child->nb_call++;

        if (duration>child->m_max) child->m_max = duration;
        if (duration<child->m_min) child->m_min = duration;

        return child;
    }

    inline void build_time_stat(const std::vector<core::helper::AdvancedTimer::Record> & records,double total, TimeStat & fullstat) {
        TimeStat * stat = &fullstat;
        stat->label = "Main";
        stat->path = "Main";
        stat->parent = NULL;
        stat->nb_call = 1;
        stat->level = -1;
        stat->m_ell_total = total;


        for (unsigned i=0;i<records.size();i++) {
            auto it_filter = d_filer.getValue().find(records[i].label);
            if (it_filter!=d_filer.getValue().cend())  continue;
            if (records[i].type != core::helper::AdvancedTimer::TIMER) continue;
            if (! records[i].valid) continue;
            //            if ((int) records[i].level<m_min_level) continue;

            //            std::cout << "RECORD " << i << " | " << records[i].label << " : " << records[i].level << " | " << stat->level << std::endl;

            while ((int) records[i].level < stat->level+1 &&
                   stat->parent != NULL)  stat = stat->parent;

            stat = addChildLevel(records[i],stat);
        }
    }

    void inline draw_table(double ell_total, double ell_in_ms,const TimeStat & stat) {
        ImGui::BeginTable("ProfilerTable",9,
                          ImGuiTableFlags_BordersInnerV |
                              ImGuiTableFlags_BordersOuterV |
                              ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_Resizable);
        ImGui::TableHeadersRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::Text("Show");
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("Level");
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("Nb call");
        ImGui::TableSetColumnIndex(3);
        ImGui::Text("Time (total ms)");
        ImGui::TableSetColumnIndex(4);
        ImGui::Text("Time (/call)");
        ImGui::TableSetColumnIndex(5);
        ImGui::Text("Max (ms)");
        ImGui::TableSetColumnIndex(6);
        ImGui::Text("Percent (parent)");
        ImGui::TableSetColumnIndex(7);
        ImGui::Text("Percent (total)");
        ImGui::TableSetColumnIndex(8);
        ImGui::Text("Name");




        //        std::cout << stat->ellTotal()  << std::endl;
        //		double elapsed = 0;
        std::string maxDepth("");

        // if (m_exportData) {
        //     auto itSteps=m_timeStepsToExport.begin();
        //     for (auto iter=m_dataToExport.begin() ; iter!=m_dataToExport.end() && itSteps!=m_timeStepsToExport.end(); iter++, itSteps++) {
        //         (*iter).second.push_back(0.0);
        //         (*itSteps).second.push_back(0);
        //     }
        // }

        printTableLineStat(&stat, ell_total);

        ImGui::TableSetColumnWidth(0,140.0f);
        ImGui::TableSetColumnWidth(1,ImGui::CalcTextSize("Level").x + 8.0f);
        ImGui::TableSetColumnWidth(2,ImGui::CalcTextSize("Nb call").x + 8.0f);
        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("Time (total ms)").x + 8.0f);
        ImGui::TableSetColumnWidth(4,ImGui::CalcTextSize("Time (/call)").x + 8.0f);
        ImGui::TableSetColumnWidth(5,ImGui::CalcTextSize("Max (ms)").x + 8.0f);
        ImGui::TableSetColumnWidth(6,ImGui::CalcTextSize("Percent (parent)").x + 8.0f);
        ImGui::TableSetColumnWidth(7,ImGui::CalcTextSize("Percent (total)").x + 8.0f);


        ImGui::EndTable();
        ImGui::Separator();

        ImGui::BeginTable("TOTALS",4,ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp);
        ImGui::TableHeadersRow();



        ImGui::TableSetColumnIndex(0);
        ImGui::Text("TOTAL TIME : %.2f",ell_total);
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("IDLE TIME : %.2f",ell_total - ell_in_ms);
        ImGui::TableSetColumnIndex(2);

        ImGui::Text("PERCENT IDLE : %.2f",(1.0 - (ell_in_ms/ell_total))*100);

        ImGui::TableSetColumnIndex(3);
        ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("Gui FPS %f ",io.Framerate);
        ImGui::EndTable();
    }

    // void exportStats() {
    //     std::cout << "inside exportStats" << std::endl;
    //     namespace fs = std::filesystem;


    //     std::string idstr;
    //     auto & recordsMap = assist::core::helper::AdvancedTimer::getRecordsMap();

    //     for (auto it=recordsMap.cbegin();it!=recordsMap.cend();it++) {
    //         if (it->first == m_selected_id) {
    //             idstr = it->second.getName();
    //         }
    //     }

    //     std::string filenamePy = "./Exported_Stats_" + std::string(m_exportFileOption) + "_" + idstr + ".py";
    //     std::ofstream myfile;
    //     myfile.open(filenamePy);
    //     myfile << "labels_" << std::string(m_exportFileOption) << " = [" << std::endl;

    //     // First writing a list of labels
    //     for (auto it=m_dataToExport.cbegin(); it!=m_dataToExport.cend(); ) {
    //         myfile <<  "'" << (*it).first.c_str() <<  "'";
    //         it++;
    //         if (it!=m_dataToExport.cend()) myfile << " , ";
    //     }
    //     myfile << "]" << std::endl;
    //     myfile << std::endl;

    //     // Then writing a list of lists of data, related to the labels
    //     myfile << "data_" << std::string(m_exportFileOption) << " = [" << std::endl;
    //     for (auto it=m_dataToExport.cbegin(); it!=m_dataToExport.cend(); ) {
    //         myfile << "[";
    //         for (unsigned i=0; i<(*it).second.size()-1; i++) {
    //             myfile << (*it).second[i] << " , ";
    //         }
    //         myfile << (*it).second[(*it).second.size()-1] << "]";

    //         it++;
    //         if (it!=m_dataToExport.cend()) myfile << " , ";
    //     }
    //     myfile << "]" << std::endl;
    //     myfile << std::endl;


    //     // Then writing the recorded "time steps" at which computations were performed
    //     myfile << "steps_" << std::string(m_exportFileOption) << " = [" << std::endl;
    //     for (auto it=m_timeStepsToExport.cbegin(); it!=m_timeStepsToExport.cend(); ) {
    //         myfile << "[";
    //         for (unsigned i=0; i<(*it).second.size()-1; i++) {
    //             myfile << (*it).second[i] << " , ";
    //         }
    //         myfile << (*it).second[(*it).second.size()-1] << "]";

    //         it++;
    //         if (it!=m_timeStepsToExport.cend()) myfile << " , ";
    //     }
    //     myfile << "]" << std::endl;



    //     myfile.close();

    //     std::cout << "data exported" << std::endl;
    // }


private:
    struct PlotHistorySample {
        unsigned index = 0;
        double total = 0.0;
        std::map<std::string,double> timers;
        std::map<std::string,int> levels;
        std::map<std::string,std::string> labels;
    };

    bool isPathSelected(const std::string & path) const {
        if (path.empty())
            return true;

        std::string current = path;
        while (!current.empty()) {
            auto it = m_selection_overrides.find(current);
            if (it != m_selection_overrides.end())
                return it->second;

            const std::size_t slash = current.rfind('/');
            if (slash == std::string::npos)
                break;
            current.resize(slash);
        }
        return true;
    }

    bool isStatSelected(const TimeStat * stat) const {
        return stat && isPathSelected(stat->path);
    }

    void eraseDescendantSelectionOverrides(const std::string & path) {
        const std::string prefix = path + "/";
        for (auto it = m_selection_overrides.begin(); it != m_selection_overrides.end(); ) {
            if (it->first.compare(0, prefix.size(), prefix) == 0)
                it = m_selection_overrides.erase(it);
            else
                ++it;
        }
    }

    void setSubtreeSelection(const TimeStat * stat, bool selected) {
        if (!stat)
            return;
        eraseDescendantSelectionOverrides(stat->path);
        m_selection_overrides[stat->path] = selected;
    }

    void getSubtreeSelectionState(const TimeStat * stat,
                                  bool & any_selected,
                                  bool & any_unselected) const {
        if (!stat)
            return;
        if (isStatSelected(stat))
            any_selected = true;
        else
            any_unselected = true;
        for (const auto & child : stat->m_childs)
            getSubtreeSelectionState(child.get(), any_selected, any_unselected);
    }

    int getMaxLevel(const TimeStat * stat) const {
        if (!stat)
            return -1;
        int result = stat->level;
        for (const auto & child : stat->m_childs)
            result = std::max(result, getMaxLevel(child.get()));
        return result;
    }

    void collectPlotHistoryValues(const TimeStat * stat, PlotHistorySample & sample) const {
        if (!stat)
            return;
        if (stat->level >= 0) {
            sample.timers[stat->path] = stat->m_ell_total;
            sample.levels[stat->path] = stat->level;
            sample.labels[stat->path] = stat->label;
        }
        for (const auto & child : stat->m_childs)
            collectPlotHistoryValues(child.get(), sample);
    }

    void capturePlotHistory(const TimeStat & stat, double total) {
        PlotHistorySample sample;
        sample.index = m_plot_history_index++;
        sample.total = total;
        collectPlotHistoryValues(&stat, sample);
        m_plot_history.push_back(std::move(sample));

        const unsigned capacity = std::max(1u, d_history_capacity.getValue());
        while (m_plot_history.size() > capacity)
            m_plot_history.pop_front();
    }

    std::uint64_t computeRecordsSignature(
        const std::vector<core::helper::AdvancedTimer::Record> & records) const {
        std::uint64_t h = 1469598103934665603ull;
        auto mix = [&h](std::uint64_t v) {
            h ^= v;
            h *= 1099511628211ull;
        };

        for (const auto & record : records) {
            if (record.type != core::helper::AdvancedTimer::TIMER || !record.valid)
                continue;

            const std::string label(record.label);
            for (unsigned char c : label)
                mix((std::uint64_t)c);

            mix((std::uint64_t)(record.level + 1));

            const auto begin_us =
                std::chrono::duration_cast<std::chrono::microseconds>(
                    record.start_time.time_since_epoch()).count();
            const auto end_us =
                std::chrono::duration_cast<std::chrono::microseconds>(
                    record.end_time.time_since_epoch()).count();

            mix((std::uint64_t)begin_us);
            mix((std::uint64_t)end_us);
        }

        return h;
    }

    void drawPlotHistory() {
        if (m_plot_history.empty()) {
            ImGui::TextUnformatted("No profiler history yet.");
            return;
        }

        ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 plot_size(
            std::max(420.0f, avail.x),
            std::max(300.0f, avail.y));

        if (!ImPlot::BeginPlot(
                "Timing history",
                plot_size)) {
            return;
        }

        ImPlotAxisFlags xflags = m_autofit ? ImPlotAxisFlags_AutoFit : ImPlotAxisFlags_None;
        ImPlotAxisFlags yflags = m_autofit ? ImPlotAxisFlags_AutoFit : ImPlotAxisFlags_None;
        ImPlot::SetupAxes("Sample", "Time (ms)", xflags, yflags);
        ImPlot::SetupLegend(
            getLegendLocation(m_history_legend_location),
            ImPlotLegendFlags_None);

        struct HistorySeries {
            std::string path;
            std::string label;
            double sort_cost = 0.0;
        };

        std::map<std::string,std::string> labels;
        std::map<std::string,double> latest_cost;

        // The legend is ordered by the most recent available cost.
        for (auto sample_it = m_plot_history.rbegin();
             sample_it != m_plot_history.rend();
             ++sample_it) {

            for (const auto & level_pair : sample_it->levels) {
                if (level_pair.second != m_graph_level)
                    continue;
                if (!isPathSelected(level_pair.first))
                    continue;

                auto value_it = sample_it->timers.find(level_pair.first);
                if (value_it == sample_it->timers.end())
                    continue;

                if (latest_cost.find(level_pair.first) == latest_cost.end())
                    latest_cost[level_pair.first] = value_it->second;

                auto label_it = sample_it->labels.find(level_pair.first);
                if (label_it != sample_it->labels.end())
                    labels[level_pair.first] = label_it->second;
            }
        }

        std::vector<HistorySeries> series;
        series.reserve(latest_cost.size());

        for (const auto & item : latest_cost) {
            HistorySeries s;
            s.path = item.first;
            s.label = labels.count(item.first) ? labels[item.first] : item.first;
            s.sort_cost = item.second;
            series.push_back(std::move(s));
        }

        std::sort(
            series.begin(), series.end(),
            [](const HistorySeries & a, const HistorySeries & b) {
                return a.sort_cost > b.sort_cost;
            });

        for (const HistorySeries & series_item : series) {
            std::vector<double> xs;
            std::vector<double> ys;
            xs.reserve(m_plot_history.size());
            ys.reserve(m_plot_history.size());

            for (const auto & sample : m_plot_history) {
                auto value_it = sample.timers.find(series_item.path);
                if (value_it == sample.timers.end())
                    continue;

                xs.push_back((double)sample.index);
                ys.push_back(value_it->second);
            }

            if (xs.empty())
                continue;

            const std::string plot_label =
                series_item.label + "###history_" + series_item.path;

            ImPlot::PlotLine(
                plot_label.c_str(),
                xs.data(),
                ys.data(),
                (int)xs.size());
        }

        ImPlot::EndPlot();
    }

    void drawGraphWindows(
        const std::vector<core::helper::AdvancedTimer::Record> & records,
        const core::helper::AdvancedTimer::Time_t & start,
        const core::helper::AdvancedTimer::Time_t & end,
        TimeStat & stat) {

        if (m_show_timeline_window) {
            if (ImGui::Begin("Profiler Timeline", &m_show_timeline_window)) {
                if(ImGui::Checkbox("AutoFit##Timeline", &m_autofit))
                    d_autofit.setValue(m_autofit);

                ImGui::SameLine();
                if(ImGui::Checkbox("Current time##Timeline", &m_timeline))
                    d_timeline.setValue(m_timeline);

                ImGui::Separator();
                draw_timeline(records, start, end);
            }
            ImGui::End();
        }

        if (m_show_timing_window) {
            if (ImGui::Begin("Profiler Timing", &m_show_timing_window)) {
                const int max_level = std::max(0, getMaxLevel(&stat));

                ImGui::PushItemWidth(80.0f);
                if (ImGui::InputInt("Level##Timing", &m_graph_level)) {
                    if (m_graph_level < 0) m_graph_level = 0;
                    if (m_graph_level > max_level) m_graph_level = max_level;
                }
                ImGui::PopItemWidth();

                ImGui::SameLine();
                ImGui::TextUnformatted("Legend");
                ImGui::SameLine();
                drawLegendLocationCombo("##TimingLegend", m_timing_legend_location);

                ImGui::Separator();
                draw_pie_chart(&stat, m_graph_level);
            }
            ImGui::End();
        }

        if (m_show_history_window) {
            if (ImGui::Begin("Profiler History", &m_show_history_window)) {
                const int max_level = std::max(0, getMaxLevel(&stat));

                ImGui::PushItemWidth(80.0f);
                if (ImGui::InputInt("Level##History", &m_graph_level)) {
                    if (m_graph_level < 0) m_graph_level = 0;
                    if (m_graph_level > max_level) m_graph_level = max_level;
                }
                ImGui::PopItemWidth();

                ImGui::SameLine();
                if(ImGui::Checkbox("AutoFit##History", &m_autofit))
                    d_autofit.setValue(m_autofit);

                ImGui::SameLine();
                ImGui::TextUnformatted("Legend");
                ImGui::SameLine();
                drawLegendLocationCombo("##HistoryLegend", m_history_legend_location);

                ImGui::SameLine();
                if (ImGui::Button("Clear history")) {
                    m_history.clear();
                    m_plot_history.clear();
                    m_history_index = 0;
                    m_plot_history_index = 0;
                    m_have_history_signature = false;
                }

                ImGui::Separator();
                drawPlotHistory();
            }
            ImGui::End();
        }
    }

    struct HistorySample {
        unsigned index;
        double total;
        std::map<std::string,double> timers;
    };

    void collectHistory(const TimeStat & stat,
                        std::map<std::string,double> & timers) const {
        if (stat.level >= 0)
            timers[stat.label] += stat.m_ell_total;

        for (const auto & child : stat.m_childs)
            collectHistory(*child, timers);
    }

    void captureHistory(const TimeStat & stat, double total) {
        HistorySample sample;
        sample.index = m_history_index++;
        sample.total = total;
        collectHistory(stat, sample.timers);
        m_history.push_back(std::move(sample));

        const unsigned capacity = std::max(1u, d_history_capacity.getValue());
        while (m_history.size() > capacity)
            m_history.pop_front();
    }

    void drawHistory() {
        const std::string & selected = d_selected_timer.getValue();
        if (selected.empty()) {
            ImGui::TextUnformatted("Select a timer row to display its history.");
            return;
        }

        std::vector<double> x;
        std::vector<double> y;
        x.reserve(m_history.size());
        y.reserve(m_history.size());

        for (const auto & sample : m_history) {
            auto found = sample.timers.find(selected);
            if (found == sample.timers.end())
                continue;

            x.push_back(sample.index);
            y.push_back(found->second);
        }

        const std::string title = "History: " + selected;
        if (ImPlot::BeginPlot(
                title.c_str(),
                ImVec2(-1, std::max(240.0f, ImGui::GetContentRegionAvail().y)))) {
            ImPlot::SetupAxes(
                "Capture",
                "Total time (ms)",
                ImPlotAxisFlags_AutoFit,
                ImPlotAxisFlags_AutoFit);

            if (!x.empty())
                ImPlot::PlotLine(selected.c_str(), x.data(), y.data(), int(x.size()));

            ImPlot::EndPlot();
        }
    }

    void exportMarkdown(const TimeStat & stat,
                        double total,
                        double measured) {
        std::ofstream output(d_export_file.getValue());
        if (!output) {
            m_export_status = "Export failed";
            return;
        }

        std::map<std::string,double> current;
        collectHistory(stat,current);

        output << "# ASSIST profiler statistics\n\n";
        output << "Total period: " << total << " ms  \n"
               << "Measured top-level work: " << measured << " ms  \n"
               << "Idle: " << (total - measured) << " ms\n\n";

        output << "## Current capture\n\n"
               << "| Timer | Total (ms) | Percent |\n"
               << "|---|---:|---:|\n";

        for (const auto & timer : current) {
            output << "| " << timer.first
                   << " | " << timer.second
                   << " | " << (total > 0.0 ? 100.0 * timer.second / total : 0.0)
                   << " |\n";
        }

        output << "\n## History\n\n"
               << "| Capture | Period (ms) | Timer | Time (ms) |\n"
               << "|---:|---:|---|---:|\n";

        for (const auto & sample : m_history) {
            for (const auto & timer : sample.timers) {
                output << "| " << sample.index
                       << " | " << sample.total
                       << " | " << timer.first
                       << " | " << timer.second
                       << " |\n";
            }
        }

        m_export_status = "Exported: " + d_export_file.getValue();
    }

    bool m_autofit;
    bool m_timeline;
    bool m_show_prev;
    bool m_draw_graph;
    bool m_draw_filter;
    bool m_show_timeline_window;
    bool m_show_timing_window;
    bool m_show_history_window;
    int m_graph_level;
    int m_timing_legend_location;
    int m_history_legend_location;
    // bool m_exportData;
    int m_min_level,m_max_level;
    // char * m_exportFileOption;
    std::chrono::high_resolution_clock::time_point m_last_draw;


    std::set<std::string> m_keys_filter;
    std::thread::id m_selected_id;
    assist::core::helper::AdvancedTimer::Time_t m_end_prof;
    std::map<std::string,std::vector<double>> m_dataToExport;
    std::map<std::string,std::vector<unsigned>> m_timeStepsToExport;
    std::deque<HistorySample> m_history;
    unsigned m_history_index=0;

    std::map<std::string,bool> m_selection_overrides;
    std::map<std::string,bool> m_branch_expanded;
    std::string m_selected_row_path;

    std::deque<PlotHistorySample> m_plot_history;
    unsigned m_plot_history_index=0;
    std::uint64_t m_last_history_signature;
    bool m_have_history_signature;

    std::string m_export_status;

};


}
