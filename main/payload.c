#include "payload.h"

#include <stdio.h>

int payload_build(const sensor_reading_t *r, char *buf, size_t buflen)
{
    if (!r || !buf || buflen == 0)
        return -1;

    int n = snprintf(
        buf, buflen,
        "{\"seq\":%lu,\"uptime_ms\":%lld,\"t_c\":%.2f,\"rh_pct\":%.2f,"
        "\"p_hpa\":%.2f}",
        (unsigned long)r->seq,
        (long long)r->uptime_ms,
        (double)r->temperature_c,
        (double)r->humidity_pct,
        (double)r->pressure_hpa);

    if (n < 0 || (size_t)n >= buflen)
        return -1;  /* truncated: report failure, never send half a message */
    return n;
}
