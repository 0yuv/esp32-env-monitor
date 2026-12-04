#include "firmware.h"
#include "payload.h"

int firmware_cycle(sensor_dev_t *sensor, const char *topic,
                   publish_fn publish, void *ctx,
                   char *buf, size_t buflen)
{
    if (!sensor || !publish || !buf || buflen == 0)
        return FW_ERR_PAYLOAD;

    sensor_reading_t reading;
    if (sensor->read(sensor, &reading) != 0)
        return FW_ERR_SENSOR;

    int n = payload_build(&reading, buf, buflen);
    if (n < 0)
        return FW_ERR_PAYLOAD;

    if (publish(topic, buf, (size_t)n, ctx) != 0)
        return FW_ERR_PUBLISH;

    return FW_OK;
}
