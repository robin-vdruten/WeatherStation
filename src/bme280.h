#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Thread entry for the sensor polling thread (BME280) */
void sensor_thread(void *a, void *b, void *c);

#ifdef __cplusplus
}
#endif