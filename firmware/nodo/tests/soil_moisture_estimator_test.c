#include "../src/sensors/soil_moisture_estimator.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    float percent = -1.0f;
    assert(tecla_soil_moisture_estimate_percent(2500.0f, 2500U, 1200U,
        &percent) && percent == 0.0f);
    assert(tecla_soil_moisture_estimate_percent(1200.0f, 2500U, 1200U,
        &percent) && percent == 100.0f);
    assert(tecla_soil_moisture_estimate_percent(1850.0f, 2500U, 1200U,
        &percent) && fabsf(percent - 50.0f) < 0.001f);
    assert(tecla_soil_moisture_estimate_percent(3000.0f, 2500U, 1200U,
        &percent) && percent == 0.0f);
    assert(tecla_soil_moisture_estimate_percent(900.0f, 2500U, 1200U,
        &percent) && percent == 100.0f);
    assert(!tecla_soil_moisture_estimate_percent(NAN, 2500U, 1200U,
        &percent));
    assert(!tecla_soil_moisture_estimate_percent(-1.0f, 2500U, 1200U,
        &percent));
    assert(!tecla_soil_moisture_estimate_percent(4096.0f, 2500U, 1200U,
        &percent));
    assert(!tecla_soil_moisture_estimate_percent(1800.0f, 1200U, 1200U,
        &percent));
    assert(!tecla_soil_moisture_estimate_percent(1800.0f, 1200U, 2500U,
        &percent));
    assert(!tecla_soil_moisture_estimate_percent(1800.0f, 2500U, 1200U,
        NULL));
    puts("PASS soil_moisture_estimate_endpoints_clamp_and_validation");
    return 0;
}
