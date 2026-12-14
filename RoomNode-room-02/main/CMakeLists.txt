idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_system freertos json log nvs_flash node_config network_manager
                             mqtt_service sensor_manager actuator_manager alarm_rules command_handler)
