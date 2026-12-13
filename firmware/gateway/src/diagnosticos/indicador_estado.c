#include "indicador_estado.h"

#if defined(CONFIG_TECLA_GATEWAY_STATUS_LED_ENABLE) && \
    CONFIG_TECLA_GATEWAY_STATUS_LED_ENABLE

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#ifndef CONFIG_TECLA_GATEWAY_STATUS_LED_BRIGHTNESS
#define CONFIG_TECLA_GATEWAY_STATUS_LED_BRIGHTNESS 64
#endif

#define STATUS_LED_GPIO GPIO_NUM_27
#define STATUS_LED_RESOLUTION_HZ 10000000U
#define STATUS_LED_REFRESH_MS 50U
#define STATUS_LED_ACTIVITY_MS 180U
#define STATUS_LED_API_FRESH_MS 300000U

static const char *TAG = "gateway_status_led";

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} led_color_t;

typedef struct {
    tecla_gateway_status_led_state_t state;
} state_message_t;

typedef struct {
    tecla_gateway_status_led_activity_t activity;
} activity_message_t;

static rmt_channel_handle_t tx_channel;
static rmt_encoder_handle_t bytes_encoder;
static QueueHandle_t state_queue;
static QueueHandle_t activity_queue;
static bool output_failed;
static uint8_t tx_payload[3];

static led_color_t color_for_state(tecla_gateway_status_led_state_t state,
                                   uint64_t elapsed_ms)
{
    const uint64_t phase = elapsed_ms % 2000U;
    const led_color_t off = {0U, 0U, 0U};
    switch (state) {
    case TECLA_GATEWAY_LED_BOOTING:
        return (phase < 180U) ? (led_color_t){0U, 0U, 255U} : off;
    case TECLA_GATEWAY_LED_WIFI_CONNECTING:
        return (phase < 120U || (phase >= 280U && phase < 400U))
            ? (led_color_t){255U, 90U, 0U} : off;
    case TECLA_GATEWAY_LED_WIFI_OFFLINE:
        return (phase < 140U || (phase >= 300U && phase < 440U))
            ? (led_color_t){255U, 0U, 0U} : off;
    case TECLA_GATEWAY_LED_LOCAL_ONLY:
        return (led_color_t){120U, 0U, 180U};
    case TECLA_GATEWAY_LED_API_WAITING:
        return (phase < 160U) ? (led_color_t){255U, 150U, 0U} : off;
    case TECLA_GATEWAY_LED_API_READY:
        return (led_color_t){0U, 255U, 0U};
    case TECLA_GATEWAY_LED_API_REJECTED:
        return (phase < 100U || (phase >= 220U && phase < 320U) ||
                (phase >= 440U && phase < 540U))
            ? (led_color_t){255U, 150U, 0U} : off;
    case TECLA_GATEWAY_LED_API_UNAVAILABLE:
        return (phase < 140U || (phase >= 300U && phase < 440U))
            ? (led_color_t){190U, 0U, 255U} : off;
    default:
        return off;
    }
}

static bool color_equal(led_color_t left, led_color_t right)
{
    return left.red == right.red && left.green == right.green &&
           left.blue == right.blue;
}

static esp_err_t write_color(led_color_t color)
{
    const uint8_t brightness = (uint8_t)CONFIG_TECLA_GATEWAY_STATUS_LED_BRIGHTNESS;
    // WS2812B recibe los bytes en orden verde, rojo, azul (GRB).
    tx_payload[0] = (uint8_t)(((uint16_t)color.green * brightness) / 255U);
    tx_payload[1] = (uint8_t)(((uint16_t)color.red * brightness) / 255U);
    tx_payload[2] = (uint8_t)(((uint16_t)color.blue * brightness) / 255U);
    const rmt_transmit_config_t transmit_config = {0};
    esp_err_t err = rmt_transmit(tx_channel, bytes_encoder, tx_payload,
                                 sizeof(tx_payload), &transmit_config);
    if (err != ESP_OK) return err;
    // El payload estático sigue válido hasta que termina cada transmisión RMT.
    return rmt_tx_wait_all_done(tx_channel, 100);
}

static void status_led_task(void *arg)
{
    (void)arg;
    tecla_gateway_status_led_state_t current_state = TECLA_GATEWAY_LED_BOOTING;
    uint64_t state_since_us = 0U;
    uint64_t activity_until_us = 0U;
    tecla_gateway_status_led_activity_t current_activity =
        TECLA_GATEWAY_LED_ACTIVITY_NODE_FRAME;
    bool activity_active = false;
    led_color_t last_color = {1U, 1U, 1U};

    for (;;) {
        state_message_t state_msg;
        if (xQueueReceive(state_queue, &state_msg, 0U) == pdTRUE) {
            current_state = state_msg.state;
            state_since_us = (uint64_t)esp_timer_get_time();
        }

        activity_message_t activity_msg;
        if (xQueueReceive(activity_queue, &activity_msg, 0U) == pdTRUE) {
            current_activity = activity_msg.activity;
            activity_until_us = (uint64_t)esp_timer_get_time() +
                ((uint64_t)STATUS_LED_ACTIVITY_MS * 1000U);
            activity_active = true;
        }

        const uint64_t now_us = (uint64_t)esp_timer_get_time();
        if (activity_active && now_us >= activity_until_us)
            activity_active = false;

        if (current_state == TECLA_GATEWAY_LED_API_READY && state_since_us != 0U &&
            now_us - state_since_us > ((uint64_t)STATUS_LED_API_FRESH_MS * 1000U)) {
            // El verde significa que hubo una respuesta HTTP 2xx reciente.
            current_state = TECLA_GATEWAY_LED_API_WAITING;
            state_since_us = now_us;
        }

        const uint64_t elapsed_ms = state_since_us == 0U ? 0U
            : (now_us - state_since_us) / 1000U;
        led_color_t color = color_for_state(current_state, elapsed_ms);
        if (activity_active) {
            color = current_activity == TECLA_GATEWAY_LED_ACTIVITY_HTTP_REQUEST
                ? (led_color_t){0U, 70U, 255U}
                : (led_color_t){0U, 220U, 220U};
        }

        if (!output_failed && !color_equal(color, last_color)) {
            const esp_err_t err = write_color(color);
            if (err != ESP_OK) {
                output_failed = true;
                ESP_LOGW(TAG, "El LED de estado dejó de responder (%s); el gateway continúa",
                         esp_err_to_name(err));
            } else {
                last_color = color;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(STATUS_LED_REFRESH_MS));
    }
}

static void release_resources(void)
{
    if (bytes_encoder != NULL) {
        (void)rmt_del_encoder(bytes_encoder);
        bytes_encoder = NULL;
    }
    if (tx_channel != NULL) {
        (void)rmt_disable(tx_channel);
        (void)rmt_del_channel(tx_channel);
        tx_channel = NULL;
    }
    if (state_queue != NULL) {
        vQueueDelete(state_queue);
        state_queue = NULL;
    }
    if (activity_queue != NULL) {
        vQueueDelete(activity_queue);
        activity_queue = NULL;
    }
}

esp_err_t tecla_gateway_status_led_init(void)
{
    state_queue = xQueueCreate(1U, sizeof(state_message_t));
    activity_queue = xQueueCreate(1U, sizeof(activity_message_t));
    if (state_queue == NULL || activity_queue == NULL) {
        release_resources();
        return ESP_ERR_NO_MEM;
    }

    const rmt_tx_channel_config_t channel_config = {
        .gpio_num = STATUS_LED_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = STATUS_LED_RESOLUTION_HZ,
        .mem_block_symbols = 64U,
        .trans_queue_depth = 1U,
    };
    esp_err_t err = rmt_new_tx_channel(&channel_config, &tx_channel);
    if (err != ESP_OK) {
        release_resources();
        return err;
    }

    const rmt_bytes_encoder_config_t encoder_config = {
        .bit0 = {.val = 4U | (1U << 15U) | (8U << 16U)},
        .bit1 = {.val = 8U | (1U << 15U) | (4U << 16U)},
        .flags = {.msb_first = 1U},
    };
    err = rmt_new_bytes_encoder(&encoder_config, &bytes_encoder);
    if (err != ESP_OK) {
        release_resources();
        return err;
    }
    err = rmt_enable(tx_channel);
    if (err != ESP_OK) {
        release_resources();
        return err;
    }

    const state_message_t initial_state = {.state = TECLA_GATEWAY_LED_BOOTING};
    (void)xQueueOverwrite(state_queue, &initial_state);
    if (xTaskCreate(status_led_task, "gateway_status_led", 2048U, NULL,
                    2U, NULL) != pdPASS) {
        release_resources();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void tecla_gateway_status_led_set_state(tecla_gateway_status_led_state_t state)
{
    if (state_queue == NULL || state < TECLA_GATEWAY_LED_BOOTING ||
        state > TECLA_GATEWAY_LED_API_UNAVAILABLE) return;
    const state_message_t message = {.state = state};
    (void)xQueueOverwrite(state_queue, &message);
}

void tecla_gateway_status_led_show_activity(
    tecla_gateway_status_led_activity_t activity)
{
    if (activity_queue == NULL ||
        (activity != TECLA_GATEWAY_LED_ACTIVITY_NODE_FRAME &&
         activity != TECLA_GATEWAY_LED_ACTIVITY_HTTP_REQUEST)) return;
    const activity_message_t message = {.activity = activity};
    (void)xQueueOverwrite(activity_queue, &message);
}

#else

esp_err_t tecla_gateway_status_led_init(void)
{
    return ESP_OK;
}

void tecla_gateway_status_led_set_state(tecla_gateway_status_led_state_t state)
{
    (void)state;
}

void tecla_gateway_status_led_show_activity(
    tecla_gateway_status_led_activity_t activity)
{
    (void)activity;
}

#endif
