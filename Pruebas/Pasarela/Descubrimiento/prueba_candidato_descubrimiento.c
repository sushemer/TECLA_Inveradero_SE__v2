#include <string.h>

#include "../../../firmware/gateway/src/descubrimiento/candidato_descubrimiento.h"

static int run_tests(void)
{
    tecla_gateway_discovery_candidate_t candidate = {0};
    candidate.firmware_node_id = 70002U;
    const uint8_t mac[6] = {0x24U, 0x6FU, 0x28U, 0xAAU, 0xBBU, 0xDDU};
    const uint8_t boot_id[16] = {
        0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x47U, 0x07U,
        0x88U, 0x09U, 0x0AU, 0x0BU, 0x0CU, 0x0DU, 0x0EU, 0x0FU};
    memcpy(candidate.mac, mac, sizeof(mac));
    memcpy(candidate.boot_id, boot_id, sizeof(boot_id));
    candidate.capabilities.slot_count = 2U;
    candidate.capabilities.slots[0].slot_code = 1U;
    candidate.capabilities.slots[0].measurement_count = 3U;
    candidate.capabilities.slots[0].measurement_codes[0] = 1U;
    candidate.capabilities.slots[0].measurement_codes[1] = 2U;
    candidate.capabilities.slots[0].measurement_codes[2] = 3U;
    candidate.capabilities.slots[1].slot_code = 2U;
    candidate.capabilities.slots[1].measurement_count = 1U;
    candidate.capabilities.slots[1].measurement_codes[0] = 7U;

    static const char expected[] =
        "{\"nodes\":[{\"firmware_node_id\":70002,\"mac_address\":\"24:6F:28:AA:BB:DD\","
        "\"boot_id\":\"00010203-0405-4707-8809-0a0b0c0d0e0f\",\"wire_version\":\"v3\","
        "\"firmware_version\":null,\"capabilities\":[{\"slot_code\":1,"
        "\"measurement_codes\":[1,2,3]},{\"slot_code\":2,\"measurement_codes\":[7]}]}]}";
    char json[TECLA_GATEWAY_DISCOVERY_JSON_CAPACITY];
    size_t length = 0U;
    if (tecla_gateway_discovery_candidate_json(&candidate, json, sizeof(json),
            &length) != TECLA_GATEWAY_DISCOVERY_OK ||
        length != strlen(expected) || strcmp(json, expected) != 0) return __LINE__;

    char small[16];
    if (tecla_gateway_discovery_candidate_json(&candidate, small, sizeof(small),
            &length) != TECLA_GATEWAY_DISCOVERY_BUFFER_TOO_SMALL ||
        small[0] != '\0' || length != 0U) return __LINE__;

    candidate.firmware_node_id = 0U;
    if (tecla_gateway_discovery_candidate_json(&candidate, json, sizeof(json),
            &length) != TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE) return __LINE__;
    candidate.firmware_node_id = 70002U;
    candidate.mac[0] = 0x25U;
    if (tecla_gateway_discovery_candidate_json(&candidate, json, sizeof(json),
            &length) != TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE) return __LINE__;
    candidate.mac[0] = 0x24U;
    candidate.capabilities.slots[1].slot_code = 1U;
    if (tecla_gateway_discovery_candidate_json(&candidate, json, sizeof(json),
            &length) != TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE) return __LINE__;
    candidate.capabilities.slots[1].slot_code = 2U;
    candidate.capabilities.slots[0].measurement_codes[1] = 1U;
    if (tecla_gateway_discovery_candidate_json(&candidate, json, sizeof(json),
            &length) != TECLA_GATEWAY_DISCOVERY_INVALID_CANDIDATE) return __LINE__;
    return 0;
}

#ifdef TECLA_HOST_TEST_EXPORT
__declspec(dllexport) int tecla_gateway_discovery_candidate_test(void)
{
    return run_tests();
}
#else
int main(void)
{
    return run_tests();
}
#endif
