#include "actuator_manager.h"

#include "esp_log.h"

static const char *TAG = "actuators";

esp_err_t actuator_manager_init(const node_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    /* Relay GPIO mapping is intentionally left unconfigured until board wiring is fixed. */
    ESP_LOGI(TAG, "initialized for %s; relay pins pending hardware mapping", config->node_id);
    return ESP_OK;
}

esp_err_t actuator_manager_set_relay(int relay_index, bool enabled)
{
    (void)relay_index;
    (void)enabled;
    return ESP_ERR_NOT_SUPPORTED;
}
