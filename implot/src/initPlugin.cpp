#include <implot.h>

namespace implot {

static void initPlugin(void) __attribute__((constructor));
static void initPlugin(void) {
//    ImPlotContext * m_context;
//    m_context =
    ImPlot::CreateContext();
}

}
