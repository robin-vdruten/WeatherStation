#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize UART/interrupts for ESP-AT */
int esp_init(void);

/* Connect to Wi‑Fi using ESP-AT */
int esp_connect_wifi(void);

/* Perform a simple HTTP GET via ESP-AT */
int esp_http_get(const char *host, int port, const char *path_with_query);

/* Thread entry for networking */
void net_thread(void *a, void *b, void *c);

#ifdef __cplusplus
}
#endif