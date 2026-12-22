/**
 * @file crc16.h
 * @brief CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final XOR. Check("123456789") = 0x29B1.
 *
 * Computed bit by bit: no table, so it costs little flash. A table would only pay off on links far faster than a UART.
 */
#ifndef COMM_CRC16_H
#define COMM_CRC16_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup comm_util
 *  @{
 */

#define CRC16_INIT 0xFFFFu   /**< start value of a CRC */

/**
 * Continues a CRC over more bytes.
 * @param crc   CRC so far; start with CRC16_INIT.
 * @param data  Bytes to add.
 * @param len   Number of bytes.
 * @return The new CRC.
 */
uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len);

/**
 * CRC of a whole buffer.
 * @param data  The bytes.
 * @param len   Number of bytes.
 * @return The CRC.
 */
static inline uint16_t crc16(const uint8_t *data, size_t len) { return crc16_update(CRC16_INIT, data, len); }

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* COMM_CRC16_H */
