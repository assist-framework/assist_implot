#include <assist/visual/ShowStats.h>
#include <assist/core/visual/custom_gui/CustomGUIFactory.h>

namespace assist::visual {

int ShowStatsInt = CustomGUIFactory::RegisterClass()
.add<ShowStats>("ShowStats");

}
