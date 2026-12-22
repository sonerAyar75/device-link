/** @file crc16.c @brief Bitwise CRC-16/CCITT-FALSE (small; fast enough for a UART link). */
#include "comm/crc16.h"

uint16_t crc16_update(uint16_t crc, const uint8_t *data, size_t len)
{
    uint32_t c = crc;                     /* 32-bit work register avoids int promotions */
    for (size_t i = 0; i < len; i++) {
        c ^= (uint32_t)data[i] << 8;
        for (int b = 0; b < 8; b++) c = (c & 0x8000u) ? ((c << 1) ^ 0x1021u) : (c << 1);
        c &= 0xFFFFu;
    }
    return (uint16_t)c;
}
