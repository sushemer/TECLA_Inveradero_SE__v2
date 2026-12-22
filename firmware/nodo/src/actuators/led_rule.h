#ifndef TECLA_LED_RULE_H
#define TECLA_LED_RULE_H
#include <stdbool.h>
#include <math.h>
/* Hysteresis for a fresh measurement. Invalid input always clears the rule. */
static inline bool tecla_led_rule_step(bool previous, unsigned direction,
    float minimum, float maximum, bool valid, float value)
{
    if (!valid || !isfinite(value) || !isfinite(minimum) ||
        !isfinite(maximum) || minimum >= maximum) return false;
    if (direction == 1U) {
        if (value <= minimum) return true;
        if (value >= maximum) return false;
    } else if (direction == 2U) {
        if (value >= maximum) return true;
        if (value <= minimum) return false;
    } else return false;
    return previous;
}
#endif
