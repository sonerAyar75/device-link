/**
 * @file bytes.h
 * @brief Little-endian field helpers for payloads. Independent of the CPU's own byte order.
 */
#ifndef COMM_BYTES_H
#define COMM_BYTES_H

#include <stdint.h>

/** @addtogroup comm_util
 *  @{
 */

/** Writes @p v to p[0 … 1], low byte first. */
static inline void comm_put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/** Writes @p v to p[0 … 3], low byte first. */
static inline void comm_put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/** Writes @p v to p[0 … 3] in two's complement, low byte first. */
static inline void comm_put_i32(uint8_t *p, int32_t v) { comm_put_u32(p, (uint32_t)v); }

/** Reads p[0 … 1], low byte first. */
static inline uint16_t comm_get_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

/** Reads p[0 … 3], low byte first. */
static inline uint32_t comm_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/** Reads p[0 … 3] as two's complement, low byte first. */
static inline int32_t comm_get_i32(const uint8_t *p) { return (int32_t)comm_get_u32(p); }

/** @} */

#endif /* COMM_BYTES_H */
