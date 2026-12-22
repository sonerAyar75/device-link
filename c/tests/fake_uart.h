/** @file fake_uart.h @brief The wire behind the fake UART driver. */
#ifndef FAKE_UART_H
#define FAKE_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t in[512];    /**< bytes on their way to the board */
    size_t in_len;
    size_t in_read;     /**< how many of them the board has taken */
    uint8_t out[512];   /**< bytes the board has sent */
    size_t out_len;
    bool full;          /**< the send buffer takes nothing */
    uint32_t now_ms;
} fake_wire_t;

extern fake_wire_t g_wire;

#ifdef __cplusplus
}
#endif

#endif /* FAKE_UART_H */
