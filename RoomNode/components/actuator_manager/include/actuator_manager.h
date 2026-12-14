#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "node_config.h"
esp_err_t actuator_manager_init(const node_config_t *config);
esp_err_t actuator_manager_set_relay(int relay_index, bool enabled);
esp_err_t actuator_manager_set_electromagnet(uint32_t duty);
esp_err_t actuator_manager_set_leds(uint8_t red, uint8_t green, uint8_t blue);
