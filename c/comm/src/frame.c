/** @file frame.c @brief Frame encoder and parser (see frame.h). */
#include "comm/frame.h"

#include <string.h>

#include "comm/crc16.h"

/** Parser states: what the next byte is expected to be. */
enum {
    ST_SOF1 = 0,   /**< first start byte; everything else is noise */
    ST_SOF2,       /**< second start byte */
    ST_LEN,        /**< payload length */
    ST_BODY,       /**< SEQ, CMD, payload and CRC */
};

size_t frame_encode(uint8_t seq, uint8_t cmd, const uint8_t *payload, uint8_t len, uint8_t *out, size_t cap)
{
    const size_t total = COMM_FRAME_OVERHEAD + (size_t)len;
    if (len > COMM_MAX_PAYLOAD || cap < total || (len > 0u && payload == NULL)) return 0u;
    out[0] = COMM_SOF1;
    out[1] = COMM_SOF2;
    out[2] = len;
    out[3] = seq;
    out[4] = cmd;
    if (len > 0u) memcpy(&out[5], payload, len);
    const uint16_t crc = crc16(&out[2], 3u + (size_t)len);
    out[5u + len] = (uint8_t)crc;
    out[6u + len] = (uint8_t)(crc >> 8);
    return total;
}

void frame_parser_reset(frame_parser_t *p)
{
    p->state = ST_SOF1;
    p->have = 0u;
    p->need = 0u;
}

bool frame_parser_busy(const frame_parser_t *p) { return p->state != ST_SOF1; }

frame_result_t frame_parser_feed(frame_parser_t *p, uint8_t b, frame_t *out)
{
    switch (p->state) {
    case ST_SOF1:
        if (b == COMM_SOF1) p->state = ST_SOF2;
        return FRAME_NONE;

    case ST_SOF2:
        if (b == COMM_SOF2) p->state = ST_LEN;
        else if (b != COMM_SOF1) p->state = ST_SOF1;   /* "AA AA 55" still starts a frame */
        return FRAME_NONE;

    case ST_LEN:
        if (b > COMM_MAX_PAYLOAD) {
            frame_parser_reset(p);
            return FRAME_TOO_LONG;
        }
        p->buf[0] = b;
        p->have = 1u;
        p->need = (uint16_t)(3u + b + 2u);
        p->state = ST_BODY;
        return FRAME_NONE;

    default: { /* ST_BODY */
        p->buf[p->have++] = b;
        if (p->have < p->need) return FRAME_NONE;
        const uint8_t len = p->buf[0];
        const uint16_t got = (uint16_t)(p->buf[3u + len] | (p->buf[4u + len] << 8));
        frame_parser_reset(p);
        if (crc16(p->buf, 3u + (size_t)len) != got) return FRAME_BAD_CRC;
        out->len = len;
        out->seq = p->buf[1];
        out->cmd = p->buf[2];
        out->payload = &p->buf[3];
        out->crc = got;
        return FRAME_OK;
    }
    }
}
