#ifndef FIRMWARE_H
#define FIRMWARE_H

#include <stddef.h>
#include "sensor.h"

/*
 * One firmware cycle, portable and free of ESP-IDF calls so it can be exercised
 * on a host:
 *   read sensor -> build JSON -> publish.
 *
 * The ESP-IDF app calls this each wake, then goes back to deep sleep.
 */

typedef int (*publish_fn)(const char *topic, const char *payload, size_t len,
                          void *ctx);

#define FW_OK            0
#define FW_ERR_SENSOR   -1
#define FW_ERR_PAYLOAD  -2
#define FW_ERR_PUBLISH  -3

int firmware_cycle(sensor_dev_t *sensor, const char *topic,
                   publish_fn publish, void *ctx,
                   char *buf, size_t buflen);

#endif /* FIRMWARE_H */
