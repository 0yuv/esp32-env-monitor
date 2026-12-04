#ifndef PAYLOAD_H
#define PAYLOAD_H

#include <stddef.h>
#include "sensor.h"

/*
 * Build the JSON message published over MQTT. Portable C with no ESP-IDF
 * dependency, so the exact bytes the device sends can be unit-tested on a host.
 *
 * Output shape:
 *   {"seq":3,"uptime_ms":1234,"t_c":21.50,"rh_pct":45.00,"p_hpa":1013.00}
 *
 * Returns the number of bytes written (excluding the NUL) or a negative value
 * if the buffer is too small.
 */
int payload_build(const sensor_reading_t *r, char *buf, size_t buflen);

#endif /* PAYLOAD_H */
