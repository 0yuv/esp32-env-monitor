#include "payload.h"
#include "duty.h"
#include "sensor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_payload_shape(void)
{
    sensor_reading_t r = {
        .temperature_c = 21.5f,
        .humidity_pct = 45.0f,
        .pressure_hpa = 1013.0f,
        .seq = 3,
        .uptime_ms = 1234,
    };
    char buf[128];
    int n = payload_build(&r, buf, sizeof(buf));
    assert(n > 0);
    assert((size_t)n == strlen(buf));
    assert(strstr(buf, "\"seq\":3") != NULL);
    assert(strstr(buf, "\"t_c\":21.50") != NULL);
    assert(strstr(buf, "\"rh_pct\":45.00") != NULL);
    assert(strstr(buf, "\"p_hpa\":1013.00") != NULL);
    assert(buf[0] == '{' && buf[n - 1] == '}');
    printf("ok test_payload_shape\n");
}

static void test_payload_truncation_fails(void)
{
    sensor_reading_t r = {0};
    char small[10];
    int n = payload_build(&r, small, sizeof(small));
    assert(n < 0);  /* must report failure, never a half-written message */
    printf("ok test_payload_truncation_fails\n");
}

static void test_payload_rejects_null(void)
{
    sensor_reading_t r = {0};
    char buf[64];
    assert(payload_build(NULL, buf, sizeof(buf)) < 0);
    assert(payload_build(&r, NULL, sizeof(buf)) < 0);
    printf("ok test_payload_rejects_null\n");
}

static void test_duty_clamps(void)
{
    assert(duty_effective_interval_s(0, 300) == 300);   /* default */
    assert(duty_effective_interval_s(-5, 300) == 300);  /* default */
    assert(duty_effective_interval_s(5, 300) == DUTY_MIN_S);   /* too small */
    assert(duty_effective_interval_s(300, 300) == 300); /* in range */
    assert(duty_effective_interval_s(999999, 300) == DUTY_MAX_S);
    printf("ok test_duty_clamps\n");
}

static void test_duty_sleep_math(void)
{
    assert(duty_sleep_us(60) == 60000000LL);
    assert(duty_sleep_us(300) == 300000000LL);
    assert(duty_sleep_us(0) == 60000000LL);  /* clamped to min */
    printf("ok test_duty_sleep_math\n");
}

static void test_mock_sensor_deterministic(void)
{
    sensor_dev_t *dev = NULL;
    assert(sensor_mock_create(&dev) == ESP_OK);
    assert(dev != NULL);
    assert(strcmp(dev->name, "mock") == 0);
    assert(dev->init(dev) == ESP_OK);

    sensor_reading_t a, b;
    assert(dev->read(dev, &a) == ESP_OK);
    assert(dev->read(dev, &b) == ESP_OK);
    assert(a.seq == 0 && b.seq == 1);     /* monotonic counter */
    assert(a.temperature_c != b.temperature_c);  /* waveform moves */

    /* Values stay finite and in a plausible band for a synthetic signal. */
    assert(a.temperature_c > -50.0f && a.temperature_c < 60.0f);
    assert(a.humidity_pct >= 0.0f && a.humidity_pct <= 100.0f);
    assert(a.pressure_hpa > 800.0f && a.pressure_hpa < 1200.0f);
    printf("ok test_mock_sensor_deterministic\n");
}

static void test_mock_payload_roundtrip(void)
{
    sensor_dev_t *dev = NULL;
    sensor_mock_create(&dev);
    dev->init(dev);
    sensor_reading_t r;
    dev->read(dev, &r);
    char buf[128];
    int n = payload_build(&r, buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "\"seq\":0") != NULL);
    printf("ok test_mock_payload_roundtrip\n");
}

int main(void)
{
    test_payload_shape();
    test_payload_truncation_fails();
    test_payload_rejects_null();
    test_duty_clamps();
    test_duty_sleep_math();
    test_mock_sensor_deterministic();
    test_mock_payload_roundtrip();
    printf("\nall esp32 host tests passed\n");
    return 0;
}
