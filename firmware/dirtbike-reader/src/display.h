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
/* Estimated air temperature in deg C at the last refresh: the die reading minus
 * DIE_TO_AIR_OFFSET_C (board.h). It stands in for the panel's temperature. */
int display_temp_c(void);
int display_die_c(void); /* the raw die reading, for the log and the offset calibration */
/* A refresh is running (battery samples wait for it to finish: moonshot G3). */
bool display_busy(void);
