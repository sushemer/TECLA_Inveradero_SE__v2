#include <assert.h>
#include <stdint.h>

#include "../src/configuracion/configuracion_sensores.h"

#ifndef EXPECT_DHT22
#define EXPECT_DHT22 0
#endif
#ifndef EXPECT_VEML7700
#define EXPECT_VEML7700 0
#endif
#ifndef EXPECT_SEN0193
#define EXPECT_SEN0193 0
#endif

int main(void)
{
    assert(TECLA_NODE_HAS_DHT22 == EXPECT_DHT22);
    assert(TECLA_NODE_HAS_VEML7700 == EXPECT_VEML7700);
    assert(TECLA_NODE_HAS_SEN0193 == EXPECT_SEN0193);
    assert(TECLA_NODE_DECLARES_SEN0193 == EXPECT_SEN0193);
    assert(TECLA_NODE_SENSOR_CAPABILITY_COUNT ==
           (EXPECT_DHT22 + EXPECT_VEML7700 + (EXPECT_SEN0193 * 4)));

    const uint32_t expected_mask =
        (EXPECT_DHT22 ? (1U << 0U) : 0U) |
        (EXPECT_SEN0193 ? ((1U << 1U) | (1U << 2U) |
                           (1U << 3U) | (1U << 4U)) : 0U) |
        (EXPECT_VEML7700 ? (1U << 5U) : 0U);
    assert(TECLA_NODE_SENSOR_CAPABILITY_MASK == expected_mask);
    assert(TECLA_NODE_SENSOR_CAPABILITY_COUNT <= 6U);

    tecla_anuncio_capacidades_t announcement = {0};
    tecla_capacidades_nodo_actuales(&announcement);
    assert(announcement.cantidad_sensores == TECLA_NODE_SENSOR_CAPABILITY_COUNT);
    assert(announcement.cantidad_sensores <= TECLA_MAX_CAPACIDADES);
    uint8_t index = 0U;
    if (EXPECT_DHT22) assert(announcement.sensores[index++] == TECLA_ID_SENSOR_DHT22);
    if (EXPECT_VEML7700) assert(announcement.sensores[index++] == TECLA_ID_SENSOR_LUZ);
    if (EXPECT_SEN0193) {
        assert(announcement.sensores[index++] == TECLA_ID_SENSOR_SEN0193_1);
        assert(announcement.sensores[index++] == TECLA_ID_SENSOR_SEN0193_2);
        assert(announcement.sensores[index++] == TECLA_ID_SENSOR_SEN0193_3);
        assert(announcement.sensores[index++] == TECLA_ID_SENSOR_SEN0193_4);
    }
    return 0;
}
