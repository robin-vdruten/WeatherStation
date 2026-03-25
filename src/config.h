#pragma once

/* ============== Periods ============== */
#define SENSOR_SAMPLE_PERIOD_MS 10000
#define NET_IDLE_PERIOD_MS       1000

/* Optional tiny delay after each HTTP send when flushing (0 for fastest) */
#define NET_FLUSH_DELAY_MS       0

/* ============== Wi‑Fi credentials ============== */
#define WIFI_SSID  "Max heistek"
#define WIFI_PASS  "12345677"

/* ============== HTTP server ============== */
#define HTTP_HOST "172.20.10.5"
#define HTTP_PORT 80
#define HTTP_PATH "/Weerstation-API/send.php"

/* Treat any 2xx HTTP code as success */
#define HTTP_STATUS_SUCCESS_MIN 200
#define HTTP_STATUS_SUCCESS_MAX 299

/* Optional: also require this substring in the HTTP response BODY to confirm
 * server-side insertion success. Leave empty "" to disable.
 * Example: "inserted successfully" or "OK"
 */
#define HTTP_CONFIRM_SUBSTR "OK"

/* ============== Thread configuration ============== */
#define SENSOR_THREAD_STACK_SIZE 2048
#define SENSOR_THREAD_PRIORITY   5

#define NET_THREAD_STACK_SIZE    4096
#define NET_THREAD_PRIORITY      7

/* ============== Measurement buffer ============== */
/* Number of stored measurements in the ring buffer.
 * 10s cadence with 256 slots ~ 42 minutes of retention.
 */
#define MEAS_BUFFER_CAPACITY 256