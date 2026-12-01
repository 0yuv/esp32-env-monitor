#include "esp_timer.h"
static int64_t t = 0;
int64_t esp_timer_get_time(void) { return (t += 1000000); }
