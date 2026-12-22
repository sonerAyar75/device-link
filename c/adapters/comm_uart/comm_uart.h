/**
 * @file comm_uart.h
 * @brief Adapter: connects a uart_t (driver) to a comm_t (protocol). The only file that knows both.
 *
 * The protocol library defines the port (comm_io_t); this adapter implements it with the UART driver and moves
 * received bytes from the driver's buffer into comm_feed(). Another transport (USB-CDC, RS-485) gets its own
 * adapter; comm and the driver stay untouched.
 *
 * The header "uart.h" is found through the include path: the folder of the chip decides which driver is used.
 *
 * @code{.c}
 * static uart_t uart;
 * static comm_t link;
 * static comm_uart_t adapter;
 *
 * uart_init(&uart, USART2);                                  // STM32F4; on AVR: uart_init(&uart, 115200)
 * comm_uart_bind(&adapter, &uart, &link, HAL_GetTick);       // first the adapter …
 * comm_init(&link, &adapter.io, &config, routes, n_routes);  // … then the engine on top of it
 * comm_announce_boot(&link);
 * for (;;) comm_uart_poll(&adapter);
 * @endcode
 */
#ifndef COMM_UART_H
#define COMM_UART_H

#include <stdint.h>

#include "comm/comm.h"
#include "uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup comm_uart
 *  @{
 */

/** One UART link. Allocate statically. */
typedef struct {
    uart_t *uart;               /**< the driver */
    comm_t *comm;               /**< the protocol engine this link feeds */
    uint32_t (*millis)(void);   /**< time base, for example HAL_GetTick */
    comm_io_t io;               /**< pass &adapter.io to comm_init */
} comm_uart_t;

/**
 * Prepares the port. Call BEFORE comm_init(&comm, &a->io, …).
 * @param a       The adapter.
 * @param uart    The driver, already initialised.
 * @param comm    The protocol engine this link feeds.
 * @param millis  Millisecond time base.
 */
void comm_uart_bind(comm_uart_t *a, uart_t *uart, comm_t *comm, uint32_t (*millis)(void));

/**
 * Main loop work: received bytes → comm, then the link watchdog. Never blocks.
 * @param a  The adapter.
 */
void comm_uart_poll(comm_uart_t *a);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* COMM_UART_H */
