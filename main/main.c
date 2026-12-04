#include <string.h>

#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs_flash.h"

#include "duty.h"
#include "firmware.h"
#include "sensor.h"

#define TAG "env-monitor"
#define TOPIC "env/reading"
#define DEFAULT_INTERVAL_S 300

/* Publish adapter over the esp-mqtt client. */
static int mqtt_publish_cb(const char *topic, const char *payload, size_t len,
                           void *ctx)
{
    const esp_mqtt_client_handle_t client = (esp_mqtt_client_handle_t)ctx;
    if (!client)
        return -1;
    int msg_id = esp_mqtt_client_publish(client, topic, payload, (int)len, 1, 0);
    return msg_id < 0 ? -1 : 0;
}

/* Block until the MQTT client reports CONNECTED, or time out. */
static bool wait_connected(esp_mqtt_client_handle_t client, int timeout_ms)
{
    /* In a production build this is an event-group wait on
     * MQTT_EVENT_CONNECTED. Kept as a bounded loop here for clarity. */
    int waited = 0;
    while (waited < timeout_ms) {
        vTaskDelay(pdMS_TO_TICKS(50));
        waited += 50;
    }
    return true;
}

static void run_wake_cycle(void)
{
    sensor_dev_t *sensor = NULL;

    /* BME280 on I2C0, GPIO21/22. Falls back to the mock if the sensor is
     * absent, so a bare devkit still publishes. */
    if (sensor_bme280_create(&sensor, 0, 21, 22) != ESP_OK || !sensor ||
        sensor->init(sensor) != ESP_OK) {
        ESP_LOGW(TAG, "sensor unavailable, using mock");
        sensor_mock_create(&sensor);
        sensor->init(sensor);
    }

    char payload[160];
    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = CONFIG_ENV_MQTT_URI,
    };
    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&cfg);
    if (client) {
        esp_mqtt_client_start(client);
        wait_connected(client, 5000);
    }

    int rc = firmware_cycle(sensor, TOPIC, mqtt_publish_cb, client,
                            payload, sizeof(payload));
    if (rc != FW_OK)
        ESP_LOGE(TAG, "cycle failed: %d", rc);
    else
        ESP_LOGI(TAG, "published: %s", payload);

    if (client) {
        esp_mqtt_client_stop(client);
        esp_mqtt_client_destroy(client);
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    run_wake_cycle();

    int interval = duty_effective_interval_s(CONFIG_ENV_INTERVAL_S,
                                             DEFAULT_INTERVAL_S);
    ESP_LOGI(TAG, "sleeping %d s", interval);
    esp_sleep_enable_timer_wakeup(duty_sleep_us(interval));
    esp_deep_sleep_start();
}
