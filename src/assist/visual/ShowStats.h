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

namespace assist::visual {

class ShowStats: public BaseCustomGUI {

public:

	ShowStats()
	{
	}

	virtual void draw(FlowView * fw) override
	{

		if(!assist::core::helper::AdvancedTimer::isActivated())
			assist::core::helper::AdvancedTimer::activate();

		
		assist::core::helper::TimerScheduler* timeS = fw->getContext()->internalData().get_or_create<assist::core::helper::TimerScheduler>();
		timeS->startScheduler();

		if(ImGui::Checkbox("Print Log",&(timeS->d_printLog.beginEdit())))
			timeS->d_printLog.endEdit();
		ImGui::SameLine();
		if(ImGui::InputInt("Time integration (ms)",&(timeS->d_ellapsed.beginEdit())))
			timeS->d_ellapsed.endEdit();

		ImGui::BeginTable(" ",7,ImGuiTableFlags_Resizable|ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_BordersOuterV);
		ImGui::TableHeadersRow();

		ImGui::TableSetColumnIndex(0);
		ImGui::Text("Level");
		ImGui::TableSetColumnIndex(1);
		ImGui::Text("Nb call");
		ImGui::TableSetColumnIndex(2);
		ImGui::Text("Time (ms)");
		ImGui::TableSetColumnIndex(3);
		ImGui::Text("Chain time (ms)");
		ImGui::TableSetColumnIndex(4);
		ImGui::Text("Time (/call)");
		ImGui::TableSetColumnIndex(5);
		ImGui::Text("Percent (total)");
		ImGui::TableSetColumnIndex(6);
		ImGui::Text("Name");


		const auto & stat = assist::core::helper::AdvancedTimer::getLast();
		double elapsed = 0;
		std::string maxDepth("");
		print(&stat, 0 ,stat.m_ellTotal/1000.0,elapsed,maxDepth);

		ImGui::TableSetColumnWidth(0,std::max(ImGui::CalcTextSize(maxDepth.c_str()).x,ImGui::CalcTextSize("Level").x));
		ImGui::TableSetColumnWidth(1,ImGui::CalcTextSize("Nb call").x);
		ImGui::TableSetColumnWidth(2,ImGui::CalcTextSize("Time (ms)").x);
		ImGui::TableSetColumnWidth(3,ImGui::CalcTextSize("Chain time (ms)").x);
		ImGui::TableSetColumnWidth(4,ImGui::CalcTextSize("Time (/call)").x);
		ImGui::TableSetColumnWidth(5,ImGui::CalcTextSize("Percent (total)").x);


		ImGui::EndTable();
		ImGui::Separator();

		ImGui::BeginTable("TOTALS",4,ImGuiTableFlags_Resizable|ImGuiTableFlags_SizingStretchProp);
		ImGui::TableHeadersRow();

		ImGui::TableSetColumnIndex(0);
		ImGui::Text("TOTAL TIME : %.2f",stat.m_ellTotal/1000.0);
		ImGui::TableSetColumnIndex(1);
		ImGui::Text("IDLE TIME : %.2f",stat.m_ellTotal/1000.0 - elapsed);
		ImGui::TableSetColumnIndex(2);

		ImGui::Text("PERCENT IDLE : %.2f",(1-elapsed/(stat.m_ellTotal/1000.0))*100);

		ImGui::TableSetColumnIndex(3);
		ImGuiIO& io = ImGui::GetIO();
		ImGui::Text("FPS %f ",io.Framerate);
		ImGui::EndTable();
	}


	static void print(const assist::core::helper::AdvancedTimer::TimeStat * stat, unsigned level, double total, double& elapsed, std::string& maxDepth) {
//        auto last = assist::core::helper::AdvancedTimer::getLast();

		for (auto it = stat->m_map.begin();it != stat->m_map.end();it++)
		{
			if (it->second->m_call)
			{
				double ell = it->second->m_ell / 1000.0;

				std::stringstream buffer;
				for (unsigned i = 0; i < level; i++) buffer << "|";
				buffer<<level;

				if(ImGui::CalcTextSize(maxDepth.c_str()).x<ImGui::CalcTextSize(buffer.str().c_str()).x)
					maxDepth = buffer.str();
				ImGui::TableNextColumn();
				ImGui::TableSetColumnIndex(0);
				ImGui::Text("%s",buffer.str().c_str());
				ImGui::TableSetColumnIndex(1);

				ImGui::Text("%d", it->second->m_call);
				ImGui::TableSetColumnIndex(2);

				elapsed += ell;
				ImGui::Text("%0.2f", ell);
				ImGui::TableSetColumnIndex(3);

				ImGui::Text("%0.2f", it->second->m_ellTotal / 1000.0);
				ImGui::TableSetColumnIndex(4);


				ImGui::Text("%0.2f", ell / ((double) it->second->m_call));
				ImGui::TableSetColumnIndex(5);

				ImGui::Text("%0.2f", ell * 100.0 / total);
				ImGui::TableSetColumnIndex(6);

				ImGui::Text("%s", it->first.c_str());
			}
			print(it->second.get(), level+1, total,elapsed,maxDepth);
		}
	}


};

}
