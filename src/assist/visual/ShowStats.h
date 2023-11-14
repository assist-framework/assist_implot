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
        d_ellapsed.addCallback([this](){ startRecordingTimer(); });

    }

    void startRecordingTimer() {
        assist::core::helper::Scheduler::SchedulingData * scheduling = assist::core::helper::Scheduler::getSchedulingData(assist::core::helper::AdvancedTimer::getRecords());
        if (scheduling == NULL) {
            scheduling = &assist::core::helper::Scheduler::addScheduler(assist::core::helper::AdvancedTimer::getRecords(),"Timer Clear", [](){
                if (assist::core::helper::AdvancedTimer::getRecords())
                    assist::core::helper::AdvancedTimer::getRecords()->swap();
                else
                    assist::core::helper::Scheduler::removeScheduler(assist::core::helper::AdvancedTimer::getRecords());
            },d_ellapsed.getValue());
        } else {
            scheduling->m_desiredEllapsedTime = d_ellapsed.getValue();
        }
    }

    void draw() override {
        ImGui::Text("Scheduler FPS = %d",core::helper::Scheduler::getFPS());
//        ImGui::SameLine();
//        ImGui::Text("  |  Completed timelines = %d",core::helper::AdvancedTimer::getCounter());

//        ImGui::SameLine();

        bool activate = assist::core::helper::AdvancedTimer::isActivated();
        if (ImGui::Checkbox("Activate",&activate)) {
            assist::core::helper::AdvancedTimer::setActivate(activate);
        }

        auto records = assist::core::helper::AdvancedTimer::getRecords();

        if (! records) return;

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


        unsigned id = core::helper::AdvancedTimer::getRecords()->idwork;
        if (m_show_prev) id = (id) ? 0 : 1;

        const std::vector<core::helper::AdvancedTimer::Record> & show_records = core::helper::AdvancedTimer::getRecords()->records[id];
        const core::helper::AdvancedTimer::Time_t & start = core::helper::AdvancedTimer::getRecords()->start_period[id];


//        const core::helper::AdvancedTimer::TimeStat * stat;
//        if (m_show_prev) stat = &assist::core::helper::AdvancedTimer::getLast();
//        else stat = &assist::core::helper::AdvancedTimer::getStat();


        if (m_draw_graph) {
            draw_timeline(show_records,start);
            ImGui::Separator();
        }

//        draw_table(records,start);

//        if (m_draw_filter) {
//            if (!ImGui::Begin("Filter", &m_draw_filter)) {
//                ImGui::End();
//                return;
//            }

//            ImGui::BeginTable(" ",2,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
//            ImGui::TableHeadersRow();

//            ImGui::TableSetColumnIndex(0);
//            ImGui::Text("Timer");
//            ImGui::TableSetColumnIndex(1);
//            ImGui::Text("Filter");

//            ImGui::TableNextColumn();

//            ImGui::TableSetColumnIndex(0);
//            draw_filter(stat);

//            ImGui::TableSetColumnIndex(1);
//            std::set<std::string> toerase;


//            for (auto it = d_filer.getValue().cbegin();it != d_filer.getValue().cend();it++) {
//                if (ImGui::Button((*it).c_str())) {
//                    toerase.insert(*it);
//                }
//            }

//            for (auto it = toerase.cbegin();it != toerase.cend();it++) {
//                d_filer.beginEdit().erase(*it);
//                d_filer.endEdit();
//            }

//            ImGui::EndTable();

//            ImGui::End();
//        }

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
        data[0] = std::chrono::duration_cast<std::chrono::microseconds>(begin.start - start).count();
        data[1] = std::chrono::duration_cast<std::chrono::microseconds>(end.start - start).count();

        ImPlot::PlotShaded(begin.label,data,level_up,level_down,2);
    }

    void inline print_plot(const std::vector<core::helper::AdvancedTimer::Record> & records,unsigned i, const core::helper::AdvancedTimer::Time_t & start ) {
        for (unsigned j=i+1;j<records.size();j++) {
            if (records[j].type==core::helper::AdvancedTimer::END &&
                records[j].label == records[i].label) {
                print_plot(records[i],records[j],start);
                return;
            }
        }

        std::cerr << "No end step found for " << records[i].label << std::endl;
    }


    void inline draw_filter(const assist::core::helper::AdvancedTimer::TimeStat * stat) {
        for (auto it = stat->m_map.cbegin();it != stat->m_map.cend();it++) {
            auto it_filter = d_filer.getValue().find(it->first);
            if (it_filter==d_filer.getValue().cend()) {
                if (ImGui::Button(it->first.c_str())) {
                    d_filer.beginEdit().insert(it->first);
                    d_filer.endEdit();
                }
            }
            draw_filter(it->second.get());
        }
    }

    void print(const assist::core::helper::AdvancedTimer::TimeStat * stat, unsigned level, double total, std::string& maxDepth) {
//        auto last = assist::core::helper::AdvancedTimer::getLast();

		for (auto it = stat->m_map.begin();it != stat->m_map.end();it++)
		{
//            std::cout << it->first << " : " << it->second->m_start_end.size() << std::endl;
            auto it_filter = d_filer.getValue().find(it->first);
            if (it_filter==d_filer.getValue().cend()) {
                unsigned nbcall = it->second->m_start_end.size();

                if (nbcall) {
                    double ell_in_ms = it->second->ellTotal();

                    double ell = ell_in_ms / (double) nbcall;
                    double max = it->second->max();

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
                    ImGui::Text("%0.2f", (ell_in_ms / stat->ellTotal()) * 100.0 );

                    ImGui::TableSetColumnIndex(6);
                    ImGui::Text("%0.2f", (ell_in_ms / total) * 100.0 );


                    ImGui::TableSetColumnIndex(7);
                    ImGui::Text("%s", it->first.c_str());

                }
            }
            print(it->second.get(), level+1, total,maxDepth);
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

            if (m_timeline) {
                double ell;
                if (records.empty()) ell = 0;
                else ell = std::chrono::duration_cast<std::chrono::microseconds>(records[records.size()-1].start - start).count();

                float timeline[2] = { 0.0f, (float) ell };
                ImPlot::PlotLine("Timeline",timeline,y,2);
            }


            std::cout << records.size() << std::endl;
//            for (auto it = stat->m_map.begin();it != stat->m_map.end();it++) {
//                print_plot(it->first.c_str(),it->second.get(),0);
//            }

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

    void inline draw_table(const assist::core::helper::AdvancedTimer::TimeStat * stat) {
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
        print(stat, 0 ,stat->ellTotal() ,maxDepth);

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

        double ell_in_ms = 0.0;
        for (auto it = stat->m_map.begin();it != stat->m_map.end();it++) {
            ell_in_ms += it->second->ellTotal();
        }

        ImGui::TableSetColumnIndex(0);
        ImGui::Text("TOTAL TIME : %.2f",stat->ellTotal());
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("IDLE TIME : %.2f",stat->ellTotal() - ell_in_ms);
        ImGui::TableSetColumnIndex(2);

        ImGui::Text("PERCENT IDLE : %.2f",(1.0 - (ell_in_ms/stat->ellTotal()))*100);

        ImGui::TableSetColumnIndex(3);
        ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("Gui FPS %f ",io.Framerate);
        ImGui::EndTable();
    }

    void inline draw_table_Val(const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val) {
        ImGui::BeginTable(" ",5,ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
        ImGui::TableHeadersRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::Text("    Min    ");
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("    Max    ");
        ImGui::TableSetColumnIndex(2);
        ImGui::Text("    Mean    ");
        ImGui::TableSetColumnIndex(3);
        ImGui::Text("    Dev    ");
        ImGui::TableSetColumnIndex(4);
        ImGui::Text("    Name    ");

        printVal(val);

        ImGui::TableSetColumnWidth(0,ImGui::CalcTextSize("    Min    ").x);
        ImGui::TableSetColumnWidth(1,ImGui::CalcTextSize("    Max    ").x);
        ImGui::TableSetColumnWidth(2,ImGui::CalcTextSize("    Mean    ").x);
        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("    Dev    ").x);
        ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("    Name    ").x);


        ImGui::EndTable();
    }

    void printVal(const std::map<std::string, assist::core::helper::AdvancedTimer::ValStat::SPtr > * val) {
        assist::core::helper::AdvancedTimer::ValStat::SPtr valStat;

        for (auto it = val->begin();it != val->end();it++) {
            valStat = it->second;

            if (valStat->m_num == 0) continue;

            ImGui::TableNextColumn();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%f",valStat->m_min);

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%f", valStat->m_max);

            ImGui::TableSetColumnIndex(2);
            double mean;
            if (valStat->m_num != 0) mean = valStat->m_vtotal/valStat->m_num;
            else mean = -1.0;
            ImGui::Text("%f", mean);

            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%f", sqrt(valStat->m_vtotal2/valStat->m_num - mean*mean));

            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%s", it->first.c_str());
        }
    }

private:
    bool m_autofit;
    bool m_timeline;
    bool m_show_prev;
    bool m_draw_graph;
    bool m_draw_filter;

};

}
