/* Display task and refresh policy (report 8.3, 8.4). */
#pragma once
#include <stdbool.h>

#include "render.h"

void display_start(void);
/* Queue a riding frame; the newest one wins. current: the view is "everything fine";
 * new_reading: a new glucose value is on it. */
void display_frame(const fb_t *fb, bool current, bool new_reading);
/* Draw a full-screen message with a full refresh and wait for it (controlled stops). */
void display_message(const char *title, const char *line2, const char *line3);
/* Next refresh is full (button press: ghost clear). */
void display_force_full(void);
/* Chip temperature in deg C from the last refresh (approximates the panel). */
int display_temp_c(void);
