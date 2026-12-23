/**
 * @file comm_protocol.h
 * @brief Wire-level constants shared by every implementation (C, C#, …). See docs/protocol.md.
 *
 * Frame: SOF1 SOF2 | LEN | SEQ | CMD | PAYLOAD[LEN] | CRC16 (little-endian)
 * CRC-16/CCITT-FALSE over LEN, SEQ, CMD and PAYLOAD.
 */
#ifndef COMM_PROTOCOL_H
#define COMM_PROTOCOL_H

/** @addtogroup comm_wire
 *  @{
 */

#define COMM_PROTO_VERSION_MAJOR 1u   /**< incompatible wire changes */
#define COMM_PROTO_VERSION_MINOR 1u   /**< compatible additions */

#define COMM_SOF1 0xAAu                /**< first start byte */
#define COMM_SOF2 0x55u                /**< second start byte */
#define COMM_FRAME_OVERHEAD 7u         /**< SOF1 SOF2 LEN SEQ CMD + CRC(2) */

/** Command code ranges. */
enum {
    /* 0x00 reserved (never valid) */
    COMM_CMD_PING = 0x01,          /**< → ACK [0x01, proto maj, proto min, max payload, app maj, app min, caps u32] */
    COMM_CMD_GET_NAME = 0x02,      /**< → ACK [0x02, name bytes (UTF-8, no terminator)] */
    COMM_CMD_SYSTEM_LAST = 0x0F,   /**< 0x03 … 0x0F reserved for future system commands */
    COMM_CMD_APP_FIRST = 0x10,     /**< application commands: 0x10 … 0x7F */
    COMM_CMD_APP_LAST = 0x7F,      /**< last application command */
    COMM_RSP_ACK = 0x80,           /**< [request cmd, reply data…] */
    COMM_RSP_NACK = 0x81,          /**< [request cmd, error code] */
    COMM_RSP_EVENT = 0x82,         /**< unsolicited, SEQ 0: [event code, data…] */
    COMM_CMD_URGENT = 0x83,        /**< host → device outside the request order, SEQ 0: [urgent code, id, data…] */
    /* 0x84 … 0xFF reserved */
};

/** NACK error codes. 0x01 … 0x3F are defined here; 0x40 … 0xFF belong to the application. */
enum {
    COMM_OK = 0x00,                /**< handler result: success (never sent in a NACK) */
    COMM_ERR_UNKNOWN_CMD = 0x01,   /**< no handler for this command */
    COMM_ERR_BAD_LENGTH = 0x02,    /**< payload length not what the command expects */
    COMM_ERR_BAD_VALUE = 0x03,     /**< a field is out of range */
    COMM_ERR_BUSY = 0x04,          /**< try again later */
    COMM_ERR_NOT_READY = 0x05,     /**< not allowed in the current state */
    COMM_ERR_NOT_SUPPORTED = 0x06, /**< known, but not available in this build */
    COMM_ERR_INTERNAL = 0x07,      /**< handler failed unexpectedly */
    COMM_ERR_APP_FIRST = 0x40,     /**< first error code of the application */
};

/** Event codes. 0x00 … 0x0F are system events; 0x10 … 0xFF belong to the application. */
enum {
    COMM_EVT_BOOT = 0x01,          /**< device (re)started: [proto maj, proto min]; the PC must forget old SEQ state */
    COMM_EVT_URGENT_DONE = 0x02,   /**< an urgent message was handled: [urgent code, id, result] */
    COMM_EVT_APP_FIRST = 0x10,     /**< first event code of the application */
};

/** Urgent codes. 0x00 … 0x0F are reserved; 0x10 … 0xFF belong to the application. */
enum {
    COMM_URGENT_APP_FIRST = 0x10,  /**< first urgent code of the application */
};

/** @} */

#endif /* COMM_PROTOCOL_H */
