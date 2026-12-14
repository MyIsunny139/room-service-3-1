#include "sensor_manager.h"

#include "dht.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hardware_config.h"
#include "sdkconfig.h"
#include <string.h>

static const char *TAG = "sensors";
static sensor_snapshot_t s_snapshot;
static SemaphoreHandle_t s_lock;
static uint32_t s_period_ms;
static bool s_room01;
static bool s_room02;
static bool s_room03;
static bool s_i2c_ready;
static bool s_adc_ready;
static int64_t s_smoke_warmup_until_us;
static adc_oneshot_unit_handle_t s_adc;

static void set_input(gpio_num_t pin, bool pullup)
{
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
}

static void bh1750_init(void)
{
    i2c_config_t cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
        .clk_flags = 0,
    };
    if (i2c_param_config(I2C_NUM_0, &cfg) == ESP_OK &&
        i2c_driver_install(I2C_NUM_0, cfg.mode, 0, 0, 0) == ESP_OK) {
        uint8_t command = 0x10; /* continuous high-resolution mode */
        if (i2c_master_write_to_device(I2C_NUM_0, 0x23, &command, 1, pdMS_TO_TICKS(100)) == ESP_OK) {
            s_i2c_ready = true;
        }
    }
    if (!s_i2c_ready) ESP_LOGW(TAG, "BH1750 unavailable on I2C SDA=%d SCL=%d", PIN_I2C_SDA, PIN_I2C_SCL);
}

static bool bh1750_read(float *lux)
{
    uint8_t data[2];
    if (!s_i2c_ready || i2c_master_read_from_device(I2C_NUM_0, 0x23, data, sizeof(data), pdMS_TO_TICKS(100)) != ESP_OK) return false;
    *lux = (((uint16_t)data[0] << 8) | data[1]) / 1.2f;
    return true;
}

static void mq2_init(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK) return;
    adc_oneshot_chan_cfg_t chan_cfg = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_oneshot_config_channel(s_adc, ADC_CHANNEL_1, &chan_cfg) == ESP_OK) s_adc_ready = true;
}

static bool mq2_read(float *raw)
{
    int value = 0;
    if (!s_adc_ready || adc_oneshot_read(s_adc, ADC_CHANNEL_1, &value) != ESP_OK) return false;
    *raw = (float)value;
    return true;
}

static void update_snapshot(void)
{
    float humidity = 0.0f, temperature = 0.0f;
    esp_err_t dht_err = ESP_FAIL;
#if CONFIG_ROOM_NODE_DHT11_ENABLED
    for (int attempt = 0; attempt < CONFIG_ROOM_NODE_DHT11_READ_RETRIES; ++attempt) {
        dht_err = dht_read_float_data(DHT_TYPE_DHT11, PIN_DHT11, &humidity, &temperature);
        if (dht_err == ESP_OK) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
#endif
    float lux = 0.0f, smoke = 0.0f;
    bool light_ok = s_room01 && bh1750_read(&lux);
    bool smoke_ok = s_room03 && esp_timer_get_time() >= s_smoke_warmup_until_us && mq2_read(&smoke);
    bool motion = s_room01 && gpio_get_level(PIN_MOTION) != 0;
    bool door = s_room02 && gpio_get_level(PIN_DOOR_HALL) != 0; /* A3144E active-low with pull-up */

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    s_snapshot.temperature_valid = dht_err == ESP_OK;
    s_snapshot.humidity_valid = dht_err == ESP_OK;
    if (dht_err == ESP_OK) { s_snapshot.temperature_c = temperature; s_snapshot.humidity_percent = humidity; }
    s_snapshot.light_valid = light_ok;
    s_snapshot.light_lux = lux;
    s_snapshot.smoke_valid = smoke_ok;
    s_snapshot.smoke_raw = smoke;
    s_snapshot.motion_active = motion;
    s_snapshot.door_open = door;
    xSemaphoreGive(s_lock);
}

static void sensor_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1200));
    for (;;) { update_snapshot(); vTaskDelay(pdMS_TO_TICKS(s_period_ms)); }
}

esp_err_t sensor_manager_init(const node_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;
    s_period_ms = config->telemetry_period_ms;
    s_room01 = strcmp(config->node_id, "room-01") == 0;
    s_room02 = strcmp(config->node_id, "room-02") == 0;
    s_room03 = strcmp(config->node_id, "room-03") == 0;
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    s_snapshot = (sensor_snapshot_t){0};
    set_input(PIN_MOTION, false);
    set_input(PIN_DOOR_HALL, true);
    if (s_room01) bh1750_init();
    if (s_room03) { mq2_init(); s_smoke_warmup_until_us = esp_timer_get_time() + 60000000LL; }
    if (xTaskCreate(sensor_task, "sensor_task", 4096, NULL, 5, NULL) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "DHT11 GPIO%d; room=%s motion GPIO%d door GPIO%d BH1750=%d MQ2=%d", PIN_DHT11, config->node_id, PIN_MOTION, PIN_DOOR_HALL, s_i2c_ready, s_adc_ready);
    return ESP_OK;
}

esp_err_t sensor_manager_get_snapshot(sensor_snapshot_t *snapshot)
{
    if (!snapshot || !s_lock) return ESP_ERR_INVALID_STATE;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) return ESP_ERR_TIMEOUT;
    *snapshot = s_snapshot;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}
