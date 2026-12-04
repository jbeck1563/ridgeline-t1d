/* Reconnect backoff and attempt rate limits (report 7.3, 10 #13). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* 0.5 s, 1, 2, 4, 8 s, then every 10 s forever. attempt counts from 0. */
uint32_t backoff_ms(int attempt);

/* At most `max` events per `window_ms`. */
#define RATELIM_MAX 8
typedef struct {
    int64_t t[RATELIM_MAX];
    int n;
} ratelim_t;
/* Records the attempt and returns true if it is within the limit; false (not recorded) otherwise. */
bool ratelim_take(ratelim_t *r, int64_t now_ms, int max, int64_t window_ms);
/* Number of events recorded in the last window_ms. */
int ratelim_count(ratelim_t *r, int64_t now_ms, int64_t window_ms);
