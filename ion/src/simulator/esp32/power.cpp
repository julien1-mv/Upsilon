#include <ion/power.h>
#include "hal.h"
namespace Ion { namespace Power {
void suspend(bool) { hal_power_suspend(); }
void standby() { hal_power_suspend(); }
}}
