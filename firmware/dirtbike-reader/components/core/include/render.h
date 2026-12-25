/* 1-bit landscape framebuffer drawing for the 296x128 panel (report 8.1). */
#pragma once
#include <stdint.h>

#include "view.h"

#define FB_W 296
#define FB_H 128
#define FB_BYTES (FB_W * FB_H / 8)

typedef struct {
    uint8_t px[FB_BYTES]; /* row-major, MSB = leftmost pixel, 1 = black */
} fb_t;

/* The riding screen. pump_time < 0 if unknown; live_tick moves the live-ness strip to the other
 * edge on every refresh. GA_LOW inverts the whole screen. Returns whether the reading's age fitted
 * in the top bar: if not, a change of the age alone changes nothing on the screen. */
bool render_main(fb_t *fb, const view_t *v, const ride_t *ride, int64_t pump_time, unsigned live_tick);
/* Full-screen message: inverted band with `title`, then up to two lines (NULL to skip).
 * Used for NO DATA at boot and on every controlled stop, OFF - BATTERY, setup, pairing. */
void render_message(fb_t *fb, const char *title, const char *line2, const char *line3);
