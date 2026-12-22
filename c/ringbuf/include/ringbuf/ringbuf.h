/**
 * @file ringbuf.h
 * @brief Lock-free single-producer / single-consumer byte ring buffer.
 *
 * Typical use: a UART receive interrupt is the producer, the main loop is the consumer (or the other way round
 * for transmit). No locks and no disabled interrupts are needed as long as there is exactly ONE producer and
 * ONE consumer, because each side writes only its own index.
 *
 * - The caller provides the storage; its size must be a power of two (2 … 32768).
 * - Indices run freely and wrap; the full capacity (size) is usable.
 * - Portable C99: no MCU headers. On a single-core MCU a compiler barrier is enough; on a multi-core host define
 *   RINGBUF_BARRIER() as a real memory barrier.
 *
 * Who may call what:
 * | Producer only            | Consumer only                     | Either side |
 * |--------------------------|-----------------------------------|-------------|
 * | ringbuf_put, _write      | ringbuf_get, _read, _peek, _clear | _count, _free, _is_empty |
 */
#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup ringbuf
 *  @{
 */

#ifndef RINGBUF_BARRIER
/** Keeps the compiler from moving buffer accesses across an index update. */
#if defined(_MSC_VER)
void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
#define RINGBUF_BARRIER() _ReadWriteBarrier()
#else
#define RINGBUF_BARRIER() __asm__ __volatile__("" ::: "memory")
#endif
#endif

/**
 * Index type. 16 bits is atomic on Cortex-M; on 8-bit AVR define RINGBUF_INDEX_T as uint8_t (buffers ≤ 128 bytes)
 * or protect the reads, because a 16-bit load there takes two instructions.
 */
#ifndef RINGBUF_INDEX_T
#define RINGBUF_INDEX_T uint16_t
#endif
/** Type of the read and write positions. */
typedef RINGBUF_INDEX_T ringbuf_index_t;

/** Ring buffer state. Treat as opaque; fields are public only so it can be allocated statically. */
typedef struct {
    uint8_t *data;                    /**< caller-provided storage */
    ringbuf_index_t mask;             /**< size − 1 */
    volatile ringbuf_index_t head;    /**< next write position (written by the producer only) */
    volatile ringbuf_index_t tail;    /**< next read position (written by the consumer only) */
} ringbuf_t;

/**
 * Initialises the buffer.
 * @param rb       The buffer.
 * @param storage  Memory of @p size bytes, owned by the caller for the buffer's lifetime.
 * @param size     Power of two, 2 … half the index range (32768 for 16-bit indices).
 * @return false if @p size is not allowed (the buffer is then unusable).
 */
bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, size_t size);

/**
 * Capacity of the buffer.
 * @param rb  The buffer.
 * @return Bytes.
 */
size_t ringbuf_capacity(const ringbuf_t *rb);

/**
 * Bytes waiting to be read. Either side may call it; the other side may change the answer at any moment.
 * @param rb  The buffer.
 * @return Bytes.
 */
size_t ringbuf_count(const ringbuf_t *rb);

/**
 * Bytes that can still be written.
 * @param rb  The buffer.
 * @return Bytes.
 */
size_t ringbuf_free(const ringbuf_t *rb);

/**
 * Whether nothing is waiting.
 * @param rb  The buffer.
 * @return true if empty.
 */
bool ringbuf_is_empty(const ringbuf_t *rb);

/**
 * Producer: appends one byte.
 * @param rb  The buffer.
 * @param b   The byte.
 * @return false if full (the byte is dropped).
 */
bool ringbuf_put(ringbuf_t *rb, uint8_t b);

/**
 * Producer: appends several bytes.
 * @param rb   The buffer.
 * @param src  Bytes to append.
 * @param len  Number of bytes.
 * @return Number written; less than @p len when the buffer fills up.
 */
size_t ringbuf_write(ringbuf_t *rb, const uint8_t *src, size_t len);

/**
 * Consumer: removes one byte.
 * @param rb  The buffer.
 * @param b   Receives the byte.
 * @return false if empty.
 */
bool ringbuf_get(ringbuf_t *rb, uint8_t *b);

/**
 * Consumer: removes several bytes.
 * @param rb   The buffer.
 * @param dst  Receives the bytes.
 * @param max  Size of @p dst.
 * @return Number read.
 */
size_t ringbuf_read(ringbuf_t *rb, uint8_t *dst, size_t max);

/**
 * Consumer: looks at a byte without removing it.
 * @param rb      The buffer.
 * @param offset  Positions from the oldest byte (0 = the oldest).
 * @param b       Receives the byte.
 * @return false if fewer than @p offset + 1 bytes are waiting.
 */
bool ringbuf_peek(const ringbuf_t *rb, size_t offset, uint8_t *b);

/**
 * Consumer: discards everything waiting.
 * @param rb  The buffer.
 */
void ringbuf_clear(ringbuf_t *rb);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* RINGBUF_H */
