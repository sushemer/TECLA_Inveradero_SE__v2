#ifndef TECLA_GATEWAY_LOCAL_TEST_MANIFEST_H
#define TECLA_GATEWAY_LOCAL_TEST_MANIFEST_H

#include <stdbool.h>
#include <stdint.h>

#include "puente_telemetria.h"
#include "registro_gateway.h"
#include "servidor_local.h"

bool tecla_gateway_test_local_manifest_build(
    const tecla_wire_v3_binding_t *bindings,
    uint8_t binding_count,
    tecla_gateway_registry_snapshot_t *registry_out,
    tecla_gateway_telemetry_manifest_t *manifest_out,
    tecla_gateway_local_manifest_node_t *local_nodes_out);

#endif
