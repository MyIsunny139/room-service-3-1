#include <stdio.h>
#include <stdbool.h>

#include "esp_log.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "alarm_rules.h"
#include "actuator_manager.h"
#include "command_handler.h"
#include "mqtt_service.h"
#include "network_manager.h"
#include "node_config.h"
#include "sensor_manager.h"

static const char *TAG = "room_node";

static void heartbeat_task(void *arg)
{
    const node_config_t *config = arg;
    uint32_t sequence = 0;
    const uint32_t boot_id = esp_random();
    char payload[128];

    for (;;) {
        int length = snprintf(payload, sizeof(payload),
                              "{\"node_id\":\"%s\",\"boot_id\":%lu,\"seq\":%lu,\"uptime_ms\":%lu}",
                              config->node_id,
                              (unsigned long)boot_id,
                              (unsigned long)sequence++,
                              (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        if (length > 0 && (size_t)length < sizeof(payload)) {
            char topic[128];
            int topic_length = snprintf(topic, sizeof(topic), "home/v1/nodes/%s/heartbeat", config->node_id);
            if (topic_length > 0 && (size_t)topic_length < sizeof(topic)) {
                esp_err_t err = mqtt_service_publish(topic, payload, 0, 0);
                if (err != ESP_OK) {
                    ESP_LOGD(TAG, "heartbeat not sent: %s", esp_err_to_name(err));
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(config->telemetry_period_ms));
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    const node_config_t *config = node_config_get();
    ESP_LOGI(TAG, "starting RoomNode id=%s room=%s", config->node_id, config->room_name);

    ESP_ERROR_CHECK(network_manager_init());
    ESP_ERROR_CHECK(actuator_manager_init(config));
    ESP_ERROR_CHECK(sensor_manager_init(config));
    ESP_ERROR_CHECK(alarm_rules_init(config));
    ESP_ERROR_CHECK(command_handler_init());
    bool mqtt_enabled = config->wifi_ssid[0] != '\0';
    if (mqtt_enabled) {
        ESP_ERROR_CHECK(mqtt_service_start(config));
    } else {
        ESP_LOGW(TAG, "MQTT not started until Wi-Fi credentials are configured");
    }
    if (mqtt_enabled && xTaskCreate(heartbeat_task, "heartbeat_task", 3072, (void *)config, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "failed to create heartbeat task");
        return;
    }

    ESP_LOGI(TAG, "RoomNode framework started; sensor drivers are pending hardware selection");
}
