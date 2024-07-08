#include <assist/visual/VectorGraphWidget.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/model/DataNode.h>

namespace assist::visual {

int defaultWidgets = WidgetFactory::RegisterClass()
.add_data_widget<core::VectorGraph<double>,VectorGraphWidget<double>>()
.add_data_widget<core::VectorGraph<unsigned>,VectorGraphWidget<unsigned>>()
;



}
