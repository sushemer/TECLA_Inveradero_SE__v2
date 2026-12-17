#ifndef TECLA_NODE_IDENTITY_H
#define TECLA_NODE_IDENTITY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TECLA_NODE_IDENTITY_RECORD_SIZE 13U

typedef enum {
    TECLA_IDENTITY_IO_OK = 0,
    TECLA_IDENTITY_IO_NOT_FOUND,
    TECLA_IDENTITY_IO_ERROR,
} tecla_identity_io_result_t;

typedef enum {
    TECLA_IDENTITY_OK = 0,
    TECLA_IDENTITY_NOT_PROVISIONED,
    TECLA_IDENTITY_INVALID_ARGUMENT,
    TECLA_IDENTITY_CORRUPT,
    TECLA_IDENTITY_ALREADY_DIFFERENT,
    TECLA_IDENTITY_CONFIRMATION_REQUIRED,
    TECLA_IDENTITY_STORAGE_ERROR,
} tecla_identity_result_t;

typedef struct {
    void *context;
    tecla_identity_io_result_t (*read)(void *context, uint8_t *bytes,
                                      size_t capacity, size_t *length);
    tecla_identity_io_result_t (*write)(void *context, const uint8_t *bytes,
                                       size_t length);
} tecla_identity_store_t;

/* The record uses magic "TNID", schema 1, uint32 LE and CRC-32/IEEE. */
tecla_identity_result_t tecla_node_identity_encode(
    uint32_t firmware_node_id, uint8_t record[TECLA_NODE_IDENTITY_RECORD_SIZE]);
tecla_identity_result_t tecla_node_identity_decode(
    const uint8_t *record, size_t length, uint32_t *firmware_node_id);
tecla_identity_result_t tecla_node_identity_load(
    const tecla_identity_store_t *store, uint32_t *firmware_node_id);
tecla_identity_result_t tecla_node_identity_provision_once(
    const tecla_identity_store_t *store, uint32_t firmware_node_id);
tecla_identity_result_t tecla_node_identity_reprovision(
    const tecla_identity_store_t *store, uint32_t firmware_node_id,
    bool explicit_physical_confirmation);

/* Identidad por MAC. La MAC de radio identifica la placa; el ID es un dato
 * que asigna la plataforma y que el gateway entrega al nodo.
 * - from_mac: ID provisional para una placa sin ID grabado (últimos 4 bytes
 *   de la MAC; nunca 0 ni UINT32_MAX). Lo reemplaza el ID que asigne el gateway.
 * - should_adopt: true si una respuesta del gateway a este despertar trae otro
 *   ID; el nodo debe guardarlo y reiniciar para usarlo. */
uint32_t tecla_node_identity_from_mac(const uint8_t mac[6]);
bool tecla_node_identity_should_adopt(uint32_t own_firmware_node_id,
                                      uint32_t gateway_firmware_node_id,
                                      uint8_t frame_type);

#endif
