#include "cadencia_gateway_nvs.h"

#include <stddef.h>

#include "esp_crc.h"
#include "nvs.h"

#define GATEWAY_WAKE_NAMESPACE "tecla_gateway"
#define GATEWAY_WAKE_KEY "wake_s_v1"
#define GATEWAY_WAKE_MAGIC UINT32_C(0x5443574B)
#define GATEWAY_WAKE_VERSION 1U

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t version;
    uint8_t reserved[3];
    uint32_t firmware_node_id;
    uint32_t interval_seconds;
    uint32_t crc32;
} gateway_wake_record_t;

static bool interval_is_valid(uint32_t seconds)
{
    return seconds >= TECLA_NODE_GATEWAY_WAKE_MIN_SECONDS &&
        seconds <= TECLA_NODE_GATEWAY_WAKE_MAX_SECONDS;
}

static uint32_t record_crc(const gateway_wake_record_t *record)
{
    return esp_crc32_le(0U, (const uint8_t *)record,
        offsetof(gateway_wake_record_t, crc32));
}

esp_err_t tecla_node_gateway_wake_nvs_load(
    uint32_t firmware_node_id, uint32_t *interval_seconds_out, bool *found_out)
{
    if (firmware_node_id == 0U || interval_seconds_out == NULL ||
        found_out == NULL) return ESP_ERR_INVALID_ARG;
    *found_out = false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(GATEWAY_WAKE_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    size_t record_size = 0U;
    err = nvs_get_blob(handle, GATEWAY_WAKE_KEY, NULL, &record_size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(handle);
        return ESP_OK;
    }
    if (err != ESP_OK) {
        nvs_close(handle);
        return err;
    }
    if (record_size != sizeof(gateway_wake_record_t)) {
        nvs_close(handle);
        return ESP_ERR_INVALID_SIZE;
    }

    gateway_wake_record_t record;
    err = nvs_get_blob(handle, GATEWAY_WAKE_KEY, &record, &record_size);
    nvs_close(handle);
    if (err != ESP_OK) return err;
    if (record.magic != GATEWAY_WAKE_MAGIC ||
        record.version != GATEWAY_WAKE_VERSION ||
        record.crc32 != record_crc(&record) ||
        !interval_is_valid(record.interval_seconds))
        return ESP_ERR_INVALID_CRC;
    if (record.firmware_node_id != firmware_node_id) return ESP_OK;

    *interval_seconds_out = record.interval_seconds;
    *found_out = true;
    return ESP_OK;
}

esp_err_t tecla_node_gateway_wake_nvs_save(
    uint32_t firmware_node_id, uint32_t interval_seconds)
{
    if (firmware_node_id == 0U || !interval_is_valid(interval_seconds))
        return ESP_ERR_INVALID_ARG;
    gateway_wake_record_t record = {
        .magic = GATEWAY_WAKE_MAGIC,
        .version = GATEWAY_WAKE_VERSION,
        .firmware_node_id = firmware_node_id,
        .interval_seconds = interval_seconds,
    };
    record.crc32 = record_crc(&record);

    nvs_handle_t handle;
    esp_err_t err = nvs_open(GATEWAY_WAKE_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(handle, GATEWAY_WAKE_KEY, &record, sizeof(record));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
