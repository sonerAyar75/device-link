/** @file fake_uart.c @brief Implements the functions of the driver headers in C, without a chip. */
#include "fake_uart.h"

#include <string.h>

#include "tick.h"
#include "uart.h"

fake_wire_t g_wire;

bool uart_write(uart_t *u, const uint8_t *data, size_t len)
{
    (void)u;
    if (g_wire.full || len > sizeof g_wire.out - g_wire.out_len) return false;
    memcpy(&g_wire.out[g_wire.out_len], data, len);
    g_wire.out_len += len;
    return true;
}

size_t uart_read(uart_t *u, uint8_t *dst, size_t max)
{
    (void)u;
    size_t n = g_wire.in_len - g_wire.in_read;
    if (n > max) n = max;
    memcpy(dst, &g_wire.in[g_wire.in_read], n);
    g_wire.in_read += n;
    return n;
}

uint32_t tick_millis(void) { return g_wire.now_ms; }
