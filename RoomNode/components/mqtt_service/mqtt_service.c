#include "mqtt_service.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "command_handler.h"
#include "esp_check.h"
#include "esp_log.h"
#include "mqtt_client.h"

static const char *TAG = "mqtt";
#define MQTT_TOPIC_SIZE 128
#define MQTT_PAYLOAD_SIZE 512

static esp_mqtt_client_handle_t s_client;
static bool s_connected;
static char s_command_topic[MQTT_TOPIC_SIZE];
static char s_ack_topic[MQTT_TOPIC_SIZE];
static char s_availability_topic[MQTT_TOPIC_SIZE];
static char s_incoming_topic[MQTT_TOPIC_SIZE];
static char s_incoming_payload[MQTT_PAYLOAD_SIZE];

static void handle_command(const char *payload, size_t payload_length)
{
    cJSON *root = cJSON_ParseWithLength(payload, payload_length);
    if (root == NULL) {
        ESP_LOGW(TAG, "discarding malformed command JSON");
        return;
    }

    const cJSON *command_id = cJSON_GetObjectItemCaseSensitive(root, "command_id");
    const cJSON *command_type = cJSON_GetObjectItemCaseSensitive(root, "command_type");
    const cJSON *command_payload = cJSON_GetObjectItemCaseSensitive(root, "payload");
    if (cJSON_IsString(command_id) && cJSON_IsString(command_type) &&
        command_id->valuestring != NULL && command_type->valuestring != NULL &&
        cJSON_IsObject(command_payload)) {
        char *body = cJSON_PrintUnformatted(command_payload);
        esp_err_t result = body == NULL ? ESP_ERR_NO_MEM :
                           command_handler_handle(command_type->valuestring, body, strlen(body));
        cJSON_free(body);

        cJSON *ack = cJSON_CreateObject();
        if (ack != NULL) {
            cJSON_AddStringToObject(ack, "command_id", command_id->valuestring);
            cJSON_AddStringToObject(ack, "status", result == ESP_OK ? "succeeded" : "failed");
            cJSON_AddStringToObject(ack, "error", esp_err_to_name(result));
            char *ack_payload = cJSON_PrintUnformatted(ack);
            if (ack_payload != NULL) {
                mqtt_service_publish(s_ack_topic, ack_payload, 1, 0);
                cJSON_free(ack_payload);
            }
            cJSON_Delete(ack);
        }
    }

    cJSON_Delete(root);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)handler_args;
    (void)base;
    esp_mqtt_event_handle_t event = event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        ESP_LOGI(TAG, "connected");
        esp_mqtt_client_subscribe(s_client, s_command_topic, 1);
        mqtt_service_publish(s_availability_topic, "online", 1, 1);
        break;
    case MQTT_EVENT_DISCONNECTED:
        s_connected = false;
        ESP_LOGW(TAG, "disconnected; client will retry");
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "client error");
        break;
    case MQTT_EVENT_DATA:
        if (event->current_data_offset == 0) {
            if (event->topic_len <= 0 || (size_t)event->topic_len >= sizeof(s_incoming_topic) ||
                event->total_data_len <= 0 || (size_t)event->total_data_len >= sizeof(s_incoming_payload)) {
                break;
            }
            memcpy(s_incoming_topic, event->topic, (size_t)event->topic_len);
            s_incoming_topic[event->topic_len] = '\0';
        }
        if (strcmp(s_incoming_topic, s_command_topic) == 0 &&
            event->current_data_offset >= 0 && event->data_len >= 0 &&
            (size_t)event->current_data_offset + (size_t)event->data_len < sizeof(s_incoming_payload)) {
            memcpy(s_incoming_payload + event->current_data_offset, event->data, (size_t)event->data_len);
            if (event->current_data_offset + event->data_len == event->total_data_len) {
                s_incoming_payload[event->total_data_len] = '\0';
                handle_command(s_incoming_payload, event->total_data_len);
            }
        }
        break;
    default:
        break;
    }
}

esp_err_t mqtt_service_start(const node_config_t *config)
{
    if (config == NULL || config->mqtt_uri[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_client != NULL) {
        return ESP_OK;
    }

    int command_length = snprintf(s_command_topic, sizeof(s_command_topic),
                                  "home/v1/nodes/%s/commands", config->node_id);
    int ack_length = snprintf(s_ack_topic, sizeof(s_ack_topic),
                              "home/v1/nodes/%s/acks", config->node_id);
    int availability_length = snprintf(s_availability_topic, sizeof(s_availability_topic),
                                       "home/v1/nodes/%s/availability", config->node_id);
    if (command_length <= 0 || (size_t)command_length >= sizeof(s_command_topic) ||
        ack_length <= 0 || (size_t)ack_length >= sizeof(s_ack_topic) ||
        availability_length <= 0 || (size_t)availability_length >= sizeof(s_availability_topic)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_mqtt_client_config_t mqtt_config = {
        .broker.address.uri = config->mqtt_uri,
        .network.disable_auto_reconnect = false,
        .credentials.username = config->mqtt_username[0] == '\0' ? NULL : config->mqtt_username,
        .credentials.client_id = config->node_id,
        .credentials.authentication.password = config->mqtt_password[0] == '\0' ? NULL : config->mqtt_password,
        .session.last_will.topic = s_availability_topic,
        .session.last_will.msg = "offline",
        .session.last_will.qos = 1,
        .session.last_will.retain = true,
    };
    s_client = esp_mqtt_client_init(&mqtt_config);
    if (s_client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL), TAG, "register event failed");
    return esp_mqtt_client_start(s_client);
}

esp_err_t mqtt_service_publish(const char *topic, const char *payload, int qos, int retain)
{
    if (s_client == NULL || topic == NULL || payload == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_mqtt_client_publish(s_client, topic, payload, 0, qos, retain) < 0 ? ESP_FAIL : ESP_OK;
}

bool mqtt_service_is_connected(void) { return s_connected; }
