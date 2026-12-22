#include "led_actuator.h"
#include "led_rule.h"
#include "driver/gpio.h"
#include "../configuracion/configuracion_sensores.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <math.h>
#include <string.h>

#if defined(CONFIG_TECLA_NODE_LED_ACTUATOR) && CONFIG_TECLA_NODE_LED_ACTUATOR
static const char *TAG = "led_actuador";
/* Retained only across timer wakes. Never written to flash. */
static RTC_DATA_ATTR tecla_wire_v3_led_policy_t policy;
static RTC_DATA_ATTR bool rule_active[TECLA_WIRE_V3_MAX_LED_RULES];
static RTC_DATA_ATTR bool auto_on, held_for_sleep;
static bool initialized, output_on;
#if !defined(CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP) || !CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP
static int64_t pulse_deadline_us;
#endif
static const gpio_num_t pin = (gpio_num_t)CONFIG_TECLA_NODE_LED_GPIO;
#if defined(CONFIG_TECLA_NODE_LED_ACTIVE_LOW) && CONFIG_TECLA_NODE_LED_ACTIVE_LOW
static const int active_level = 0;
#else
static const int active_level = 1;
#endif

static void output(bool on)
{
    if (!initialized) return;
    if (gpio_set_level(pin, on ? active_level : !active_level) != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo cambiar GPIO del LED");
        return;
    }
    if (on != output_on) ESP_LOGI(TAG, "LED GPIO%d: %s", (int)pin, on ? "ENCENDIDO" : "APAGADO");
#if !defined(CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP) || !CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP
    if (on && !output_on)
        pulse_deadline_us = esp_timer_get_time() + (int64_t)CONFIG_TECLA_NODE_LED_PULSE_SECONDS * 1000000;
    if (!on) pulse_deadline_us = 0;
#endif
    output_on = on;
}
void tecla_led_init(void)
{
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) {
        memset(&policy, 0, sizeof(policy));
        memset(rule_active, 0, sizeof(rule_active));
        auto_on = false;
    }
    if (!GPIO_IS_VALID_OUTPUT_GPIO(pin)) return;
    /* Set a known OFF level before releasing a pad held through deep sleep. */
    if (gpio_set_level(pin, !active_level) != ESP_OK ||
        gpio_set_direction(pin, GPIO_MODE_OUTPUT) != ESP_OK) return;
#if defined(CONFIG_IDF_TARGET_ESP32) && CONFIG_IDF_TARGET_ESP32
    gpio_hold_dis(pin);
    if (held_for_sleep) gpio_deep_sleep_hold_dis();
#endif
    held_for_sleep = false;
    initialized = true;
    output(false);
    ESP_LOGI(TAG, "LED de prueba en GPIO%d; inicio apagado", (int)pin);
}
void tecla_led_off(void)
{
    memset(&policy, 0, sizeof(policy));
    memset(rule_active, 0, sizeof(rule_active));
    auto_on = false;
    output(false);
}
void tecla_led_set_policy(const tecla_wire_v3_led_policy_t *next)
{
    if (next == NULL) { tecla_led_off(); return; }
    /* Compare fields, not struct padding. Reset hysteresis when rules change. */
    bool same = policy.mode == next->mode && policy.count == next->count;
    for (uint8_t i = 0U; same && i < next->count; ++i) {
        const tecla_wire_v3_led_rule_t *a = &policy.rules[i], *b = &next->rules[i];
        same = a->slot_code == b->slot_code && a->measurement_code == b->measurement_code &&
            a->direction == b->direction && a->minimum == b->minimum && a->maximum == b->maximum;
    }
    if (!same) {
        memset(rule_active, 0, sizeof(rule_active));
        auto_on = false;
        output(false);
    }
    policy = *next;
    if (policy.mode == 0U) output(false);
    else if (policy.mode == 1U) output(true);
#if defined(CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP) && CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP
    else if (same) output(auto_on);
#endif
}
/* Match the same physical slot and measurement used by radio telemetry. */
static bool matches(const tecla_lectura_t *r, const tecla_wire_v3_led_rule_t *rule)
{
    if (r->id_sensor == TECLA_ID_SENSOR_DHT22 && rule->slot_code == TECLA_WIRE_V3_SLOT_DHT22_1)
        return (r->tipo_valor == TECLA_TIPO_VALOR_TEMPERATURA && rule->measurement_code == 1U) ||
               (r->tipo_valor == TECLA_TIPO_VALOR_HUMEDAD && rule->measurement_code == 2U);
    if (r->id_sensor == TECLA_ID_SENSOR_LUZ && rule->slot_code == TECLA_WIRE_V3_SLOT_VEML7700_1)
        return r->tipo_valor == TECLA_TIPO_VALOR_LUZ && rule->measurement_code == 7U;
    return r->id_sensor >= TECLA_ID_SENSOR_SEN0193_1 && r->id_sensor <= TECLA_ID_SENSOR_SEN0193_4 &&
        rule->slot_code == TECLA_WIRE_V3_SLOT_SEN0193_A0 + r->id_sensor - TECLA_ID_SENSOR_SEN0193_1 &&
        r->tipo_valor == TECLA_TIPO_VALOR_HUMEDAD_SUELO && rule->measurement_code == 4U;
}
void tecla_led_evaluate(const tecla_resultado_sensores_t *sample, bool operational)
{
    if (!operational || sample == NULL) { tecla_led_off(); return; }
    if (policy.mode != 2U) return;
    bool all = policy.count > 0U;
    for (uint8_t i = 0U; i < policy.count; ++i) {
        const tecla_wire_v3_led_rule_t *rule = &policy.rules[i];
        bool valid = false;
        for (size_t j = 0U; j < sample->cantidad; ++j) {
            const tecla_lectura_t *r = &sample->lecturas[j];
            if (!matches(r, rule) || r->estado != TECLA_ESTADO_SENSOR_FUNCIONANDO || !isfinite(r->valor)) continue;
            valid = true;
            rule_active[i] = tecla_led_rule_step(rule_active[i], rule->direction,
                rule->minimum, rule->maximum, true, r->valor);
            break;
        }
        if (!valid) rule_active[i] = false;
        all = all && valid && rule_active[i];
    }
    ESP_LOGI(TAG, "Tarea automática: %u reglas, resultado %s", (unsigned)policy.count, all ? "ENCENDIDO" : "APAGADO");
    auto_on = all;
    output(all);
}

void tecla_led_finish_cycle(void)
{
#if !defined(CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP) || !CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP
    if (!output_on) return;
    int64_t remaining_us = pulse_deadline_us - esp_timer_get_time();
    if (remaining_us > 0) {
        const uint32_t ms = (uint32_t)((remaining_us + 999) / 1000);
        TickType_t ticks = pdMS_TO_TICKS(ms);
        vTaskDelay(ticks > 0 ? ticks : 1);
    }
    output(false); /* Keep hysteresis state for the next fresh reading. */
#endif
}

void tecla_led_prepare_sleep(void)
{
#if defined(CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP) && CONFIG_TECLA_NODE_LED_HOLD_IN_SLEEP && \
    defined(CONFIG_IDF_TARGET_ESP32) && CONFIG_IDF_TARGET_ESP32
    if (initialized && output_on) {
        if (gpio_hold_en(pin) == ESP_OK) {
            gpio_deep_sleep_hold_en();
            held_for_sleep = true;
        } else {
            ESP_LOGE(TAG, "No se pudo retener el LED; se apaga antes de dormir");
            output(false);
        }
    }
#endif
}
#else
void tecla_led_init(void) {}
void tecla_led_off(void) {}
void tecla_led_finish_cycle(void) {}
void tecla_led_prepare_sleep(void) {}
void tecla_led_set_policy(const tecla_wire_v3_led_policy_t *policy) { (void)policy; }
void tecla_led_evaluate(const tecla_resultado_sensores_t *sample, bool operational) { (void)sample; (void)operational; }
#endif
