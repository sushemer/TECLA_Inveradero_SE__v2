set(tecla_node_sources
    "app/app_main.c" "actuators/led_actuator.c" "sensors/lectura_sensores.c" "sensors/sensor_validation.c"
    "sensors/promedio_lecturas.c"
    "sensors/ads1115.c" "sensors/ads1115_conversion.c" "sensors/soil_moisture_estimator.c"
    "sensors/sen0193_pulldown.c"
    "power/battery_estimator.c" "power/battery_adc_espidf.c"
    "sensors/veml7700.c" "configuracion/configuracion_remota.c"
    "power/retry_policy.c"
    "configuracion/command_config_state.c" "storage/command_config_nvs.c"
    "storage/configuracion_nvs.c" "storage/node_identity.c" "storage/node_identity_nvs.c"
    "storage/cadencia_gateway_nvs.c"
    "configuracion/manifest_config_state.c" "storage/manifest_config_nvs.c"
    "../../comun/operacion/ciclo_nodo.c"
    "../../comun/operacion/espnow_tx_gate.c"
    "../../protocol/v3/tecla_wire_v3.c"
)
if(CONFIG_TECLA_NODE_IDENTITY_CONSOLE)
    list(APPEND tecla_node_sources "storage/node_identity_cli.c" "storage/node_identity_console.c")
endif()
if(CONFIG_TECLA_NODE_ESPNOW_ENABLE)
    list(APPEND tecla_node_sources
        "radio/node_wire_v3_espnow.c"
        "radio/channel_scan_policy.c"
        "storage/node_radio_channel_nvs.c")
endif()

idf_component_register(
    SRCS ${tecla_node_sources}
    INCLUDE_DIRS "." "../../comun/protocolo" "../../comun/operacion" "../../protocol/v3" "sensors" "configuracion" "power" "radio"
    # Dependency discovery runs before feature Kconfig is evaluated; list all optional-path APIs here.
    REQUIRES dht driver esp_adc nvs_flash console esp_event esp_netif esp_timer esp_wifi esp_hw_support
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    TECLA_ID_NODO=${TECLA_NODO_ID}
)
