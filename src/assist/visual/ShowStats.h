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

namespace assist::visual {

struct TimeStat {
    typedef std::shared_ptr<TimeStat> SPtr;

    std::map<std::string,TimeStat::SPtr > m_map;

    double m_ell_total;
    float m_max;
    float m_min;
    unsigned nb_call;
    TimeStat * parent;
    unsigned last_begin;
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

    ShowStats()
    : d_filer(initParams(&d_filer,"filer","List of filter"))
    , d_ellapsed(initParams(&d_ellapsed, (double) 1000, "ellapsed","List of filter"))
    , m_autofit(true)
    , m_timeline(true)
    , m_show_prev(false)
    , m_draw_graph(true)
    , m_draw_filter(false) {
        m_min = 0;
        m_max = 5;
        d_ellapsed.addCallback([this](){ startRecordingTimer(); });
        m_selected_id = std::this_thread::get_id();
    }

    virtual ~ShowStats() {
        assist::core::helper::Scheduler::removeScheduler(this);
    }

    void startRecordingTimer() {
        if (! assist::core::helper::AdvancedTimer::isActivated()) return;

        if (assist::core::helper::Scheduler::hasSchedulingData(this)) {
            assist::core::helper::Scheduler::SchedulingData * scheduling = assist::core::helper::Scheduler::getSchedulingData(this);
            scheduling->m_desiredEllapsedTime = d_ellapsed.getValue();
        } else {
            assist::core::helper::Scheduler::addScheduler(this,"Timer Clear", [this](){
                if (! assist::core::helper::AdvancedTimer::isActivated()) return;
                assist::core::helper::AdvancedTimer::getRecords(getThreadId()).swap();
//                assist::core::helper::AdvancedTimer::stepBegin("Timer Clear");
            },d_ellapsed.getValue());
        }
    }

    std::thread::id getThreadId() {
        return m_selected_id;
    }

    void draw() override {
        ImGui::Text("Scheduler FPS = %d",core::helper::Scheduler::getFPS());
//        ImGui::SameLine();
//        ImGui::Text("  |  Completed timelines = %d",core::helper::AdvancedTimer::getCounter());


        auto & recordsMap = assist::core::helper::AdvancedTimer::getRecordsMap();

        unsigned item_current_idx = 0;
        std::vector<std::string> m_record_thread_id;
        for (auto it=recordsMap.cbegin();it!=recordsMap.cend();it++) {
            if (it->first == m_selected_id)
                item_current_idx = m_record_thread_id.size();

            std::thread::id id = it->first;
            std::stringstream ss;
            ss << id;
            m_record_thread_id.push_back(ss.str());
        }

        ImGui::PushItemWidth(ImGui::CalcTextSize("ThreadId").x * 1.5);
        bool hasSelected = visual::comboSelection(m_record_thread_id,item_current_idx,std::string("Thread Id"));
        if(hasSelected) {
            auto it = recordsMap.cbegin();
            for (unsigned i=0;i<item_current_idx;i++) it++;
            m_selected_id = it->first;
        }
        ImGui::PopItemWidth();

        auto & record = assist::core::helper::AdvancedTimer::getRecords(getThreadId());

        ImGui::SameLine();

        bool b = assist::core::helper::AdvancedTimer::isActivated();
        if (ImGui::Checkbox("Activate",&b)) {
            assist::core::helper::AdvancedTimer::setActivated(b);

            if (b) {
                record.clear();
                startRecordingTimer();
            }
//            else assist::core::helper::Scheduler::removeScheduler(this);
        }

        ImGui::SameLine();
        ImGui::Checkbox("Show graph",&m_draw_graph);

        ImGui::SameLine();
        ImGui::Checkbox("Show Previous",&m_show_prev);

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



        unsigned id = record.idwork;
        if (m_show_prev) id = (id) ? 0 : 1;

        const std::vector<core::helper::AdvancedTimer::Record> & show_records = record.records[id];
        const core::helper::AdvancedTimer::Time_t & start = record.start_period[id];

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


        if (m_draw_graph) {
            draw_timeline(show_records,start);
            ImGui::Separator();
        }

        ImGui::PushItemWidth(80);
        ImGui::InputInt("min Level",&m_min);
        ImGui::PopItemWidth();
        ImGui::SameLine();
        ImGui::PushItemWidth(80);
        ImGui::InputInt("max Level",&m_max);
        ImGui::PopItemWidth();

        TimeStat stat;
        build_time_stat(show_records,stat);
        draw_table(show_records,start,stat);

//        ImGui::Separator();

//        const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val;
//        if (m_show_prev) val = &assist::core::helper::AdvancedTimer::getLastValStat();
//        else val = &assist::core::helper::AdvancedTimer::getValStat();

//        draw_table_Val(val);

	}

    void print_plot(const core::helper::AdvancedTimer::Record & begin,const core::helper::AdvancedTimer::Record & end, const core::helper::AdvancedTimer::Time_t & start) {
        const float width=0.4;
        int level = 0; //for multi threading
        float level_up[2] = { level+width , level+width};
        float level_down[2] = { level-width , level-width};
        float data[2];
        data[0] = std::chrono::duration_cast<std::chrono::microseconds>(begin.start - start).count()/ 1000.0;;
        data[1] = std::chrono::duration_cast<std::chrono::microseconds>(end.start - start).count()/ 1000.0;;

        ImPlot::PlotShaded(begin.label,data,level_up,level_down,2);
    }

    void inline print_plot(const std::vector<core::helper::AdvancedTimer::Record> & records,unsigned i, const core::helper::AdvancedTimer::Time_t & start ) {
        std::string label(records[i].label);
//        std::cout << label << std::endl;
//        if (label == "Timer Clear")
//        std::cout << std::chrono::duration_cast<std::chrono::microseconds>(records[i].start - start).count() / 1000 << std::endl;
        for (unsigned j=i+1;j<records.size();j++) {
            if (records[j].type==core::helper::AdvancedTimer::END &&
                std::string(records[j].label) == label) {
                print_plot(records[i],records[j],start);
                return;
            }
        }
//        std::cerr << "No end step found for " << records[i].label << std::endl;
    }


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

    void inline draw_timeline(const std::vector<core::helper::AdvancedTimer::Record> & records,const core::helper::AdvancedTimer::Time_t & start ) {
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

        ImGui::Checkbox("AutoFit##X", &m_autofit);ImGui::SameLine();
        ImGui::Checkbox("Timeline", &m_timeline);

        if (ImPlot::BeginPlot("Timeline")) {
            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;

            float y[2] = { 0.0f, 0.0f };

            if (m_autofit) {
                float autofit[2] = { 0.0f, (float) freq };
                xflags|=ImPlotAxisFlags_AutoFit;

                ImPlot::PlotLine("",autofit,y,2);
            }

            ImPlot::SetupAxes("X","Y",xflags,ImPlotAxisFlags_AutoFit|ImPlotAxisFlags_NoTickMarks|ImPlotAxisFlags_NoGridLines|ImPlotAxisFlags_NoLabel|ImPlotAxisFlags_NoTickLabels);
            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);
//            ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_NoButtons);

            if (! m_show_prev && m_timeline) {
                double ell = (std::chrono::duration_cast<std::chrono::microseconds>(core::helper::AdvancedTimer::getTime() - start).count())/ 1000.0;;

                float timeline[2] = { 0.0f, (float) ell };
                ImPlot::PlotLine("Timeline",timeline,y,2);
            }

            for (unsigned i=0;i<records.size();i++) {
                auto it_filter = d_filer.getValue().find(records[i].label);
                if (it_filter!=d_filer.getValue().cend())  continue;

                if (records[i].type==core::helper::AdvancedTimer::BEGIN) {
                    print_plot(records,i,start);
                }
            }

            ImPlot::EndPlot();
        }
    }

    void printTableLineStat(const TimeStat * stat, unsigned level, std::string& maxDepth) {
//        auto last = assist::core::helper::AdvancedTimer::getLast();

        double total = stat->m_ell_total;

        for (auto it = stat->m_map.begin();it != stat->m_map.end();it++)
        {
            if ((int) level>=m_min && (int) level <= m_max) {

                auto it_filter = d_filer.getValue().find(it->first);
                if (it_filter==d_filer.getValue().cend()) {
                    unsigned nbcall = it->second->nb_call;

                    if (nbcall) {
                        double ell_in_ms = it->second->m_ell_total;

                        double ell = ell_in_ms / (double) nbcall;
                        double max = it->second->m_max;

                        std::stringstream buffer;
                        for (unsigned i = 0; i < level; i++) buffer << "|";
                        buffer<<level;

                        if(ImGui::CalcTextSize(maxDepth.c_str()).x<ImGui::CalcTextSize(buffer.str().c_str()).x)
                            maxDepth = buffer.str();

                        ImGui::TableNextColumn();
                        ImGui::TableSetColumnIndex(0);
                        ImGui::Text("%s",buffer.str().c_str());
                        ImGui::TableSetColumnIndex(1);

                        ImGui::Text("%d", nbcall);
                        ImGui::TableSetColumnIndex(2);

                        ImGui::Text("%0.2f", ell_in_ms);
                        ImGui::TableSetColumnIndex(3);

                        ImGui::Text("%0.2f", ell);
                        ImGui::TableSetColumnIndex(4);

                        ImGui::Text("%0.2f", max);
                        ImGui::TableSetColumnIndex(5);
                        ImGui::Text("%0.2f", (ell_in_ms / stat->m_ell_total) * 100.0 );

                        ImGui::TableSetColumnIndex(6);
                        ImGui::Text("%0.2f", (ell_in_ms / total) * 100.0 );


                        ImGui::TableSetColumnIndex(7);
                        ImGui::Text("%s", it->first.c_str());

                    }
                }
            }
            printTableLineStat(it->second.get(), level+1, maxDepth);
        }
    }

    inline void build_time_stat(const std::vector<core::helper::AdvancedTimer::Record> & records,TimeStat & fullstat) {

        TimeStat * stat = &fullstat;
        stat->last_begin = std::numeric_limits<unsigned>::max();
        stat->parent = NULL;
        stat->nb_call = 0;

        for (unsigned i=0;i<records.size();i++) {
            if (records[i].type == core::helper::AdvancedTimer::BEGIN) {
                std::string label(records[i].label);

                TimeStat::SPtr child;
                auto it = stat->m_map.find(label);
                if (it==stat->m_map.cend()) {
                    child = TimeStat::SPtr(new TimeStat());
                    stat->m_map[label] = child;
                    child->parent=stat;
                    child->m_ell_total = 0;
                    child->nb_call = 0;
                    child->m_max = std::numeric_limits<double>::min();
                    child->m_min = std::numeric_limits<double>::max();
                } else {
                    child = it->second;
                }

                stat->m_map[label] = child;
                stat = child.get();
                stat->last_begin = i;
            } else if (records[i].type == core::helper::AdvancedTimer::END)  {
                if ((stat->last_begin!=std::numeric_limits<unsigned>::max())) {
                    if (std::string(records[i].label) != std::string(records[stat->last_begin].label)) {
                        std::cerr << "Wrong label begin = " << records[stat->last_begin].label  << " end = " << records[i].label << std::endl;
                    }

                    double ell = std::chrono::duration_cast<std::chrono::microseconds>(records[i].start - records[stat->last_begin].start).count()/ 1000.0;;

                    stat->nb_call++;
                    stat->m_ell_total += ell;
                    if (ell>stat->m_max) stat->m_max = ell;
                    if (ell<stat->m_min) stat->m_min = ell;

                    stat->last_begin = std::numeric_limits<unsigned>::max();
                }

                if (stat->parent==NULL) continue;
                stat = stat->parent;
            }
        }
    }

    void inline draw_table(const std::vector<core::helper::AdvancedTimer::Record> & records,const core::helper::AdvancedTimer::Time_t & start, TimeStat & stat) {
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


        stat.m_ell_total = 0;
        if (! records.empty()) {
            stat.m_ell_total = std::chrono::duration_cast<std::chrono::microseconds>(records[records.size()-1].start - start).count()/ 1000.0;
        }

        double ell_in_ms = 0.0;
        for (auto it = stat.m_map.begin();it != stat.m_map.end();it++) {
            ell_in_ms += it->second->m_ell_total;
        }

//        std::cout << stat->ellTotal()  << std::endl;
//		double elapsed = 0;
        std::string maxDepth("");
        printTableLineStat(&stat, 0 , maxDepth);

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
        ImGui::Text("TOTAL TIME : %.2f",stat.m_ell_total);
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("IDLE TIME : %.2f",stat.m_ell_total - ell_in_ms);
        ImGui::TableSetColumnIndex(2);

        ImGui::Text("PERCENT IDLE : %.2f",(1.0 - (ell_in_ms/stat.m_ell_total))*100);

        ImGui::TableSetColumnIndex(3);
        ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("Gui FPS %f ",io.Framerate);
        ImGui::EndTable();
    }

//    void inline draw_table_Val(const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val) {
//        ImGui::BeginTable(" ",5,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
//        ImGui::TableHeadersRow();

//        ImGui::TableSetColumnIndex(0);
//        ImGui::Text("    Min    ");
//        ImGui::TableSetColumnIndex(1);
//        ImGui::Text("    Max    ");
//        ImGui::TableSetColumnIndex(2);
//        ImGui::Text("    Mean    ");
//        ImGui::TableSetColumnIndex(3);
//        ImGui::Text("    Dev    ");
//        ImGui::TableSetColumnIndex(4);
//        ImGui::Text("    Name    ");

//        printVal(val);

//        ImGui::TableSetColumnWidth(0,ImGui::CalcTextSize("    Min    ").x);
//        ImGui::TableSetColumnWidth(1,ImGui::CalcTextSize("    Max    ").x);
//        ImGui::TableSetColumnWidth(2,ImGui::CalcTextSize("    Mean    ").x);
//        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("    Dev    ").x);
//        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("    Name    ").x);


//        ImGui::EndTable();
//    }

//    void printVal(const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val) {
//        assist::core::helper::AdvancedTimer::ValStat::SPtr valStat;

//        for (auto it = val->begin();it != val->end();it++) {
//            valStat = it->second;

//            if (valStat->m_num == 0) continue;

//            ImGui::TableNextColumn();
//            ImGui::TableSetColumnIndex(0);
//            ImGui::Text("%f",valStat->m_min);

//            ImGui::TableSetColumnIndex(1);
//            ImGui::Text("%f", valStat->m_max);

//            ImGui::TableSetColumnIndex(2);
//            double mean;
//            if (valStat->m_num != 0) mean = valStat->m_vtotal/valStat->m_num;
//            else mean = -1.0;
//            ImGui::Text("%f", mean);

//            ImGui::TableSetColumnIndex(3);
//            ImGui::Text("%f", sqrt(valStat->m_vtotal2/valStat->m_num - mean*mean));

//            ImGui::TableSetColumnIndex(4);
//            ImGui::Text("%s", it->first.c_str());
//        }
//    }

private:
    bool m_autofit;
    bool m_timeline;
    bool m_show_prev;
    bool m_draw_graph;
    bool m_draw_filter;
    int m_min,m_max;

    std::set<std::string> m_keys_filter;
    std::thread::id m_selected_id;

};

}
