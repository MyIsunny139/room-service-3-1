idf_component_register(SRCS "sensor_manager.c"
                    INCLUDE_DIRS "include"
                    REQUIRES dht freertos log node_config driver esp_adc esp_timer)

