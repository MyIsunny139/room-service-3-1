idf_component_register(SRCS "alarm_rules.c"
                    INCLUDE_DIRS "include"
                    REQUIRES freertos log node_config sensor_manager actuator_manager mqtt_service)
