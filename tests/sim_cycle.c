#include "firmware.h"
#include "duty.h"
#include "sensor.h"
#include "payload.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/*
 * Host simulation of the deployed duty cycle.
 *
 * Drives the real `firmware_cycle()` (sensor read -> JSON -> publish) through N
 * wake/sleep cycles using the mock sensor, a fake clock, and an in-memory MQTT
 * sink. This is what a deployed device does each wake; here the radio and the
 * deep-sleep timer are replaced by host stand-ins. It is a simulation, not a
 * hardware test, and the output log says so.
 *
 * Runs: sensor read, payload build, publish, interval math, fault path.
 * Writes: esp32-sim-log.txt (the simulation record).
 */

extern void host_clock_set_us(int64_t v);
extern void host_clock_advance_us(int64_t d);

#define SIM_CYCLES 6
#define INTERVAL_S 300

struct sink {
    int count;
    int fail_after;   /* -1 = never fail */
    size_t total_bytes;
    char last[256];
    int seqs[16];
};

static int sink_publish(const char *topic, const char *payload, size_t len,
                        void *ctx)
{
    struct sink *s = (struct sink *)ctx;
    if (!topic || !payload)
        return -1;
    if (s->fail_after >= 0 && s->count >= s->fail_after)
        return -1;

    if (len >= sizeof(s->last))
        return -1;
    memcpy(s->last, payload, len);
    s->last[len] = '\0';
    s->total_bytes += len;

    unsigned seq = 0;
    if (sscanf(s->last, "{\"seq\":%u", &seq) == 1 && s->count < 16)
        s->seqs[s->count] = (int)seq;

    s->count++;
    return 0;
}

/* A sensor whose read always fails, for the fault path. */
static esp_err_t fail_read(sensor_dev_t *self, sensor_reading_t *out)
{
    (void)self;
    (void)out;
    return ESP_FAIL;
}
static esp_err_t fail_init(sensor_dev_t *self) { (void)self; return ESP_OK; }

int main(void)
{
    char buf[160];
    struct sink sink = {0};
    sink.fail_after = -1;

    sensor_dev_t *sensor = NULL;
    assert(sensor_mock_create(&sensor) == ESP_OK);
    assert(sensor->init(sensor) == ESP_OK);

    int interval = duty_effective_interval_s(INTERVAL_S, 300);
    int64_t sleep_us = duty_sleep_us(interval);
    assert(interval == INTERVAL_S);

    FILE *log = fopen("esp32-sim-log.txt", "w");
    assert(log != NULL);

    printf("simulating %d duty cycles, interval %d s (simulation)\n",
           SIM_CYCLES, interval);
    fprintf(log, "# host simulation of firmware_cycle(), interval=%d s, "
                 "cycles=%d\n", interval, SIM_CYCLES);
    fprintf(log, "# cycle\tseq\tuptime_ms\tbytes\tpayload\n");

    int64_t t_us = 1000000;
    for (int c = 0; c < SIM_CYCLES; c++) {
        host_clock_set_us(t_us);

        int rc = firmware_cycle(sensor, "env/reading", sink_publish, &sink,
                                buf, sizeof(buf));
        assert(rc == FW_OK);

        /* Payload must be well-formed JSON-ish and carry the sequence. */
        assert(buf[0] == '{');
        assert(buf[strlen(buf) - 1] == '}');
        assert(strstr(buf, "\"seq\":") != NULL);
        assert(strstr(buf, "\"t_c\":") != NULL);
        assert(strstr(buf, "\"rh_pct\":") != NULL);
        assert(strstr(buf, "\"p_hpa\":") != NULL);
        assert(sink.count == c + 1);
        assert(sink.seqs[c] == c);

        unsigned uptime = 0;
        sscanf(strstr(buf, "\"uptime_ms\":") + 12, "%u", &uptime);
        assert((int64_t)uptime * 1000 == t_us);

        printf("  cycle %d: seq=%d uptime_ms=%u bytes=%zu %s\n",
               c, sink.seqs[c], uptime, strlen(buf), buf);
        fprintf(log, "%d\t%d\t%u\t%zu\t%s\n", c, sink.seqs[c], uptime,
                strlen(buf), buf);

        /* Advance to the next wake exactly as the device would. */
        t_us += sleep_us;
        host_clock_advance_us(sleep_us);
    }

    assert(sink.count == SIM_CYCLES);
    printf("  published %d messages, %zu bytes total\n",
           sink.count, sink.total_bytes);

    /* Fault path: sensor failure must abort the cycle, not publish garbage. */
    sensor_dev_t bad = { .init = fail_init, .read = fail_read,
                         .name = "fail", .priv = NULL };
    struct sink dead = {0};
    dead.fail_after = -1;
    int rc = firmware_cycle(&bad, "env/reading", sink_publish, &dead,
                            buf, sizeof(buf));
    assert(rc == FW_ERR_SENSOR);
    assert(dead.count == 0);
    printf("  fault path: sensor failure -> FW_ERR_SENSOR, 0 publishes\n");
    fprintf(log, "# fault path: sensor failure -> FW_ERR_SENSOR, 0 publishes\n");

    /* Publish failure surfaces as FW_ERR_PUBLISH. */
    struct sink full = {0};
    full.fail_after = 0;
    rc = firmware_cycle(sensor, "env/reading", sink_publish, &full,
                        buf, sizeof(buf));
    assert(rc == FW_ERR_PUBLISH);
    printf("  fault path: broker failure -> FW_ERR_PUBLISH\n");
    fprintf(log, "# fault path: broker failure -> FW_ERR_PUBLISH\n");

    /* Buffer too small surfaces as FW_ERR_PAYLOAD. */
    rc = firmware_cycle(sensor, "env/reading", sink_publish, &sink, buf, 8);
    assert(rc == FW_ERR_PAYLOAD);
    printf("  fault path: tiny buffer -> FW_ERR_PAYLOAD\n");
    fprintf(log, "# fault path: tiny buffer -> FW_ERR_PAYLOAD\n");

    fprintf(log, "# result: PASS\n");
    fclose(log);

    printf("\nsimulation PASSED, log written to esp32-sim-log.txt\n");
    return 0;
}
