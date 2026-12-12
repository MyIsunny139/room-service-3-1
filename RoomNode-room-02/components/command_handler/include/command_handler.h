#pragma once

#include <stddef.h>

#include "esp_err.h"

esp_err_t command_handler_init(void);
esp_err_t command_handler_handle(const char *command_type, const char *payload, size_t payload_length);
