#include <ion/timing.h>
#include "hal.h"
namespace Ion { namespace Timing {
uint64_t millis() { return hal_millis(); }
void usleep(uint32_t us) { hal_delay_us(us); }
void msleep(uint32_t ms) { hal_delay_us(ms * 1000); }
}}
