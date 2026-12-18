# Reutiliza la conversión, la estimación y la validación del firmware del nodo
# para que los mV y el % salgan igual que en firmware/nodo.
set(NODO_SENSORES "${CMAKE_CURRENT_LIST_DIR}/../../../firmware/nodo/src/sensors")
set(COMUN_PROTOCOLO "${CMAKE_CURRENT_LIST_DIR}/../../../firmware/comun/protocolo")
idf_component_register(
    SRCS
        "prueba_ads_sen0193.c"
        "${NODO_SENSORES}/ads1115_conversion.c"
        "${NODO_SENSORES}/soil_moisture_estimator.c"
        "${NODO_SENSORES}/sensor_validation.c"
        "${NODO_SENSORES}/sen0193_pulldown.c"
    INCLUDE_DIRS "." "${NODO_SENSORES}" "${COMUN_PROTOCOLO}"
    PRIV_REQUIRES driver esp_timer log
)
