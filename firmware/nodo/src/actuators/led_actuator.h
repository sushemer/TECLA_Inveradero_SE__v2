#ifndef TECLA_LED_ACTUATOR_H
#define TECLA_LED_ACTUATOR_H
#include "tecla_wire_v3.h"
#include "lectura_sensores.h"
void tecla_led_init(void);
void tecla_led_off(void);
void tecla_led_finish_cycle(void);
void tecla_led_prepare_sleep(void);
void tecla_led_set_policy(const tecla_wire_v3_led_policy_t *policy);
void tecla_led_evaluate(const tecla_resultado_sensores_t *sample, bool operational);
#endif
