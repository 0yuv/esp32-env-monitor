#include "esp_timer.h"

/* Host stand-in for the ESP timer. The simulation controls time explicitly. */
static int64_t s_now_us = 1000000;

int64_t esp_timer_get_time(void)
{
    return s_now_us;
}

void host_clock_set_us(int64_t v)
{
    s_now_us = v;
}

void host_clock_advance_us(int64_t d)
{
    s_now_us += d;
}
