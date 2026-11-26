#include <implot.h>

namespace implot {

static const bool initPluginAtLoad = []() {
//    ImPlotContext * m_context;
//    m_context =
    ImPlot::CreateContext();
    return true;
}();

}
