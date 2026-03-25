#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/printk.h>

#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>

#include "esp.h"
#include "config.h"
#include "buffer.h"

/* UART for ESP8266/ESP32-AT: adjust in DTS/overlay if needed */
#define UART_ESP_NODE DT_NODELABEL(usart1)
static const struct device *uart_esp = DEVICE_DT_GET(UART_ESP_NODE);

/* ======== RX line-oriented message queue (reliable) ======== */
#define RX_LINE_MAX   256
#define RX_QUEUE_LEN  16  /* how many lines we can queue */
K_MSGQ_DEFINE(esp_line_q, RX_LINE_MAX, RX_QUEUE_LEN, 4);

static uint8_t isr_rx_buf[RX_LINE_MAX];
static size_t  isr_rx_pos = 0;

/* Push a completed line into the queue (from ISR); drop if full */
static inline void isr_push_line(void)
{
    isr_rx_buf[isr_rx_pos] = '\0';
    (void)k_msgq_put(&esp_line_q, isr_rx_buf, K_NO_WAIT);
    isr_rx_pos = 0;
}

static void uart_cb(const struct device *dev, void *user_data)
{
    ARG_UNUSED(user_data);

    if (!uart_irq_update(dev)) {
        return;
    }
    while (uart_irq_rx_ready(dev)) {
        uint8_t c;
        if (uart_fifo_read(dev, &c, 1) > 0) {
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                isr_push_line();
            } else if (isr_rx_pos < RX_LINE_MAX - 1) {
                isr_rx_buf[isr_rx_pos++] = c;
            } else {
                /* overflow -> reset current line */
                isr_rx_pos = 0;
            }
        }
    }
}

/* Utilities for TX/RX */
static void esp_send_raw(const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        uart_poll_out(uart_esp, s[i]);
    }
}
static void esp_send(const char *s)
{
    esp_send_raw(s, strlen(s));
}

/* Get next line from queue into out; returns 0 or -ETIMEDOUT */
static int get_line(char out[RX_LINE_MAX], int timeout_ms)
{
    int rc = k_msgq_get(&esp_line_q, out, K_MSEC(timeout_ms));
    if (rc == 0) {
        printk("<< %s\n", out);
        return 0;
    }
    return -ETIMEDOUT;
}

/* Drain any stale lines before a new phase */
static void flush_lines(void)
{
    char tmp[RX_LINE_MAX];
    while (k_msgq_get(&esp_line_q, tmp, K_NO_WAIT) == 0) {
        /* discard */
    }
}

/* Wait until a line contains expect; returns 0 or negative */
static int wait_for_line_with(const char *expect, int timeout_ms)
{
    char line[RX_LINE_MAX];
    int64_t end = k_uptime_get() + timeout_ms;
    while (k_uptime_get() < end) {
        if (get_line(line, 200) == 0) {
            if (expect && strstr(line, expect)) {
                return 0;
            }
            if (strstr(line, "ERROR") || strstr(line, "FAIL")) {
                return -EIO;
            }
        }
    }
    return -ETIMEDOUT;
}

/* Wait until any of the tokens appear; returns index (>=0) or negative */
static int wait_for_any(const char *const tokens[], size_t ntokens, int timeout_ms)
{
    char line[RX_LINE_MAX];
    int64_t end = k_uptime_get() + timeout_ms;
    while (k_uptime_get() < end) {
        if (get_line(line, 200) == 0) {
            for (size_t i = 0; i < ntokens; i++) {
                if (tokens[i] && strstr(line, tokens[i])) {
                    return (int)i;
                }
            }
            if (strstr(line, "ERROR") || strstr(line, "FAIL")) {
                return -EIO;
            }
        }
    }
    return -ETIMEDOUT;
}

int esp_init(void)
{
    if (!device_is_ready(uart_esp)) {
        printk("ESP UART not ready!\n");
        return -1;
    }
    uart_irq_callback_user_data_set(uart_esp, uart_cb, NULL);
    uart_irq_rx_enable(uart_esp);

    /* Small delay and ATE0 to disable echo (reduces noise). Ignore failure. */
    k_sleep(K_MSEC(100));
    flush_lines();
    esp_send("ATE0\r\n");
    (void)wait_for_line_with("OK", 500);

    return 0;
}

/* Utility: sensor_value to "X.YYYYYY" */
static int sensor_value_to_str(const struct sensor_value *val, char *out, size_t out_sz)
{
    int len = snprintk(out, out_sz, "%d.%06d", val->val1, val->val2 < 0 ? -val->val2 : val->val2);
    return (len > 0 && (size_t)len < out_sz) ? 0 : -EINVAL;
}

static int send_cmd_wait(const char *cmd, const char *expect, int timeout_ms)
{
    if (cmd) {
        printk(">> %s", cmd);
        esp_send(cmd);
    }
    return wait_for_line_with(expect, timeout_ms);
}

/* Parse HTTP status when status line may be prefixed by +IPD, e.g.:
 * "+IPD,276:HTTP/1.1 200 OK"
 * We search for "HTTP/" anywhere and then parse the first integer after the space.
 */
static int wait_for_http_status(int *status_out, int timeout_ms)
{
    char line[RX_LINE_MAX];
    int64_t end = k_uptime_get() + timeout_ms;
    while (k_uptime_get() < end) {
        if (get_line(line, 250) == 0) {
            char *h = strstr(line, "HTTP/");
            if (h) {
                /* Find first space after HTTP/... */
                char *sp = strchr(h, ' ');
                if (sp) {
                    char *endp = NULL;
                    long code = strtol(sp + 1, &endp, 10);
                    if (code > 0 && code < 1000) {
                        if (status_out) *status_out = (int)code;
                        return 0;
                    }
                }
                /* If we saw HTTP/ but failed to parse code, treat as error */
                return -EINVAL;
            }
            if (strstr(line, "ERROR") || strstr(line, "FAIL")) {
                return -EIO;
            }
        }
    }
    return -ETIMEDOUT;
}

/* Optionally require a confirmation substring in response body.
 * If HTTP_CONFIRM_SUBSTR is empty, return 0 immediately.
 * Note: body lines may come without +IPD prefix after the first chunk.
 */
static int wait_for_body_confirmation(int timeout_ms)
{
#if defined(HTTP_CONFIRM_SUBSTR)
    if (strlen(HTTP_CONFIRM_SUBSTR) == 0) {
        return 0;
    }
#else
    return 0;
#endif
    char line[RX_LINE_MAX];
    bool in_headers = true;
    int64_t end = k_uptime_get() + timeout_ms;
    while (k_uptime_get() < end) {
        if (get_line(line, 300) == 0) {
            /* End of headers: blank line "" (we strip \r) */
            if (in_headers) {
                if (line[0] == '\0') {
                    in_headers = false;
                    continue;
                }
            } else {
                if (strstr(line, HTTP_CONFIRM_SUBSTR)) {
                    return 0;
                }
            }
            if (strstr(line, "ERROR") || strstr(line, "FAIL")) {
                return -EIO;
            }
        }
    }
    return -EAGAIN;
}

int esp_connect_wifi(void)
{
    flush_lines();
    if (send_cmd_wait("AT\r\n", "OK", 2000)) return -1;
    if (send_cmd_wait("AT+CWMODE=1\r\n", "OK", 2000)) return -1;

    char join[128];
    snprintk(join, sizeof(join), "AT+CWJAP=\"%s\",\"%s\"\r\n", WIFI_SSID, WIFI_PASS);
    printk(">> %s", join);
    esp_send(join);

    /* Accept either WIFI GOT IP or final OK after background connect */
    const char *const ok_tokens[] = { "WIFI GOT IP", "OK", "CONNECTED" };
    if (wait_for_any(ok_tokens, 3, 20000) < 0) {
        return -1;
    }

    /* Show IP (optional) */
    flush_lines();
    (void)send_cmd_wait("AT+CIFSR\r\n", "OK", 3000);
    return 0;
}

int esp_http_get(const char *host, int port, const char *path_with_query)
{
    char cmd[128];

    /* Start TCP: accept CONNECT, ALREADY CONNECTED, or OK */
    flush_lines();
    snprintk(cmd, sizeof(cmd), "AT+CIPSTART=\"TCP\",\"%s\",%d\r\n", host, port);
    printk(">> %s", cmd);
    esp_send(cmd);
    const char *const conn_tokens[] = { "CONNECT", "ALREADY CONNECTED", "OK" };
    if (wait_for_any(conn_tokens, 3, 5000) < 0) {
        printk("CIPSTART failed\n");
        return -1;
    }

    /* Build HTTP request */
    char req[512];
    int req_len = snprintk(req, sizeof(req),
                           "GET %s HTTP/1.1\r\n"
                           "Host: %s\r\n"
                           "Connection: close\r\n"
                           "\r\n",
                           path_with_query, host);
    if (req_len <= 0 || req_len >= (int)sizeof(req)) {
        return -EINVAL;
    }

    /* Send length and payload */
    flush_lines();
    snprintk(cmd, sizeof(cmd), "AT+CIPSEND=%d\r\n", req_len);
    printk(">> %s", cmd);
    esp_send(cmd);
    if (wait_for_line_with(">", 2000) != 0) {
        k_sleep(K_MSEC(150));
    }
    esp_send_raw(req, req_len);

    /* Confirm via HTTP status (tolerate +IPD prefix) */
    int status = 0;
    if (wait_for_http_status(&status, 6000) != 0) {
        printk("HTTP status not seen\n");
        return -1;
    }
    if (!(status >= HTTP_STATUS_SUCCESS_MIN && status <= HTTP_STATUS_SUCCESS_MAX)) {
        printk("HTTP status not successful: %d\n", status);
        return -1;
    }

    /* Optional body confirmation token */
    if (wait_for_body_confirmation(4000) != 0) {
        printk("Body confirmation token not found (optional)\n");
        /* Still treat as success if only 2xx is required */
    }

    return 0;
}

void net_thread(void *a, void *b, void *c)
{
    ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);

    printk("Init UART for ESP...\n");
    if (esp_init() != 0) {
        printk("ESP UART init failed, net thread exiting.\n");
        return;
    }
    k_sleep(K_MSEC(200));

    while (1) {
        if (esp_connect_wifi() == 0) {
            printk("Wi‑Fi connected.\n");

            /* Flush buffered measurements as fast as possible */
            while (1) {
                struct measurement m;
                int rc = meas_buffer_peek(&m);
                if (rc == 0) {
                    char t_str[24], h_str[24], p_str[24];
                    if (sensor_value_to_str(&m.temp,  t_str, sizeof(t_str))) strcpy(t_str, "0");
                    if (sensor_value_to_str(&m.hum,   h_str, sizeof(h_str))) strcpy(h_str, "0");
                    if (sensor_value_to_str(&m.press, p_str, sizeof(p_str))) strcpy(p_str, "0");

                    char path[256];
                    snprintk(path, sizeof(path),
                             "%s?temperature=%s&humidity=%s&pressure=%s&ts_ms=%lld",
                             HTTP_PATH, t_str, h_str, p_str, (long long)m.timestamp_ms);

                    if (esp_http_get(HTTP_HOST, HTTP_PORT, path) == 0) {
                        (void)meas_buffer_drop_oldest(); /* commit only after confirmed */
#if NET_FLUSH_DELAY_MS > 0
                        k_sleep(K_MSEC(NET_FLUSH_DELAY_MS));
#endif
                    } else {
                        printk("HTTP send failed/not confirmed; retaining item and reconnecting.\n");
                        goto reconnect;
                    }
                } else if (rc == -ENOENT) {
                    k_sleep(K_MSEC(NET_IDLE_PERIOD_MS));
                } else {
                    printk("Buffer peek error: %d\n", rc);
                    k_sleep(K_MSEC(200));
                }
            }
        } else {
            printk("Wi‑Fi connect failed, retrying...\n");
            k_sleep(K_SECONDS(3));
        }
reconnect:
        k_sleep(K_SECONDS(2));
    }
}