/**
 * @file bytes.h
 * @brief Little-endian field helpers for payloads. Independent of the CPU's own byte order.
 *
 * They access single bytes, so a field may start at any address; casting a payload pointer to a wider type instead
 * would fault on a CPU that requires alignment. None of them checks a length: compare request->len first.
 *
 * @code{.c}
 * static uint8_t on_move(void *ctx, const comm_request_t *req, comm_reply_t *reply)
 * {
 *     if (req->len != 4u) return COMM_ERR_BAD_LENGTH;
 *     const int32_t target = motor_move(ctx, comm_get_i32(req->data));
 *     comm_put_i32(reply->data, target);
 *     reply->len = 4u;
 *     return COMM_OK;
 * }
 * @endcode
 */
#ifndef COMM_BYTES_H
#define COMM_BYTES_H

#include <stdint.h>

/** @addtogroup comm_util
 *  @{
 */

/**
 * Writes 16 bits, low byte first.
 * @param p  Receives 2 bytes.
 * @param v  The number.
 */
static inline void comm_put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/**
 * Writes 32 bits, low byte first.
 * @param p  Receives 4 bytes.
 * @param v  The number.
 */
static inline void comm_put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/**
 * Writes a signed number in two's complement, low byte first.
 * @param p  Receives 4 bytes.
 * @param v  The number.
 */
static inline void comm_put_i32(uint8_t *p, int32_t v) { comm_put_u32(p, (uint32_t)v); }

/**
 * Reads 16 bits, low byte first.
 * @param p  2 bytes.
 * @return The number.
 */
static inline uint16_t comm_get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/**
 * Reads 32 bits, low byte first.
 * @param p  4 bytes.
 * @return The number.
 */
static inline uint32_t comm_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/**
 * Reads a signed number in two's complement, low byte first.
 * @param p  4 bytes.
 * @return The number.
 */
static inline int32_t comm_get_i32(const uint8_t *p) { return (int32_t)comm_get_u32(p); }

/** @} */

#endif /* COMM_BYTES_H */
