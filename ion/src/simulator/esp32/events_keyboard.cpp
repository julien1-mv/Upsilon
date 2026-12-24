#include <ion/events.h>
#include "events.h"
#include "hal.h"

namespace Ion {
namespace Events {

/* Texte tapé sur le clavier du PC (écran miroir, mode « saisie texte ») :
 * il arrive caractère par caractère sous forme d'événement ExternalText. */
Event getPlatformEvent() {
  if (hal_text_input(sharedExternalTextBuffer(), sharedExternalTextBufferSize)) {
    return ExternalText;
  }
  return None;
}

}
}
