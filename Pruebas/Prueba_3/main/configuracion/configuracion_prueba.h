#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PRUEBA_PERFIL_NODO_1 = 1,
    PRUEBA_PERFIL_NODO_2 = 2,
    PRUEBA_PERFIL_NODO_3 = 3,
    PRUEBA_PERFIL_NODO_4 = 4,
} prueba_perfil_nodo_t;

typedef enum {
    PRUEBA_MODO_CPU = 0,
    PRUEBA_MODO_TX,
    PRUEBA_MODO_RX,
    PRUEBA_MODO_DEEP_SLEEP,
    PRUEBA_MODO_CICLO_NORMAL,
} prueba_modo_operacion_t;

typedef struct {
    uint8_t id_nodo;
    prueba_perfil_nodo_t perfil_nodo;
    prueba_modo_operacion_t modo;
    uint32_t ventana_estado_s;
    uint32_t espera_inicial_s;
    uint32_t intervalo_lecturas_s;
    uint32_t ventana_rx_ciclo_s;
    bool ciclo_usar_deep_sleep;
    uint32_t duracion_deep_sleep_ciclo_s;
    bool deep_sleep_despertar_timer;
    uint32_t duracion_deep_sleep_test_s;
    bool log_lecturas;
} prueba_nodo_config_t;

typedef struct {
    uint8_t canal;
    uint32_t intervalo_transmision_ms;
    uint32_t ciclo_espera_tx_ms;
    bool ciclo_tx;
    bool ciclo_rx;
    bool ciclo_rx_antes_tx;
} prueba_comunicacion_config_t;

typedef struct {
    /* Controla inicialización/lecturas; no enciende ni desconecta el VCC físico. */
    bool dht22;
    bool veml7700;
    bool ads1115;
    bool sen0193[4];
    bool divisor_bateria;
    int gpio_adc_bateria;
    uint32_t divisor_r1_ohm;
    uint32_t divisor_r2_ohm;
    uint32_t divisor_bateria_vmax_mv;
} prueba_cargas_config_t;

typedef struct {
    prueba_nodo_config_t nodo;
    prueba_comunicacion_config_t comunicacion;
    prueba_cargas_config_t cargas;
} configuracion_prueba_t;

const configuracion_prueba_t *configuracion_prueba_obtener(void);
void configuracion_prueba_mostrar(const configuracion_prueba_t *config);
bool configuracion_prueba_validar(const configuracion_prueba_t *config);
const char *configuracion_prueba_nombre_modo(prueba_modo_operacion_t modo);
