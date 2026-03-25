#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/sys/printk.h>

#include "bme280.h"
#include "buffer.h"
#include "config.h"

/* BME280 device handle (from any compatible node in DTS) */
static const struct device *const bme_dev = DEVICE_DT_GET_ANY(bosch_bme280);

static const struct device *check_bme280_device(void)
{
    if (bme_dev == NULL) {
        printk("Error: BME280 device not found in devicetree or not okay\n");
        return NULL;
    }
    if (!device_is_ready(bme_dev)) {
        printk("Error: Device \"%s\" not ready; check init logs\n", bme_dev->name);
        return NULL;
    }
    printk("BME280: Found device \"%s\"\n", bme_dev->name);
    return bme_dev;
}

void sensor_thread(void *a, void *b, void *c)
{
    ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);

    const struct device *dev = check_bme280_device();
    if (dev == NULL) {
        return;
    }

    while (1) {
        int rc = sensor_sample_fetch(dev);
        if (rc != 0) {
            printk("%s: sensor_sample_fetch failed: %d\n", dev->name, rc);
            k_sleep(K_MSEC(SENSOR_SAMPLE_PERIOD_MS));
            continue;
        }

        struct sensor_value temp, press, hum;

        rc = sensor_channel_get(dev, SENSOR_CHAN_AMBIENT_TEMP, &temp);
        if (rc) {
            printk("temp get failed: %d\n", rc);
            k_sleep(K_MSEC(SENSOR_SAMPLE_PERIOD_MS));
            continue;
        }
        rc = sensor_channel_get(dev, SENSOR_CHAN_PRESS, &press);
        if (rc) {
            printk("press get failed: %d\n", rc);
            k_sleep(K_MSEC(SENSOR_SAMPLE_PERIOD_MS));
            continue;
        }
        rc = sensor_channel_get(dev, SENSOR_CHAN_HUMIDITY, &hum);
        if (rc) {
            printk("hum get failed: %d\n", rc);
            k_sleep(K_MSEC(SENSOR_SAMPLE_PERIOD_MS));
            continue;
        }

        struct measurement m = {
            .temp = temp,
            .press = press,
            .hum = hum,
            .timestamp_ms = k_uptime_get(),
        };

        (void)meas_buffer_push(&m);

        printk("BME280 -> T:%d.%06d P:%d.%06d H:%d.%06d (buf %zu/%zu, overwrites:%zu)\n",
               temp.val1, temp.val2, press.val1, press.val2, hum.val1, hum.val2,
               meas_buffer_count(), meas_buffer_capacity(), meas_buffer_overwrite_count());

        k_sleep(K_MSEC(SENSOR_SAMPLE_PERIOD_MS));
    }
}