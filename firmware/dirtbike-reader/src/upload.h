/* Ride log upload to Ridgeline (moonshot G18): setup boot only, never while riding. */
#pragma once
#include <stddef.h>

/* Call with Wi-Fi initialised (esp_wifi_init) and a station netif created; returns with Wi-Fi
 * stopped, for the caller to bring its access point back. Sends the queued rides oldest first
 * and erases each only after Ridgeline confirms it. Returns rides sent; msg says what happened. */
int upload_rides(char *msg, size_t n);
