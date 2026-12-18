#include "../src/sensors/ads1115_conversion.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    float millivolts = -1.0f;
    assert(tecla_ads1115_raw_a_millivolts(0, &millivolts));
    assert(millivolts == 0.0f);
    assert(tecla_ads1115_raw_a_millivolts(1, &millivolts));
    assert(fabsf(millivolts - 0.125f) < 0.0001f);
    assert(tecla_ads1115_raw_a_millivolts(INT16_MAX, &millivolts));
    assert(fabsf(millivolts - 4095.875f) < 0.001f);
    millivolts = -1.0f;
    assert(tecla_ads1115_raw_a_millivolts(-1, &millivolts));
    assert(millivolts == 0.0f);
    millivolts = -1.0f;
    assert(tecla_ads1115_raw_a_millivolts(-80, &millivolts));
    assert(millivolts == 0.0f);
    assert(!tecla_ads1115_raw_a_millivolts(-81, &millivolts));
    assert(!tecla_ads1115_raw_a_millivolts(INT16_MIN, &millivolts));
    assert(!tecla_ads1115_raw_a_millivolts(1, NULL));
    puts("PASS ads1115_raw_single_ended_millivolt_conversion");
    return 0;
}
