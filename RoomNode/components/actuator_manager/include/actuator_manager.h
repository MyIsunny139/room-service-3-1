#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "node_config.h"

esp_err_t actuator_manager_init(const node_config_t *config);
esp_err_t actuator_manager_set_relay(int relay_index, bool enabled);
