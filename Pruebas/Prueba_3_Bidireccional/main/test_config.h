#pragma once
/* Build exactly one role by passing -DTEST_ROLE_COORDINATOR=1 or 0. */
#ifndef TEST_ROLE_COORDINATOR
#define TEST_ROLE_COORDINATOR 1
#endif
#define TEST_CHANNEL 1
#define TEST_DURATION_MS 30000
#define TEST_ACK_TIMEOUT_MS 500
#define TEST_MAX_RETRIES 2 /* retries after the initial attempt */
#define TEST_QUEUE_DEPTH 8
