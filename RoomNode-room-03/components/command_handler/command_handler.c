#include "command_handler.h"

#include <string.h>

#include "actuator_manager.h"
#include "cJSON.h"
#include "esp_log.h"

static const char *TAG = "commands";

esp_err_t command_handler_init(void)
{
    ESP_LOGI(TAG, "initialized");
    return ESP_OK;
}

esp_err_t command_handler_handle(const char *command_type, const char *payload, size_t payload_length)
{
    if (command_type == NULL || payload == NULL || payload_length == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_ParseWithLength(payload, payload_length);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = ESP_ERR_NOT_SUPPORTED;
    if (strcmp(command_type, "set_relay") == 0) {
        const cJSON *relay = cJSON_GetObjectItemCaseSensitive(root, "relay_index");
        const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(root, "enabled");
        if (cJSON_IsNumber(relay) && cJSON_IsBool(enabled)) {
            result = actuator_manager_set_relay(relay->valueint, cJSON_IsTrue(enabled));
        } else {
            result = ESP_ERR_INVALID_ARG;
        }
    }

    if (result != ESP_OK) {
        ESP_LOGW(TAG, "command rejected: type=%s reason=%s", command_type, esp_err_to_name(result));
    }
    cJSON_Delete(root);
    return result;
}
