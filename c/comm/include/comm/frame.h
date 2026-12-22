/**
 * @file frame.h
 * @brief Frame encoding and a byte-at-a-time parser. Knows nothing about commands or I/O.
 *
 * The engine (comm.h) uses both; on their own they serve a gateway, a logger or a host written in C.
 *
 * @code{.c}
 * static frame_parser_t parser;
 * frame_parser_reset(&parser);
 *
 * frame_t f;
 * if (frame_parser_feed(&parser, byte, &f) == FRAME_OK) log_frame(f.seq, f.cmd, f.payload, f.len);
 * @endcode
 */
#ifndef COMM_FRAME_H
#define COMM_FRAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comm/comm_config.h"
#include "comm/comm_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup comm_frame
 *  @{
 */

/** Largest encoded frame. */
#define FRAME_MAX_SIZE (COMM_FRAME_OVERHEAD + COMM_MAX_PAYLOAD)

/** A decoded frame. payload points into the parser and is valid until the next byte is fed. */
typedef struct {
    uint8_t seq;                   /**< sequence number */
    uint8_t cmd;                   /**< command or response code */
    uint8_t len;                   /**< payload length */
    const uint8_t *payload;        /**< payload bytes */
    uint16_t crc;                  /**< the frame's CRC field (identifies an exact retransmission) */
} frame_t;

/**
 * Encodes a frame.
 * @param seq      Sequence number.
 * @param cmd      Command or response code.
 * @param payload  Payload; may be NULL when @p len is 0.
 * @param len      Payload length.
 * @param out      Receives the frame.
 * @param cap      Size of @p out; FRAME_MAX_SIZE is always enough.
 * @return Number of bytes written to @p out, or 0 if @p len exceeds COMM_MAX_PAYLOAD or @p cap is too small.
 */
size_t frame_encode(uint8_t seq, uint8_t cmd, const uint8_t *payload, uint8_t len, uint8_t *out, size_t cap);

/** Parser result for one byte. */
typedef enum {
    FRAME_NONE = 0,       /**< need more bytes */
    FRAME_OK,             /**< a complete, valid frame is in *out */
    FRAME_BAD_CRC,        /**< a frame arrived but its CRC is wrong; dropped */
    FRAME_TOO_LONG,       /**< LEN exceeds COMM_MAX_PAYLOAD; dropped */
} frame_result_t;

/** Parser state (allocate statically; fields are private). */
typedef struct {
    uint8_t state;                             /**< what is expected next (frame.c) */
    uint16_t have;                             /**< bytes in buf */
    uint16_t need;                             /**< bytes of the complete frame, without SOF */
    uint8_t buf[3u + COMM_MAX_PAYLOAD + 2u];   /**< LEN SEQ CMD PAYLOAD CRC */
} frame_parser_t;

/**
 * Forgets a partial frame and searches for the next start of frame. Also initialises a new parser.
 * @param p  The parser.
 */
void frame_parser_reset(frame_parser_t *p);

/**
 * Whether part of a frame has been received.
 * @param p  The parser.
 * @return true in the middle of a frame.
 */
bool frame_parser_busy(const frame_parser_t *p);

/**
 * Feeds one byte.
 * Resynchronises on its own: noise between frames is skipped, a bad frame is dropped and the search for the next
 * SOF1 SOF2 starts again.
 * @param p    The parser.
 * @param b    The byte.
 * @param out  Receives the frame when the result is FRAME_OK; untouched otherwise.
 * @return What this byte completed.
 */
frame_result_t frame_parser_feed(frame_parser_t *p, uint8_t b, frame_t *out);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* COMM_FRAME_H */
