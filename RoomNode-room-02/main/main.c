#include <stdio.h>
#include "esp_log.h"
#include "esp_random.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "alarm_rules.h"
#include "actuator_manager.h"
#include "command_handler.h"
#include "mqtt_service.h"
#include "network_manager.h"
#include "node_config.h"
#include "sensor_manager.h"
#include "hardware_config.h"

static const char *TAG = "room_node";
static uint32_t s_boot_id;

static void status_led_task(void *arg)
{
    (void)arg;
    gpio_config_t cfg = {.pin_bit_mask = (1ULL << PIN_WORK_LED) | (1ULL << PIN_COMM_LED), .mode = GPIO_MODE_OUTPUT, .pull_up_en = GPIO_PULLUP_DISABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE};
    ESP_ERROR_CHECK(gpio_config(&cfg));
    for (;;) {
        uint32_t ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        gpio_set_level(PIN_COMM_LED, mqtt_service_is_connected() ? 1 : ((ms / 250) & 1));
        sensor_snapshot_t snapshot = {0};
        bool alert = sensor_manager_get_snapshot(&snapshot) == ESP_OK &&
                     (snapshot.door_open || (snapshot.smoke_valid && snapshot.smoke_raw >= 1800.0f));
        gpio_set_level(PIN_WORK_LED, alert ? ((ms / 125) & 1) : ((ms % 1000) < 100));
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

static void heartbeat_task(void *arg)
{
    const node_config_t *config = arg; uint32_t sequence = 0; char payload[256];
    for (;;) {
        int length = snprintf(payload, sizeof(payload), "{\"node_id\":\"%s\",\"room_name\":\"%s\",\"boot_id\":%lu,\"seq\":%lu,\"uptime_ms\":%lu}", config->node_id, config->room_name, (unsigned long)s_boot_id, (unsigned long)sequence++, (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS));
        if (length > 0 && (size_t)length < sizeof(payload)) { char topic[128]; int n = snprintf(topic, sizeof(topic), "home/v1/nodes/%s/heartbeat", config->node_id); if (n > 0 && (size_t)n < sizeof(topic)) mqtt_service_publish(topic, payload, 0, 0); }
        vTaskDelay(pdMS_TO_TICKS(config->heartbeat_period_ms));
    }
}

static void telemetry_task(void *arg)
{
    const node_config_t *config = arg; uint32_t sequence = 0;
    for (;;) {
        sensor_snapshot_t s;
        if (sensor_manager_get_snapshot(&s) == ESP_OK) {
            cJSON *root = cJSON_CreateObject(); cJSON *validity = cJSON_CreateObject();
            if (root && validity) {
                cJSON_AddStringToObject(root, "node_id", config->node_id); cJSON_AddStringToObject(root, "room_name", config->room_name); cJSON_AddNumberToObject(root, "boot_id", s_boot_id); cJSON_AddNumberToObject(root, "seq", sequence++); cJSON_AddNumberToObject(root, "uptime_ms", (double)(xTaskGetTickCount() * portTICK_PERIOD_MS));
                if (s.temperature_valid) cJSON_AddNumberToObject(root, "temperature_c", s.temperature_c); else cJSON_AddNullToObject(root, "temperature_c");
                if (s.humidity_valid) cJSON_AddNumberToObject(root, "humidity_percent", s.humidity_percent); else cJSON_AddNullToObject(root, "humidity_percent");
                if (s.light_valid) cJSON_AddNumberToObject(root, "light", s.light_lux); else cJSON_AddNullToObject(root, "light");
                if (s.smoke_valid) cJSON_AddNumberToObject(root, "smoke", s.smoke_raw); else cJSON_AddNullToObject(root, "smoke");
                cJSON_AddBoolToObject(root, "motion_active", s.motion_active); cJSON_AddBoolToObject(root, "door_open", s.door_open);
                cJSON_AddBoolToObject(validity, "temperature_c", s.temperature_valid); cJSON_AddBoolToObject(validity, "humidity_percent", s.humidity_valid); cJSON_AddBoolToObject(validity, "light", s.light_valid); cJSON_AddBoolToObject(validity, "smoke", s.smoke_valid); cJSON_AddItemToObject(root, "validity", validity); validity = NULL;
                char *body = cJSON_PrintUnformatted(root); if (body) { char topic[128]; int n = snprintf(topic, sizeof(topic), "home/v1/nodes/%s/telemetry", config->node_id); if (n > 0 && (size_t)n < sizeof(topic)) mqtt_service_publish(topic, body, 0, 0); cJSON_free(body); }
            }
            cJSON_Delete(validity); cJSON_Delete(root);
        }
        vTaskDelay(pdMS_TO_TICKS(config->telemetry_period_ms));
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) { ESP_ERROR_CHECK(nvs_flash_erase()); err = nvs_flash_init(); }
    ESP_ERROR_CHECK(err);
    const node_config_t *config = node_config_get(); s_boot_id = esp_random();
    ESP_LOGI(TAG, "starting RoomNode id=%s room=%s", config->node_id, config->room_name);
    ESP_ERROR_CHECK(network_manager_init()); ESP_ERROR_CHECK(actuator_manager_init(config)); ESP_ERROR_CHECK(sensor_manager_init(config)); ESP_ERROR_CHECK(alarm_rules_init(config)); ESP_ERROR_CHECK(command_handler_init());
    xTaskCreate(status_led_task, "status_led", 2048, NULL, 3, NULL);
    bool mqtt_enabled = config->wifi_ssid[0] != '\0';
    if (mqtt_enabled) ESP_ERROR_CHECK(mqtt_service_start(config)); else ESP_LOGW(TAG, "MQTT not started until Wi-Fi credentials are configured");
    if (mqtt_enabled) { ESP_ERROR_CHECK(xTaskCreate(heartbeat_task, "heartbeat_task", 3072, (void *)config, 4, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM); ESP_ERROR_CHECK(xTaskCreate(telemetry_task, "telemetry_task", 4096, (void *)config, 4, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM); }
}
