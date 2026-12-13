#include "envio_espnow_gateway.h"

#include <stdbool.h>

#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_now.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "espnow_tx_gate.h"

#define ESPNOW_TX_CALLBACK_TIMEOUT_MS 500U

static const char *TAG = "gateway_radio_tx";
static QueueHandle_t s_status_queue;
static SemaphoreHandle_t s_send_mutex;
static tecla_espnow_tx_gate_t s_tx_gate;
static bool s_ready;

static void record_send_callback(esp_now_send_status_t status)
{
    if (s_status_queue != NULL)
        (void)xQueueSend(s_status_queue, &status, 0U);
}

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
static void send_callback(const esp_now_send_info_t *tx_info,
                          esp_now_send_status_t status)
{
    (void)tx_info;
    record_send_callback(status);
}
#else
static void send_callback(const uint8_t *mac_addr,
                          esp_now_send_status_t status)
{
    (void)mac_addr;
    record_send_callback(status);
}
#endif

esp_err_t tecla_gateway_espnow_tx_start(void)
{
    if (s_ready) return ESP_ERR_INVALID_STATE;

    s_status_queue = xQueueCreate(1U, sizeof(esp_now_send_status_t));
    s_send_mutex = xSemaphoreCreateMutex();
    if (s_status_queue == NULL || s_send_mutex == NULL) {
        if (s_status_queue != NULL) vQueueDelete(s_status_queue);
        if (s_send_mutex != NULL) vSemaphoreDelete(s_send_mutex);
        s_status_queue = NULL;
        s_send_mutex = NULL;
        return ESP_ERR_NO_MEM;
    }

    tecla_espnow_tx_gate_init(&s_tx_gate);
    const esp_err_t err = esp_now_register_send_cb(send_callback);
    if (err != ESP_OK) {
        vQueueDelete(s_status_queue);
        vSemaphoreDelete(s_send_mutex);
        s_status_queue = NULL;
        s_send_mutex = NULL;
        return err;
    }
    s_ready = true;
    return ESP_OK;
}

// El callback solo informa el resultado de radio a nivel MAC. El ACK de
// aplicación se maneja por separado.
esp_err_t tecla_gateway_espnow_tx_send_and_wait(
    const uint8_t destination_mac[6], const uint8_t *frame, size_t frame_len)
{
    if (destination_mac == NULL || frame == NULL || frame_len == 0U ||
        frame_len > ESP_NOW_MAX_DATA_LEN || !s_ready || s_send_mutex == NULL ||
        s_status_queue == NULL) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(s_send_mutex,
            pdMS_TO_TICKS(ESPNOW_TX_CALLBACK_TIMEOUT_MS * 2U)) != pdTRUE)
        return ESP_ERR_TIMEOUT;

    if (tecla_espnow_tx_gate_is_in_flight(&s_tx_gate)) {
        esp_now_send_status_t previous_status = ESP_NOW_SEND_FAIL;
        if (xQueueReceive(s_status_queue, &previous_status,
                pdMS_TO_TICKS(ESPNOW_TX_CALLBACK_TIMEOUT_MS)) != pdTRUE) {
            xSemaphoreGive(s_send_mutex);
            return ESP_ERR_TIMEOUT;
        }
        bool previous_succeeded = false;
        if (!tecla_espnow_tx_gate_complete(&s_tx_gate,
                previous_status == ESP_NOW_SEND_SUCCESS) ||
            !tecla_espnow_tx_gate_finish(&s_tx_gate, &previous_succeeded)) {
            xSemaphoreGive(s_send_mutex);
            return ESP_ERR_INVALID_STATE;
        }
        ESP_LOGD(TAG, "Callback tardío previo (%s); continúa la trama actual",
                 previous_succeeded ? "MAC OK" : "MAC falló");
    } else {
        esp_now_send_status_t stale_status;
        while (xQueueReceive(s_status_queue, &stale_status, 0U) == pdTRUE) {}
    }

    if (!tecla_espnow_tx_gate_begin(&s_tx_gate)) {
        xSemaphoreGive(s_send_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    const esp_err_t enqueue_err = esp_now_send(destination_mac, frame, frame_len);
    if (enqueue_err != ESP_OK) {
        (void)tecla_espnow_tx_gate_cancel(&s_tx_gate);
        xSemaphoreGive(s_send_mutex);
        return enqueue_err;
    }

    esp_now_send_status_t status = ESP_NOW_SEND_FAIL;
    if (xQueueReceive(s_status_queue, &status,
            pdMS_TO_TICKS(ESPNOW_TX_CALLBACK_TIMEOUT_MS)) != pdTRUE) {
        xSemaphoreGive(s_send_mutex);
        return ESP_ERR_TIMEOUT;
    }
    bool succeeded = false;
    const bool completed = tecla_espnow_tx_gate_complete(&s_tx_gate,
        status == ESP_NOW_SEND_SUCCESS) &&
        tecla_espnow_tx_gate_finish(&s_tx_gate, &succeeded);
    xSemaphoreGive(s_send_mutex);
    if (!completed) return ESP_ERR_INVALID_STATE;
    return succeeded ? ESP_OK : ESP_FAIL;
}
