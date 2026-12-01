#ifndef DUTY_H
#define DUTY_H

#include <stdint.h>

/* Deep-sleep wake interval bounds, in seconds. */
#define DUTY_MIN_S   60
#define DUTY_MAX_S   86400

/*
 * Clamp a requested publish interval into a sane range. Returns the effective
 * interval in seconds. A value of 0 or below falls back to the default.
 */
int duty_effective_interval_s(int requested_s, int default_s);

/*
 * Given the current wake time and the interval, return the microseconds to
 * request from the deep-sleep timer. Kept in one place so the scheduling math
 * is tested once.
 */
int64_t duty_sleep_us(int interval_s);

#endif /* DUTY_H */
