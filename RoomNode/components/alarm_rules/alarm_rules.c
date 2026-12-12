#include "alarm_rules.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "sensor_manager.h"

static const char *TAG = "alarm_rules";

static void alarm_task(void *arg)
{
    (void)arg;
    sensor_snapshot_t snapshot;
    for (;;) {
        if (sensor_manager_get_snapshot(&snapshot) == ESP_OK) {
            /* Threshold, hysteresis, debounce, and local smoke rules go here. */
            (void)snapshot;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t alarm_rules_init(const node_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xTaskCreate(alarm_task, "alarm_task", 3072, NULL, 6, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "initialized for %s", config->node_id);
    return ESP_OK;
}
