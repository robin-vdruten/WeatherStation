#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "config.h"
#include "bme280.h"
#include "esp.h"

/* Start both threads */
K_THREAD_DEFINE(sensor_tid,
                SENSOR_THREAD_STACK_SIZE,
                sensor_thread, NULL, NULL, NULL,
                SENSOR_THREAD_PRIORITY, 0, 0);

K_THREAD_DEFINE(net_tid,
                NET_THREAD_STACK_SIZE,
                net_thread, NULL, NULL, NULL,
                NET_THREAD_PRIORITY, 0, 0);

int main(void)
{
    printk("Zephyr BME280 -> buffered -> ESP AT example starting...\n");
    /* Threads start automatically via K_THREAD_DEFINE */
    return 0;
}