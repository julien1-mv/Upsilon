#include <ion/keyboard.h>
#include "main.h"
#include "hal.h"
namespace Ion { namespace Keyboard {
State scan() {
  /* Profite de chaque lecture du clavier pour envoyer à l'écran ce qui a changé */
  Simulator::Main::refresh();
  return State(hal_keyboard_state());
}
}}
