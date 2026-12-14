#include "command_handler.h"
#include <string.h>
#include "actuator_manager.h"
#include "cJSON.h"
#include "esp_log.h"
static const char *TAG = "commands";

esp_err_t command_handler_init(void)
{
    ESP_LOGI(TAG, "initialized: set_relay, set_pwm, set_leds");
    return ESP_OK;
}

esp_err_t command_handler_handle(const char *command_type, const char *payload, size_t payload_length)
{
    if (!command_type || !payload || payload_length == 0) return ESP_ERR_INVALID_ARG;
    cJSON *root = cJSON_ParseWithLength(payload, payload_length);
    if (!root) return ESP_ERR_INVALID_ARG;
    esp_err_t result = ESP_ERR_NOT_SUPPORTED;
    if (strcmp(command_type, "set_relay") == 0) {
        const cJSON *relay = cJSON_GetObjectItemCaseSensitive(root, "relay_index");
        const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(root, "enabled");
        result = cJSON_IsNumber(relay) && cJSON_IsBool(enabled) ? actuator_manager_set_relay(relay->valueint, cJSON_IsTrue(enabled)) : ESP_ERR_INVALID_ARG;
    } else if (strcmp(command_type, "set_pwm") == 0) {
        const cJSON *duty = cJSON_GetObjectItemCaseSensitive(root, "duty");
        result = cJSON_IsNumber(duty) ? actuator_manager_set_electromagnet((uint32_t)duty->valuedouble) : ESP_ERR_INVALID_ARG;
    } else if (strcmp(command_type, "set_leds") == 0) {
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(root, "red");
        const cJSON *g = cJSON_GetObjectItemCaseSensitive(root, "green");
        const cJSON *b = cJSON_GetObjectItemCaseSensitive(root, "blue");
        result = cJSON_IsNumber(r) && cJSON_IsNumber(g) && cJSON_IsNumber(b) ? actuator_manager_set_leds((uint8_t)r->valueint, (uint8_t)g->valueint, (uint8_t)b->valueint) : ESP_ERR_INVALID_ARG;
    }
    if (result != ESP_OK) ESP_LOGW(TAG, "command rejected: type=%s reason=%s", command_type, esp_err_to_name(result));
    cJSON_Delete(root);
    return result;
}
