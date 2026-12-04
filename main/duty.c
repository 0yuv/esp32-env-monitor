#include "duty.h"

int duty_effective_interval_s(int requested_s, int default_s)
{
    if (requested_s <= 0)
        requested_s = default_s;
    if (requested_s < DUTY_MIN_S)
        requested_s = DUTY_MIN_S;
    if (requested_s > DUTY_MAX_S)
        requested_s = DUTY_MAX_S;
    return requested_s;
}

int64_t duty_sleep_us(int interval_s)
{
    if (interval_s <= 0)
        interval_s = DUTY_MIN_S;
    return (int64_t)interval_s * 1000000LL;
}
