/**
 * @file uart_port.h
 * @brief Sets up a USART of an STM32F4 for the driver in uart.h, for a firmware without CubeMX.
 *
 * Takes care of what uart_init() leaves to CubeMX: pins, clock, baud rate and interrupt. It also brings USART1_IRQHandler
 * and USART2_IRQHandler; a project with handlers of its own does not compile this folder.
 */
#ifndef UART_PORT_H
#define UART_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup uart_port_stm32
 *  @{
 */

#ifndef UART_PORT_IRQ_PRIORITY
#define UART_PORT_IRQ_PRIORITY 1u   /**< of both interrupts; a received byte may wait just for the length of the next one */
#endif

/** The serial lines that can be opened. Both have their pins on every Nucleo-64 and Discovery board. */
typedef enum {
    UART_PORT_1,   /**< USART1: PA9 sends, PA10 receives; D8 and D2 on a Nucleo-64 */
    UART_PORT_2,   /**< USART2: PA2 sends, PA3 receives; on a Nucleo-64 these go to the ST-LINK and its COM port */
} uart_port_t;

/**
 * Opens a line with 8 data bits, no parity and one stop bit. The clock must be running at its final speed, and
 * SystemCoreClock must tell it.
 * @param u     UART instance; must stay where it is.
 * @param port  Which line. Each can be used once.
 * @param baud  Bits per second.
 * @return false if the buffer sizes of the driver are invalid.
 */
bool uart_port_open(uart_t *u, uart_port_t port, uint32_t baud);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* UART_PORT_H */
