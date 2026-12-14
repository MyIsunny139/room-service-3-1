#include "node_config.h"

#include "sdkconfig.h"

static const node_config_t s_config = {
    .node_id = CONFIG_ROOM_NODE_ID,
    .room_name = CONFIG_ROOM_NODE_ROOM_NAME,
    .wifi_ssid = CONFIG_ROOM_NODE_WIFI_SSID,
    .wifi_password = CONFIG_ROOM_NODE_WIFI_PASSWORD,
    .mqtt_uri = CONFIG_ROOM_NODE_MQTT_URI,
    .mqtt_username = CONFIG_ROOM_NODE_MQTT_USERNAME,
    .mqtt_password = CONFIG_ROOM_NODE_MQTT_PASSWORD,
    .telemetry_period_ms = CONFIG_ROOM_NODE_TELEMETRY_PERIOD_MS,
    .heartbeat_period_ms = CONFIG_ROOM_NODE_HEARTBEAT_PERIOD_MS,
};

const node_config_t *node_config_get(void)
{
    return &s_config;
}
