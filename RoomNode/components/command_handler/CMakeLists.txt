idf_component_register(SRCS "command_handler.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_common json log actuator_manager)
