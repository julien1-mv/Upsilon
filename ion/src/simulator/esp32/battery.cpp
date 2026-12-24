#include <ion/battery.h>
#include "hal.h"
/* Batterie : tension mesurée par le MAX17048, état de charge par le BQ24075 */
bool Ion::Battery::isCharging() { return hal_battery_charging(); }
float Ion::Battery::voltage() { return hal_battery_millivolts() / 1000.0f; }
Ion::Battery::Charge Ion::Battery::level() {
  float v = voltage();
  /* Pas de batterie (MAX17048 absent ou tension incohérente) : on est sur l'USB */
  if (v < 3.0f) { return Charge::FULL; }
  if (v < 3.6f) { return Charge::EMPTY; }
  if (v < 3.7f) { return Charge::LOW; }
  if (v < 4.0f) { return Charge::SOMEWHERE_INBETWEEN; }
  return Charge::FULL;
}
