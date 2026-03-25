#pragma once

#include <zephyr/kernel.h>
#include <zephyr/drivers/sensor.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A single measurement item placed in the buffer */
struct measurement {
    struct sensor_value temp;
    struct sensor_value press;
    struct sensor_value hum;
    int64_t timestamp_ms;
};

/* Push a measurement into the buffer.
 * Overwrites the oldest element if the buffer is full.
 * Returns 0 on success (including overwrite case), negative on error.
 */
int meas_buffer_push(const struct measurement *m);

/* Pop the oldest measurement from the buffer.
 * Returns 0 on success, -ENOENT if the buffer is empty, negative on error.
 * Note: Prefer peek + drop for "send-commit" semantics.
 */
int meas_buffer_pop(struct measurement *out);

/* Peek the oldest measurement without removing it.
 * Returns 0 on success, -ENOENT if empty.
 */
int meas_buffer_peek(struct measurement *out);

/* Drop (remove) the oldest measurement.
 * Returns 0 on success, -ENOENT if empty.
 */
int meas_buffer_drop_oldest(void);

/* Current number of items in the buffer */
size_t meas_buffer_count(void);

/* Buffer capacity (constant at build time) */
size_t meas_buffer_capacity(void);

/* Optional: stats for overwritten entries (drops) */
size_t meas_buffer_overwrite_count(void);

#ifdef __cplusplus
}
#endif