#include <ion/backlight.h>
#include "hal.h"
namespace Ion { namespace Backlight {
uint8_t brightness() { return hal_backlight_get(); }
void setBrightness(uint8_t b) { hal_backlight_set(b); }
void init() {}
bool isInitialized() { return true; }
void shutdown() { hal_backlight_set(0); }
}}
