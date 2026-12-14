#include "alarm_rules.h"
#include "actuator_manager.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sensor_manager.h"
#include "mqtt_service.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "alarm_rules";
static char s_node_id[32];
static bool s_smoke_alarm;
static bool s_door_alarm;
static bool s_smoke_reported;
static bool s_door_reported;
static bool s_smoke_reported_valid;
static bool s_door_reported_valid;

static void report_alarm(const char *event_type, const char *message, bool active,
                         bool *reported, bool *reported_valid)
{
    if (*reported_valid && *reported == active) return;
    if (!active && !*reported_valid) {
        *reported = false;
        *reported_valid = true;
        return;
    }
    if (!mqtt_service_is_connected()) return;

    char topic[128];
    char payload[256];
    int topic_len = snprintf(topic, sizeof(topic), "home/v1/nodes/%s/events", s_node_id);
    int payload_len = snprintf(payload, sizeof(payload),
        "{\"event_type\":\"%s\",\"alarm_key\":\"%s:%s\",\"active\":%s,\"severity\":\"warning\",\"message\":\"%s\"}",
        event_type, s_node_id, event_type, active ? "true" : "false", message);
    if (topic_len > 0 && (size_t)topic_len < sizeof(topic) &&
        payload_len > 0 && (size_t)payload_len < sizeof(payload) &&
        mqtt_service_publish(topic, payload, 1, 0) == ESP_OK) {
        *reported = active;
        *reported_valid = true;
    }
}

static void alarm_task(void *arg)
{
    (void)arg;
    sensor_snapshot_t snapshot = {0};
    for (;;) {
        bool snapshot_valid = sensor_manager_get_snapshot(&snapshot) == ESP_OK;
        if (snapshot_valid) {
            bool door_alarm = snapshot.door_open;
            if (snapshot.smoke_valid) {
                bool smoke_alarm = s_smoke_alarm ? snapshot.smoke_raw >= 1650.0f : snapshot.smoke_raw >= 1800.0f;
                if (smoke_alarm != s_smoke_alarm) {
                    s_smoke_alarm = smoke_alarm;
                    if (strcmp(s_node_id, "room-03") == 0) {
                        actuator_manager_set_relay(0, smoke_alarm);
                        ESP_LOGW(TAG, "MQ-2 smoke %s raw=%.0f; relay0=%s", smoke_alarm ? "alarm" : "recovered", snapshot.smoke_raw, smoke_alarm ? "on" : "off");
                    }
                }
            }
            if (door_alarm != s_door_alarm) {
                s_door_alarm = door_alarm;
                if (strcmp(s_node_id, "room-02") == 0) {
                    ESP_LOGW(TAG, "A3144E door %s", door_alarm ? "open" : "closed");
                }
            }
        }
        if (snapshot_valid && strcmp(s_node_id, "room-03") == 0 && snapshot.smoke_valid)
            report_alarm("smoke_alarm", "MQ-2 smoke threshold exceeded", s_smoke_alarm, &s_smoke_reported, &s_smoke_reported_valid);
        if (snapshot_valid && strcmp(s_node_id, "room-02") == 0)
            report_alarm("door_open", "Door is open", s_door_alarm, &s_door_reported, &s_door_reported_valid);
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

esp_err_t alarm_rules_init(const node_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;
    strlcpy(s_node_id, config->node_id, sizeof(s_node_id));
    if (xTaskCreate(alarm_task, "alarm_task", 3072, NULL, 6, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "initialized for %s", config->node_id);
    return ESP_OK;
}
