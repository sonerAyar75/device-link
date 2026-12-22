/** @file comm_uart.c @brief UART ↔ comm adapter (see comm_uart.h). */
#include "comm_uart.h"

/**
 * comm_io_t::write: hands one frame to the UART driver.
 * @param ctx   The adapter.
 * @param data  The frame.
 * @param len   Its length.
 * @return Whether it was queued.
 */
static bool io_write(void *ctx, const uint8_t *data, size_t len)
{
    return uart_write(((comm_uart_t *)ctx)->uart, data, len);
}

/**
 * comm_io_t::millis: the time base given to comm_uart_bind().
 * @param ctx  The adapter.
 * @return Milliseconds; wraps.
 */
static uint32_t io_millis(void *ctx) { return ((comm_uart_t *)ctx)->millis(); }

void comm_uart_bind(comm_uart_t *a, uart_t *uart, comm_t *comm, uint32_t (*millis)(void))
{
    a->uart = uart;
    a->comm = comm;
    a->millis = millis;
    a->io.ctx = a;
    a->io.write = io_write;
    a->io.millis = io_millis;
}

void comm_uart_poll(comm_uart_t *a)
{
    uint8_t buf[32];
    size_t n;
    while ((n = uart_read(a->uart, buf, sizeof buf)) > 0u) comm_feed(a->comm, buf, n);
    comm_poll(a->comm);
}
