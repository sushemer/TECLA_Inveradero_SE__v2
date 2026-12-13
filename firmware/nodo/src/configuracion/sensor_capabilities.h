#ifndef TECLA_SENSOR_CAPABILITIES_H
#define TECLA_SENSOR_CAPABILITIES_H

/* La selección de hardware es independiente del ID legacy y del ID SQL. */
#if defined(CONFIG_TECLA_NODE_SENSOR_DHT22) && CONFIG_TECLA_NODE_SENSOR_DHT22
#define TECLA_NODE_HAS_DHT22 1
#else
#define TECLA_NODE_HAS_DHT22 0
#endif

#if defined(CONFIG_TECLA_NODE_SENSOR_VEML7700) && CONFIG_TECLA_NODE_SENSOR_VEML7700
#define TECLA_NODE_HAS_VEML7700 1
#else
#define TECLA_NODE_HAS_VEML7700 0
#endif

#if defined(CONFIG_TECLA_NODE_SENSOR_SEN0193) && CONFIG_TECLA_NODE_SENSOR_SEN0193
#define TECLA_NODE_HAS_SEN0193 1
#define TECLA_NODE_DECLARES_SEN0193 1
#else
#define TECLA_NODE_HAS_SEN0193 0
#define TECLA_NODE_DECLARES_SEN0193 0
#endif

// Estas capacidades son ranuras compiladas, no deteccion de sensores fisicos.
// Bits de compatibilidad para los IDs legacy 1..6 en tecla_protocol.h.
#define TECLA_NODE_SENSOR_CAPABILITY_MASK ( \
    (TECLA_NODE_HAS_DHT22 ? (1U << 0U) : 0U) | \
    (TECLA_NODE_HAS_SEN0193 ? ((1U << 1U) | (1U << 2U) | \
                                  (1U << 3U) | (1U << 4U)) : 0U) | \
    (TECLA_NODE_HAS_VEML7700 ? (1U << 5U) : 0U))

#define TECLA_NODE_SENSOR_CAPABILITY_COUNT ( \
    TECLA_NODE_HAS_DHT22 + TECLA_NODE_HAS_VEML7700 + \
    (TECLA_NODE_HAS_SEN0193 * 4))

#endif
