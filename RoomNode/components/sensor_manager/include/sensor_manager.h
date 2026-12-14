#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "node_config.h"

typedef struct {
    float temperature_c;
    float humidity_percent;
    float light_lux;
    float smoke_raw;
    bool temperature_valid;
    bool humidity_valid;
    bool light_valid;
    bool smoke_valid;
    bool motion_active;
    bool door_open;
} sensor_snapshot_t;

esp_err_t sensor_manager_init(const node_config_t *config);
esp_err_t sensor_manager_get_snapshot(sensor_snapshot_t *snapshot);
