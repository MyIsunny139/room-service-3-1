#pragma once

#include <stdint.h>

#define NODE_CONFIG_TEXT_SIZE 64

typedef struct {
    char node_id[NODE_CONFIG_TEXT_SIZE];
    char room_name[NODE_CONFIG_TEXT_SIZE];
    char wifi_ssid[NODE_CONFIG_TEXT_SIZE];
    char wifi_password[NODE_CONFIG_TEXT_SIZE];
    char mqtt_uri[NODE_CONFIG_TEXT_SIZE];
    char mqtt_username[NODE_CONFIG_TEXT_SIZE];
    char mqtt_password[NODE_CONFIG_TEXT_SIZE];
    uint32_t telemetry_period_ms;
    uint32_t heartbeat_period_ms;
} node_config_t;

const node_config_t *node_config_get(void);
