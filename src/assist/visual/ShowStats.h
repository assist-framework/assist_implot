#pragma once
#include <memory>

#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <utility>

#include <assist/core/model/Base.h>

#include <assist/core/visual/FlowView.h>
#include <assist/core/visual/custom_gui/BaseCustomGUI.h>
#include <assist/core/visual/widget/WidgetFactory.h>
#include <assist/core/helper/BackTrace.h>
#include <assist/core/helper/AdvancedTimer.h>
#include <assist/core/helper/Scheduler.h>
#include <implot.h>

namespace assist::visual {

class ShowStats: public BaseCustomGUI {

public:

	ShowStats()
    : m_autofit(true)
    , m_timeline(true) {}

    void draw(FlowView * fw) override {
//        bool activated = assist::core::helper::AdvancedTimer::isActivated();

//        ImGui::Checkbox("Activate",&activated);

//        if (activated) {
//            assist::core::helper::AdvancedTimer::activate();
//        } else {
//            assist::core::helper::AdvancedTimer::deActivate();
//            return;
//        }


//		if(!assist::core::helper::AdvancedTimer::isActivated())
//			assist::core::helper::AdvancedTimer::activate();

		
//		assist::core::helper::TimerScheduler* timeS = fw->getContext()->internalData().get_or_create<assist::core::helper::TimerScheduler>();
//		timeS->startScheduler();

        ImGui::Text("Scheduler FPS = %d",core::helper::AdvancedTimer::getSchedulerFPS());



        bool update = assist::core::helper::AdvancedTimer::isUpdated();
        if (ImGui::Checkbox("Update",&update)) {
            assist::core::helper::AdvancedTimer::setUpdate(update);
        }

        ImGui::SameLine();

        double freq = assist::core::helper::AdvancedTimer::getFrequencyUpdate();
        if (ImGui::InputDouble("Time integration (ms)",&freq))
            assist::core::helper::AdvancedTimer::setFrequencyUpdate(freq);

        if (freq == 0) return;

        const auto & stat = (update) ? assist::core::helper::AdvancedTimer::getStat() : assist::core::helper::AdvancedTimer::getLast();

        draw_timeline(&stat);
        draw_table(&stat);
	}

    void print_plot(const char * name, const assist::core::helper::AdvancedTimer::TimeStat * stat, unsigned level) {
        const float width=0.4;
        float level_up[2] = { level+width , level+width};
        float level_down[2] = { level-width , level-width};

//        std::cout << "TEST " << name << " ==> " << stat->m_start_end.size() << std::endl;
        for (unsigned i=0;i<stat->m_start_end.size();i++) {
////            float data[2] = { level-width , level-width};
            float * data = (float*) &stat->m_start_end[i];
//            std::cout << "PRINT DATA = " << name << " " << data[0] << " " << data[1] << std::endl;
//            std::cout << "CHECK DATA = " << name << " " << stat->m_start_end[i].start << " " << stat->m_start_end[i].end << std::endl;

            ImPlot::PlotShaded(name,data,level_up,level_down,2);
        }

        for (auto it = stat->m_map.begin();it != stat->m_map.end();it++) {
            print_plot(it->first.c_str(), it->second.get(), level);
        }
    }

    void print(const assist::core::helper::AdvancedTimer::TimeStat * stat, unsigned level, double total, std::string& maxDepth) {
//        auto last = assist::core::helper::AdvancedTimer::getLast();



		for (auto it = stat->m_map.begin();it != stat->m_map.end();it++)
		{
//            std::cout << it->first << " : " << it->second->m_start_end.size() << std::endl;

            unsigned nbcall = it->second->m_start_end.size();

            if (nbcall) {
                double ell_in_ms = it->second->ellTotal();

                double ell = ell_in_ms / (double) nbcall;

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
                ImGui::Text("%0.2f", (ell_in_ms / stat->ellTotal()) * 100.0 );

                ImGui::TableSetColumnIndex(5);
                ImGui::Text("%0.2f", (ell_in_ms / total) * 100.0 );


                ImGui::TableSetColumnIndex(6);
                ImGui::Text("%s", it->first.c_str());

            }
            print(it->second.get(), level+1, total,maxDepth);
		}
	}

    void inline draw_timeline(const assist::core::helper::AdvancedTimer::TimeStat * stat) {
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

        double freq = assist::core::helper::AdvancedTimer::getFrequencyUpdate();

        ImGui::Checkbox("AutoFit##X", &m_autofit);ImGui::SameLine();
        ImGui::Checkbox("Timeline", &m_timeline);

        if (ImPlot::BeginPlot("Timeline")) {
            ImPlotAxisFlags xflags = ImPlotAxisFlags_NoLabel;

            float y[2] = { 0.0f, 0.0f };

            if (m_autofit) {
                float autofit[2] = { 0.0f, freq };
                xflags|=ImPlotAxisFlags_AutoFit;

                ImPlot::PlotLine("",autofit,y,2);
            }

            ImPlot::SetupAxes("X","Y",xflags,ImPlotAxisFlags_AutoFit|ImPlotAxisFlags_NoTickMarks|ImPlotAxisFlags_NoGridLines|ImPlotAxisFlags_NoLabel|ImPlotAxisFlags_NoTickMarks);
            ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, freq);
            ImPlot::SetupLegend(ImPlotLocation_East, ImPlotLegendFlags_Outside|ImPlotLocation_South);

            if (m_timeline) {
                double ell = stat->ellTotal();
                float timeline[2] = { 0.0f, ell };
                ImPlot::PlotLine("Timeline",timeline,y,2);
            }

            for (auto it = stat->m_map.begin();it != stat->m_map.end();it++) {
                print_plot(it->first.c_str(),it->second.get(),0);
            }

            ImPlot::EndPlot();
        }
    }

    void inline draw_table(const assist::core::helper::AdvancedTimer::TimeStat * stat) {
        ImGui::BeginTable(" ",7,ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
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
        ImGui::Text("Percent (parent)");
        ImGui::TableSetColumnIndex(5);
        ImGui::Text("Percent (total)");
        ImGui::TableSetColumnIndex(6);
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
        ImGui::TableSetColumnWidth(4,ImGui::CalcTextSize("Percent (parent)").x);
        ImGui::TableSetColumnWidth(5,ImGui::CalcTextSize("Percent (total)").x);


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
        ImGui::Text("FPS %f ",io.Framerate);
        ImGui::EndTable();
    }

private:
    bool m_autofit;
    bool m_timeline;
};

}
