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
    , m_draw_filter(false) {
        m_min_level = 0;
        m_max_level = 5;
        m_selected_id = std::thread::id();
    }

    virtual ~ShowStats() {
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
            out.push_back(stat);
            return;
        }

        for (auto& child : stat->m_childs) {
            collect_level_stats(child.get(), target_level, out);
        }
    }

    void draw_pie_chart(TimeStat * root, int level) {
        std::vector<const char*> labels;
        std::vector<double> values;
        std::vector<TimeStat*> stats;

        labels.clear();
        values.clear();
        stats.clear();

        collect_level_stats(root, level, stats);

        for (auto* stat : stats) {

            if (stat->m_ell_total <= 0.0)
                continue;

            labels.push_back(stat->label.c_str());
            values.push_back(stat->m_ell_total);
        }

        if (labels.empty())
            return;

        if (ImPlot::BeginPlot(
                "Profiler Pie",
                ImVec2(300, 300),
                ImPlotFlags_Equal |
                // ImPlotFlags_NoMouseText |
                ImPlotAxisFlags_AutoFit)) {

            ImPlot::SetupLegend(ImPlotLocation_SouthWest | ImPlotLegendFlags_Horizontal);

            ImPlot::PlotPieChart(
                labels.data(),
                values.data(),
                (int)values.size(),
                0.5,
                0.5,
                0.45,
                "%.1f ms",
                90.0
            );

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
        if(ImGui::Checkbox("Show graph",&m_draw_graph)) d_draw_graph.setValue(m_draw_graph);

        ImGui::SameLine();
        if(ImGui::Checkbox("Show Previous",&m_show_prev)) d_show_previous.setValue(m_show_prev);

        double freq = d_ellapsed.getValue();
        ImGui::SameLine();

        ImGui::PushItemWidth(80);
        if (ImGui::InputDouble("Time integration (ms)",&freq))
            d_ellapsed.setValue(freq);
        ImGui::PopItemWidth();

        if (freq == 0) return;

        ImGui::SameLine();
        if (ImGui::Button("Filter")) {
            m_draw_filter=!m_draw_filter;
        }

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
        if(captured) captureHistory(m_stat,ell_total);

        if (m_draw_graph) {
            if(ImGui::Checkbox("AutoFit##X", &m_autofit)) d_autofit.setValue(m_autofit);ImGui::SameLine();
            if(ImGui::Checkbox("Timeline##X", &m_timeline)) d_timeline.setValue(m_timeline);

            draw_pie_chart(&m_stat,m_min_level);
            ImGui::SameLine();
            draw_timeline(show_records,start,m_end_prof);
            drawHistory();
            ImGui::Separator();
        }

        char exportPath[512];
        std::snprintf(exportPath,sizeof(exportPath),"%s",d_export_file.getValue().c_str());
        ImGui::PushItemWidth(300);
        if(ImGui::InputText("Export file",exportPath,sizeof(exportPath))) d_export_file.setValue(exportPath);
        ImGui::PopItemWidth();ImGui::SameLine();
        if(ImGui::Button("Export Markdown")) exportMarkdown(m_stat,ell_total,ell_in_ms);
        ImGui::SameLine();
        if(ImGui::Button("Clear history")) m_history.clear();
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


//        ImGui::Separator();

//        const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val;
//        if (m_show_prev) val = &assist::core::helper::AdvancedTimer::getLastValStat();
//        else val = &assist::core::helper::AdvancedTimer::getValStat();

//        draw_table_Val(val);

	}

    void print_plot(const core::helper::AdvancedTimer::Record & record, const core::helper::AdvancedTimer::Time_t & start_period) {
        float level = record.level;
        float level_up[2] = { level+1, level+1};
        float level_down[2] = { level, level};
        float data[2];
        double start = std::chrono::duration_cast<std::chrono::microseconds>(record.start_time - start_period).count();
        double end = std::chrono::duration_cast<std::chrono::microseconds>(record.end_time - start_period).count();
        data[0] = start / 1000.0;
        data[1] = end / 1000.0;

        ImPlot::PlotShaded(record.label,data,level_down,level_up,2);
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

    void inline draw_timeline(const std::vector<core::helper::AdvancedTimer::Record> & records,const core::helper::AdvancedTimer::Time_t & start,const core::helper::AdvancedTimer::Time_t & end) {
        //        ImGui::BulletText("The Y-axis has been configured to auto-fit to only the data visible in X-axis range.");
        //        ImGui::BulletText("Zoom and pan the X-axis. Disable Stems to see a difference in fit.");
        //        ImGui::BulletText("If ImPlotAxisFlags_RangeFit is disabled, the axis will fit ALL data.");
        //        static ImPlotAxisFlags xflags = ImPlotAxisFlags_None;
        //        static ImPlotAxisFlags yflags = ImPlotAxisFlags_AutoFit|ImPlotAxisFlags_RangeFit;
        //        ImGui::TextUnformatted("X: "); ImGui::SameLine();
        //        ImGui::CheckboxFlags("ImPlotAxisFlags_AutoFit##X", (unsigned int*)&xflags, ImPlotAxisFlags_AutoFit); ImGui::SameLine();
        //        ImGui::CheckboxFlags("ImPlotAxisFlags_RangeFit##X", (unsigned int*)&xflags, ImPlotAxisFlags_RangeFit);
        //        ImGui::TextUnformatted("Y: "); ImGui::SameLine();
        //        ImGui::CheckboxFlags("ImPlotAxisFlags_AutoFit##Y", (unsigned int*)&yflags, ImPlotAxisFlags_AutoFit); ImGui::SameLine();
        //        ImGui::CheckboxFlags("ImPlotAxisFlags_RangeFit##Y", (unsigned int*)&yflags, ImPlotAxisFlags_RangeFit);

        double freq = d_ellapsed.getValue();

        if (ImPlot::BeginPlot("Timeline",ImVec2(ImGui::GetContentRegionAvail().x, 300),ImPlotFlags_NoInputs)) {
            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;

            float y[2] = { 0.0f, 0.0f };

            if (m_autofit) {
                xflags |= ImPlotAxisFlags_AutoFit;
            }


            ImPlot::SetupAxes("X","Y",xflags,ImPlotAxisFlags_AutoFit|ImPlotAxisFlags_NoTickMarks|ImPlotAxisFlags_NoGridLines|ImPlotAxisFlags_NoLabel|ImPlotAxisFlags_NoTickLabels);
            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);

            

            if (m_autofit) {
                float autofit[2] = { 0.0f, (float) freq };
                

                ImPlot::PlotLine("",autofit,y,2);
            }

            
//            ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_NoButtons);

            if (m_timeline) {
                double ell = (m_show_prev) ?
                                std::chrono::duration_cast<std::chrono::microseconds>(end - start).count() :
                                std::chrono::duration_cast<std::chrono::microseconds>(core::helper::AdvancedTimer::getTime() - start).count();

                ell *= 1.0 / 1000.0;

                float timeline[2] = { 0.0f, (float) ell };
                ImPlot::PlotLine("Timeline",timeline,y,2);
            }

            for (unsigned i=0;i<records.size();i++) {
                auto it_filter = d_filer.getValue().find(records[i].label);
                if (it_filter!=d_filer.getValue().cend())  continue;
                if (records[i].type != core::helper::AdvancedTimer::TIMER) continue;
                if (! records[i].valid) continue;

                print_plot(records[i],start);
            }

            ImPlot::EndPlot();
        }
    }

    void printTableLineStat(const TimeStat * stat, double total) {
        auto it_filter = d_filer.getValue().find(stat->label);
        if (it_filter != d_filer.getValue().cend())
            return;

        if ((int)stat->level >= m_min_level &&
            (int)stat->level <= m_max_level) {

            unsigned nbcall = stat->nb_call;
            double ell_in_ms = stat->m_ell_total;
            double ell = ell_in_ms / (double)nbcall;
            double max = stat->m_max;

            std::stringstream buffer;
            for (int i = 0; i < stat->level; i++)
                buffer << "|";

            buffer << stat->level;

            // Nouvelle ligne
            ImGui::TableNextRow();

            // IMPORTANT :
            // crée une zone hoverable sur toute la ligne
            ImGui::TableSetColumnIndex(0);

            ImGuiSelectableFlags flags =
                ImGuiSelectableFlags_SpanAllColumns |
                ImGuiSelectableFlags_AllowOverlap;

            bool selected = d_selected_timer.getValue()==stat->label;

            ImGui::Selectable(
                ("##row_" + stat->label + std::to_string(stat->level)).c_str(),
                &selected,
                flags,
                ImVec2(0, 0)
            );
            if(ImGui::IsItemClicked()) {
                d_selected_timer.setValue(stat->label);
                selected=true;
            }

            bool hovered = ImGui::IsItemHovered();

            // Couleur hover
            if (hovered) {
                ImGui::TableSetBgColor(
                    ImGuiTableBgTarget_RowBg0,
                    IM_COL32(80, 120, 255, 60)
                );
            }

            ImGui::SameLine();
            // ---- Colonnes ----

            // ImGui::TableSetColumnIndex(0);
            ImGui::Text("%s", buffer.str().c_str());

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d", nbcall);

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%0.2f", ell_in_ms);

            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%0.2f", ell);

            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%0.2f", max);

            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%0.2f",
                (ell_in_ms / stat->parent->m_ell_total) * 100.0);

            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%0.2f",
                (ell_in_ms / total) * 100.0);

            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%s", stat->label.c_str());

            // // Export
            // if (m_exportData) {
            //     if (m_dataToExport[stat->label].size() == 0) {
            //         m_dataToExport[stat->label]
            //             .push_back(stat->m_duration.back());

            //         m_timeStepsToExport[stat->label]
            //             .push_back(stat->nb_call);
            //     }
            //     else {
            //         m_dataToExport[stat->label].back()
            //             += stat->m_duration.back();

            //         if (m_timeStepsToExport[stat->label].back() == 0) {
            //             m_timeStepsToExport[stat->label].back()
            //                 = stat->nb_call;
            //         }
            //     }
            // }
        }

        for (auto &child : stat->m_childs) {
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
        ImGui::BeginTable(" ",8,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
        ImGui::TableHeadersRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::Text("Level");
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("Nb call");
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("Time (total ms)");
        ImGui::TableSetColumnIndex(3);
        ImGui::Text("Time (/call)");
        ImGui::TableSetColumnIndex(4);
        ImGui::Text("Max (ms)");
        ImGui::TableSetColumnIndex(5);
        ImGui::Text("Percent (parent)");
        ImGui::TableSetColumnIndex(6);
        ImGui::Text("Percent (total)");
        ImGui::TableSetColumnIndex(7);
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

        ImGui::TableSetColumnWidth(0,std::max(ImGui::CalcTextSize(maxDepth.c_str()).x,ImGui::CalcTextSize("Level").x));
        ImGui::TableSetColumnWidth(1,ImGui::CalcTextSize("Nb call").x);
        ImGui::TableSetColumnWidth(2,ImGui::CalcTextSize("Time (total ms)").x);
//        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("Chain time (ms)").x);
        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("Time (/call)").x);
        ImGui::TableSetColumnWidth(4,ImGui::CalcTextSize("Max (ms)").x);
        ImGui::TableSetColumnWidth(5,ImGui::CalcTextSize("Percent (parent)").x);
        ImGui::TableSetColumnWidth(6,ImGui::CalcTextSize("Percent (total)").x);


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
    struct HistorySample {
        unsigned index;
        double total;
        std::map<std::string,double> timers;
    };

    void captureHistory(const TimeStat & stat,double total);
    void collectHistory(const TimeStat & stat,std::map<std::string,double> & timers) const;
    void drawHistory();
    void exportMarkdown(const TimeStat & stat,double total,double measured);

    bool m_autofit;
    bool m_timeline;
    bool m_show_prev;
    bool m_draw_graph;
    bool m_draw_filter;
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
    std::string m_export_status;

};

}
