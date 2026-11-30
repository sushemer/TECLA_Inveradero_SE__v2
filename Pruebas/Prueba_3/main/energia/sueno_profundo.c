#include "sueno_profundo.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_sleep.h"

static const char *TAG = "sueno_prueba";

bool energia_entrar_sueno_profundo(bool despertar_por_timer, uint32_t duracion_s)
{
    if (despertar_por_timer) {
        if (duracion_s == 0U) {
            ESP_LOGE(TAG, "Duración de deep sleep debe ser mayor a cero");
            return false;
        }
        const esp_err_t err = esp_sleep_enable_timer_wakeup((uint64_t)duracion_s * 1000000ULL);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "No se pudo configurar el despertar por timer: %s", esp_err_to_name(err));
            return false;
        }
    }

    ESP_LOGI(TAG, "Entrando a deep sleep%s", despertar_por_timer ? " con despertar por timer" : " sin timer");
    esp_deep_sleep_start();
    return true;
}
