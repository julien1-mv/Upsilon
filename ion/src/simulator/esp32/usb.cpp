#include <ion.h>
#include <ion/usb.h>
#include "hal.h"
/* USB : « branché » = le BQ24075 voit une alimentation USB (broche /PGOOD).
 * Sans ça, Upsilon croit tourner sur une batterie vide et s'éteint en boucle. */
namespace Ion { namespace USB {
bool isPlugged() { return hal_usb_plugged(); }
bool isEnumerated() { return false; }
void clearEnumerationInterrupt() {}
void DFU(bool, void *) {}
void enable() {}
void disable() {}
}}
