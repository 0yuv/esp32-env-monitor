#include "sensor.h"

#include <math.h>
#include <string.h>

#include "esp_timer.h"

/*
 * Mock sensor. Produces a smooth, deterministic waveform so the publish and
 * sleep cycle can be exercised with no hardware attached. The values are not
 * realistic measurements; they only need to be well-formed JSON numbers.
 */

typedef struct {
    uint32_t seq;
} mock_state_t;

static esp_err_t mock_init(sensor_dev_t *self)
{
    mock_state_t *st = (mock_state_t *)self->priv;
    st->seq = 0;
    return ESP_OK;
}

static esp_err_t mock_read(sensor_dev_t *self, sensor_reading_t *out)
{
    mock_state_t *st = (mock_state_t *)self->priv;
    float phase = (float)st->seq * 0.1f;

    out->temperature_c = 21.0f + 2.0f * sinf(phase);
    out->humidity_pct = 45.0f + 5.0f * cosf(phase * 0.5f);
    out->pressure_hpa = 1013.0f + 3.0f * sinf(phase * 0.25f);
    out->seq = st->seq++;
    out->uptime_ms = esp_timer_get_time() / 1000;
    return ESP_OK;
}

static mock_state_t s_mock_state;

esp_err_t sensor_mock_create(sensor_dev_t **out)
{
    static sensor_dev_t dev;
    dev.init = mock_init;
    dev.read = mock_read;
    dev.name = "mock";
    dev.priv = &s_mock_state;
    *out = &dev;
    return ESP_OK;
}
