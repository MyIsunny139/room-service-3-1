#pragma once

#include "esp_err.h"
#include "node_config.h"

esp_err_t mqtt_service_start(const node_config_t *config);
esp_err_t mqtt_service_publish(const char *topic, const char *payload, int qos, int retain);
