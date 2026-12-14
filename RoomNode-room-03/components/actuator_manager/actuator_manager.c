#include "actuator_manager.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#include "esp_rom_sys.h"
#include "hardware_config.h"
#include <string.h>

static const char *TAG = "actuators";
static bool s_ready;
static bool s_magnet_enabled;
static bool s_strip_enabled;
static rmt_channel_handle_t s_rmt_channel;
static const gpio_num_t s_relays[] = {PIN_RELAY_0};

static esp_err_t ws2812_send(const uint8_t *data, size_t length)
{
    rmt_bytes_encoder_config_t encoder_cfg = {
        .bit0 = {.duration0 = 4, .level0 = 1, .duration1 = 9, .level1 = 0},
        .bit1 = {.duration0 = 8, .level0 = 1, .duration1 = 5, .level1 = 0},
        .flags.msb_first = 1,
    };
    rmt_encoder_handle_t encoder = NULL;
    esp_err_t err = rmt_new_bytes_encoder(&encoder_cfg, &encoder);
    if (err != ESP_OK) return err;
    rmt_transmit_config_t tx_cfg = {.loop_count = 0};
    err = rmt_transmit(s_rmt_channel, encoder, data, length, &tx_cfg);
    if (err == ESP_OK) err = rmt_tx_wait_all_done(s_rmt_channel, pdMS_TO_TICKS(100));
    rmt_del_encoder(encoder);
    esp_rom_delay_us(80);
    return err;
}
esp_err_t actuator_manager_init(const node_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;
    s_magnet_enabled = strcmp(config->node_id, "room-01") == 0;
    s_strip_enabled = s_magnet_enabled;
    gpio_config_t relay_cfg = {
        .pin_bit_mask = 1ULL << PIN_RELAY_0,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&relay_cfg), TAG, "relay gpio init failed");
    gpio_set_level(PIN_RELAY_0, RELAY_ACTIVE_LEVEL ? 0 : 1);

    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "pwm timer init failed");
    ledc_channel_config_t channel = {
        .gpio_num = PIN_ELECTROMAGNET,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel), TAG, "pwm channel init failed");

    if (s_strip_enabled) {
    gpio_config_t led_cfg = {
        .pin_bit_mask = 1ULL << PIN_WS2812,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&led_cfg), TAG, "ws2812 gpio init failed");
    gpio_set_level(PIN_WS2812, 0);
    rmt_tx_channel_config_t rmt_cfg = {
        .gpio_num = PIN_WS2812,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000,
        .mem_block_symbols = 48,
        .trans_queue_depth = 1,
        .flags.invert_out = false,
        .flags.with_dma = false,
    };
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&rmt_cfg, &s_rmt_channel), TAG, "WS2812 RMT init failed");
    ESP_RETURN_ON_ERROR(rmt_enable(s_rmt_channel), TAG, "WS2812 RMT enable failed");
    }
    s_ready = true;
    ESP_LOGI(TAG, "relay GPIO%d, electromagnet PWM GPIO%d, WS2812 GPIO%d x%d", PIN_RELAY_0, PIN_ELECTROMAGNET, PIN_WS2812, WS2812_COUNT);
    return ESP_OK;
}

esp_err_t actuator_manager_set_relay(int relay_index, bool enabled)
{
    if (!s_ready || relay_index < 0 || relay_index >= (int)(sizeof(s_relays) / sizeof(s_relays[0]))) return ESP_ERR_INVALID_ARG;
    return gpio_set_level(s_relays[relay_index], enabled ? RELAY_ACTIVE_LEVEL : !RELAY_ACTIVE_LEVEL);
}

esp_err_t actuator_manager_set_electromagnet(uint32_t duty)
{
    if (!s_ready || !s_magnet_enabled || duty > 1023) return ESP_ERR_INVALID_ARG;
    return ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty) == ESP_OK ?
           ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0) : ESP_FAIL;
}

esp_err_t actuator_manager_set_leds(uint8_t red, uint8_t green, uint8_t blue)
{
    if (!s_ready || !s_strip_enabled) return ESP_ERR_NOT_SUPPORTED;

    uint8_t frame[WS2812_COUNT * 3];
    for (int i = 0; i < WS2812_COUNT; ++i) { frame[i * 3] = green; frame[i * 3 + 1] = red; frame[i * 3 + 2] = blue; }
    return ws2812_send(frame, sizeof(frame));

}




