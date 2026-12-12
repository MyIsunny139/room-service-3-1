#include "sensor_manager.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "sensors";
static sensor_snapshot_t s_snapshot;
static SemaphoreHandle_t s_lock;
static uint32_t s_period_ms;

static void sensor_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* Hardware drivers will update this snapshot after sensor models are confirmed. */
        ESP_LOGD(TAG, "sensor sampling tick");
        vTaskDelay(pdMS_TO_TICKS(s_period_ms));
    }
}

esp_err_t sensor_manager_init(const node_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    s_period_ms = config->telemetry_period_ms;
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_snapshot = (sensor_snapshot_t){0};
    if (xTaskCreate(sensor_task, "sensor_task", 3072, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "initialized; hardware drivers pending");
    return ESP_OK;
}

esp_err_t sensor_manager_get_snapshot(sensor_snapshot_t *snapshot)
{
    if (snapshot == NULL || s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    *snapshot = s_snapshot;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}
