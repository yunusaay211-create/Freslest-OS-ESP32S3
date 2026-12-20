#pragma once
#include "host_idf.h"
typedef struct host_frame_queue *QueueHandle_t;
#ifdef DOOM_THREADED_FRAME_TEST
QueueHandle_t xQueueCreate(unsigned count, size_t size);
int xQueueReceive(QueueHandle_t queue, void *item, TickType_t timeout);
int xQueueSend(QueueHandle_t queue, const void *item, TickType_t timeout);
void vQueueDelete(QueueHandle_t queue);
#else
// The single-threaded LCD tests use the synchronous presentation fallback.
static inline QueueHandle_t xQueueCreate(unsigned n, size_t s) { (void)n; (void)s; return NULL; }
static inline int xQueueReceive(QueueHandle_t q, void *p, TickType_t t) {
    (void)q; (void)p; (void)t; abort();
}
static inline int xQueueSend(QueueHandle_t q, const void *p, TickType_t t) {
    (void)q; (void)p; (void)t; abort();
}
static inline void vQueueDelete(QueueHandle_t q) { (void)q; }
#endif
