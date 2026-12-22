#include "../src/actuators/led_rule.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    bool s = false;
    s = tecla_led_rule_step(s, 1, 20, 35, true, 20); assert(s);
    s = tecla_led_rule_step(s, 1, 20, 35, true, 28); assert(s);
    s = tecla_led_rule_step(s, 1, 20, 35, true, 35); assert(!s);
    s = tecla_led_rule_step(s, 1, 20, 35, true, 28); assert(!s);
    s = tecla_led_rule_step(s, 2, 20, 35, true, 35); assert(s);
    s = tecla_led_rule_step(s, 2, 20, 35, true, 20); assert(!s);
    assert(!tecla_led_rule_step(true, 1, 20, 35, false, 10));
    assert(!tecla_led_rule_step(true, 1, 20, 35, true, NAN));
    assert(!tecla_led_rule_step(true, 3, 20, 35, true, 10));
    puts("PASS LED hysteresis and invalid readings");
    return 0;
}
