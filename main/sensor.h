#ifndef SENSOR_H
#define SENSOR_H

#include <stdint.h>
#include "esp_err.h"

/*
 * Sensor abstraction. The firmware talks to a sensor through this interface so
 * the same build can run against a mock (no hardware) or a real BME280.
 * Concrete drivers live in sensor_mock.c and sensor_bme280.c.
 */

typedef struct {
    float temperature_c;
    float humidity_pct;
    float pressure_hpa;
    uint32_t seq;          /* monotonic sample counter */
    int64_t uptime_ms;
} sensor_reading_t;

typedef struct sensor_dev sensor_dev_t;

struct sensor_dev {
    esp_err_t (*init)(sensor_dev_t *self);
    esp_err_t (*read)(sensor_dev_t *self, sensor_reading_t *out);
    const char *name;
    void *priv;
};

/* Mock sensor: deterministic synthetic readings, no hardware. */
esp_err_t sensor_mock_create(sensor_dev_t **out);

/* BME280 over I2C. Returns ESP_ERR_NOT_SUPPORTED until hardware is present. */
esp_err_t sensor_bme280_create(sensor_dev_t **out, int i2c_port, int sda, int scl);

#endif /* SENSOR_H */
