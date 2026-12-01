idf_component_register(
    SRCS "app/app_main.c" "queue/command_queue.c" "commands/command_wire_bridge.c" "diagnostics/rssi_monitor.c" "diagnostics/reading_average.c" "diagnostics/telemetry_cache.c" "discovery/discovery_candidate.c" "telemetry/telemetry_bridge.c" "telemetry/manifest_config_builder.c" "network/gateway_api_url.c" "network/gateway_network_settings.c" "network/web_server/local_server.c" "registry/gateway_registry.c" "registry/gateway_registry_nvs.c" "registry/gateway_manifest_cache.c" "registry/gateway_manifest_cache_nvs.c" "../../comun/operacion/espnow_tx_gate.c" "../../protocol/v3/tecla_wire_v3.c" "../../protocol/v3/gateway_dispatch.c"
    INCLUDE_DIRS "." "../../comun/protocolo" "../../comun/operacion" "../../protocol/v3" "config" "queue" "commands" "diagnostics" "discovery" "telemetry" "network" "network/web_server" "registry"
    REQUIRES esp_wifi esp_event esp_netif esp_http_client esp_http_server esp_timer json nvs_flash
)
