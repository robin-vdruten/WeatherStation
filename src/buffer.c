#include "buffer.h"
#include "config.h"

#include <string.h>

/* Ring buffer storage */
static struct measurement g_buf[MEAS_BUFFER_CAPACITY];
static size_t g_head;   /* next write index */
static size_t g_tail;   /* next read index (oldest) */
static size_t g_count;  /* number of valid items */
static size_t g_overwrites;

static K_MUTEX_DEFINE(g_buf_mutex);

static inline size_t inc_idx(size_t idx)
{
    return (idx + 1) % MEAS_BUFFER_CAPACITY;
}

int meas_buffer_push(const struct measurement *m)
{
    if (!m) {
        return -EINVAL;
    }
    k_mutex_lock(&g_buf_mutex, K_FOREVER);

    g_buf[g_head] = *m;             /* copy */
    g_head = inc_idx(g_head);

    if (g_count == MEAS_BUFFER_CAPACITY) {
        /* overwrite oldest */
        g_tail = inc_idx(g_tail);
        g_overwrites++;
    } else {
        g_count++;
    }

    k_mutex_unlock(&g_buf_mutex);
    return 0;
}

int meas_buffer_pop(struct measurement *out)
{
    if (!out) {
        return -EINVAL;
    }
    k_mutex_lock(&g_buf_mutex, K_FOREVER);

    if (g_count == 0) {
        k_mutex_unlock(&g_buf_mutex);
        return -ENOENT;
    }

    *out = g_buf[g_tail];           /* copy */
    g_tail = inc_idx(g_tail);
    g_count--;

    k_mutex_unlock(&g_buf_mutex);
    return 0;
}

int meas_buffer_peek(struct measurement *out)
{
    if (!out) {
        return -EINVAL;
    }
    k_mutex_lock(&g_buf_mutex, K_FOREVER);

    if (g_count == 0) {
        k_mutex_unlock(&g_buf_mutex);
        return -ENOENT;
    }

    *out = g_buf[g_tail];           /* copy without removing */

    k_mutex_unlock(&g_buf_mutex);
    return 0;
}

int meas_buffer_drop_oldest(void)
{
    k_mutex_lock(&g_buf_mutex, K_FOREVER);

    if (g_count == 0) {
        k_mutex_unlock(&g_buf_mutex);
        return -ENOENT;
    }

    g_tail = inc_idx(g_tail);
    g_count--;

    k_mutex_unlock(&g_buf_mutex);
    return 0;
}

size_t meas_buffer_count(void)
{
    k_mutex_lock(&g_buf_mutex, K_FOREVER);
    size_t n = g_count;
    k_mutex_unlock(&g_buf_mutex);
    return n;
}

size_t meas_buffer_capacity(void)
{
    return MEAS_BUFFER_CAPACITY;
}

size_t meas_buffer_overwrite_count(void)
{
    k_mutex_lock(&g_buf_mutex, K_FOREVER);
    size_t n = g_overwrites;
    k_mutex_unlock(&g_buf_mutex);
    return n;
}