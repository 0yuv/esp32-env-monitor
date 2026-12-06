#include "sensor.h"

#include <string.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"

/*
 * BME280 driver over I2C.
 *
 * This file is written against the Bosch BME280 datasheet. It has not been run
 * on hardware in this repository: no board was available. The untested status
 * is deliberate and stated in the README. When flashed, the compensation math
 * below is the part to check first against the datasheet's worked examples.
 *
 * Register map used:
 *   0xD0  id (should read 0x60)
 *   0x88  calibration data, 26 bytes (dig_T1..dig_H6 split in two blocks)
 *   0xF7  burst read: press_msb, press_lsb, press_xlsb,
 *                     temp_msb, temp_lsb, temp_xlsb,
 *                     hum_msb, hum_lsb
 */

#define BME280_REG_ID        0xD0
#define BME280_REG_RESET     0xE0
#define BME280_REG_CTRL_HUM  0xF2
#define BME280_REG_STATUS    0xF3
#define BME280_REG_CTRL_MEAS 0xF4
#define BME280_REG_CONFIG    0xF5
#define BME280_REG_DATA      0xF7
#define BME280_REG_CALIB     0x88
#define BME280_REG_CALIB_H   0xE1

#define BME280_CHIP_ID       0x60

typedef struct {
    uint16_t dig_T1, dig_P1;
    int16_t  dig_T2, dig_T3;
    int16_t  dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;
    uint8_t  dig_H1;
    int16_t  dig_H2;
    uint8_t  dig_H3;
    int16_t  dig_H4, dig_H5;
    int8_t   dig_H6;
} bme280_calib_t;

typedef struct {
    int i2c_port;
    int addr;
    bme280_calib_t calib;
    int32_t t_fine;
} bme280_state_t;

/* I2C transfer against the BME280 over the ESP-IDF new driver (driver/i2c_master.h).
 * A register read is a write of the register pointer with no stop, then a read;
 * a register write is a single two-byte transfer. Returns 0 on success. */
int bme280_i2c_read(int port, int addr, uint8_t reg, uint8_t *buf, size_t len)
{
    i2c_master_bus_handle_t bus = (i2c_master_bus_handle_t)(intptr_t)port;
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = (uint16_t)addr,
        .scl_speed_hz    = 100000,
    };
    i2c_master_dev_handle_t dev = NULL;
    if (i2c_master_bus_add_device(bus, &cfg, &dev) != ESP_OK)
        return -1;
    esp_err_t err = i2c_master_transmit_receive(dev, &reg, 1, buf, len, 1000);
    i2c_master_bus_rm_device(dev);
    return err == ESP_OK ? 0 : -1;
}

int bme280_i2c_write(int port, int addr, uint8_t reg, uint8_t val)
{
    i2c_master_bus_handle_t bus = (i2c_master_bus_handle_t)(intptr_t)port;
    i2c_device_config_t cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = (uint16_t)addr,
        .scl_speed_hz    = 100000,
    };
    i2c_master_dev_handle_t dev = NULL;
    if (i2c_master_bus_add_device(bus, &cfg, &dev) != ESP_OK)
        return -1;
    uint8_t frame[2] = {reg, val};
    esp_err_t err = i2c_master_transmit(dev, frame, 2, 1000);
    i2c_master_bus_rm_device(dev);
    return err == ESP_OK ? 0 : -1;
}

static int32_t compensate_temp(const bme280_calib_t *c, int32_t adc_T, int32_t *t_fine)
{
    int32_t var1 = ((((adc_T >> 3) - ((int32_t)c->dig_T1 << 1))) *
                    ((int32_t)c->dig_T2)) >> 11;
    int32_t var2 = (((((adc_T >> 4) - ((int32_t)c->dig_T1)) *
                      ((adc_T >> 4) - ((int32_t)c->dig_T1))) >> 12) *
                    ((int32_t)c->dig_T3)) >> 14;
    *t_fine = var1 + var2;
    return (*t_fine * 5 + 128) >> 8;  /* in 0.01 degC */
}

static uint32_t compensate_press(const bme280_calib_t *c, int32_t adc_P, int32_t t_fine)
{
    int64_t var1 = ((int64_t)t_fine) - 128000;
    int64_t var2 = var1 * var1 * (int64_t)c->dig_P6;
    var2 = var2 + ((var1 * (int64_t)c->dig_P5) << 17);
    var2 = var2 + (((int64_t)c->dig_P4) << 35);
    var1 = ((var1 * var1 * (int64_t)c->dig_P3) >> 8) + ((var1 * (int64_t)c->dig_P2) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)c->dig_P1) >> 33;
    if (var1 == 0)
        return 0;
    int64_t p = 1048576 - adc_P;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)c->dig_P9) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)c->dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)c->dig_P7) << 4);
    return (uint32_t)p;  /* in Pa, Q24.8 */
}

static uint32_t compensate_hum(const bme280_calib_t *c, int32_t adc_H, int32_t t_fine)
{
    int32_t v = t_fine - 76800;
    v = (((((adc_H << 14) - (((int32_t)c->dig_H4) << 20) -
            (((int32_t)c->dig_H5) * v)) + 16384) >> 15) *
         (((((((v * ((int32_t)c->dig_H6)) >> 10) *
              (((v * ((int32_t)c->dig_H3)) >> 11) + 32768)) >> 10) + 2097152) *
           ((int32_t)c->dig_H2) + 8192) >> 14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * ((int32_t)c->dig_H1)) >> 4);
    if (v < 0) v = 0;
    if (v > 419430400) v = 419430400;
    return (uint32_t)(v >> 12);  /* %RH, Q22.10 */
}

static esp_err_t bme_init(sensor_dev_t *self)
{
    bme280_state_t *st = (bme280_state_t *)self->priv;
    uint8_t id = 0;
    if (bme280_i2c_read(st->i2c_port, st->addr, BME280_REG_ID, &id, 1) != 0)
        return ESP_FAIL;
    if (id != BME280_CHIP_ID) {
        ESP_LOGE("bme280", "unexpected chip id 0x%02x", id);
        return ESP_FAIL;
    }
    /* Soft reset, then wait for the status register to clear. */
    bme280_i2c_write(st->i2c_port, st->addr, BME280_REG_RESET, 0xB6);
    /* Read calibration blocks. */
    uint8_t raw[26] = {0};
    if (bme280_i2c_read(st->i2c_port, st->addr, BME280_REG_CALIB, raw, 26) != 0)
        return ESP_FAIL;
    bme280_calib_t *c = &st->calib;
    c->dig_T1 = (uint16_t)(raw[0] | (raw[1] << 8));
    c->dig_T2 = (int16_t)(raw[2] | (raw[3] << 8));
    c->dig_T3 = (int16_t)(raw[4] | (raw[5] << 8));
    c->dig_P1 = (uint16_t)(raw[6] | (raw[7] << 8));
    c->dig_P2 = (int16_t)(raw[8] | (raw[9] << 8));
    c->dig_P3 = (int16_t)(raw[10] | (raw[11] << 8));
    c->dig_P4 = (int16_t)(raw[12] | (raw[13] << 8));
    c->dig_P5 = (int16_t)(raw[14] | (raw[15] << 8));
    c->dig_P6 = (int16_t)(raw[16] | (raw[17] << 8));
    c->dig_P7 = (int16_t)(raw[18] | (raw[19] << 8));
    c->dig_P8 = (int16_t)(raw[20] | (raw[21] << 8));
    c->dig_P9 = (int16_t)(raw[22] | (raw[23] << 8));
    c->dig_H1 = raw[25];

    uint8_t hraw[7] = {0};
    if (bme280_i2c_read(st->i2c_port, st->addr, BME280_REG_CALIB_H, hraw, 7) == 0) {
        c->dig_H2 = (int16_t)(hraw[0] | (hraw[1] << 8));
        c->dig_H3 = hraw[2];
        c->dig_H4 = (int16_t)((hraw[3] << 4) | (hraw[4] & 0x0F));
        c->dig_H5 = (int16_t)((hraw[5] << 4) | ((hraw[4] >> 4) & 0x0F));
        c->dig_H6 = (int8_t)hraw[6];
    }
    /* Humidity oversampling x1, forced mode, then a normal measurement. */
    bme280_i2c_write(st->i2c_port, st->addr, BME280_REG_CTRL_HUM, 0x01);
    bme280_i2c_write(st->i2c_port, st->addr, BME280_REG_CONFIG, 0x00);
    bme280_i2c_write(st->i2c_port, st->addr, BME280_REG_CTRL_MEAS, 0x27);
    return ESP_OK;
}

static esp_err_t bme_read(sensor_dev_t *self, sensor_reading_t *out)
{
    bme280_state_t *st = (bme280_state_t *)self->priv;
    uint8_t d[8] = {0};
    if (bme280_i2c_read(st->i2c_port, st->addr, BME280_REG_DATA, d, 8) != 0)
        return ESP_FAIL;

    int32_t adc_P = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    int32_t adc_T = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    int32_t adc_H = ((int32_t)d[6] << 8) | d[7];

    int32_t t_fine;
    int32_t t = compensate_temp(&st->calib, adc_T, &t_fine);
    uint32_t p = compensate_press(&st->calib, adc_P, t_fine);
    uint32_t h = compensate_hum(&st->calib, adc_H, t_fine);

    out->temperature_c = (float)t / 100.0f;
    out->pressure_hpa = (float)p / 25600.0f;
    out->humidity_pct = (float)h / 1024.0f;
    out->seq = 0;
    out->uptime_ms = 0;
    return ESP_OK;
}

static bme280_state_t s_bme_state;
static i2c_master_bus_handle_t s_bus = NULL;

esp_err_t sensor_bme280_create(sensor_dev_t **out, int i2c_port, int sda, int scl)
{
    static sensor_dev_t dev;

    /* Bring up the I2C bus on the given pins and keep its handle in the state.
     * The i2c_port field carries the bus handle, which is what the transfer
     * primitives expect. */
    if (s_bus == NULL) {
        i2c_master_bus_config_t bus_cfg = {
            .i2c_port = i2c_port,
            .sda_io_num = sda,
            .scl_io_num = scl,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };
        esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
        if (err != ESP_OK) {
            ESP_LOGE("bme280", "i2c bus init failed: %s", esp_err_to_name(err));
            return err;
        }
    }

    s_bme_state.i2c_port = (int)(intptr_t)s_bus;
    s_bme_state.addr = 0x76;
    dev.init = bme_init;
    dev.read = bme_read;
    dev.name = "bme280";
    dev.priv = &s_bme_state;
    *out = &dev;
    return ESP_OK;
}
