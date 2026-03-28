#include <assist/visual/VectorGraphWidget.h>
#include <assist/visual/widget/WidgetFactory.h>
#include <assist/core/model/nodes/DataNode.h>

namespace assist::visual {

int defaultWidgets = WidgetFactory::RegisterWidget()
.add<VectorGraphWidget>()
;



}
