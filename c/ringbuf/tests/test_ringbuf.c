/** @file test_ringbuf.c @brief Host tests for the ring buffer. */
#include "ringbuf/ringbuf.h"
#include "test.h"

static void rejects_bad_sizes(void)
{
    ringbuf_t rb;
    uint8_t mem[64];
    CHECK(!ringbuf_init(&rb, mem, 0));
    CHECK(!ringbuf_init(&rb, mem, 1));
    CHECK(!ringbuf_init(&rb, mem, 48));                /* not a power of two */
    CHECK(!ringbuf_init(&rb, NULL, 16));
    CHECK(!ringbuf_put(&rb, 1));                       /* an unusable buffer refuses everything */
    CHECK(ringbuf_init(&rb, mem, 64));
    CHECK_EQ(ringbuf_capacity(&rb), 64u);
}

static void fifo_order_and_full_capacity(void)
{
    ringbuf_t rb;
    uint8_t mem[8];
    ringbuf_init(&rb, mem, sizeof mem);
    for (uint8_t i = 0; i < 8; i++) CHECK(ringbuf_put(&rb, i));
    CHECK(!ringbuf_put(&rb, 99));                      /* all 8 bytes usable, the 9th refused */
    CHECK_EQ(ringbuf_count(&rb), 8u);
    CHECK_EQ(ringbuf_free(&rb), 0u);
    for (uint8_t i = 0; i < 8; i++) {
        uint8_t b = 0;
        CHECK(ringbuf_get(&rb, &b));
        CHECK_EQ(b, i);
    }
    uint8_t b;
    CHECK(!ringbuf_get(&rb, &b));
    CHECK(ringbuf_is_empty(&rb));
}

static void wraps_around_many_times(void)
{
    ringbuf_t rb;
    uint8_t mem[16];
    ringbuf_init(&rb, mem, sizeof mem);
    uint8_t next_in = 0, next_out = 0;
    for (int round = 0; round < 20000; round++) {      /* > 65536 bytes: the 16-bit indices wrap too */
        const size_t n = (size_t)(round % 7) + 1u;
        for (size_t i = 0; i < n; i++) ringbuf_put(&rb, next_in++);
        for (size_t i = 0; i < n; i++) {
            uint8_t b = 0;
            CHECK(ringbuf_get(&rb, &b));
            if (b != next_out++) { CHECK(0); return; }
        }
    }
    CHECK(ringbuf_is_empty(&rb));
}

static void bulk_write_and_read_are_partial_when_needed(void)
{
    ringbuf_t rb;
    uint8_t mem[8];
    ringbuf_init(&rb, mem, sizeof mem);
    const uint8_t src[12] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    CHECK_EQ(ringbuf_write(&rb, src, 5), 5u);
    CHECK_EQ(ringbuf_write(&rb, src + 5, 7), 3u);      /* only 3 slots left */
    uint8_t dst[12] = { 0 };
    CHECK_EQ(ringbuf_read(&rb, dst, 3), 3u);
    CHECK_MEM(dst, src, 3);
    CHECK_EQ(ringbuf_read(&rb, dst, 12), 5u);
    CHECK_MEM(dst, src + 3, 5);
}

static void peek_and_clear(void)
{
    ringbuf_t rb;
    uint8_t mem[4];
    ringbuf_init(&rb, mem, sizeof mem);
    ringbuf_put(&rb, 0xA1);
    ringbuf_put(&rb, 0xB2);
    uint8_t b = 0;
    CHECK(ringbuf_peek(&rb, 1, &b) && b == 0xB2);
    CHECK(!ringbuf_peek(&rb, 2, &b));
    CHECK_EQ(ringbuf_count(&rb), 2u);                  /* peek removes nothing */
    ringbuf_clear(&rb);
    CHECK(ringbuf_is_empty(&rb));
    CHECK_EQ(ringbuf_free(&rb), 4u);
}

int main(void)
{
    RUN(rejects_bad_sizes);
    RUN(fifo_order_and_full_capacity);
    RUN(wraps_around_many_times);
    RUN(bulk_write_and_read_are_partial_when_needed);
    RUN(peek_and_clear);
    return TEST_SUMMARY();
}
