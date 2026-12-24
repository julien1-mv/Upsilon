#include "main.h"
#include "display.h"
#include "framebuffer.h"
#include <ion.h>
#include <stdio.h>

/* Point d'entrée appelé par app_main() (projet ESP-IDF), dans une tâche à grosse pile. */
extern "C" void upsilon_main(void) {
  printf("[upsilon] init\n");
  Ion::Simulator::Main::init();
  printf("[upsilon] ion_main\n");
  ion_main(0, nullptr);
  Ion::Simulator::Main::quit();
}

namespace Ion {
namespace Simulator {
namespace Main {

void init() { Display::init(); }
void quit() { Display::quit(); }
void setNeedsRefresh() {}
void refresh() { Display::draw(); }
void runPowerOffSafe(void (*f)(), bool) { f(); }

}
}
}
