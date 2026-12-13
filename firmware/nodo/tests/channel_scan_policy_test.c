#include "../src/radio/channel_scan_policy.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_cached_channel_is_tried_first_then_all_allowed_channels(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 6U, 1U, 11U));
    uint8_t channel = 0U;
    const uint8_t expected[] = {6U, 1U, 2U, 3U, 4U, 5U, 7U, 8U, 9U, 10U, 11U};
    for (uint8_t i = 0U; i < (uint8_t)(sizeof(expected) / sizeof(expected[0])); ++i) {
        assert(tecla_node_channel_scan_next(&scan, &channel));
        assert(channel == expected[i]);
    }
    assert(!tecla_node_channel_scan_next(&scan, &channel));
}

static void test_saved_channel_outside_configured_range_is_not_used(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 13U, 1U, 11U));
    uint8_t channel = 0U;
    assert(tecla_node_channel_scan_next(&scan, &channel) && channel == 1U);
    for (uint8_t expected = 2U; expected <= 11U; ++expected)
        assert(tecla_node_channel_scan_next(&scan, &channel) && channel == expected);
    assert(!tecla_node_channel_scan_next(&scan, &channel));
}

static void test_custom_range_is_respected_when_saved_channel_is_outside(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 1U, 6U, 11U));
    uint8_t channel = 0U;
    for (uint8_t expected = 6U; expected <= 11U; ++expected)
        assert(tecla_node_channel_scan_next(&scan, &channel) && channel == expected);
    assert(!tecla_node_channel_scan_next(&scan, &channel));
}

static void test_router_channel_change_is_found_without_reprogramming(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 1U, 1U, 11U));
    uint8_t channel = 0U;
    uint8_t attempts = 0U;
    while (tecla_node_channel_scan_next(&scan, &channel)) {
        ++attempts;
        if (channel == 6U) break;
    }
    assert(channel == 6U);
    assert(attempts == 6U);
}

static void test_gateway_offline_exhausts_the_allowed_range(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 4U, 1U, 11U));
    uint8_t channel = 0U;
    uint8_t attempts = 0U;
    while (tecla_node_channel_scan_next(&scan, &channel)) ++attempts;
    assert(attempts == 11U);
}

static void test_mexico_default_range_can_find_channel_13(void)
{
    tecla_node_channel_scan_t scan;
    assert(tecla_node_channel_scan_init(&scan, 1U, 1U, 13U));
    uint8_t channel = 0U;
    uint8_t attempts = 0U;
    while (tecla_node_channel_scan_next(&scan, &channel)) {
        ++attempts;
        if (channel == 13U) break;
    }
    assert(channel == 13U);
    assert(attempts == 13U);
}

static void test_invalid_ranges_and_outputs_are_rejected(void)
{
    tecla_node_channel_scan_t scan;
    uint8_t channel = 0U;
    assert(!tecla_node_channel_scan_init(&scan, 0U, 1U, 11U));
    assert(!tecla_node_channel_scan_init(&scan, 1U, 0U, 11U));
    assert(!tecla_node_channel_scan_init(&scan, 1U, 12U, 11U));
    assert(!tecla_node_channel_scan_init(&scan, 1U, 1U, 15U));
    assert(!tecla_node_channel_scan_next(NULL, &channel));
    assert(!tecla_node_channel_scan_next(&scan, NULL));
}

int main(void)
{
    test_cached_channel_is_tried_first_then_all_allowed_channels();
    test_saved_channel_outside_configured_range_is_not_used();
    test_custom_range_is_respected_when_saved_channel_is_outside();
    test_router_channel_change_is_found_without_reprogramming();
    test_gateway_offline_exhausts_the_allowed_range();
    test_mexico_default_range_can_find_channel_13();
    test_invalid_ranges_and_outputs_are_rejected();
    puts("PASS node_radio_channel_scan_policy");
    return 0;
}
