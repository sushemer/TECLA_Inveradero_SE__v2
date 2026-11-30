#include "prueba_espnow.h"

#include <string.h>

#include "esp_log.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

static const char *TAG = "espnow_prueba";
static const uint8_t s_broadcast_mac[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static bool s_wifi_inicializado;
static bool s_wifi_iniciado;
static bool s_espnow_iniciado;
static bool s_nvs_inicializado;
static bool s_transmision_permitida;
static uint32_t s_secuencia;
static volatile uint32_t s_paquetes_recibidos;

typedef struct __attribute__((packed)) {
    uint32_t marca;
    uint32_t secuencia;
} paquete_prueba_espnow_t;

/* Cuenta cualquier trama recibida; no valida formato ni representa un ACK. */
static void al_recibir(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    (void)info;
    if (data != NULL && len > 0) s_paquetes_recibidos++;
}

void prueba_espnow_detener(void)
{
    s_transmision_permitida = false;
    if (s_espnow_iniciado) {
        const esp_err_t err = esp_now_deinit();
        if (err != ESP_OK) ESP_LOGW(TAG, "esp_now_deinit: %s", esp_err_to_name(err));
        s_espnow_iniciado = false;
    }
    if (s_wifi_iniciado) {
        const esp_err_t err = esp_wifi_stop();
        if (err != ESP_OK) ESP_LOGW(TAG, "esp_wifi_stop: %s", esp_err_to_name(err));
        s_wifi_iniciado = false;
    }
    if (s_wifi_inicializado) {
        const esp_err_t err = esp_wifi_deinit();
        if (err != ESP_OK) ESP_LOGW(TAG, "esp_wifi_deinit: %s", esp_err_to_name(err));
        s_wifi_inicializado = false;
    }
}

esp_err_t prueba_espnow_iniciar(uint8_t canal, bool permitir_transmision)
{
    if (s_wifi_inicializado || s_wifi_iniciado || s_espnow_iniciado) {
        return ESP_ERR_INVALID_STATE;
    }

    /* ESP-IDF necesita NVS disponible para inicializar Wi-Fi/PHY aunque
     * la configuración de Wi-Fi se mantenga en RAM. No se borra la partición. */
    if (!s_nvs_inicializado) {
        esp_err_t err_nvs = nvs_flash_init();
        if (err_nvs != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo inicializar NVS: %s", esp_err_to_name(err_nvs));
            return err_nvs;
        }
        s_nvs_inicializado = true;
    }

    const wifi_init_config_t configuracion_wifi = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&configuracion_wifi);
    if (err != ESP_OK) return err;
    s_wifi_inicializado = true;

    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) goto error;
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) goto error;
    err = esp_wifi_start();
    if (err != ESP_OK) goto error;
    s_wifi_iniciado = true;

    err = esp_wifi_set_ps(WIFI_PS_NONE);
    if (err != ESP_OK) goto error;
    err = esp_wifi_set_channel(canal, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) goto error;

    err = esp_now_init();
    if (err != ESP_OK) goto error;
    s_espnow_iniciado = true;
    err = esp_now_register_recv_cb(al_recibir);
    if (err != ESP_OK) goto error;

    if (permitir_transmision) {
        esp_now_peer_info_t peer = {0};
        memcpy(peer.peer_addr, s_broadcast_mac, sizeof(s_broadcast_mac));
        peer.channel = canal;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = false;
        err = esp_now_add_peer(&peer);
        if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) goto error;
    }

    s_transmision_permitida = permitir_transmision;
    s_paquetes_recibidos = 0U;
    return ESP_OK;

error:
    prueba_espnow_detener();
    return err;
}

/* Broadcast de laboratorio sin ACK ni validación de la aplicación. */
esp_err_t prueba_espnow_transmitir(void)
{
    if (!s_espnow_iniciado || !s_transmision_permitida) return ESP_ERR_INVALID_STATE;

    const paquete_prueba_espnow_t paquete = {
        .marca = 0x54455354u,
        .secuencia = s_secuencia++,
    };
    return esp_now_send(s_broadcast_mac, (const uint8_t *)&paquete, sizeof(paquete));
}

uint32_t prueba_espnow_paquetes_recibidos(void)
{
    return s_paquetes_recibidos;
}
