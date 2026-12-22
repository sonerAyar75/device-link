/**
 * @file ringbuf.c
 * @brief SPSC ring buffer implementation (see ringbuf.h).
 *
 * Ordering rule that makes it lock-free: the producer writes the data byte FIRST and publishes the new head
 * AFTER a barrier; the consumer reads the data byte FIRST and publishes the new tail AFTER a barrier. Each index
 * has a single writer, so no read-modify-write races exist.
 */
#include "ringbuf/ringbuf.h"

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, size_t size)
{
    const size_t max = ((size_t)(ringbuf_index_t)~(ringbuf_index_t)0 >> 1) + 1u;   /* half the index range */
    rb->data = storage;
    rb->head = 0;
    rb->tail = 0;
    rb->mask = 0;
    if (storage == NULL || size < 2u || size > max || (size & (size - 1u)) != 0u) {
        rb->data = NULL;
        return false;
    }
    rb->mask = (ringbuf_index_t)(size - 1u);
    return true;
}

size_t ringbuf_capacity(const ringbuf_t *rb) { return rb->data ? (size_t)rb->mask + 1u : 0u; }

size_t ringbuf_count(const ringbuf_t *rb)
{
    const ringbuf_index_t h = rb->head;
    const ringbuf_index_t t = rb->tail;
    return (ringbuf_index_t)(h - t);      /* free-running indices: the difference is the fill level */
}

size_t ringbuf_free(const ringbuf_t *rb) { return ringbuf_capacity(rb) - ringbuf_count(rb); }

bool ringbuf_is_empty(const ringbuf_t *rb) { return rb->head == rb->tail; }

bool ringbuf_put(ringbuf_t *rb, uint8_t b)
{
    if (rb->data == NULL || ringbuf_free(rb) == 0u) return false;
    const ringbuf_index_t h = rb->head;
    rb->data[h & rb->mask] = b;
    RINGBUF_BARRIER();                    /* data before index */
    rb->head = (ringbuf_index_t)(h + 1u);
    return true;
}

size_t ringbuf_write(ringbuf_t *rb, const uint8_t *src, size_t len)
{
    if (rb->data == NULL) return 0u;
    size_t n = ringbuf_free(rb);
    if (len < n) n = len;
    ringbuf_index_t h = rb->head;
    for (size_t i = 0; i < n; i++, h++) rb->data[h & rb->mask] = src[i];
    RINGBUF_BARRIER();
    rb->head = h;                         /* publish all at once */
    return n;
}

bool ringbuf_get(ringbuf_t *rb, uint8_t *b)
{
    if (rb->data == NULL || ringbuf_is_empty(rb)) return false;
    const ringbuf_index_t t = rb->tail;
    *b = rb->data[t & rb->mask];
    RINGBUF_BARRIER();                    /* read the byte before releasing its slot */
    rb->tail = (ringbuf_index_t)(t + 1u);
    return true;
}

size_t ringbuf_read(ringbuf_t *rb, uint8_t *dst, size_t max)
{
    if (rb->data == NULL) return 0u;
    size_t n = ringbuf_count(rb);
    if (max < n) n = max;
    ringbuf_index_t t = rb->tail;
    for (size_t i = 0; i < n; i++, t++) dst[i] = rb->data[t & rb->mask];
    RINGBUF_BARRIER();
    rb->tail = t;
    return n;
}

bool ringbuf_peek(const ringbuf_t *rb, size_t offset, uint8_t *b)
{
    if (rb->data == NULL || offset >= ringbuf_count(rb)) return false;
    *b = rb->data[(ringbuf_index_t)(rb->tail + offset) & rb->mask];
    return true;
}

void ringbuf_clear(ringbuf_t *rb)
{
    RINGBUF_BARRIER();
    rb->tail = rb->head;
}
